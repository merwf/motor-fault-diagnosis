# ⚙️ ESP32 ile DC Motor Arıza Teşhisi (TinyML)

<div align="center">

![ESP32](https://img.shields.io/badge/ESP32-ESP--WROOM--32-E7352C?style=for-the-badge&logo=espressif&logoColor=white)
![Arduino](https://img.shields.io/badge/Arduino_IDE-2.3-00878F?style=for-the-badge&logo=arduino&logoColor=white)
![ESP32 Core](https://img.shields.io/badge/ESP32_Core-2.0.17-1F425F?style=for-the-badge&logo=espressif&logoColor=white)
![C++](https://img.shields.io/badge/C%2B%2B-Arduino-00599C?style=for-the-badge&logo=cplusplus&logoColor=white)

![Edge Impulse](https://img.shields.io/badge/Edge_Impulse-TinyML-3B47C2?style=for-the-badge)
![Model](https://img.shields.io/badge/Model-FFT_%2B_NN_(int8)-FF6F00?style=for-the-badge&logo=tensorflow&logoColor=white)
![Sensors](https://img.shields.io/badge/Sensors-MPU6500_%C2%B7_INA219-555555?style=for-the-badge)
![Blynk](https://img.shields.io/badge/Notify-Blynk_IoT-23C48E?style=for-the-badge)
![Status](https://img.shields.io/badge/Status-Model_e%C4%9Fitimi_s%C4%B1rada-F2C200?style=for-the-badge)

**DC motorun titreşim ve akım imzasından, ESP32 üzerinde çalışan bir sinir ağıyla 4 durumu (normal, aşırı yük, dengesizlik, gevşek montaj) gerçek zamanlı ayırt eden kestirimci bakım prototipi.**

</div>

Gömülü Sistem Tasarımı dersi kapsamında geliştirilen 2 kişilik proje.

<p align="center">
  <img src="report/figures/01-donanim/09-sistem-calisirken.gif" width="280" alt="Sistem çalışırken">
  &nbsp;
  <img src="report/figures/01-donanim/08-oled-veri-toplama-ekrani.jpg" width="280" alt="OLED veri toplama ekranı">
</p>

Küçük bir DC motorun **titreşimi** (MPU6500) ve **çektiği akım** (INA219) ölçülür. ESP32 üzerinde çalışan bir makine öğrenmesi modeli motorun durumunu 4 sınıftan birine ayırır:

| Sınıf | Nasıl oluşturuluyor | Beklenen imza |
|---|---|---|
| `normal` | Motor üstten 2 tur bantla sıkıca bağlı, tek başına döner | Düzenli, düşük titreşim |
| `asiri_yuk` | Platforma bantlanan silgi, pervane göbeğine/mile sürtünür | Akım biraz artar, akım dalgalanması kaybolur |
| `dengesizlik` | Pervanenin bir kanadına bant/hamur yapıştırılır | Titreşim belirgin artar (rms ~4 kat), düzenli sallantı |
| `gevsek_montaj` | Üst bantlar sökülür, motor sadece alttaki çift taraflı bantla durur | Düzensiz, darbeli titreşim |

Sonuç OLED ekranda gösterilir, arıza durumunda buzzer çalar ve telefona Blynk üzerinden bildirim gider. Model Edge Impulse'ta eğitilir ve çıkarım **cihaz üzerinde** yapılır.

## Proje durumu

*Son güncelleme: 14.12.2026*

| # | İş | Durum |
|---|---|---|
| 0 | Geliştirme ortamı kurulumu | ✅ Tamamlandı |
| 1 | GitHub reposu, ekip erişimi | ✅ Tamamlandı |
| 2 | Edge Impulse telefon provası | ✅ Tamamlandı ([sonuçlar](#edge-impulse-telefon-provası)) |
| 3 | Lehim ve devre kurulumu | ✅ Tamamlandı |
| 4 | Sensör testleri, motor gürültüsü sorununun çözümü | ✅ Tamamlandı ([ayrıntılar](#motor-gürültüsü-ve-alınan-önlemler)) |
| 5 | Eğitim verisi toplama (Edge Impulse) | ✅ Tamamlandı: 4 sınıf × 4 kayıt, toplam ~13 dk ([ayrıntılar](#toplanan-veri)) |
| 6 | Test verisi toplama (ayrı oturum) | ⏳ Sırada |
| 7 | Model eğitimi (Spectral Analysis + NN, int8) | ⏳ |
| 8 | Modeli karta gömme, canlı test | ⏳ |
| 9 | Blynk bildirimi | ⏳ |
| 10 | Rapor ve demo provası | ⏳ |

## Klasör yapısı

```
motor-fault-diagnosis/
├── firmware/
│   ├── motor_diagnosis/
│   │   ├── motor_diagnosis.ino     # Ana kod (veri toplama + canlı teşhis)
│   │   └── secrets.h.example       # Wi-Fi ve Blynk bilgileri için şablon
│   └── hardware_test/
│       └── hardware_test.ino       # Donanım test menüsü (115200 baud)
├── wokwi/
│   ├── diagram.json                # Simülasyon devresi
│   └── libraries.txt               # Wokwi kütüphane listesi
├── data/                           # Toplanan sensör verileri (CSV)
└── report/
    └── figures/
        ├── 01-donanim/             # Devre ve donanım fotoğrafları
        ├── 02-gurultu/             # Gürültü sorunu: önce / sonra seri çıktıları
        ├── 03-veri-toplama/        # Forwarder, veri seti ve 16 ham kayıt
        └── edge-impulse-prova/     # Telefon provası ekran görüntüleri
```

## Donanım

| Parça | Görevi |
|---|---|
| ESP32 DevKit (ESP-WROOM-32, CP2102) | Sensör okuma, model çıkarımı, Wi-Fi |
| DC motor, 130 tipi (3–6 V) + plastik pervane | Test edilen motor |
| TB6612FNG motor sürücü | PWM ile hız kontrolü (20 kHz) |
| GY-521 modülü (içinde **MPU6500**, WHO_AM_I = `0x70`) | Titreşim ölçümü |
| INA219 | Motor akımı ölçümü (motor hattına seri, high-side) |
| 0.96" OLED SSD1306 (128×64, I2C) | Durum ekranı |
| Aktif buzzer modülü | Sesli uyarı |
| 3×AA alkalin pil yuvası | Motor beslemesi |
| Film kondansatör (motor uçları arasında) | Fırça gürültüsünü bastırma |
| 100 µF elektrolitik (TB6612 VM–GND, + bacak VM'de) | Motor beslemesini tamponlama |

**Güç:** ESP32 USB'den beslenir. Motor pilden beslenir: Pil + → INA219 VIN+ → INA219 VIN− → TB6612 VM. Motor asla ESP32'den beslenmez. TB6612 VCC (lojik) ESP32 3V3'ten beslenir. Tüm GND'ler ortaktır.

**Mekanik yerleşim:**
- Motor platforma alttan çift taraflı bant, üstten 2 tur bantla bağlı. Gevşek montaj için üst bantlar sökülür.
- MPU **motorun gövdesinde değil, motorun hemen yanındaki platformda** duruyor (altında elektrik bandı, sıcak silikonla sabit). Nedeni aşağıda.
- MPU kabloları karttan 2–3 cm sonra platforma bantlı.

Devre fotoğrafları (lehimli modüller, ilk kurulum, eski yerleşim) [`report/figures/01-donanim/`](report/figures/01-donanim/) klasöründe.

### Pin bağlantıları

| Bağlantı | ESP32 pini |
|---|---|
| I2C SDA / SCL (MPU6500 `0x68`, INA219 `0x40`, OLED `0x3C`) | GPIO21 / GPIO22, **100 kHz** |
| TB6612 PWMA / AIN1 / AIN2 / STBY | GPIO25 / GPIO26 / GPIO27 / GPIO14 |
| Buzzer | GPIO4 |
| Hız tuşu girişi (canlı mod) | GPIO13 (jumper ile GND'ye değdirme; donanımda henüz doğrulanmadı) |
| Sahte akım potansiyometresi (sadece Wokwi) | GPIO34 |

Kaçınılan pinler: GPIO0/2/12/15 (boot sırasında sorun), GPIO6–11 (flash), GPIO34–39 (sadece giriş).

> **Not:** Hız tuşu başta GPIO0 (BOOT) idi. Edge Impulse data forwarder seri portu açınca USB çipi GPIO0'ı aşağıda tuttuğu için tuş çalışmadı. Bu yüzden veri toplama modunda tuş tamamen kaldırıldı (bkz. [Veri toplama](#veri-toplama)).

## Yazılım kurulumu

| Araç | Sürüm / not |
|---|---|
| Arduino IDE | 2.3.x |
| ESP32 board paketi (Espressif) | **2.0.17** (güncellenmeyecek). 3.x çekirdekte Edge Impulse kütüphanesi derleme hatası verebiliyor. Board: *ESP32 Dev Module*, port: COM5 |
| Kütüphaneler | Adafruit INA219, Adafruit SSD1306, Adafruit GFX, Blynk 1.4.0. MPU sensörü kütüphanesiz, doğrudan yazmaçlarla okunuyor (Adafruit_MPU6050 MPU6500'ü reddediyor) |
| CP2102 sürücüsü | Silicon Labs CP210x Universal Windows Driver |
| Node.js | v22 LTS |
| Edge Impulse CLI | `npm install -g edge-impulse-cli` (data forwarder için) |

### Gizli bilgiler

Wi-Fi şifresi, Blynk token'ı ve Edge Impulse API anahtarı repoya girmez:

```powershell
Copy-Item firmware\motor_diagnosis\secrets.h.example firmware\motor_diagnosis\secrets.h
# secrets.h dosyasını doldurun (.gitignore'da)
```

`secrets.h` yoksa kod Blynk olmadan çalışır.

## Firmware

`motor_diagnosis.ino` dosyasının başındaki ayarlar:

| Ayar | Değer | Açıklama |
|---|---|---|
| `WOKWI_SIM` | `0` | Gerçek kart (Wokwi için `1`) |
| `MODE_COLLECT` | `1` / `0` | Veri toplama / canlı teşhis |
| `I2C_HZ` | 100 000 | Gürültüye dayanıklılık için 400 kHz'den düşürüldü |
| `SAMPLE_HZ` | **500** | İvme okuma hızı. Veri toplamaya başlandıktan sonra değiştirilmemeli |
| `WINDOW_MS` | 1000 | Sınıflandırma penceresi = 500 örnek (Edge Impulse ile aynı olmalı) |
| `CURRENT_EVERY_N` | 10 | Akım 50 Hz'de okunur, arada son değer tekrar edilir |
| `PWM_STEPS` | 0, 40, 60, 80 | Motor hızı (%). %100 gürültü yüzünden çıkarıldı |
| İvme aralığı | ±8 g | MPU filtresi en geniş ayarda |

Her örnek iki modda da **aynı fonksiyonla** okunur (`readSample`). Böylece model eğitimde ne gördüyse sahada da onu görür.

### Veri toplama

`MODE_COLLECT 1` olduğunda:
- Her örnek seri porta `ax,ay,az,akim_mA` satırı olarak yazılır (921600 baud). Seri porta başka hiçbir şey yazılmaz.
- Motor açılışta **%40** ile başlar ve hız **her 15 saniyede bir kendiliğinden %40 ↔ %60** arasında değişir. Böylece her 60 saniyelik kayıtta iki hız da bulunur.
- Motoru durdurmak için pil çıkarılır.
- I2C kesintisinde bozuk örnek gönderilmez, hat toparlanır ve akış devam eder. Kesinti sayısı OLED'de görünür.
- Buzzer çalmaz (breadboard'u titretip veriyi bozmasın diye).

**Forwarder'ı bağlama sırası** (bu sıra önemli; forwarder açılırken kartı yeniden başlatabiliyor):

1. Arduino IDE'de Serial Monitor'ü kapatın ve USB kablosunu çıkarın.
2. Forwarder'ı başlatın. Studio şifresi yoksa (Google/GitHub ile giriş) API anahtarı kullanılır:
   ```powershell
   edge-impulse-data-forwarder --baud-rate 921600 --frequency 500 --api-key ei_...
   ```
3. *"Could not find any devices… Retrying"* yazısı görününce USB'yi takın.
4. Eksen isimleri: `accX,accY,accZ,akim`, cihaz adı: `esp32`.

`--frequency 500` şart. Otomatik algılama kesintiler yüzünden 358–402 Hz gibi düşük değerler bulabiliyor. Doğru sırayla bağlanınca 501 Hz algılandı ([ekran görüntüsü](report/figures/03-veri-toplama/01-forwarder-baglandi-501hz.png), API anahtarı gizlendi).

**Kayıt kuralları:**
- Her kayıt 60 000 ms.
- Pili takın, motorun 3–4 sn dönmesini bekleyin, sonra *Start sampling*.
- Başında motorun durduğu kısım varsa *Crop sample* ile kırpın.
- Test verisi ayrı bir oturumda toplanacak.

### Canlı teşhis

`MODE_COLLECT 0` olduğunda:
- 1 saniyelik pencere toplanır, sınıflandırılır, sonuç OLED'e yazılır.
- Durum değişimi için art arda 2 pencerenin aynı sonucu en az %70 güvenle vermesi gerekir.
- Bildirim yalnızca arızaya geçişte gönderilir. İki bildirim arasında en az 10 sn vardır ve açılış başına en fazla 60 bildirim gönderilir (Blynk ücretsiz planı günde 100 olayla sınırlı).
- İnternet yoksa sistem OLED ve buzzer ile çalışmaya devam eder.
- Seri komutlar (921600 baud): `0`–`3` sınıfı zorlar (test için), `a` otomatiğe döner, `+`/`-` motor hızını değiştirir, `h` yardım.
- Çıktı satırı: `tahmin | durum | rms crest I | siniflandirma dsp nn | gecikme i2c_hata donma | dongu`.

Edge Impulse kütüphanesi eklenene kadar sınıflandırma geçici bir eşik kuralıyla yapılır. Kütüphane eklenince dosyanın başındaki `#include <..._inferencing.h>` satırı açılır ve kod otomatik olarak `run_classifier()`'a geçer. Etiketler tam olarak `normal`, `asiri_yuk`, `dengesizlik`, `gevsek_montaj` olmalıdır.

### Toplanan veri

| Sınıf | Eğitim kaydı | Not |
|---|---|---|
| `normal` | 4 × ~60 sn | |
| `dengesizlik` | 4 × ~60 sn | %60'ta akım normalden ~30 mA yüksek |
| `asiri_yuk` | 4 × ~60 sn | Akım artışı küçük (~10–25 mA), ama akımdaki sivri inişler kayboluyor |
| `gevsek_montaj` | 4 × ~60 sn | |

- Toplam ~13 dakika, 500 Hz, 4 eksen (`accX, accY, accZ, akim`).
- Her kayıtta iki hız var (%40 ve %60, 15 sn'de bir değişiyor).
- Kayıtların ~53–58 sn olması normal: I2C kesintilerinde birkaç saniye düşüyor.
- İlk denemede yalnızca %40'ta alınan `normal` kayıtları, diğer sınıflarla tutarlı olsun diye silinip yeniden alındı.
- Test verisi henüz yok; ayrı bir oturumda toplanacak.

Her sınıftan birer ham kayıt (turuncu çizgi akım; ivme eksenleri ölçek yüzünden düz görünüyor). Akımdaki iki seviye %40 ve %60 hızlarıdır:

| `normal` | `dengesizlik` |
|---|---|
| ![normal](report/figures/03-veri-toplama/04-ham-normal-1.png) | ![dengesizlik](report/figures/03-veri-toplama/08-ham-dengesizlik-1.png) |
| **`asiri_yuk`** | **`gevsek_montaj`** |
| ![asiri_yuk](report/figures/03-veri-toplama/12-ham-asiri-yuk-1.png) | ![gevsek_montaj](report/figures/03-veri-toplama/16-ham-gevsek-montaj-1.png) |

Aşırı yükte akımdaki sivri inişlerin kaybolduğu grafikte açıkça görülüyor. Tüm kayıtlar ve veri seti ekranı [`report/figures/03-veri-toplama/`](report/figures/03-veri-toplama/) klasöründe.

## Motor gürültüsü ve alınan önlemler

Fırçalı DC motorun ürettiği elektriksel gürültü, motor dönerken I2C haberleşmesini bozdu. Motor dururken hiç hata yoktu. ESP32'nin I2C sürücüsü her hatada yaklaşık 1 sn donduğu için bazı pencereler kayboluyordu.

| Önlem | Etkisi |
|---|---|
| Kablo düzeni, motoru sabitleme | I2C hatası 29 → 5 |
| Motor uçlarına film kondansatör, VM'ye 100 µF | Kısmi iyileşme |
| Motor güç hattı kablolarını kısaltma | — |
| I2C hızını 400 → 100 kHz'e düşürme | Hata azaldı |
| Örneklemeyi 1000 → 500 Hz'e düşürme | Okumaya zaman payı kaldı |
| %100 hızı kullanmama | Gürültünün en yüksek olduğu bölge atlandı |
| Yazılım: donmuş pencereyi atma, hattı yeniden başlatma, 0,25 g altı okumaları atma, yeniden başlatma sonrası ilk 20 örneği atma, 3 noktalı medyan filtresi | Veride gizli sıçramalar tamamen temizlendi |
| **MPU'yu motor gövdesinden alıp yanındaki platforma taşıma** | **Belirleyici çözüm** (aşağıda) |

**MPU'nun yeri:** MPU motor gövdesine silikonla yapıştırıldığında, motor dönerken neredeyse her pencere atıldı ve sensör sık sık hattan tamamen kayboldu. Aynı hattaki INA219 ise hiç hata vermedi. Bu da gürültünün motor gövdesinden doğrudan MPU'ya geçtiğini gösterdi. Jumper'ları elle bastırmak sonucu değiştirmedi, yani sorun temas değildi. MPU motorun hemen yanındaki platforma taşınınca kesintiler büyük ölçüde azaldı:

| Hız | MPU motor gövdesinde | MPU platformda |
|---|---|---|
| %40 | Neredeyse her pencere atılıyor | ~15 pencerede 1–2 |
| %60 | Neredeyse her pencere atılıyor | ~7 pencerede 1 |
| %80 | Neredeyse her pencere atılıyor | ~3 pencerede 1 |

Platformdaki sensör arızaları hâlâ net görüyor: Dengesizlikte titreşim rms'i ~0,03'ten ~0,12'ye (yaklaşık 4 kat) çıktı.

| MPU motor gövdesinde (%60) | MPU platformda (%60) |
|---|---|
| ![önce](report/figures/02-gurultu/03-mpu-motor-govdesinde-her-pencere-atiliyor.png) | ![sonra](report/figures/02-gurultu/05-mpu-platformda-pwm60.png) |

Diğer kanıtlar [`report/figures/02-gurultu/`](report/figures/02-gurultu/) klasöründe:

| Dosya | İçerik |
|---|---|
| [`01-ilk-deneme-pencere-kayiplari.png`](report/figures/02-gurultu/01-ilk-deneme-pencere-kayiplari.png) | İlk denemelerde art arda atılan pencereler |
| [`02-motor-duruyor-hata-yok.png`](report/figures/02-gurultu/02-motor-duruyor-hata-yok.png) | Motor dururken hiç I2C hatası yok |
| [`03-mpu-motor-govdesinde-her-pencere-atiliyor.png`](report/figures/02-gurultu/03-mpu-motor-govdesinde-her-pencere-atiliyor.png) | MPU motora yapıştırılınca neredeyse her pencere atılıyor |
| [`04-mpu-platformda-pwm40.png`](report/figures/02-gurultu/04-mpu-platformda-pwm40.png), [`05-mpu-platformda-pwm60.png`](report/figures/02-gurultu/05-mpu-platformda-pwm60.png), [`06-mpu-platformda-pwm80.png`](report/figures/02-gurultu/06-mpu-platformda-pwm80.png) | MPU platformda: %40, %60, %80'de az sayıda atılan pencere |
| [`07-dengesizlik-rms-artisi.png`](report/figures/02-gurultu/07-dengesizlik-rms-artisi.png) | Pervaneye bant yapıştırılınca rms ~0,12'ye çıkıyor |

**Bilinen sorun:** Gürültü nadiren MPU'yu kilitliyor ve kart veri göndermeyi bırakıyor. Kartın EN tuşu yetmiyor, çünkü sensörün elektriği kesilmiyor. Çözüm: USB'yi ve pili çıkarıp 5 sn sonra tekrar takmak.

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

- **Montajı ezberleme riski.** `masada` kayıtları feature explorer'da her kayıt için ayrı bir küme oluşturdu. Motor projesinde bu yüzden **test verisi ayrı bir oturumda toplanacak**.
- **Validation doğruluğu iyimserdir.** Validation pencereleri eğitim pencereleriyle aynı kayıtlardan kesiliyor ve üst üste biniyor. Asıl ölçüt, hiç görülmemiş kayıtlarla yapılan testtir.
- **%100 beklenmemeli.** Motorda `dengesizlik` ile `gevsek_montaj` birbirine daha yakın olacak. Önemli olan, karışan sınıfları confusion matrix üzerinden yorumlamak.
- **Motor için ayarlar:** Planlanan 1000 Hz yerine gürültü nedeniyle **500 Hz** seçildi. Motorun dönme frekansı %40–60 hızlarda 250 Hz'in (Nyquist sınırı) altında kalıyor. Pencere 1000 ms.
- **Raporda karta giden modelin doğruluğu yazılmalı:** Model testing sayfasında *Quantized (int8)* sürümü seçilmelidir.

### Ekran görüntüleri

[`report/figures/edge-impulse-prova/`](report/figures/edge-impulse-prova/)

| Dosya | İçerik |
|---|---|
| [`01-raw-masada.png`](report/figures/edge-impulse-prova/01-raw-masada.png), [`02-raw-sallama.png`](report/figures/edge-impulse-prova/02-raw-sallama.png), [`03-raw-titresim.png`](report/figures/edge-impulse-prova/03-raw-titresim.png) | Üç sınıfın ham ivme sinyalleri |
| [`04-impulse-design.png`](report/figures/edge-impulse-prova/04-impulse-design.png) | Pencere, kayma ve frekans ayarları |
| [`05-spectral-features.png`](report/figures/edge-impulse-prova/05-spectral-features.png) | FFT parametreleri ve spektral güç grafiği |
| [`06-feature-explorer.png`](report/figures/edge-impulse-prova/06-feature-explorer.png) | Eğitim verisinin özellik uzayındaki dağılımı |
| [`07-training-graph.png`](report/figures/edge-impulse-prova/07-training-graph.png) | Epoch'a göre eğitim ve validation doğruluğu |
| [`08-classifier-validation.png`](report/figures/edge-impulse-prova/08-classifier-validation.png) | Validation doğruluğu ve confusion matrix |
| [`09-on-device-performance.png`](report/figures/edge-impulse-prova/09-on-device-performance.png) | Sınıflandırılmış örnekler ve ESP32 performans tahmini |
| [`10-test-samples.png`](report/figures/edge-impulse-prova/10-test-samples.png) | Test kayıtlarının tek tek sonuçları |
| [`11-test-results.png`](report/figures/edge-impulse-prova/11-test-results.png) | Test doğruluğu ve metrikler (float32) |
| [`12-test-confusion-matrix.png`](report/figures/edge-impulse-prova/12-test-confusion-matrix.png) | Test confusion matrix |
| [`13-test-feature-explorer.png`](report/figures/edge-impulse-prova/13-test-feature-explorer.png) | Test verisinin özellik uzayındaki dağılımı |

## Wokwi simülasyonu

1. wokwi.com'da yeni bir ESP32 projesi açın.
2. `sketch.ino` içeriğini `motor_diagnosis.ino` ile değiştirin ve `WOKWI_SIM` değerini `1` yapın.
3. `diagram.json` ve `libraries.txt` dosyalarını ekleyin.

Wokwi'de INA219 olmadığı için akımı potansiyometre taklit eder. Wokwi'deki zamanlama gerçek donanımı yansıtmaz.

## Git kuralları

- Commit mesajları İngilizce ve [Conventional Commits](https://www.conventionalcommits.org/) biçiminde: `feat(firmware): ...`, `docs(report): ...`, `chore: ...`
- `secrets.h`, derleme çıktıları ve Edge Impulse `.zip` arşivleri repoya eklenmez (`.gitignore`). Edge Impulse API anahtarı hiçbir dosyaya yazılmaz.
- Repoyu OneDrive dışındaki bir klasöre klonlamak önerilir. OneDrive senkronu `.git` klasöründe sorun çıkarabilir.