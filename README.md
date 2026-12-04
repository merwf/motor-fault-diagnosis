# ⚙️ ESP32 ile DC Motor Arıza Teşhisi (TinyML)
 
<div align="center">
 
![ESP32](https://img.shields.io/badge/ESP32-ESP--WROOM--32-E7352C?style=for-the-badge&logo=espressif&logoColor=white)
![Arduino](https://img.shields.io/badge/Arduino_IDE-2.3-00878F?style=for-the-badge&logo=arduino&logoColor=white)
![ESP32 Core](https://img.shields.io/badge/ESP32_Core-2.0.17-1F425F?style=for-the-badge&logo=espressif&logoColor=white)
![C++](https://img.shields.io/badge/C%2B%2B-Arduino-00599C?style=for-the-badge&logo=cplusplus&logoColor=white)
 
![Edge Impulse](https://img.shields.io/badge/Edge_Impulse-TinyML-3B47C2?style=for-the-badge)
![Model](https://img.shields.io/badge/Model-FFT_%2B_NN_(int8)-FF6F00?style=for-the-badge&logo=tensorflow&logoColor=white)
![Sensors](https://img.shields.io/badge/Sensors-MPU6050_%C2%B7_INA219-555555?style=for-the-badge)
![Blynk](https://img.shields.io/badge/Notify-Blynk_IoT-23C48E?style=for-the-badge)
![Wokwi](https://img.shields.io/badge/Simulation-Wokwi-6E40C9?style=for-the-badge)
![Status](https://img.shields.io/badge/Status-In_Progress-F2C200?style=for-the-badge)
 
**DC motorun titreşim ve akım imzasından, ESP32 üzerinde çalışan bir sinir ağıyla 4 durumu (normal, aşırı yük, dengesizlik, gevşek montaj) gerçek zamanlı ayırt eden kestirimci bakım prototipi.**

Gömülü Sistem Tasarımı dersi kapsamında geliştirilen 2 kişilik proje.

Küçük bir DC motorun **titreşimi** (MPU6050) ve **çektiği akım** (INA219) ölçülür. ESP32 üzerinde çalışan bir makine öğrenmesi modeli motorun durumunu 4 sınıftan birine ayırır:

| Sınıf | Nasıl oluşturuluyor | Beklenen imza |
|---|---|---|
| `normal` | Motor tek başına döner | Düzenli, düşük titreşim; sabit akım |
| `asiri_yuk` | Mile hafif sürtünme verilir | Akım artar, devir düşer |
| `dengesizlik` | Pervanenin bir kanadına bant/hamur yapıştırılır | Dönme frekansında belirgin tepe |
| `gevsek_montaj` | Motoru tutan vida gevşetilir | Düzensiz, darbeli titreşim |

Sonuç OLED ekranda gösterilir, arıza durumunda buzzer çalar ve telefona Blynk üzerinden bildirim gider. Model Edge Impulse'ta eğitilir ve çıkarım **cihaz üzerinde** yapılır.

## Proje durumu

| # | İş | Durum |
|---|---|---|
| 0 | Geliştirme ortamı kurulumu | ✅ Tamamlandı |
| 1 | GitHub reposu, ekip erişimi | ✅ Tamamlandı |
| 2 | Edge Impulse telefon provası | ✅ Tamamlandı ([sonuçlar](#edge-impulse-telefon-provası)) |
| 3 | Blynk hesabı ve şablonu | ⏳ Sırada |
| 4 | Kod iskeletini Wokwi'de çalıştırma | ⏳ Kod hazır, simülasyonda denenmedi |
| 5 | Rapor iskeleti ve blok diyagram | ⏳ |
| 6 | Lehim ve devre kurulumu | ⏳ Malzemeler bekleniyor |
| 7 | Motor verisi toplama, model eğitimi | ⏳ |
| 8 | Modeli karta gömme, test, demo | ⏳ |

## Klasör yapısı

```
motor-fault-diagnosis/
├── firmware/motor_diagnosis/
│   ├── motor_diagnosis.ino     # ESP32 kodu
│   └── secrets.h.example       # Wi-Fi ve Blynk bilgileri için şablon
├── wokwi/
│   ├── diagram.json            # Simülasyon devresi
│   └── libraries.txt           # Wokwi kütüphane listesi
├── data/                       # Toplanan sensör verileri (CSV)
└── report/
    └── figures/
        └── edge-impulse-prova/ # Telefon provası ekran görüntüleri
```

## Donanım

| Parça | Görevi |
|---|---|
| ESP32 DevKit (ESP-WROOM-32, CP2102) | Sensör okuma, model çıkarımı, Wi-Fi |
| DC motor, 130 tipi (3–6 V) + plastik pervane | Test edilen motor |
| TB6612FNG motor sürücü | PWM ile hız kontrolü |
| MPU6050 (GY-521) | Titreşim ölçümü (motor gövdesine yapıştırılı) |
| INA219 | Motor akımı ölçümü (motor hattına seri, high-side) |
| 0.96" OLED SSD1306 (128×64, I2C) | Durum ekranı |
| Aktif buzzer modülü | Sesli uyarı |
| 4×AA pil yuvası (~6 V) | Motor beslemesi |

**Güç:** ESP32 USB'den beslenir. Motor pilden beslenir: Pil → INA219 Vin+ → INA219 Vin− → TB6612 VM. Motor asla ESP32'den beslenmez. Tüm GND'ler ortaktır.

### Pin bağlantıları

| Bağlantı | ESP32 pini |
|---|---|
| I2C SDA / SCL (MPU6050 `0x68`, INA219 `0x40`, OLED `0x3C`) | GPIO21 / GPIO22, 400 kHz |
| TB6612 PWMA / AIN1 / AIN2 / STBY | GPIO25 / GPIO26 / GPIO27 / GPIO14 |
| Buzzer | GPIO4 |
| Hız düğmesi | GPIO0 (kart üzerindeki BOOT tuşu) |
| Sahte akım potansiyometresi (sadece Wokwi) | GPIO34 |

Kaçınılan pinler: GPIO0/2/12/15 (boot sırasında sorun), GPIO6–11 (flash), GPIO34–39 (sadece giriş).

## Yazılım kurulumu

| Araç | Sürüm / not |
|---|---|
| Arduino IDE | 2.3.x |
| ESP32 board paketi (Espressif) | **2.0.17.** 3.x çekirdekte Edge Impulse kütüphanesi derleme hatası verebiliyor. Board: *ESP32 Dev Module* |
| Kütüphaneler | Adafruit MPU6050, Adafruit INA219, Adafruit SSD1306, Adafruit GFX, Blynk 1.4.0 |
| CP2102 sürücüsü | Silicon Labs CP210x Universal Windows Driver |
| Node.js | v22 LTS |
| Edge Impulse CLI | `npm install -g edge-impulse-cli` (data forwarder için) |

### Gizli bilgiler

Wi-Fi şifresi ve Blynk token'ı repoya girmez:

```powershell
Copy-Item firmware\motor_diagnosis\secrets.h.example firmware\motor_diagnosis\secrets.h
# secrets.h dosyasını doldurun (.gitignore'da)
```

`secrets.h` yoksa kod Blynk olmadan çalışır.

## Firmware

`motor_diagnosis.ino` dosyasının başındaki ayarlar:

| Ayar | Değer | Açıklama |
|---|---|---|
| `WOKWI_SIM` | `1` / `0` | Wokwi simülasyonu / gerçek kart |
| `MODE_COLLECT` | `1` / `0` | Veri toplama / canlı teşhis |
| `SAMPLE_HZ` | 1000 | MPU6050 okuma hızı |
| `WINDOW_MS` | 1000 | Sınıflandırma penceresi (Edge Impulse ile aynı olmalı) |
| `CURRENT_EVERY_N` | 10 | Akım 100 Hz'de okunur |

**Veri toplama modu** (`MODE_COLLECT 1`): Her örnek seri porta `ax,ay,az,akim_mA` satırı olarak yazılır ve Edge Impulse'a şu komutla gönderilir:

```powershell
edge-impulse-data-forwarder --baud-rate 921600
```

**Canlı teşhis modu** (`MODE_COLLECT 0`):
- 1 saniyelik pencere toplanır, sınıflandırılır, sonuç OLED'e yazılır.
- Durum değişimi için art arda 2 pencerenin aynı sonucu en az %70 güvenle vermesi gerekir.
- Bildirim yalnızca arızaya geçişte gönderilir. İki bildirim arasında en az 10 sn vardır ve açılış başına en fazla 60 bildirim gönderilir (Blynk ücretsiz planı günde 100 olayla sınırlı).
- İnternet yoksa sistem OLED ve buzzer ile çalışmaya devam eder.
- Seri komutlar: `0`–`3` sınıfı zorlar (test için), `a` otomatiğe döner, `+`/`-` motor hızını değiştirir, `h` yardım.

Edge Impulse kütüphanesi eklenene kadar sınıflandırma geçici bir eşik kuralıyla yapılır. Kütüphane eklenince dosyanın başındaki `#include <..._inferencing.h>` satırı açılır ve kod otomatik olarak `run_classifier()`'a geçer. Edge Impulse'taki etiketler tam olarak `normal`, `asiri_yuk`, `dengesizlik`, `gevsek_montaj` olmalıdır.

### Wokwi simülasyonu

1. wokwi.com'da yeni bir ESP32 projesi açın.
2. `sketch.ino` içeriğini `motor_diagnosis.ino` ile değiştirin.
3. `diagram.json` ve `libraries.txt` dosyalarını ekleyin.

Wokwi'de INA219 olmadığı için akımı potansiyometre taklit eder. Potu sona çevirmek `asiri_yuk` durumunu tetikler. Wokwi'deki zamanlama gerçek donanımı yansıtmaz.

## Edge Impulse telefon provası

Motor verisi gelmeden önce Edge Impulse iş akışını öğrenmek için telefonun ivmeölçeriyle 3 sınıflı bir deneme yapıldı. Bu model karta gömülmeyecek. Amaç, aynı adımları motor verisiyle tekrarlamadan önce akışı ve ayarları tanımaktı.

### Ayarlar

| Adım | Ayar |
|---|---|
| Veri | 3 sınıf (`masada`, `sallama`, `titresim`) × 6 kayıt × 10 sn, 62.5 Hz, 3 eksen |
| Eğitim/test ayrımı | Sınıfa göre dengeli: 12 eğitim / 6 test kaydı |
| Pencereleme | 2000 ms pencere, 200 ms kayma → 504 eğitim penceresi (sınıf başına 168) |
| Özellik çıkarma | Spectral Analysis (FFT, uzunluk 16) → pencere başına 39 özellik |
| Model | Dense 20 → Dense 10 → 3 sınıf, 30 epoch, öğrenme oranı 0.0005 |
| Hedef cihaz | Espressif ESP-EYE (ESP32, 240 MHz) |

### Sonuçlar

| Ölçüm | Değer |
|---|---|
| Validation doğruluğu | %100 |
| Test doğruluğu (görülmemiş 6 kayıt) | %100 |
| ESP32 tahmini: DSP (FFT) | 29 ms, 2 KB RAM |
| ESP32 tahmini: sinir ağı (int8, EON Compiler) | 2 ms, 1.3 KB RAM, 14.6 KB flash |

Model, ESP32'nin kaynaklarının (520 KB RAM, 4 MB flash) çok küçük bir kısmını kullanıyor. Çıkarım süresinin büyük kısmını sinir ağı değil FFT alıyor.

### Motor projesi için çıkarılan dersler

- **Montajı ezberleme riski.** `masada` kayıtları feature explorer'da her kayıt için ayrı bir küme oluşturdu. Gerçek sinyal olmadığında model kaydın kendine has koşullarını (telefonun açısı, sensör gürültüsü) öğreniyor. Motor projesinde bu yüzden **kayıtlar arasında motor söküp yeniden takılacak** ve **test verisi ayrı bir oturumda toplanacak**.
- **Validation doğruluğu iyimserdir.** Validation pencereleri eğitim pencereleriyle aynı kayıtlardan kesiliyor ve üst üste biniyor. Asıl ölçüt, hiç görülmemiş kayıtlarla yapılan testtir.
- **%100 beklenmemeli.** Bu üç sınıf birbirinden çok farklıydı. Motorda `dengesizlik` ile `gevsek_montaj` birbirine daha yakın olacak. Önemli olan, karışan sınıfları confusion matrix üzerinden yorumlamak.
- **Motor için ayar değişiklikleri:** 1000 Hz örnekleme, 1000 ms pencere, FFT uzunluğu 128–256 (motor frekansları ~150–250 Hz) ve yerçekimini atmak için düşük frekanslı yüksek geçiren filtre.
- **Raporda karta giden modelin doğruluğu yazılmalı:** Model testing sayfasında *Quantized (int8)* sürümü seçilmelidir.

### Ekran görüntüleri

[`report/figures/edge-impulse-prova/`](report/figures/edge-impulse-prova/)

| Dosya | İçerik |
|---|---|
| `01-raw-masada.png`, `02-raw-sallama.png`, `03-raw-titresim.png` | Üç sınıfın ham ivme sinyalleri |
| `04-impulse-design.png` | Pencere, kayma ve frekans ayarları |
| `05-spectral-features.png` | FFT parametreleri ve spektral güç grafiği |
| `06-feature-explorer.png` | Eğitim verisinin özellik uzayındaki dağılımı |
| `07-training-graph.png` | Epoch'a göre eğitim ve validation doğruluğu |
| `08-classifier-validation.png` | Validation doğruluğu ve confusion matrix |
| `09-on-device-performance.png` | Sınıflandırılmış örnekler ve ESP32 performans tahmini |
| `10-test-samples.png` | Test kayıtlarının tek tek sonuçları |
| `11-test-results.png` | Test doğruluğu ve metrikler (float32) |
| `12-test-confusion-matrix.png` | Test confusion matrix |
| `13-test-feature-explorer.png` | Test verisinin özellik uzayındaki dağılımı |

## Git kuralları

- Commit mesajları İngilizce ve [Conventional Commits](https://www.conventionalcommits.org/) biçiminde: `feat(firmware): ...`, `docs(report): ...`, `chore: ...`
- `secrets.h`, derleme çıktıları ve Edge Impulse `.zip` arşivleri repoya eklenmez (`.gitignore`).
- Repoyu OneDrive dışındaki bir klasöre klonlamak önerilir. OneDrive senkronu `.git` klasöründe sorun çıkarabilir.
