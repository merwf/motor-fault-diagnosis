/*
 * hardware_test.ino - Devre kurulum testi (ESP32 + MPU6050 + INA219 + OLED + TB6612 + buzzer)
 *
 * Kart: ESP32 Dev Module, çekirdek 2.0.17
 * Seri Monitör: 115200 baud
 * Kütüphaneler: Adafruit INA219, Adafruit SSD1306, Adafruit GFX (+ Adafruit BusIO)
 *
 * Motor açılışta kapalıdır, yalnızca 6 ve 7 komutlarında döner.
 * Motor dönerken seri porttan gönderilen herhangi bir karakter motoru durdurur.
 */
#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_INA219.h>

// ---------- Pinler (README ile aynı) ----------
const int PIN_SDA = 21, PIN_SCL = 22;
const int PIN_PWMA = 25, PIN_AIN1 = 26, PIN_AIN2 = 27, PIN_STBY = 14;
const int PIN_BUZZER = 4;

// Buzzer modülünüz LOW ile ötüyorsa (açılışta sürekli ötüyorsa) bunu LOW yapın.
const int BUZZER_ON = HIGH;

const uint8_t ADDR_MPU = 0x68, ADDR_INA = 0x40, ADDR_OLED = 0x3C;

const int PWM_CH = 0, PWM_HZ = 20000, PWM_BITS = 8;
const float MAX_CURRENT_MA = 1000.0f;  // TB6612 sürekli akım sınırı 1.2 A
const float MIN_BATTERY_V = 4.0f;

// Son iki değer: OLED çizerken ve çizdikten sonra I2C hızı. Yazılmazsa kütüphane hattı 100 kHz'e düşürür.
Adafruit_SSD1306 oled(128, 64, &Wire, -1, 400000UL, 400000UL);
Adafruit_INA219 ina(ADDR_INA);

// ---------- Yardımcılar ----------
bool i2cPresent(uint8_t addr) {
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}

void buzzer(bool on) {
  digitalWrite(PIN_BUZZER, on ? BUZZER_ON : !BUZZER_ON);
}

void pwmInit() {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(PIN_PWMA, PWM_HZ, PWM_BITS);
#else
  ledcSetup(PWM_CH, PWM_HZ, PWM_BITS);
  ledcAttachPin(PIN_PWMA, PWM_CH);
#endif
}

void pwmWrite(int duty) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(PIN_PWMA, duty);
#else
  ledcWrite(PWM_CH, duty);
#endif
}

void motorStop() {
  pwmWrite(0);
  digitalWrite(PIN_AIN1, LOW);
  digitalWrite(PIN_AIN2, LOW);
  digitalWrite(PIN_STBY, LOW);
}

void motorRun(int percent) {
  digitalWrite(PIN_STBY, HIGH);
  digitalWrite(PIN_AIN1, HIGH);
  digitalWrite(PIN_AIN2, LOW);
  pwmWrite(percent * 255 / 100);
}

void flushSerial() {
  delay(20);
  while (Serial.available()) Serial.read();
}

bool mpuWrite(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(ADDR_MPU);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}

int mpuReadReg(uint8_t reg) {
  Wire.beginTransmission(ADDR_MPU);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return -1;
  if (Wire.requestFrom((int)ADDR_MPU, 1) != 1) return -1;
  return Wire.read();
}

int mpuWhoAmI() { return mpuReadReg(0x75); }

// Uyandır, DLPF 260 Hz, +-8 g (4096 LSB/g)
bool mpuInit() {
  bool ok = mpuWrite(0x6B, 0x01);
  delay(50);
  ok = mpuWrite(0x19, 0x00) && ok;
  ok = mpuWrite(0x1A, 0x00) && ok;
  ok = mpuWrite(0x1C, 0x10) && ok;
  delay(50);
  return ok;
}

bool mpuRead(float &x, float &y, float &z) {
  Wire.beginTransmission(ADDR_MPU);
  Wire.write(0x3B);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)ADDR_MPU, 6) != 6) return false;
  int16_t v[3];
  for (int i = 0; i < 3; i++) {
    uint8_t hi = Wire.read();
    uint8_t lo = Wire.read();
    v[i] = (int16_t)((hi << 8) | lo);
  }
  x = v[0] / 4096.0f;
  y = v[1] / 4096.0f;
  z = v[2] / 4096.0f;
  return true;
}

// n örnek (~1 kHz) okur. mag: ortalama ivme vektörünün boyu (g), vib: titreşim RMS (g)
bool vibStats(int n, float &mag, float &vib) {
  double s[3] = {0, 0, 0}, q[3] = {0, 0, 0};
  int good = 0;
  for (int i = 0; i < n; i++) {
    uint32_t t = micros();
    float a[3];
    if (mpuRead(a[0], a[1], a[2])) {
      for (int k = 0; k < 3; k++) {
        s[k] += a[k];
        q[k] += (double)a[k] * a[k];
      }
      good++;
    }
    while (micros() - t < 1000) {}
  }
  if (good < n * 9 / 10) return false;
  double m2 = 0, var = 0;
  for (int k = 0; k < 3; k++) {
    double m = s[k] / good;
    m2 += m * m;
    var += q[k] / good - m * m;
  }
  mag = sqrt(m2);
  vib = sqrt(var > 0 ? var : 0);
  return true;
}

// Motoru çalıştırmadan önce INA219 ve pil kontrolü
bool motorReady() {
  if (!i2cPresent(ADDR_INA) || !ina.begin()) {
    Serial.println("[HATA] INA219 yok, motor calistirilmadi. Once 1 ve 4 testleri.");
    return false;
  }
  delay(5);
  float v = ina.getBusVoltage_V();
  if (v < MIN_BATTERY_V) {
    Serial.printf("[HATA] Pil gerilimi %.2f V. Piller takili mi, GND ortak mi?\n", v);
    return false;
  }
  return true;
}

// ---------- Testler ----------
void testScan() {
  Serial.println("\n--- 1) I2C tarama ---");
  int n = 0;
  for (uint8_t a = 1; a < 127; a++) {
    if (i2cPresent(a)) {
      const char *name = a == ADDR_MPU ? "MPU6050" : a == ADDR_INA ? "INA219" : a == ADDR_OLED ? "OLED" : "beklenmeyen adres";
      Serial.printf("  0x%02X  %s\n", a, name);
      n++;
    }
  }
  if (n == 0) Serial.println("  Hicbir cihaz yok: SDA/SCL ters mi, 3V3 ve GND bagli mi?");
  Serial.printf("[%s] MPU6050 0x68\n", i2cPresent(ADDR_MPU) ? "OK" : "HATA");
  Serial.printf("[%s] INA219  0x40\n", i2cPresent(ADDR_INA) ? "OK" : "HATA");
  Serial.printf("[%s] OLED    0x3C\n", i2cPresent(ADDR_OLED) ? "OK" : "HATA");
}

void testOled() {
  Serial.println("\n--- 2) OLED ---");
  if (!i2cPresent(ADDR_OLED) || !oled.begin(SSD1306_SWITCHCAPVCC, ADDR_OLED)) {
    Serial.println("[HATA] OLED bulunamadi");
    return;
  }
  Wire.setClock(400000);
  oled.clearDisplay();
  oled.drawRect(0, 0, 128, 64, SSD1306_WHITE);
  oled.setTextColor(SSD1306_WHITE);
  oled.setTextSize(2);
  oled.setCursor(10, 12);
  oled.print("OLED OK");
  oled.setTextSize(1);
  oled.setCursor(10, 42);
  oled.print("Motor Teshis");
  oled.display();
  Serial.println("Ekranda cerceve icinde 'OLED OK' yazmali.");
}

void testMpu() {
  Serial.println("\n--- 3) MPU6050 (motor dururken, sensore dokunmadan) ---");
  int id = mpuWhoAmI();
  if (id < 0) {
    Serial.println("[HATA] MPU6050 cevap vermiyor");
    return;
  }
  Serial.printf("WHO_AM_I = 0x%02X %s\n", id, id == 0x68 ? "(orijinal kimlik)" : "(FARKLI KIMLIK: Adafruit_MPU6050 bu cipi reddedebilir, Claude'a yazin)");
  float mag, vib;
  if (!mpuInit() || !vibStats(1000, mag, vib)) {
    Serial.println("[HATA] Okuma hatalari var, kablo/lehim kontrol edin");
    return;
  }
  Serial.printf("Toplam ivme = %.2f g (beklenen ~1.0)\n", mag);
  Serial.printf("Durgun gurultu = %.4f g RMS\n", vib);
  Serial.printf("[%s] MPU6050\n", (mag > 0.8f && mag < 1.2f) ? "OK" : "HATA");
}

void testIna() {
  Serial.println("\n--- 4) INA219 (motor dururken) ---");
  if (!i2cPresent(ADDR_INA) || !ina.begin()) {
    Serial.println("[HATA] INA219 bulunamadi");
    return;
  }
  delay(5);
  float v = ina.getBusVoltage_V();
  float i = ina.getCurrent_mA();
  Serial.printf("Pil gerilimi = %.2f V, akim = %.1f mA\n", v, i);
  if (v < MIN_BATTERY_V) Serial.println("Pil takili degilse bu normal. Takiliysa Vin+/Vin- hattini ve ortak GND'yi kontrol edin.");
  else Serial.println("[OK] Pil INA219 uzerinden gorunuyor. Motor dururken akim 0'a yakin olmali.");
}

void testBuzzer() {
  Serial.println("\n--- 5) Buzzer: 3 kisa bip duymalisiniz ---");
  for (int i = 0; i < 3; i++) {
    buzzer(true);
    delay(150);
    buzzer(false);
    delay(200);
  }
  Serial.println("Bip aralarinda ve sonrasinda surekli otuyorsa BUZZER_ON degerini LOW yapin.");
}

void testMotor() {
  Serial.println("\n--- 6) Motor: kademeli hiz. DURDURMAK ICIN herhangi bir karakter gonderin ---");
  if (!motorReady()) return;
  bool mpuOk = mpuWhoAmI() >= 0 && mpuInit();
  flushSerial();
  Serial.println("PWM%   pil_V   akim_mA   titresim_g");
  const int steps[] = {40, 60, 80};
  for (int p : steps) {
    motorRun(p);
    for (int k = 0; k < 6; k++) {
      delay(250);
      float i = ina.getCurrent_mA();
      if (Serial.available()) {
        motorStop();
        flushSerial();
        Serial.println("Durduruldu.");
        return;
      }
      if (fabsf(i) > MAX_CURRENT_MA) {
        motorStop();
        Serial.printf("[HATA] Akim %.0f mA, motor durduruldu. Mil sikisik mi, kisa devre var mi?\n", i);
        return;
      }
    }
    float sum = 0;
    for (int k = 0; k < 50; k++) {
      sum += ina.getCurrent_mA();
      delay(2);
    }
    float mag = 0, vib = NAN;
    if (mpuOk && !vibStats(500, mag, vib)) vib = NAN;
    Serial.printf("%3d    %.2f    %7.1f   %.3f\n", p, ina.getBusVoltage_V(), sum / 50, vib);
  }
  motorStop();
  Serial.println("Akim eksi cikiyorsa Vin+ ile Vin- ters bagli.");
  Serial.println("Motor donmediyse: STBY, AIN1/AIN2, VM ve motor kablolari.");
}

void testRate() {
  Serial.println("\n--- 7) 1 kHz okuma testi: motor %60, 5 sn. DURDURMAK ICIN karakter gonderin ---");
  if (!motorReady()) return;
  if (mpuWhoAmI() < 0 || !mpuInit()) {
    Serial.println("[HATA] MPU6050 yok");
    return;
  }
  flushSerial();
  motorRun(60);
  delay(1000);
  const int N = 5000;
  const uint32_t FREEZE_US = 20000;  // bundan uzun okuma = donma
  int err = 0, inaErr = 0, freeze = 0, late = 0, done = 0;
  uint32_t maxUs = 0;
  const char *stopReason = nullptr;
  uint32_t next = micros();
  for (int i = 0; i < N; i++) {
    while ((int32_t)(micros() - next) < 0) {}
    uint32_t t = micros();
    float x, y, z;
    if (!mpuRead(x, y, z)) err++;
    if (i % 10 == 0) {
      float mA = ina.getCurrent_mA();
      if (!ina.success()) inaErr++;
      else if (fabsf(mA) > MAX_CURRENT_MA) stopReason = "akim siniri asildi";
    }
    uint32_t dt = micros() - t;
    if (dt > maxUs) maxUs = dt;
    if (dt > FREEZE_US) freeze++;
    next += 1000;
    if ((int32_t)(micros() - next) > 0) {
      late++;
      next = micros();
    }
    done++;
    if (Serial.available()) stopReason = "kullanici";
    if (stopReason) break;
  }
  motorStop();
  if (stopReason) {
    flushSerial();
    Serial.printf("Durduruldu: %s\n", stopReason);
  }
  // Sensör beslemesi anlık kesildiyse ayarları sıfırlanır (±8g yerine ±2g, uyku)
  int cfg = mpuReadReg(0x1C), pwr = mpuReadReg(0x6B);
  bool mpuReset = cfg >= 0 && pwr >= 0 && (cfg != 0x10 || pwr != 0x01);
  Serial.printf("Ornek: %d, MPU hatasi: %d, INA hatasi: %d, donma: %d, geciken: %d, en uzun okuma: %u us\n",
                done, err, inaErr, freeze, late, (unsigned)maxUs);
  if (mpuReset) Serial.println("[HATA] MPU test sirasinda sifirlanmis: VCC/GND kablosu anlik kopuyor.");
  if (cfg < 0 || pwr < 0) Serial.println("[HATA] MPU test sonunda cevap vermiyor.");
  bool ok = err + inaErr <= done / 1000 && freeze == 0 && late < N / 100 && cfg == 0x10 && pwr == 0x01;
  if (!stopReason) Serial.printf("[%s] 1 kHz okuma (sinir: 5 hata, 0 donma)\n", ok ? "OK" : "HATA");
  if (!ok && (err || inaErr || freeze)) Serial.println("Kablo temasi ya da motor gurultusu: kablolari sabitleyin, motor uclarina 100 nF kondansator.");
}

void menu() {
  Serial.println("\n=== DONANIM TESTI ===");
  Serial.println("Pilsiz : 1 I2C tarama | 2 OLED | 3 MPU6050 | 4 INA219 | 5 buzzer");
  Serial.println("Pilli  : 4 pil gerilimi | 6 motor | 7 1 kHz okuma (motor doner)");
}

void setup() {
  pinMode(PIN_STBY, OUTPUT);
  digitalWrite(PIN_STBY, LOW);
  pinMode(PIN_AIN1, OUTPUT);
  pinMode(PIN_AIN2, OUTPUT);
  pwmInit();
  motorStop();
  pinMode(PIN_BUZZER, OUTPUT);
  buzzer(false);

  Serial.begin(115200);
  delay(500);
  Wire.begin(PIN_SDA, PIN_SCL);
  Wire.setClock(400000);
  Wire.setTimeOut(20);
  testScan();
  menu();
}

void loop() {
  if (!Serial.available()) return;
  char c = Serial.read();
  if (c == '\n' || c == '\r' || c == ' ') return;
  flushSerial();
  switch (c) {
    case '1': testScan(); break;
    case '2': testOled(); break;
    case '3': testMpu(); break;
    case '4': testIna(); break;
    case '5': testBuzzer(); break;
    case '6': testMotor(); break;
    case '7': testRate(); break;
    default: break;
  }
  menu();
}