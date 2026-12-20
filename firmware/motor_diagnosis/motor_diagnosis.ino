/*
  motor_diagnosis.ino
  ESP32 ile DC motor arıza teşhisi — Gömülü Sistem Tasarımı projesi

  Sınıflar: NORMAL / AŞIRI YÜK / DENGESİZLİK / GEVŞEK MONTAJ
  Sensörler: MPU6050 ya da MPU6500 (titreşim, ~1 kHz) + INA219 (akım, ~100 Hz)
  Çıktı:     OLED (SSD1306) + buzzer + Blynk bildirimi (sadece durum değişince)

  İki çalışma modu var (aşağıdaki AYARLAR bölümü):
    MODE_COLLECT 1 → Veri toplama. Seri porta her örnek için "ax,ay,az,akim" satırı basar.
                     edge-impulse-data-forwarder --baud-rate 921600 ile Edge Impulse'a gider.
                     Bu modda seri porta BAŞKA hiçbir şey yazılmaz (forwarder karışmasın diye).
    MODE_COLLECT 0 → Canlı teşhis. 1 sn'lik pencere toplar, sınıflandırır, OLED/buzzer/Blynk.

  Model:
    Edge Impulse kütüphanesi eklenene kadar classifyWindow() basit eşik kurallarıyla çalışır
    (sadece Wokwi'de ekran/buzzer/Blynk akışını test etmek için). Kütüphane gelince aşağıdaki
    #include satırını açmanız yeterli; kod otomatik olarak run_classifier()'a geçer.

  Not: OLED'in yerleşik fontunda Ş, Ğ, İ, Ü yok; ekranda ASCII karşılıkları kullanılıyor.
  ESP32 çekirdeği: 2.0.x (gerçek kart) ve 3.x (Wokwi) ile uyumlu yazıldı.
*/

// ---- Edge Impulse kütüphanesi gelince bu satırı açın (dosya adı projenizin adına göre değişir) ----
#include <motor-ariza_inferencing.h>
#ifndef EI_CLASSIFIER_FREQUENCY
#error "EI_CLASSIFIER_FREQUENCY tanimli degil"
#endif

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_INA219.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// =====================================================================
//                               AYARLAR
// =====================================================================
#define WOKWI_SIM          0   // Wokwi: 1  | Gerçek kart: 0
#define MODE_COLLECT       0   // 1: veri toplama  | 0: canlı teşhis
#define USE_BLYNK          1   // secrets.h yoksa kendiliğinden kapanır

#define SERIAL_BAUD        921600
// Motor gürültüsüne dayanıklı ayar: yavaş I2C + 500 Hz örnekleme.
// Hat temizse 400000 / 1000 yapılabilir. Veri toplamaya başladıktan sonra DEĞİŞTİRMEYİN.
#define I2C_HZ             100000UL
#define SAMPLE_HZ          500     // ivme okuma hızı (Edge Impulse'ta da bu frekans görünür)
#define WINDOW_MS          1000    // Bir sınıflandırma penceresi (Edge Impulse'taki window size ile AYNI olmalı)
#define CURRENT_EVERY_N    10      // Akım her 10 örnekte bir okunur (100 Hz), arada son değer tekrar edilir
#define N_AXES             4       // ax, ay, az, akim_mA

// Pinler (proje bağlamındaki öneriyle aynı)
#define PIN_SDA            21
#define PIN_SCL            22
#define PIN_PWMA           25
#define PIN_AIN1           26
#define PIN_AIN2           27
#define PIN_STBY           14
#define PIN_BUZZER         4
#define PIN_BUTTON         13      // DevKit üzerindeki BOOT tuşu → motor hızını değiştirir
#define PIN_SIM_CURRENT    34      // Sadece Wokwi: potansiyometre ile sahte akım

#define BUZZER_ACTIVE_LOW  0       // Buzzer modülünüz LOW verince ötüyorsa 1 yapın

// MPU6050 / MPU6500 (kartın üstünde MPU6050 yazsa da içinden MPU6500 çıkabiliyor; kod ikisini de destekler)
// Veri toplamaya başladıktan sonra aralığı değiştirmeyin.
#define MPU_ADDR           0x68
#define ACC_RANGE_REG      0x10    // ±8g (0x08: ±4g, 0x18: ±16g)
#define ACC_LSB_PER_G      4096.0f // ±8g için (±4g: 8192, ±16g: 2048)

// I2C hata yönetimi. Hat kilitlenirse ESP32 sürücüsü okuma başına ~1 sn bekler; bu süre koddan kısaltılamıyor.
// Bu yüzden donma fark edilince pencere atılır, hat ve sensör yeniden başlatılır.
#define FREEZE_US          20000UL // Tek okuma bundan uzun sürerse "donma"
#define MAX_CONSEC_ERRORS  5       // Art arda bu kadar hata = sensör koptu
#define MAX_WINDOW_ERRORS  10      // Pencerede en fazla bu kadar hatalı okuma (%1) kabul edilir

// Motor PWM (TB6612)
#define PWM_FREQ_HZ        20000   // 20 kHz: duyulmaz
#define PWM_RES_BITS       8
#define PWM_CHANNEL        2       // 2.x çekirdek için LEDC kanalı (0 tone() ile çakışabilir)
const uint8_t PWM_STEPS[] = {0, 40, 60, 80};   // %; BOOT tuşu sırayla gezer. %100 çıkarıldı: I2C kesintisi çok artıyor

// Kararlılık ve bildirim
#define CONF_MIN           0.70f   // Bunun altındaki tahminler "emin değil" sayılır
#define VOTE_WINDOWS       10      // Çoğunluk oylaması: son kaç pencereye bakılır (~11 sn)
#define VOTE_MIN           7       // Durum değişimi için bu pencerelerin en az kaçı aynı sınıfı demeli
#define MOTOR_ON_MA        50.0f   // Ortalama akım bunun altındaysa motor duruyor sayılır, teşhis yapılmaz
#define LIVE_START_PWM_IDX 2       // Canlı modda açılış hızı: PWM_STEPS[2] = %60 (demo hızı)
#define BLYNK_EVENT_CODE   "motor_fault"  // Blynk şablonundaki Event code ile aynı olmalı
#define EVENT_MIN_GAP_MS   10000UL // İki bildirim arası en az 10 sn (Blynk sınırı 5 sn)
#define MAX_EVENTS_PER_BOOT 60     // Günlük 100 olay kotasını korumak için

// Kural tabanlı geçici sınıflandırıcı eşikleri (sadece model gelene kadar)
#define TH_OVERLOAD_MA     350.0f
#define TH_VIB_RMS         0.30f   // m/s^2
#define TH_CREST           4.0f

// =====================================================================

#if __has_include("secrets.h")
  #include "secrets.h"
  #define HAS_SECRETS 1
#else
  #define HAS_SECRETS 0
#endif

#define BLYNK_ON (USE_BLYNK && HAS_SECRETS && !MODE_COLLECT)

#if BLYNK_ON
  #include <WiFi.h>
  #include <WiFiClient.h>
  #include <BlynkSimpleEsp32.h>
#endif

constexpr uint16_t WINDOW_SAMPLES = (uint32_t)SAMPLE_HZ * WINDOW_MS / 1000;
constexpr uint32_t PERIOD_US      = 1000000UL / SAMPLE_HZ;

#ifdef EI_CLASSIFIER_FREQUENCY
static_assert(EI_CLASSIFIER_RAW_SAMPLES_PER_FRAME == N_AXES,
              "Edge Impulse eksen sayisi N_AXES ile uyusmuyor");
static_assert(EI_CLASSIFIER_RAW_SAMPLE_COUNT == WINDOW_SAMPLES,
              "Edge Impulse pencere boyu SAMPLE_HZ/WINDOW_MS ile uyusmuyor");
#endif

// ---------------------------------------------------------------------
enum MotorState : uint8_t { ST_NORMAL = 0, ST_OVERLOAD, ST_IMBALANCE, ST_LOOSE, ST_COUNT, ST_UNKNOWN = 255 };

// Edge Impulse'ta etiketleri TAM OLARAK böyle yazın
const char* const EI_LABELS[ST_COUNT]   = {"normal", "asiri_yuk", "dengesizlik", "gevsek_montaj"};
// Telefon bildirimi (UTF-8 sorun değil)
const char* const FULL_LABELS[ST_COUNT] = {"NORMAL", "AŞIRI YÜK", "DENGESİZLİK", "GEVŞEK MONTAJ"};
// OLED: iki satır, büyük font (satır başına en fazla 10 karakter)
const char* const OLED_L1[ST_COUNT]     = {"NORMAL", "ASIRI YUK", "DENGE-", "GEVSEK"};
const char* const OLED_L2[ST_COUNT]     = {"",       "",          "SIZLIK", "MONTAJ"};

struct Result {
  MotorState state;
  float conf;
};

// ---------------------------------------------------------------------
Adafruit_INA219  ina219;
// Son iki değer: OLED çizerken ve çizdikten sonra I2C hızı. Yazılmazsa kütüphane hattı 100 kHz'e
// düşürür ve 1 kHz örnekleme yetişmez.
Adafruit_SSD1306 oled(128, 64, &Wire, -1, I2C_HZ, I2C_HZ);

bool mpuOk = false, inaOk = false, oledOk = false;
int  mpuId = -1;                                   // WHO_AM_I: 0x68 = MPU6050, 0x70 = MPU6500

static float windowBuf[WINDOW_SAMPLES * N_AXES];   // Edge Impulse'ın beklediği sırayla: ax,ay,az,I,ax,ay,...

uint8_t   pwmIdx = 0;
bool      speedChangeRequested = false;
uint32_t  overruns = 0, i2cErrors = 0, busFaults = 0;
uint8_t   consecErrors = 0;

MotorState currentState   = ST_NORMAL;
MotorState lastCandidate  = ST_UNKNOWN;
uint8_t    streak         = 0;
MotorState forcedState    = ST_UNKNOWN;    // Seri porttan test için zorlanan sınıf

// Son pencerenin özellikleri (seri çıktıda ve raporda işe yarar)
float featRms = 0, featCrest = 0, featMeanI = 0;
int   lastDspMs = -1, lastNnMs = -1;

// =====================================================================
//                         DONANIM YARDIMCILARI
// =====================================================================
void motorSetPercent(uint8_t pct) {
  uint32_t duty = (uint32_t)pct * ((1u << PWM_RES_BITS) - 1) / 100;
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(PIN_PWMA, duty);
#else
  ledcWrite(PWM_CHANNEL, duty);
#endif
}

void motorInit() {
  pinMode(PIN_AIN1, OUTPUT);
  pinMode(PIN_AIN2, OUTPUT);
  pinMode(PIN_STBY, OUTPUT);
  digitalWrite(PIN_AIN1, HIGH);   // tek yön
  digitalWrite(PIN_AIN2, LOW);
  digitalWrite(PIN_STBY, HIGH);
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(PIN_PWMA, PWM_FREQ_HZ, PWM_RES_BITS);
#else
  ledcSetup(PWM_CHANNEL, PWM_FREQ_HZ, PWM_RES_BITS);
  ledcAttachPin(PIN_PWMA, PWM_CHANNEL);
#endif
  motorSetPercent(0);
}

void buzzer(bool on) {
#if WOKWI_SIM
  if (on) tone(PIN_BUZZER, 2000); else noTone(PIN_BUZZER);   // Wokwi buzzer'ı pasif
#else
  bool level = BUZZER_ACTIVE_LOW ? !on : on;                  // Gerçek modül aktif buzzer
  digitalWrite(PIN_BUZZER, level ? HIGH : LOW);
#endif
}

void beep(uint8_t times, uint16_t ms) {
  for (uint8_t i = 0; i < times; i++) {
    buzzer(true);  delay(ms);
    buzzer(false); delay(ms);
  }
}

// BOOT tuşu: basılma anını yakalar (250 ms debounce)
bool buttonPressed() {
  static bool last = HIGH;
  static uint32_t lastMs = 0;
  bool now = digitalRead(PIN_BUTTON);
  bool pressed = false;
  if (last == HIGH && now == LOW && millis() - lastMs > 250) {
    pressed = true;
    lastMs = millis();
  }
  last = now;
  return pressed;
}

bool mpuWrite(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}

int mpuReadReg(uint8_t reg) {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return -1;
  if (Wire.requestFrom((uint8_t)MPU_ADDR, (uint8_t)1) != 1) return -1;
  return Wire.read();
}

// Adafruit_MPU6050 kimliği 0x68 olmayan çipi reddettiği için sensör doğrudan ayarlanıyor.
// İki çipte de ivme 1 kHz'de güncellenir ve filtre en geniş ayardadır.
bool mpuInit() {
  mpuId = mpuReadReg(0x75);                           // WHO_AM_I
  if (mpuId < 0) return false;
  mpuWrite(0x6B, 0x80);                               // sıfırla
  delay(100);
  bool ok = mpuWrite(0x6B, 0x01);                     // uyandır
  delay(50);
  if (mpuId == 0x68) {                                // MPU6050
    ok = mpuWrite(0x1A, 0x00) && ok;                  // DLPF 260 Hz
    ok = mpuWrite(0x19, 7) && ok;                     // 8 kHz / (1+7) = 1 kHz
  } else {                                            // MPU6500 ve benzerleri
    ok = mpuWrite(0x1A, 0x01) && ok;                  // iç hız 1 kHz
    ok = mpuWrite(0x19, 0) && ok;                     // bölme yok = 1 kHz
    ok = mpuWrite(0x1D, 0x00) && ok;                  // ivme filtresi (ayrı yazmaç): en geniş
  }
  ok = mpuWrite(0x1C, ACC_RANGE_REG) && ok;
  delay(50);
  return ok;
}

// Beslemesi anlık kesilen sensör cevap vermeye devam eder ama ayarları sıfırlanmıştır (yanlış ölçek, uyku).
bool mpuConfigOk() {
  for (int i = 0; i < 2; i++)                         // tek okuma hatasını sıfırlanma sanma
    if (mpuReadReg(0x1C) == ACC_RANGE_REG && mpuReadReg(0x6B) == 0x01) return true;
  return false;
}

bool readAccel(float &ax, float &ay, float &az);   // aşağıda tanımlı

// Kilitlenen I2C hattını açar ve sensörü yeniden ayarlar.
bool busRecover() {
  busFaults++;
  Wire.end();
  pinMode(PIN_SDA, INPUT_PULLUP);
  digitalWrite(PIN_SCL, HIGH);
  pinMode(PIN_SCL, OUTPUT_OPEN_DRAIN);
  for (int i = 0; i < 9; i++) {                       // yarım kalan baytı bitirip SDA'yı bıraktır
    digitalWrite(PIN_SCL, LOW);  delayMicroseconds(5);
    digitalWrite(PIN_SCL, HIGH); delayMicroseconds(5);
  }
  Wire.begin(PIN_SDA, PIN_SCL);
  Wire.setClock(I2C_HZ);
  consecErrors = 0;
  if (!mpuInit() || !mpuConfigOk()) return false;
  // Sıfırlanan sensörün ilk ölçümleri hatalı olabiliyor (tek örneklik ~1 g sıçrama). Bunları at.
  delay(100);
  float a, b, c;
  for (int i = 0; i < 20; i++) { readAccel(a, b, c); delay(1); }
  return true;
}

// Sadece ivmeyi (6 bayt) okur, 1 kHz'e yetişmek için.
bool readAccel(float &ax, float &ay, float &az) {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(0x3B);                                   // ACCEL_XOUT_H
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint8_t)MPU_ADDR, (uint8_t)6) != 6) return false;
  uint8_t b[6];
  for (int i = 0; i < 6; i++) b[i] = Wire.read();
  int16_t x = (int16_t)((b[0] << 8) | b[1]);
  int16_t y = (int16_t)((b[2] << 8) | b[3]);
  int16_t z = (int16_t)((b[4] << 8) | b[5]);
  // Gürültü bazen hata bildirmeden boş hat okutuyor: baytlar 0x00 ya da 0xFF gelir, ivme ~0 g çıkar.
  // Yerçekimi yüzünden gerçek ölçümün büyüklüğü ~1 g'dir; 0,25 g'nin altı bozuk okumadır.
  const float minRaw = 0.25f * ACC_LSB_PER_G;
  if ((float)x * x + (float)y * y + (float)z * z < minRaw * minRaw) return false;
  const float k = 9.80665f / ACC_LSB_PER_G;           // m/s^2
  ax = x * k; ay = y * k; az = z * k;
  return true;
}

// Hatalı okumada false döner ve mA değişmez.
bool readCurrent(float &mA) {
#if WOKWI_SIM
  mA = analogRead(PIN_SIM_CURRENT) * (600.0f / 4095.0f);   // pot: 0–600 mA
  return true;
#else
  float v = ina219.getCurrent_mA();
  if (!ina219.success()) return false;
  mA = v;
  return true;
#endif
}

// Tek örnek. Veri toplama ve canlı teşhis AYNI fonksiyonu kullanır → model eğitimde ne gördüyse sahada da onu görür.
// Tek tük hatada önceki değer kalır. Hat donduysa ya da sensör koptuysa false döner: örnek kullanılmamalı.
// 3 noktalı medyan: gürültünün I2C verisinde çevirdiği tek bitlik hataları (tek örneklik 0,25 g / 1 g
// sıçramaları) siler. Veri toplama ve canlı teşhis aynı filtreyi kullandığı için model de bunu görür.
static inline float med3(float a, float b, float c) {
  return max(min(a, b), min(max(a, b), c));
}

bool readSample(uint32_t idx, float *out) {
  static float ax = 0, ay = 0, az = 0, cur = 0;
  static float h[3][2];                               // her eksenin son 2 ham değeri
  static bool  hInit = false;
  uint32_t t = micros();
  bool ok = readAccel(ax, ay, az);
  if (micros() - t <= FREEZE_US && idx % CURRENT_EVERY_N == 0) ok = readCurrent(cur) && ok;
  if (ok) consecErrors = 0;
  else { i2cErrors++; consecErrors++; }
  const float raw[3] = {ax, ay, az};
  for (int k = 0; k < 3; k++) {
    if (!hInit) h[k][0] = h[k][1] = raw[k];
    out[k] = med3(h[k][0], h[k][1], raw[k]);
    h[k][0] = h[k][1];
    h[k][1] = raw[k];
  }
  hInit = true;
  out[3] = cur;
  return micros() - t <= FREEZE_US && consecErrors < MAX_CONSEC_ERRORS;
}

// =====================================================================
//                                 OLED
// =====================================================================
void oledCenter(const char *s, uint8_t size, int16_t y) {
  int16_t w = strlen(s) * 6 * size;
  oled.setTextSize(size);
  oled.setCursor(max(0, (128 - w) / 2), y);
  oled.print(s);
}

void oledScreen(const char *header, const char *big1, const char *big2,
                const char *line3, const char *line4) {
  if (!oledOk) return;
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);
  oled.setTextSize(1);
  oled.setCursor(0, 0);
  oled.print(header);
  oled.drawFastHLine(0, 9, 128, SSD1306_WHITE);
  if (big2 && big2[0]) {            // iki satırlık etiket
    oledCenter(big1, 2, 12);
    oledCenter(big2, 2, 28);
  } else {
    oledCenter(big1, 2, 20);
  }
  oled.setTextSize(1);
  oled.setCursor(0, 46); oled.print(line3);
  oled.setCursor(0, 56); oled.print(line4);
  oled.display();
}

void oledError(const char *msg) {
  oledScreen("HATA", "SENSOR", "YOK", msg, "Kablolari kontrol et");
}

// =====================================================================
//                                BLYNK
// =====================================================================
#if BLYNK_ON
bool       blynkTried = false;
uint32_t   lastBlynkTry = 0, lastEventMs = 0;
uint16_t   eventsSent = 0;
MotorState pendingEvent = ST_UNKNOWN;

void blynkBegin() {
  WiFi.mode(WIFI_STA);
#if WOKWI_SIM
  WiFi.begin("Wokwi-GUEST", "", 6);
#else
  WiFi.begin(WIFI_SSID, WIFI_PASS);
#endif
  Blynk.config(BLYNK_AUTH_TOKEN);     // bağlanmayı beklemez; internet yoksa sistem yine çalışır
}

bool blynkReady() { return WiFi.status() == WL_CONNECTED && Blynk.connected(); }

// Pencereler arasında çağrılır. Bağlantı yoksa en fazla 30 sn'de bir, 3 sn denenir.
void blynkService() {
  if (WiFi.status() != WL_CONNECTED) return;
  if (!Blynk.connected()) {
    if (!blynkTried || millis() - lastBlynkTry > 30000UL) {
      blynkTried = true;
      lastBlynkTry = millis();
      Blynk.connect(3000);
    }
    return;
  }
  Blynk.run();

  // Bekleyen bildirim (durum değiştiğinde bağlantı yoksa burada gönderilir)
  if (pendingEvent != ST_UNKNOWN && pendingEvent == currentState &&
      eventsSent < MAX_EVENTS_PER_BOOT &&
      (lastEventMs == 0 || millis() - lastEventMs > EVENT_MIN_GAP_MS)) {
    String msg = String("Motor durumu: ") + FULL_LABELS[pendingEvent];
    Blynk.logEvent(BLYNK_EVENT_CODE, msg);
    eventsSent++;
    lastEventMs = millis();
    pendingEvent = ST_UNKNOWN;
  } else if (pendingEvent != currentState) {
    pendingEvent = ST_UNKNOWN;        // durum zaten değişmiş, eski bildirimi atma
  }
}

void blynkPublish(const Result &r) {
  if (!blynkReady()) return;
  Blynk.virtualWrite(V0, FULL_LABELS[currentState]);   // String datastream
  Blynk.virtualWrite(V1, (int)(r.conf * 100));         // Güven %
  Blynk.virtualWrite(V2, featMeanI);                   // Akım mA
}

void blynkOnStateChange(MotorState to) {
  pendingEvent = (to == ST_NORMAL) ? ST_UNKNOWN : to;  // sadece arızaya geçişte bildirim
}
#else
void blynkBegin() {}
void blynkService() {}
bool blynkReady() { return false; }
void blynkPublish(const Result &) {}
void blynkOnStateChange(MotorState) {}
#endif

// =====================================================================
//                            SINIFLANDIRMA
// =====================================================================
void computeFeatures() {
  double m[3] = {0, 0, 0}, mi = 0;
  for (uint16_t i = 0; i < WINDOW_SAMPLES; i++) {
    const float *p = &windowBuf[i * N_AXES];
    m[0] += p[0]; m[1] += p[1]; m[2] += p[2]; mi += p[3];
  }
  for (int k = 0; k < 3; k++) m[k] /= WINDOW_SAMPLES;
  featMeanI = mi / WINDOW_SAMPLES;

  double sumsq = 0, peak = 0;
  for (uint16_t i = 0; i < WINDOW_SAMPLES; i++) {
    const float *p = &windowBuf[i * N_AXES];
    double dx = p[0] - m[0], dy = p[1] - m[1], dz = p[2] - m[2];   // yerçekimini (DC) çıkar
    double d2 = dx * dx + dy * dy + dz * dz;
    sumsq += d2;
    if (d2 > peak) peak = d2;
  }
  featRms   = sqrt(sumsq / WINDOW_SAMPLES);
  featCrest = featRms > 1e-3 ? sqrt(peak) / featRms : 0;   // yüksekse darbeli/düzensiz titreşim
}

#ifdef EI_CLASSIFIER_FREQUENCY
static int eiGetData(size_t offset, size_t length, float *out) {
  memcpy(out, windowBuf + offset, length * sizeof(float));
  return 0;
}

MotorState labelToState(const char *label) {
  for (uint8_t i = 0; i < ST_COUNT; i++)
    if (strcmp(label, EI_LABELS[i]) == 0) return (MotorState)i;
  return ST_UNKNOWN;
}

Result classifyWindow() {
  Result r = {ST_UNKNOWN, 0};
  signal_t sig;
  sig.total_length = EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE;
  sig.get_data = &eiGetData;
  ei_impulse_result_t res = {0};
  if (run_classifier(&sig, &res, false) != EI_IMPULSE_OK) return r;
  for (size_t i = 0; i < EI_CLASSIFIER_LABEL_COUNT; i++) {
    if (res.classification[i].value > r.conf) {
      r.conf = res.classification[i].value;
      r.state = labelToState(res.classification[i].label);
    }
  }
  lastDspMs = res.timing.dsp;
  lastNnMs  = res.timing.classification;
  return r;
}
#else
// GEÇİCİ: model gelene kadar basit kurallar. Wokwi'de potu çevirerek AŞIRI YÜK'ü,
// MPU6050 kaydırıcılarını pencere sırasında oynatarak DENGESİZLİK/GEVŞEK'i tetikleyebilirsiniz.
Result classifyWindow() {
  if (featMeanI > TH_OVERLOAD_MA)                      return {ST_OVERLOAD, 0.90f};
  if (featRms > TH_VIB_RMS && featCrest > TH_CREST)    return {ST_LOOSE, 0.80f};
  if (featRms > TH_VIB_RMS)                            return {ST_IMBALANCE, 0.80f};
  return {ST_NORMAL, 0.95f};
}
#endif

// Çoğunluk oylaması: son VOTE_WINDOWS pencerenin en az VOTE_MIN tanesi aynı sınıfı
// (en az CONF_MIN güvenle) verirse durum değişir. Tek tük hatalı pencereler ekrana yansımaz.
MotorState voteBuf[VOTE_WINDOWS];
uint8_t    voteIdx = 0, voteFill = 0;

void resetVotes() { voteIdx = 0; voteFill = 0; }

MotorState voteLeader(uint8_t &count) {
  uint8_t c[ST_COUNT] = {0};
  for (uint8_t i = 0; i < voteFill; i++)
    if (voteBuf[i] != ST_UNKNOWN) c[voteBuf[i]]++;
  MotorState best = ST_UNKNOWN;
  count = 0;
  for (uint8_t s = 0; s < ST_COUNT; s++)
    if (c[s] > count) { count = c[s]; best = (MotorState)s; }
  return best;
}

void updateState(const Result &r) {
  MotorState cand = (r.conf >= CONF_MIN) ? r.state : ST_UNKNOWN;
  voteBuf[voteIdx] = cand;
  voteIdx = (voteIdx + 1) % VOTE_WINDOWS;
  if (voteFill < VOTE_WINDOWS) voteFill++;

  uint8_t n;
  MotorState lead = voteLeader(n);
  if (lead != ST_UNKNOWN && lead != currentState && n >= VOTE_MIN) {
    cand = lead;
    currentState = cand;
    if (cand != ST_NORMAL) beep(3, 80);
    blynkOnStateChange(cand);
  }
}

// =====================================================================
//                             SERİ KOMUTLAR
// =====================================================================
void printHelp() {
  Serial.println(F("Komutlar: 0=NORMAL 1=ASIRI YUK 2=DENGESIZLIK 3=GEVSEK (test icin zorla)"));
  Serial.println(F("          a=otomatik  +/-=motor hizi  h=yardim"));
}

void changeSpeed(int dir) {
  int n = sizeof(PWM_STEPS);
  pwmIdx = (pwmIdx + n + dir) % n;
  motorSetPercent(PWM_STEPS[pwmIdx]);
}

void handleSerial() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c >= '0' && c <= '3') { forcedState = (MotorState)(c - '0'); Serial.printf("Zorlandi: %s\n", FULL_LABELS[forcedState]); }
    else if (c == 'a')        { forcedState = ST_UNKNOWN; Serial.println(F("Otomatik mod")); }
    else if (c == '+')        changeSpeed(+1);
    else if (c == '-')        changeSpeed(-1);
    else if (c == 'h')        printHelp();
  }
}

#if MODE_COLLECT
void collectScreen() {
  char big[12], l3[22];
  snprintf(big, sizeof(big), "PWM %%%u", PWM_STEPS[pwmIdx]);
  if (busFaults) snprintf(l3, sizeof(l3), "Kesinti: %lu", (unsigned long)busFaults);
  else           snprintf(l3, sizeof(l3), "%u Hz  ax,ay,az,mA", SAMPLE_HZ);
  oledScreen("VERI TOPLAMA", big, "", l3, "Hiz 15 sn'de degisir");
}
#endif

// =====================================================================
//                                 SETUP
// =====================================================================
void setup() {
  Serial.begin(SERIAL_BAUD);
  pinMode(PIN_BUTTON, INPUT_PULLUP);
  pinMode(PIN_BUZZER, OUTPUT);
  buzzer(false);
  motorInit();

  Wire.begin(PIN_SDA, PIN_SCL);
  Wire.setClock(I2C_HZ);

  oledOk = oled.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  mpuOk  = mpuInit();
#if !WOKWI_SIM
  inaOk = ina219.begin(&Wire);                      // varsayılan 32V/2A kalibrasyonu
#endif
  Wire.setClock(I2C_HZ);                            // kütüphaneler saati değiştirmiş olabilir

  if (!mpuOk) {
    Serial.println(F("HATA: MPU6050 bulunamadi (0x68)"));
    oledError("MPU6050 (0x68)");
    while (true) delay(1000);
  }
#if !WOKWI_SIM
  if (!inaOk) {
    Serial.println(F("HATA: INA219 bulunamadi (0x40)"));
    oledError("INA219 (0x40)");
    while (true) delay(1000);
  }
#endif

#if MODE_COLLECT
  pwmIdx = 1;                                       // veri toplama %40 ile başlar
  motorSetPercent(PWM_STEPS[pwmIdx]);
  collectScreen();
#else
  pwmIdx = LIVE_START_PWM_IDX;                      // canlı mod demo hızıyla başlar
  motorSetPercent(PWM_STEPS[pwmIdx]);
  oledScreen("TESHIS", "HAZIR", "", "Pencere: 1 sn", "");
  blynkBegin();
  Serial.printf("Ivme sensoru kimligi: 0x%02X\n", mpuId);
  printHelp();
#if !BLYNK_ON
  Serial.println(F("Blynk kapali (secrets.h yok ya da USE_BLYNK=0)"));
#endif
#endif
}

// =====================================================================
//                                 LOOP
// =====================================================================
#if MODE_COLLECT
// Sürekli akış: her örnek bir satır. Forwarder frekansı kendisi algılar.
// Motor gürültüsü ara sıra I2C hattını dondurur (~1 sn). Kod hattı toparlayıp devam eder, bozuk örnek
// gönderilmez; veride kısa bir kesinti olur. Sayı OLED'de "Kesinti" olarak görünür.
// Buzzer çalınmaz: breadboard'u titretip ivme verisini bozar.
void loop() {
  static uint32_t next = micros();
  static uint32_t idx = 0;

  while ((int32_t)(micros() - next) < 0) { }
  next += PERIOD_US;
  if ((int32_t)(micros() - next) > (int32_t)(10 * PERIOD_US)) next = micros();   // çok geride kaldıysa yeniden hizala

  float s[N_AXES];
  bool ok = readSample(idx, s);
  // Saniyede bir, akım okunmayan bir örnekte sensör ayarı kontrolü
  if (ok && idx % SAMPLE_HZ == 5) ok = mpuConfigOk();
  idx++;
  if (!ok) {                       // bozuk veri gönderme; hattı toparla ve devam et
    while (!busRecover()) delay(200);
    collectScreen();
    next = micros();
    return;
  }
  Serial.printf("%.4f,%.4f,%.4f,%.1f\r\n", s[0], s[1], s[2], s[3]);

  // Tuş yerine: hız her 15 sn'de bir kendiliğinden değişir (%40 <-> %60).
  // Böylece her 60 sn'lik kayıtta iki hız da bulunur.
  static uint32_t lastSwitch = millis();
  if (millis() - lastSwitch >= 15000UL) {
    lastSwitch = millis();
    pwmIdx = (pwmIdx == 1) ? 2 : 1;
    motorSetPercent(PWM_STEPS[pwmIdx]);
    collectScreen();
    next = micros();
  }
}

#else
// false: pencere bozuk, sınıflandırılmamalı
bool captureWindow() {
  uint32_t next = micros();
  uint32_t errStart = i2cErrors;
  for (uint16_t i = 0; i < WINDOW_SAMPLES; i++) {
    while ((int32_t)(micros() - next) < 0) { }
    if ((int32_t)(micros() - next) > (int32_t)PERIOD_US) overruns++;
    next += PERIOD_US;
    if (!readSample(i, &windowBuf[i * N_AXES])) return false;
    if (buttonPressed()) speedChangeRequested = true;
  }
  return i2cErrors - errStart <= MAX_WINDOW_ERRORS && mpuConfigOk();
}

void loop() {
  uint32_t t0 = millis();
  static uint8_t badWindows = 0;
  bool windowOk = captureWindow();

  if (speedChangeRequested || (!windowOk && buttonPressed())) { speedChangeRequested = false; changeSpeed(+1); }
  handleSerial();

  if (!windowOk) {                 // bozuk pencereyle tahmin yapma, son durum korunur
    bool recovered = busRecover();
    if (badWindows < 250) badWindows++;
    Serial.printf("Pencere atildi: i2c_hata=%lu donma/kopma=%lu sensor=%s\n",
                  (unsigned long)i2cErrors, (unsigned long)busFaults, recovered ? "duzeldi" : "YOK");
    if (badWindows >= 3) oledError("Okuma hatasi");
    blynkService();
    return;
  }
  badWindows = 0;

  computeFeatures();

  // Motor duruyorsa (pil çıkık ya da PWM %0) teşhis yapma: model bu durumu hiç görmedi
  if (featMeanI < MOTOR_ON_MA) {
    resetVotes();
    currentState = ST_NORMAL;
    char hs[22], ls[22];
    snprintf(hs, sizeof(hs), "PWM %%%-3u  Blynk:%s", PWM_STEPS[pwmIdx], blynkReady() ? "OK" : "--");
    snprintf(ls, sizeof(ls), "Akim: %.0f mA", featMeanI);
    oledScreen(hs, "MOTOR", "DURUYOR", "Teshis yapilmiyor", ls);
    Serial.printf("motor duruyor | I=%.1fmA | rms=%.3f\n", featMeanI, featRms);
    blynkService();
    return;
  }

  uint32_t tc = micros();
  Result r = classifyWindow();
  uint32_t classifyUs = micros() - tc;
  if (forcedState != ST_UNKNOWN) r = {forcedState, 1.0f};
  updateState(r);

  // OLED
  char header[22], l3[22], l4[22];
  snprintf(header, sizeof(header), "PWM %%%-3u  Blynk:%s", PWM_STEPS[pwmIdx], blynkReady() ? "OK" : "--");
  if (r.state == ST_UNKNOWN)       snprintf(l3, sizeof(l3), "Tahmin: emin degil");
  else {
    uint8_t vn;
    MotorState vl = voteLeader(vn);
    if (vl != ST_UNKNOWN && vl != currentState)
      snprintf(l3, sizeof(l3), "Aday:%-9.9s %u/%u", OLED_L1[vl], (unsigned)vn, (unsigned)VOTE_WINDOWS);
    else
      snprintf(l3, sizeof(l3), "Guven: %%%d  Oy:%u/%u", (int)(r.conf * 100), (unsigned)vn, (unsigned)VOTE_WINDOWS);
  }
  snprintf(l4, sizeof(l4), "Akim: %.0f mA", featMeanI);
  oledScreen(header, OLED_L1[currentState], OLED_L2[currentState], l3, l4);

  // Seri çıktı (raporda tablo için de kullanılabilir)
  uint8_t voteN;
  MotorState voteL = voteLeader(voteN);
  Serial.printf("oy=%s %u/%u | ", voteL == ST_UNKNOWN ? "?" : EI_LABELS[voteL], (unsigned)voteN, (unsigned)VOTE_WINDOWS);
  Serial.printf("tahmin=%s guven=%.2f | durum=%s | rms=%.3f crest=%.2f I=%.1fmA | "
                "siniflandirma=%luus dsp=%dms nn=%dms | gecikme=%lu i2c_hata=%lu donma=%lu | dongu=%lums\n",
                r.state == ST_UNKNOWN ? "?" : EI_LABELS[r.state], r.conf, EI_LABELS[currentState],
                featRms, featCrest, featMeanI,
                (unsigned long)classifyUs, lastDspMs, lastNnMs,
                (unsigned long)overruns, (unsigned long)i2cErrors, (unsigned long)busFaults, (unsigned long)(millis() - t0));

  blynkService();
  blynkPublish(r);
}
#endif