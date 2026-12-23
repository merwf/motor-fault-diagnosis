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
![Status](https://img.shields.io/badge/Status-Model_kartta_%C3%A7al%C4%B1%C5%9F%C4%B1yor-2EA44F?style=for-the-badge)

**DC motorun titreşim ve akım imzasından, ESP32 üzerinde çalışan bir sinir ağıyla 3 durumu (normal, aşırı yük, dengesizlik) gerçek zamanlı ayırt eden kestirimci bakım prototipi.**

</div>

Gömülü Sistem Tasarımı dersi kapsamında geliştirilen 2 kişilik proje.

<p align="center">
  <img src="report/figures/01-donanim/09-sistem-calisirken.gif" width="280" alt="Sistem çalışırken">
  &nbsp;
  <img src="report/figures/01-donanim/08-oled-veri-toplama-ekrani.jpg" width="280" alt="OLED veri toplama ekranı">
</p>

Küçük bir DC motorun **titreşimi** (MPU6500) ve **çektiği akım** (INA219) ölçülür. ESP32 üzerinde çalışan bir makine öğrenmesi modeli motorun durumunu 3 sınıftan birine ayırır:

| Sınıf | Nasıl oluşturuluyor | Beklenen imza |
|---|---|---|
| `normal` | Motor platforma üstten 2 tur bantla sıkıca bağlı, tek başına döner | Düzenli, düşük titreşim |
| `asiri_yuk` | Silgi, pervane göbeğine/mile parmakla bastırılır | Akım dalgalanması (sivri inişler) kaybolur, akım biraz artar |
| `dengesizlik` | Pervanenin bir kanadına bant/hamur yapıştırılır | Titreşim belirgin artar, düzenli sallantı |

Sonuç OLED ekranda gösterilir, arıza durumunda buzzer çalar ve telefona Blynk üzerinden bildirim gider. Model Edge Impulse'ta eğitilir ve çıkarım **cihaz üzerinde** yapılır.

> **Kapsam notu:** Başlangıçta 4. sınıf olarak `gevsek_montaj` da planlanmıştı. Üç farklı yöntemle veri toplanmasına rağmen model bu sınıfı montaj farkından güvenilir biçimde ayıramadı, bu yüzden son modelden çıkarıldı (bkz. [Sınırlamalar](#sınırlamalar)). Kayıtlar silinmedi, Edge Impulse'ta devre dışı bırakıldı.

## Proje durumu

*Son güncelleme: 23.12.2026*

| # | İş | Durum |
|---|---|---|
| 0 | Geliştirme ortamı kurulumu | ✅ Tamamlandı |
| 1 | GitHub reposu, ekip erişimi | ✅ Tamamlandı |
| 2 | Edge Impulse telefon provası | ✅ Tamamlandı ([sonuçlar](#edge-impulse-telefon-provası)) |
| 3 | Lehim ve devre kurulumu | ✅ Tamamlandı ([donanım testi](#donanım-testi)) |
| 4 | Sensör testleri, motor gürültüsü sorununun çözümü | ✅ Tamamlandı ([ayrıntılar](#motor-gürültüsü-ve-alınan-önlemler)) |
| 5 | Eğitim verisi toplama (Edge Impulse) | ✅ Tamamlandı: birden fazla kurulumdan sınıf başına 12 kayıt ([ayrıntılar](#toplanan-veri)) |
| 6 | Test verisi toplama (ayrı oturum) | ✅ Tamamlandı: farklı kurulum + demo düzeneği |
| 7 | Model eğitimi (Spectral Analysis + NN, int8) | ✅ Tamamlandı: 7 sürüm denendi, son model v7 ([ayrıntılar](#model)) |
| 8 | Demo düzeneğine kalibrasyon | ✅ Tamamlandı ([ayrıntılar](#kurulum-kalibrasyonu)) |
| 9 | Modeli karta gömme, canlı test | ✅ Tamamlandı ([ayrıntılar](#kart-üzerinde-çalıştırma)) |
| 10 | Blynk bildirimi, web ve telefon paneli | ✅ Tamamlandı ([ayrıntılar](#blynk-kurulumu)) |
| 11 | Yedek demo videosu, rapor ve demo provası | ✅ Tamamlandı ([prova sonucu](#kart-üzerindeki-test)) |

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
        ├── 00-kurulum/             # Sürücü kurulumu ve ilk donanım testi
        ├── 01-donanim/             # Devre ve donanım fotoğrafları
        ├── 02-gurultu/             # Gürültü sorunu: önce / sonra seri çıktıları
        ├── 03-veri-toplama/        # Forwarder, veri seti, ham kayıtlar, kayıt ayarları
        ├── 04-model/               # Model denemeleri, v7 sonuçları, live classification, derleme
        ├── 05-blynk/               # Bildirimler, web ve telefon paneli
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
- Motor platforma alttan çift taraflı bant, üstten 2 tur bantla bağlı.
- **Demo düzeneği 19.12'de son haline getirildi ve fotoğraflandı.** Model bu düzeneğe göre kalibre edildiği için demoya kadar motora, bantlara, MPU'ya ve platformun masadaki yerine dokunulmadı.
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

### Donanım testi

Lehimden sonra `hardware_test.ino` ile her parça tek tek denendi. Windows kartı CP210x sürücüsüyle COM5 olarak tanıdı. I2C taramasında üç cihaz da beklenen adreste bulundu.

| Kart COM5 olarak tanındı | I2C taraması: `0x68`, `0x40`, `0x3C` |
|---|---|
| ![COM5](report/figures/00-kurulum/01-cp210x-com5-tanindi.png) | ![I2C](report/figures/00-kurulum/02-donanim-testi-i2c-tarama.png) |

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

### Blynk kurulumu

Blynk Console'da `motorAriza` adında bir şablon (ESP32, WiFi) ve bu şablondan bir cihaz oluşturuldu. `secrets.h` içindeki `BLYNK_TEMPLATE_ID`, `BLYNK_TEMPLATE_NAME` ve `BLYNK_AUTH_TOKEN`, cihaz sayfasındaki *Firmware configuration* kutusundan kopyalanır.

| Datastream | Pin | Tip | Not |
|---|---|---|---|
| `durum` | V0 | String | Teşhis metni |
| `guven` | V1 | Integer | 0–100 (%) |
| `akim` | V2 | Double | mA. Max değeri motor akımından (~300–400 mA) yüksek olmalı. Varsayılan 1 kalırsa değerler sınırlanır |

| Event | Ayar |
|---|---|
| Event code | `motor_fault` (kodda bu yazımla geçer) |
| Tip | Critical |
| Bildirim | Push, cihaz sahibine (Blynk IoT telefon uygulaması) |
| Limits | Varsayılan "once per **1 hour**" idi, en kısa süreye düşürüldü (bkz. aşağıdaki not) |

**Wi-Fi:**
- ESP32 yalnızca **2.4 GHz** ağlara bağlanır.
- Yurt ve okul ağları tarayıcıda giriş sayfası istediği için ESP32 bu ağlara bağlanamıyor. Bu yüzden **telefonun hotspot'u** kullanılıyor (mobil veri açık olmalı).
- Hotspot adında Türkçe karakter (İ, ğ…) olmamalı.

**Test (22.12):**
- Cihaz Blynk Console'da **Online** göründü, OLED'in 1. satırında `Blynk: OK` yazdı.
- Motor %60'ta dönerken silgiyle aşırı yük verildi. Ekran AŞIRI YÜK'e geçti, buzzer çaldı ve telefona `motor_fault` bildirimi geldi (açıklama: *Motor durumu: AŞIRI YÜK*).
- **İnternet kesilme testi:** Motor dönerken hotspot kapatıldı. OLED'deki değerler güncellenmeye devam etti, aşırı yük tanındı ve buzzer çaldı. Hotspot açılınca kart reset atmadan yaklaşık 5 sn içinde yeniden bağlandı (`Blynk: OK`) ve sonraki arızada bildirim geldi.
- Bağlantı yokken oluşan arızanın bildirimi, internet geri gelince **sonradan gönderilmedi**, çünkü motor bağlantı gelmeden normale dönmüştü (bkz. [Sınırlamalar](#sınırlamalar)).
- İkinci denemede arıza bağlantı gelene kadar sürdürüldü. Bekleyen bildirim, kart çevrimiçi olduktan **2 sn sonra** gönderildi.

| Telefona gelen bildirimler | Kesinti sonrası gönderilen bildirim (Blynk olay kaydı) |
|---|---|
| <img src="report/figures/05-blynk/01-telefon-bildirimleri.jpg" width="320" alt="Telefon bildirimleri"> | <img src="report/figures/05-blynk/02-kesinti-sonrasi-bildirim.png" width="320" alt="Kesinti sonrası bildirim"> |

> **Not:** İlk testte yalnızca ilk bildirim geldi, sonrakiler gelmedi. Sebep, event'in *Limits* ayarındaki varsayılan "saatte en fazla bir kez" sınırıydı. Kodda hata yoktu. Sınır en kısa süreye düşürülünce bildirimler tekrar gelmeye başladı.

**Paneller:** Durum, güven ve akım hem web hem telefon panelinde canlı izlenir. Blynk'te bu iki panel ayrı tasarlanır, web'de yapılan düzen telefona geçmez.

<p align="center">
  <img src="report/figures/05-blynk/03-web-paneli-asiri-yuk.png" width="460" alt="Web paneli, aşırı yük">
</p>

| NORMAL | AŞIRI YÜK | DENGESİZLİK |
|---|---|---|
| <img src="report/figures/05-blynk/04-telefon-paneli-normal.jpg" width="220" alt="Telefon paneli normal"> | <img src="report/figures/05-blynk/05-telefon-paneli-asiri-yuk.jpg" width="220" alt="Telefon paneli aşırı yük"> | <img src="report/figures/05-blynk/06-telefon-paneli-dengesizlik.jpg" width="220" alt="Telefon paneli dengesizlik"> |

Telefon uygulaması akımı amper olarak gösteriyor (0.32 A = 320 mA).

> **Mesaj kotası:** Kart her pencerede 3 değer gönderdiği için saatte yaklaşık 9 700 mesaj harcar. Kullanılan ücretsiz hesapta sınır 30 günde 100 000 mesajdır. Kullanılmadığında kartın bağlantısı kesilmelidir.

## Firmware

`motor_diagnosis.ino` dosyasının başındaki ayarlar:

| Ayar | Değer | Açıklama |
|---|---|---|
| `WOKWI_SIM` | `0` | Gerçek kart (Wokwi için `1`) |
| `MODE_COLLECT` | **`0`** / `1` | Canlı teşhis (şu anki hali) / veri toplama |
| `I2C_HZ` | 100 000 | Gürültüye dayanıklılık için 400 kHz'den düşürüldü |
| `SAMPLE_HZ` | **500** | İvme okuma hızı. Veri toplamaya başlandıktan sonra değiştirilmemeli |
| `WINDOW_MS` | 1000 | Sınıflandırma penceresi = 500 örnek (Edge Impulse ile aynı olmalı) |
| `CURRENT_EVERY_N` | 10 | Akım 50 Hz'de okunur, arada son değer tekrar edilir |
| `PWM_STEPS` | 0, 40, 60, 80 | Motor hızı (%). %100 gürültü yüzünden çıkarıldı |
| İvme aralığı | ±8 g | MPU filtresi en geniş ayarda |
| `CONF_MIN` | 0.70 | Bunun altındaki tahminler "emin değil" sayılır |
| `VOTE_WINDOWS` / `VOTE_MIN` | 10 / 7 | Çoğunluk oylaması: son 10 pencerenin en az 7'si aynı sınıfı demeli |
| `MOTOR_ON_MA` | 50 mA | Ortalama akım bunun altındaysa motor duruyor sayılır, teşhis yapılmaz |
| `LIVE_START_PWM_IDX` | 2 | Canlı mod açılışta **%60** ile başlar (demo hızı) |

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

<img src="report/figures/03-veri-toplama/17-collect-data-ayarlari.png" width="300" align="right" alt="Collect data ayarları">

- Her kayıt 60 000 ms.
- Pili takın, motorun 3–4 sn dönmesini bekleyin, sonra *Start sampling*.
- Başında motorun durduğu kısım varsa *Crop sample* ile kırpın.
- Test verisi ayrı bir oturumda toplandı.
- Edge Impulse ayarları: cihaz `esp32`, 4 eksen, 500 Hz (sağdaki görüntü).

<br clear="right">


### Canlı teşhis

`MODE_COLLECT 0` olduğunda:
- Motor açılışta **%60** ile döner. Hız seri porttan `+`/`-` ile değiştirilebilir (0 → 40 → 60 → 80).
- 1 saniyelik pencere toplanır, Edge Impulse modeliyle (`run_classifier()`) sınıflandırılır, sonuç OLED'e yazılır.
- **Motor duruyor kuralı:** Penceredeki ortalama akım 50 mA'in altındaysa (pil çıkık ya da PWM %0) model çalıştırılmaz, ekranda **MOTOR DURUYOR** yazar, buzzer çalmaz. Model "motor kapalı" durumunu hiç görmediği için bu durumda rastgele arıza gösteriyordu.
- **Çoğunluk oylaması:** Durumun değişmesi için son 10 pencerenin en az 7'sinin aynı sınıfı en az %70 güvenle vermesi gerekir. Tek tük hatalı pencereler ekrana yansımaz. Bedeli, arıza oluştuktan sonra ekranın değişmesinin ~7–8 sn sürmesidir. OLED'in 3. satırı oylamayı gösterir (`Aday:DENGE- 5/10`).
  - İlk sürümde "art arda 2 pencere" kuralı vardı. Kart üzerinde normal çalışan motor bu kuralla sık sık dengesizliğe atladığı için oylamaya geçildi.
- Arızaya geçişte buzzer 3 kez öter. Bildirim (`Blynk.logEvent("motor_fault", ...)`) yalnızca arızaya geçişte gönderilir. İki bildirim arasında en az 10 sn vardır ve açılış başına en fazla 60 bildirim gönderilir (Blynk ücretsiz planı günde 100 olayla sınırlı). Blynk tarafındaki event limiti de ayrıca uygulanır (bkz. [Blynk kurulumu](#blynk-kurulumu)).
- İnternet yoksa sistem OLED ve buzzer ile çalışmaya devam eder (22.12'de hotspot kapatılarak denendi, bkz. [Blynk kurulumu](#blynk-kurulumu)).
- Seri komutlar (921600 baud): `0`–`3` sınıfı zorlar (test için), `a` otomatiğe döner, `+`/`-` motor hızını değiştirir, `h` yardım.
- Çıktı satırı: `oy | tahmin guven | durum | rms crest I | siniflandirma dsp nn | gecikme i2c_hata donma | dongu`.

**Edge Impulse kütüphanesi:** Deployment → *Arduino library* (Quantized int8, EON Compiler) ile indirilen `.zip`, Arduino IDE'de *Sketch → Include Library → Add .ZIP Library* ile eklenir. Kodun başında:

```cpp
#include <motor-ariza_inferencing.h>
#ifndef EI_CLASSIFIER_FREQUENCY
#error "EI_CLASSIFIER_FREQUENCY tanimli degil"
#endif
```

Alttaki üç satır bir güvenlik kontrolüdür. Bir keresinde `#include` satırı düzenleme sırasında kaybolmuş, kod hata vermeden derlenmiş ve model yerine eski geçici eşik kuralı çalışmıştı (belirtisi: seri çıktıda `dsp=-1ms nn=-1ms`, her pencerede `guven=0.95`). Bu kontrol sayesinde model eksikse derleme hata verir ([kodda görünümü](report/figures/04-model/18-include-ve-error-kontrolu.png)).

Etiketler kodda isimle eşleştirilir: `normal`, `asiri_yuk`, `dengesizlik` (kodda `gevsek_montaj` tanımı duruyor ama son model bu sınıfı üretmiyor).

### Toplanan veri

Veri birkaç oturumda, her oturumda motor söküp takılarak ("kurulum") toplandı. Son modelde kullanılan aktif kayıtlar:

| Sınıf | Eğitim | Test | Not |
|---|---|---|---|
| `normal` | 14 (12 + 2 kalibrasyon) | 3 (1 farklı kurulum + 2 demo düzeneği) | |
| `asiri_yuk` | 14 (12 + 2 kalibrasyon) | 3 (1 farklı kurulum + 2 demo düzeneği) | Akım artışı küçük (~10–25 mA), ama akımdaki sivri inişler kayboluyor |
| `dengesizlik` | 14 (12 + 2 kalibrasyon) | 3 (2 farklı kurulum + 1 demo düzeneği) | %60'ta akım normalden belirgin yüksek |
| `gevsek_montaj` | — (devre dışı) | — (devre dışı) | Bkz. [Sınırlamalar](#sınırlamalar) |

- Eğitim: 42 kayıt, ~9 100 pencere. Her kayıt ~60 sn, 500 Hz, 4 eksen (`accX, accY, accZ, akim`).
- Her kayıtta iki hız var (%40 ve %60, 15 sn'de bir değişiyor).
- Kayıtların ~53–58 sn olması normal: I2C kesintilerinde birkaç saniye düşüyor. Başında motor kalkışından kaynaklı zıplama olan kayıtlar *Crop sample* ile kırpıldı.
- **Test verisi her zaman eğitimden ayrı bir oturumda** alındı (pil ve USB çıkarılıp birkaç dakika beklendi). Test kaydı hiçbir zaman eğitime taşınmadı. Bir sürümde (v4b) bu yanlışlıkla olunca sonuç geçersiz sayıldı.
- İlk denemede yalnızca %40'ta alınan `normal` kayıtları, diğer sınıflarla tutarlı olsun diye silinip yeniden alındı.

İlk veri toplama oturumundan her sınıftan birer ham kayıt (turuncu çizgi akım; ivme eksenleri ölçek yüzünden düz görünüyor). Akımdaki iki seviye %40 ve %60 hızlarıdır:

| `normal` | `dengesizlik` |
|---|---|
| ![normal](report/figures/03-veri-toplama/04-ham-normal-1.png) | ![dengesizlik](report/figures/03-veri-toplama/08-ham-dengesizlik-1.png) |
| **`asiri_yuk`** | **`gevsek_montaj`** |
| ![asiri_yuk](report/figures/03-veri-toplama/12-ham-asiri-yuk-1.png) | ![gevsek_montaj](report/figures/03-veri-toplama/16-ham-gevsek-montaj-1.png) |

Aşırı yükte akımdaki sivri inişlerin kaybolduğu grafikte açıkça görülüyor. Tüm kayıtlar ve veri seti ekranı [`report/figures/03-veri-toplama/`](report/figures/03-veri-toplama/) klasöründe.

## Model

### Impulse ve sinir ağı ayarları

| Adım | Ayar |
|---|---|
| Pencereleme | 1000 ms pencere, 250 ms kayma, 500 Hz, zero-pad açık |
| Özellik çıkarma | Spectral Analysis, 4 eksen (akım dahil), FFT 128, log spektrum, örtüşen FFT çerçeveleri → pencere başına 276 özellik |
| Normalizasyon | scikit-learn standart ölçekleme |
| Sinir ağı | Dense 20 → Dense 10 → 3 sınıf, 100 epoch, öğrenme oranı 0.0005, validation %20, **Auto-weight classes açık** |
| Karta giden sürüm | Quantized (int8), EON Compiler |

Son modelin özellik çıkarma ekranı: 3 sınıf, 9 093 eğitim penceresi, Edge Impulse tahmini DSP süresi 43 ms.

<p align="center">
  <img src="report/figures/04-model/06-v7-spectral-features.png" width="600" alt="v7 Spectral features">
</p>

### Model denemeleri

Bütün sürümlerde validation doğruluğu %96–99 çıktı. Ama **ayrı bir kurulumdan alınan test kayıtlarında** sonuç çok daha düşüktü. Asıl ölçüt test sonucudur.

| Sürüm | Ne değişti | Validation | Test |
|---|---|---|---|
| v1 | 1 kurulum, ivme + akım | %97.7 | %28.5 |
| v2 | 1 kurulum, sadece ivme | — | %15.6 |
| v3 | 4 kurulum, ivme + akım | %96.5 | %51.7 |
| v4 | v3 + normalizasyon | %99.1 | %57.6 |
| v4b | Bir test kaydı yanlışlıkla eğitime girdi | %99.3 | %63.5, **geçersiz** (veri sızıntısı) |
| v5 | `gevsek_montaj` için yeni toplama yöntemi | %99.0 | %43.5 (float32) |
| v6 | v5 oturumuna `asiri_yuk` + `dengesizlik` eklendi, 4 sınıf | %99.4 | %51.6 (float32) |
| v7a | `gevsek_montaj` çıkarıldı (3 sınıf) + demo düzeneğinden kalibrasyon kayıtları | %99.6 | %75.0 (int8) |
| *(deneme)* | Eski kayıtlar kapatılıp yalnızca yeni düzenek verisiyle eğitim | — | Düştü, geri alındı |
| **v7** | v7a ile aynı veri ve ayarlar, yeniden eğitim (**karttaki model**) | %99.5 | **%79.3 (int8)** |

v1–v6 dört sınıflıdır ve test kümelerinde demo düzeneği kayıtları yoktur. v7a ve v7 üç sınıflıdır ve bu kayıtları içerir. Bu yüzden %51.6'dan %79.3'e çıkış tek başına modelin iyileşmesi olarak okunmamalıdır.

v7a ile v7 arasındaki fark yalnızca eğitimin rastgele başlangıcından kaynaklanıyor, veri ve ayarlar aynı.

İlk denemelerden kanıtlar:

| v1 testi: validation %97.7 iken test %28.5 | v6 testi: 4 sınıf, %51.6 |
|---|---|
| <img src="report/figures/04-model/02-v1-test-28-5.png" width="400" alt="v1 test"> | <img src="report/figures/04-model/04-v6-test-51-6.png" width="400" alt="v6 test"> |

| v1 feature explorer | v4 feature explorer: kayıtlar sınıfa göre değil kayda göre kümeleniyor |
|---|---|
| ![v1 feature explorer](report/figures/04-model/01-v1-feature-explorer.png) | ![v4 feature explorer](report/figures/04-model/03-v4-feature-explorer-kayda-gore-kumelenme.png) |

Sürümler Edge Impulse *Versioning* sayfasında açıklamalarıyla kayıtlı:

![Versioning](report/figures/04-model/05-proje-surumleri-v1-v5.png)

### v7 test sonuçları (int8)

| Eğitim (validation %99.5) | Test (%79.3) |
|---|---|
| <img src="report/figures/04-model/07-v7-egitim-validation.png" width="400" alt="v7 eğitim"> | <img src="report/figures/04-model/08-v7-test-79-3.png" width="400" alt="v7 test"> |

**Sınıf bazında:**

| Gerçek \ Tahmin | asiri_yuk | dengesizlik | normal | belirsiz |
|---|---|---|---|---|
| `asiri_yuk` | **%95.1** | %0.7 | %4.0 | %0.1 |
| `dengesizlik` | %37.4 | **%53.8** | %3.1 | %5.8 |
| `normal` | %9.0 | %0.9 | **%88.7** | %1.4 |

**Kayıt bazında** (hataların nereden geldiği burada görülüyor):

| Kurulum | Kayıtlar | Doğruluk |
|---|---|---|
| **Demo düzeneği** (19.12) | 2 normal, 2 asiri_yuk, 1 dengesizlik | **%99–100** (5/5 kayıt) |
| **Farklı kurulum** (16.12) | asiri_yuk / normal / dengesizlik / dengesizlik | %87 / %67 / %18 / %41 |

<img src="report/figures/04-model/09-v7-test-kayit-bazinda.png" width="420" align="right" alt="Kayıt bazında test">

Sağdaki görüntüde yeşil satırlar demo düzeneği, kırmızı satırlar farklı kurulum kayıtlarıdır. Farklı kurulumdaki dengesizlik kayıtlarının büyük kısmı `asiri_yuk` olarak tahmin edilmiş.

Model kalibre edildiği düzenekte çok iyi çalışıyor. Farklı bir montajda ise özellikle dengesizlik aşırı yükle karışıyor. Genel %79.3, bu iki durumun karışımıdır.

<br clear="right">

### Kurulum kalibrasyonu

Denemelerden çıkan ana bulgu: **Motoru söküp takmanın titreşimde yarattığı fark, sınıflar arasındaki farktan büyük.** MPU motorun yanındaki platformda durduğu için titreşimin sensöre ne kadar iyi geçtiği, motorun platforma ne kadar sıkı bağlandığına bağlı. Kanıtlar:

- Aynı kurulumdan tek bir kayıt eğitime girince o kurulumun test doğruluğu %96'ya çıktı (v4b, geçersiz sayıldı ama bulgu olarak önemli).
- Feature explorer'da kayıtlar sınıfa göre değil, büyük ölçüde kayda/kuruluma göre kümelendi.

Bu yüzden demo düzeneği son haline getirilip sabitlendi ve bu düzenekten sınıf başına 2 eğitim kaydı eklendi ("kalibrasyon"). Test kayıtları ayrı bir oturumda alındı. Bu, endüstride sensörün her makineye ayrı kalibre edilmesine benzer bir yaklaşımdır.

### Live classification (Edge Impulse, ertesi gün)

20 sn'lik canlı kayıtlar, motor %40 ↔ %60 arasında değişirken:

| Durum | %40 | %60 | Not |
|---|---|---|---|
| `normal` | ❌ aşırı yük | ✅ | %40'a geçince art arda 9 pencere aşırı yük |
| `asiri_yuk` | ✅ | ✅ | Hız geçiş anında 5 pencere dengesizlik |
| `dengesizlik` | ✅ | ✅ | 77/77 pencere doğru |

| `normal` (66 normal, 10 aşırı yük) | `asiri_yuk` (72 aşırı yük, 5 dengesizlik) | `dengesizlik` (77/77) |
|---|---|---|
| <img src="report/figures/04-model/10-live-normal.png" width="280" alt="Live normal"> | <img src="report/figures/04-model/11-live-asiri-yuk.png" width="280" alt="Live aşırı yük"> | <img src="report/figures/04-model/12-live-dengesizlik.png" width="280" alt="Live dengesizlik"> |

Normal kayıtta yanlış pencerelerin tamamı, motorun %40'a düştüğü son bölümde. Aşırı yük kaydındaki 5 dengesizlik penceresi tam hız geçiş anına denk geliyor.

Ertesi gün normal çalışan motorun akımındaki sivri inişler kaybolmuştu, yani akım aşırı yükteki gibi düzleşmişti:

| Eğitim kaydı, 19.12 (normal) | Live classification kaydı, 20.12 (normal) |
|---|---|
| ![19.12](report/figures/04-model/13-normal-akim-19-12-sivri-inisli.png) | ![20.12](report/figures/04-model/14-normal-akim-20-12-duzlesmis.png) |

Pervanede sürtünme ya da kalıntı bulunmadı, sebebi belirlenemedi. Model %40'ta bu yüzden normali aşırı yük sanıyor. **Demo bu nedenle %60 sabit hızda yapılıyor.**

## Kart üzerinde çalıştırma

### Kaynak kullanımı

| | Edge Impulse tahmini (ESP-EYE) | **Ölçülen (bu kart)** |
|---|---|---|
| DSP (FFT) | 43 ms | **8 ms** |
| Sinir ağı (int8) | 1 ms | **1 ms** |
| Toplam sınıflandırma | 44 ms | **~9.5 ms** |
| Model RAM / flash | 10.2 KB / 19.8 KB | — |

Ölçülen süreler seri çıktıdaki `siniflandirma`, `dsp` ve `nn` alanlarından alındı. Bir döngü (1 sn pencere + işleme + OLED) ~1110 ms sürüyor.

| Derleme | Flash | RAM (global) |
|---|---|---|
| Model kütüphanesi olmadan | 308 KB (%23) | 30.1 KB (%9) |
| **Model kütüphanesiyle** | **447 KB (%34)** | **32.9 KB (%10)** |

| Edge Impulse deployment tahmini (int8 / float32) | Derleme: kütüphanesiz | Derleme: model kütüphanesiyle |
|---|---|---|
| <img src="report/figures/04-model/15-deployment-tahmini.png" width="260" alt="Deployment"> | ![Kütüphanesiz](report/figures/04-model/16-derleme-kutuphanesiz.png) | ![Model ile](report/figures/04-model/17-derleme-model-ile.png) |

Int8 sürüm float32'ye göre sinir ağında daha hızlı (1 ms / 6 ms) ve flash'ta daha küçük (19.8 KB / 33.3 KB). Karta int8 sürüm yüklendi.

### Kart üzerindeki test

- Motor %60'ta, pervane temizken ekran **NORMAL**'de sabit kaldı.
- Pervaneye ağırlık takılınca **DENGESİZLİK**, silgiyle bastırılınca **AŞIRI YÜK** doğru tanındı ve buzzer çaldı.
- Demo provasında üç durum da videoya çekildi. Video dışında yapılan 3 aşırı yük denemesinin 3'ü de doğru tanındı.
- Dengesizlik için ağırlık takılırken pervane elle kısa süre durdurulursa ekran önce AŞIRI YÜK gösterip sonra DENGESİZLİK'e geçebiliyor. Pervane o anda gerçekten frenlendiği için bu beklenen bir davranıştır.

**Demo düzeneği çalışırken** (motor %60'ta, MPU motorun yanındaki platformda):

![Demo düzeneği](report/figures/04-model/19-demo-motor-platformda.jpg)

**OLED ekranındaki üç durum.** 1. satır hız ve Blynk durumu, 2. satır teşhis, 3. satır güven ve oy sayısı, 4. satır akımdır.

| NORMAL | AŞIRI YÜK | DENGESİZLİK |
|---|---|---|
| ![OLED normal](report/figures/04-model/22-oled-normal.jpg) | ![OLED aşırı yük](report/figures/04-model/23-oled-asiri-yuk.jpg) | ![OLED dengesizlik](report/figures/04-model/24-oled-dengesizlik.jpg) |

**Arızaların oluşturulması:**

| Aşırı yük: pervane göbeğine silgiyle bastırma | Dengesizlik: pervaneye ağırlık takma |
|---|---|
| ![Aşırı yük oluşturma](report/figures/04-model/20-asiri-yuk-olusturma.jpg) | ![Dengesizlik oluşturma](report/figures/04-model/21-dengesizlik-olusturma.jpg) |

**Ekran geçişleri** (gerçek hızda). Oylama sürerken 3. satırda `Aday:ASIRI YUK 6/10` gibi bekleyen sınıf görünüyor. Ekran ancak 10 pencerenin 7'si aynı sınıfı verince değişiyor.

| NORMAL → AŞIRI YÜK | AŞIRI YÜK → DENGESİZLİK |
|---|---|
| ![Normal → aşırı yük](report/figures/04-model/25-gecis-normal-asiri-yuk.gif) | ![Aşırı yük → dengesizlik](report/figures/04-model/26-gecis-asiri-yuk-dengesizlik.gif) |

> Deneme sayısı az olduğu için kart üzerindeki sonuç bir doğruluk yüzdesi olarak verilmedi. Binlerce pencerelik test ölçümü yukarıdaki v7 test sonucudur.

## Sınırlamalar

- **Kuruluma bağımlılık:** Model tek bir sabit düzeneğe kalibre edildi. Farklı bir montajda doğruluk belirgin şekilde düşüyor (dengesizlik %18–41).
- **Hız:** %40'ta normal çalışma aşırı yük olarak sınıflandırılıyor. Demo %60 sabit hızda yapılıyor.
- **Gevşek montaj:** Üç yöntem denendi: motoru titreşen bir telefonun üstüne koymak, motoru sadece arka ucundan bantlamak, motoru havada elle gevşekçe tutmak. İlk ikisinde ivme spektrumu normalden ayırt edilemedi. Üçüncüsünde model bu sınıfı tanıdı ama başka sınıflarla karışıklığa yol açtı (v6'da normalin %37'si gevşek sanıldı). Sınıf son modelden çıkarıldı.
- **Tepki süresi:** Çoğunluk oylaması nedeniyle arıza ekrana ~7–8 sn sonra yansıyor.
- **Çevrimdışı bildirim:** İnternet yokken oluşan arıza, bağlantı gelmeden biterse bildirimi hiç gönderilmiyor. Arıza hâlâ sürüyorsa bekleyen bildirim bağlantı gelince gönderiliyor (22.12'de denendi: kart çevrimiçi olduktan 2 sn sonra).
- **Motor durumu değişkenliği:** Aynı motorun akım imzası günden güne değişebildi (sivri inişlerin kaybolması). Uzun süreli kullanımda yeniden kalibrasyon gerekebilir.

## Çıkarılan dersler

- **Validation doğruluğu yanıltıcı.** Validation hep %96–99, ayrı kurulum testi %15–79 arasında. Validation pencereleri eğitimle aynı kayıtlardan kesildiği için ezberi ölçüyor.
- **Model iki kez veriyi değil oturumu öğrendi:** v1'de akımdaki sivri inişleri, v5'te "bugünkü oturum = gevşek montaj" bilgisini.
- **Test verisi ayrı oturumda alınmalı ve asla eğitime taşınmamalı.** v4b'de bu yapılınca sonuç yapay olarak yükseldi.
- **Sınıf sayısını azaltmak tek başına çözüm değil.** v6'da "arıza var mı" açısından bakıldığında bile normalin %57'si yanlış alarm veriyordu. Asıl iyileşme kalibrasyondan geldi.
- **Sistemin sessizce eski koda dönmesine karşı derleme zamanı kontrolü eklenmeli** (`#error`).
- **Kart üzerindeki karar kuralı en az model kadar önemli.** Aynı model "art arda 2 pencere" kuralıyla kararsız, "10'da 7" oylamasıyla kararlı çalıştı.
- **Bildirim gelmiyorsa önce platformun ayarlarına bakılmalı.** Blynk'in varsayılan event limiti saatte bir bildirimdi. Kod doğru çalışırken ikinci bildirim gelmedi. Sorun cihazın *Notifications & Events* kaydından anlaşıldı: 14:33'ten sonra hiç event düşmemişti.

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

Motor verisi gelmeden önce Edge Impulse iş akışını öğrenmek için telefonun ivmeölçeriyle 3 sınıflı bir deneme yapıldı. Bu model karta gömülmedi. Amaç, aynı adımları motor verisiyle tekrarlamadan önce akışı ve ayarları tanımaktı.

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

- **Montajı ezberleme riski.** `masada` kayıtları feature explorer'da her kayıt için ayrı bir küme oluşturdu. Motor projesinde bu yüzden **test verisi ayrı bir oturumda toplandı**.
- **Validation doğruluğu iyimserdir.** Validation pencereleri eğitim pencereleriyle aynı kayıtlardan kesiliyor ve üst üste biniyor. Asıl ölçüt, hiç görülmemiş kayıtlarla yapılan testtir.
- **%100 beklenmemeli.** Önemli olan, karışan sınıfları confusion matrix üzerinden yorumlamak. (Motor projesinde en çok karışan çift `dengesizlik` → `asiri_yuk` oldu.)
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
