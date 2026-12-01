/*
  motor_diagnosis.ino
  ESP32 ile DC motor arıza teşhisi — Gömülü Sistem Tasarımı projesi

  Sınıflar: NORMAL / AŞIRI YÜK / DENGESİZLİK / GEVŞEK MONTAJ
  Sensörler: MPU6050 (titreşim, ~1 kHz) + INA219 (akım, ~100 Hz)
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
// #include <motor-fault-diagnosis_inferencing.h>

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_INA219.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// =====================================================================
//                               AYARLAR
// =====================================================================
#define WOKWI_SIM          1   // Wokwi: 1  | Gerçek kart: 0
#define MODE_COLLECT       0   // 1: veri toplama  | 0: canlı teşhis
#define USE_BLYNK          1   // secrets.h yoksa kendiliğinden kapanır

#define SERIAL_BAUD        921600
#define SAMPLE_HZ          1000    // MPU6050 okuma hızı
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
#define PIN_BUTTON         0       // DevKit üzerindeki BOOT tuşu → motor hızını değiştirir
#define PIN_SIM_CURRENT    34      // Sadece Wokwi: potansiyometre ile sahte akım

#define BUZZER_ACTIVE_LOW  0       // Buzzer modülünüz LOW verince ötüyorsa 1 yapın

// MPU6050
#define MPU_ADDR           0x68
#define ACC_RANGE          MPU6050_RANGE_4_G
#define ACC_LSB_PER_G      8192.0f // ±4g için. ±8g'ye geçerseniz 4096 yapın

// Motor PWM (TB6612)
#define PWM_FREQ_HZ        20000   // 20 kHz: duyulmaz
#define PWM_RES_BITS       8
#define PWM_CHANNEL        2       // 2.x çekirdek için LEDC kanalı (0 tone() ile çakışabilir)
const uint8_t PWM_STEPS[] = {0, 40, 60, 80, 100};   // %; BOOT tuşu sırayla gezer

// Kararlılık ve bildirim
#define CONF_MIN           0.70f   // Bunun altındaki tahminler "emin değil" sayılır
#define CONFIRM_WINDOWS    2       // Durum değişimi için art arda kaç pencere aynı sonucu vermeli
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
Adafruit_MPU6050 mpu;
Adafruit_INA219  ina219;
Adafruit_SSD1306 oled(128, 64, &Wire, -1);

bool mpuOk = false, inaOk = false, oledOk = false;

static float windowBuf[WINDOW_SAMPLES * N_AXES];   // Edge Impulse'ın beklediği sırayla: ax,ay,az,I,ax,ay,...

uint8_t   pwmIdx = 0;
bool      speedChangeRequested = false;
uint32_t  overruns = 0, i2cErrors = 0;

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

// MPU6050'den sadece ivmeyi (6 bayt) okur. Adafruit getEvent() 14 bayt okuduğu için 1 kHz'de yavaş kalır.
bool readAccel(float &ax, float &ay, float &az) {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(0x3B);                                   // ACCEL_XOUT_H
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint8_t)MPU_ADDR, (uint8_t)6) != 6) return false;
  int16_t x = (Wire.read() << 8) | Wire.read();
  int16_t y = (Wire.read() << 8) | Wire.read();
  int16_t z = (Wire.read() << 8) | Wire.read();
  const float k = 9.80665f / ACC_LSB_PER_G;           // m/s^2
  ax = x * k; ay = y * k; az = z * k;
  return true;
}

float readCurrent_mA() {
#if WOKWI_SIM
  return analogRead(PIN_SIM_CURRENT) * (600.0f / 4095.0f);   // pot: 0–600 mA
#else
  return inaOk ? ina219.getCurrent_mA() : 0.0f;
#endif
}

// Tek örnek. Veri toplama ve canlı teşhis AYNI fonksiyonu kullanır → model eğitimde ne gördüyse sahada da onu görür.
void readSample(uint32_t idx, float *out) {
  static float ax = 0, ay = 0, az = 0, cur = 0;
  if (!readAccel(ax, ay, az)) i2cErrors++;           // hata olursa önceki değer kalır
  if (idx % CURRENT_EVERY_N == 0) cur = readCurrent_mA();
  out[0] = ax; out[1] = ay; out[2] = az; out[3] = cur;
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

// Tek pencerelik titremeleri ve düşük güvenli tahminleri filtreler
void updateState(const Result &r) {
  MotorState cand = (r.conf >= CONF_MIN) ? r.state : ST_UNKNOWN;
  streak = (cand == lastCandidate) ? min<uint8_t>(streak + 1, 250) : 1;
  lastCandidate = cand;

  if (cand != ST_UNKNOWN && cand != currentState && streak >= CONFIRM_WINDOWS) {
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
  Wire.setClock(400000);

  oledOk = oled.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  mpuOk  = mpu.begin(MPU_ADDR, &Wire);
  if (mpuOk) {
    mpu.setAccelerometerRange(ACC_RANGE);
    mpu.setFilterBandwidth(MPU6050_BAND_260_HZ);   // DLPF geniş: motor frekansları kesilmesin
    mpu.setSampleRateDivisor(7);                    // 8 kHz / (1+7) = 1 kHz
  }
#if !WOKWI_SIM
  inaOk = ina219.begin(&Wire);                      // varsayılan 32V/2A kalibrasyonu
#endif
  Wire.setClock(400000);                            // kütüphaneler saati değiştirmiş olabilir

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
  char l3[22];
  snprintf(l3, sizeof(l3), "%u Hz  ax,ay,az,mA", SAMPLE_HZ);
  oledScreen("VERI TOPLAMA", "PWM %0", "", l3, "BOOT: hizi degistir");
#else
  oledScreen("TESHIS", "HAZIR", "", "Pencere: 1 sn", "");
  blynkBegin();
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
void loop() {
  static uint32_t next = micros();
  static uint32_t idx = 0;

  while ((int32_t)(micros() - next) < 0) { }
  next += PERIOD_US;
  if ((int32_t)(micros() - next) > (int32_t)(10 * PERIOD_US)) next = micros();   // çok geride kaldıysa yeniden hizala

  float s[N_AXES];
  readSample(idx++, s);
  Serial.printf("%.4f,%.4f,%.4f,%.1f\r\n", s[0], s[1], s[2], s[3]);

  if (buttonPressed()) {           // OLED yenilemesi ~25 ms sürer; hızı kayıtlar ARASINDA değiştirin
    changeSpeed(+1);
    char big[12];
    snprintf(big, sizeof(big), "PWM %%%u", PWM_STEPS[pwmIdx]);
    oledScreen("VERI TOPLAMA", big, "", "1000 Hz  ax,ay,az,mA", "BOOT: hizi degistir");
    next = micros();
  }
}

#else
void captureWindow() {
  uint32_t next = micros();
  for (uint16_t i = 0; i < WINDOW_SAMPLES; i++) {
    while ((int32_t)(micros() - next) < 0) { }
    if ((int32_t)(micros() - next) > (int32_t)PERIOD_US) overruns++;
    next += PERIOD_US;
    readSample(i, &windowBuf[i * N_AXES]);
    if (buttonPressed()) speedChangeRequested = true;
  }
}

void loop() {
  uint32_t t0 = millis();
  captureWindow();

  if (speedChangeRequested) { speedChangeRequested = false; changeSpeed(+1); }
  handleSerial();

  computeFeatures();
  uint32_t tc = micros();
  Result r = classifyWindow();
  uint32_t classifyUs = micros() - tc;
  if (forcedState != ST_UNKNOWN) r = {forcedState, 1.0f};
  updateState(r);

  // OLED
  char header[22], l3[22], l4[22];
  snprintf(header, sizeof(header), "PWM %%%-3u  Blynk:%s", PWM_STEPS[pwmIdx], blynkReady() ? "OK" : "--");
  if (r.state == ST_UNKNOWN)       snprintf(l3, sizeof(l3), "Tahmin: emin degil");
  else if (r.state != currentState) snprintf(l3, sizeof(l3), "Aday:%-9.9s %%%d", OLED_L1[r.state], (int)(r.conf * 100));
  else                             snprintf(l3, sizeof(l3), "Guven: %%%d", (int)(r.conf * 100));
  snprintf(l4, sizeof(l4), "Akim: %.0f mA", featMeanI);
  oledScreen(header, OLED_L1[currentState], OLED_L2[currentState], l3, l4);

  // Seri çıktı (raporda tablo için de kullanılabilir)
  Serial.printf("tahmin=%s guven=%.2f | durum=%s | rms=%.3f crest=%.2f I=%.1fmA | "
                "siniflandirma=%luus dsp=%dms nn=%dms | gecikme=%lu i2c_hata=%lu | dongu=%lums\n",
                r.state == ST_UNKNOWN ? "?" : EI_LABELS[r.state], r.conf, EI_LABELS[currentState],
                featRms, featCrest, featMeanI,
                (unsigned long)classifyUs, lastDspMs, lastNnMs,
                (unsigned long)overruns, (unsigned long)i2cErrors, (unsigned long)(millis() - t0));

  blynkService();
  blynkPublish(r);
}
#endif
