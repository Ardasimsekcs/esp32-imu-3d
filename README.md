# ESP32-S3 + LSM6DS3 ile Kablosuz 3D Hareket Takibi

Elinde tuttuğun sensör modülünü çevirdiğinde, tarayıcıdaki 3D model de aynı şekilde dönüyor.
ESP32-S3 sensörü okuyup açıları hesaplıyor, **Bluetooth Low Energy (BLE)** ile gönderiyor;
web sayfası **Web Bluetooth** ile bağlanıp modeli **three.js** ile çiziyor.

> Wireless 3D orientation tracking with an ESP32-S3 and an LSM6DS3 IMU, streamed over BLE to a three.js page in the browser.

<!-- Buraya çalışırken çekilmiş bir GIF ekle: ![demo](docs/demo.gif) -->

---

## Özellikler

- **Sensör füzyonu:** İvmeölçer + jiroskop, tamamlayıcı filtre (complementary filter) ile birleştiriliyor.
  Hareket halinde pürüzsüz, zamanla kaymayan roll/pitch açıları.
- **Jiroskop kalibrasyonu:** Açılışta 200 ölçümle bias hesaplanıp çıkarılıyor.
- **BLE sunucusu:** Roll, pitch ve yaw 50 Hz'de 12 baytlık paket (3 × float) olarak notify ediliyor.
  Bağlantı kopunca yayın kendiliğinden yeniden başlıyor.
- **Tek butonla kontrol:** tek tık / çift tık / uzun basma.
- **Web arayüzü:** Kurulum gerektirmeyen tek bir HTML dosyası. Kutu, `.glb` ya da MMD (`.pmx`) model gösterebiliyor.

## Donanım

| Parça | Not |
|---|---|
| ESP32-S3-DevKitC-1 (N16R8) | 16 MB flash, 8 MB PSRAM |
| LSM6DS3 modülü | 6 eksen IMU (ivmeölçer + jiroskop), I2C adresi `0x6B` |
| Push buton | Ek direnç gerekmez (iç pull-up kullanılıyor) |

### Kablolama

| LSM6DS3 | ESP32-S3 |
|---|---|
| 3V3 | 3V3 |
| GND | GND |
| SDA | GPIO 8 |
| SCL | GPIO 9 |

| Buton | ESP32-S3 |
|---|---|
| Bir bacak | GPIO 4 |
| Diğer bacak | GND |

Modüldeki diğer pinler (VIN, CS, SA0, INT1/2, SDX/SCX, OCS) boşta kalıyor.

## Buton kontrolleri

| Hareket | Görev |
|---|---|
| Tek tık | Seri porta açıları yazdırmayı aç / kapat |
| Çift tık | Açıları sıfırla (o anki duruşu "düz" kabul et, yaw'ı sıfırla) |
| Uzun basma (~0.8 sn) | BLE bağlantısını kopar ve yayını yeniden başlat |

---

## Kurulum

### 1. Firmware (ESP32)

[PlatformIO](https://platformio.org/) ile:

1. Projeyi VS Code'da aç. Kütüphaneler (`platformio.ini` → `lib_deps`) ilk derlemede otomatik iner.
2. Kartı **UART/COM** USB girişinden bağla.
3. **Upload** ile yükle, **Serial Monitor**'ü 115200 baud'da aç.
4. Açılışta modülü masada sabit tut (jiroskop kalibrasyonu ~1 saniye).

`platformio.ini` N16R8 kart için ayarlı (OPI PSRAM, 16 MB flash). Farklı bir kart kullanıyorsan bu satırları kartına göre değiştir.

### 2. Web sayfası

Web Bluetooth sadece güvenli bağlamda (`https://` ya da `localhost`) çalışır, dosyaya çift tıklayarak açılamaz.

1. VS Code'a **Live Server** eklentisini kur.
2. `web/index.html` → sağ tık → **Open with Live Server**.
3. Sayfayı **Chrome** ya da **Edge**'de aç (Firefox ve Safari Web Bluetooth desteklemiyor).
4. **Bağlan** → listeden cihazı seç → modülü döndür.

ESP32'yi Windows Bluetooth ayarlarından **eşleştirme**, bağlantıyı tarayıcı yapıyor. Aynı anda tek bir cihaz bağlanabilir.

### 3. Model (isteğe bağlı)

Model yoksa sayfa basit bir kutu gösterir. Kendi modelini kullanmak için `web/index.html` başındaki `MODEL_YOLU`:

- **MMD modeli:** `.pmx` dosyasını dokularıyla birlikte `web/mmd/` klasörüne koy, adını `model.pmx` yap → `'mmd/model.pmx'`
- **glTF modeli:** `web/model.glb` → `'model.glb'`

Modeller depoya dahil değil (bkz. `.gitignore`), çünkü çoğu modelin kullanım şartları yeniden dağıtıma izin vermiyor.

### Eksen ayarı

Breadboard'u nasıl koyduğuna göre eksenler farklı eşleşebilir. `web/index.html` başındaki `ESLEME` tablosunda
her ekran eksenine hangi açının gideceğini (`aci`) ve yönünü (`isaret: 1 / -1`) ayarla.
Her hareketi tek tek dene: öne eğ, masada çevir, yana yatır.

---

## Nasıl çalışıyor?

```
LSM6DS3 ──I2C──▶ ESP32-S3 ──BLE notify (50 Hz)──▶ Tarayıcı (Web Bluetooth) ──▶ three.js
           100 Hz   │                               12 bayt: roll, pitch, yaw
                    ├─ bias çıkar
                    ├─ ivmeden açı:  roll = atan2(ay, az), pitch = atan2(-ax, √(ay²+az²))
                    ├─ jiroskoptan açı: açı += hız × dt
                    └─ tamamlayıcı filtre: açı = 0.98·(açı + gyro·dt) + 0.02·ivmeAçısı
```

- **İvmeölçer** yerçekimini ölçtüğü için durağanken eğimi doğru verir, ama hareket halinde elin ivmesiyle karışır.
- **Jiroskop** dönüş hızını ölçer; hareket halinde pürüzsüzdür ama integral alınınca zamanla kayar (drift).
- **Tamamlayıcı filtre** ikisinin iyi yanlarını birleştirir: kısa vadede jiroskop, uzun vadede ivmeölçer.
- **Yaw** için ivmeölçerin bir referansı yok (yerçekimine dik dönüş), bu yüzden sadece jiroskoptan gelir ve yavaşça kayar. Çift tıkla sıfırlanır.

## Proje yapısı

```
├── platformio.ini      Kart ve kütüphane ayarları
├── src/main.cpp        Firmware: sensör, filtre, buton, BLE
└── web/
    ├── index.html      Web Bluetooth + three.js arayüzü
    └── mmd/            Kendi modelin (git'e dahil değil)
```

## Öğrenme yolculuğu

Bu proje ESP32 ve IMU'yu sıfırdan öğrenmek için adım adım yapıldı:

1. **I2C tarayıcı** — cihaz adresini bulmak (`0x6B`)
2. **WHO_AM_I** — register okuyarak çipi tanımak (`0x69` → LSM6DS3)
3. **Register'a yazmak** — ivmeölçeri açmak (`CTRL1_XL`), yazdığını geri okuyup doğrulamak
4. **Ham veri** — iki baytı `int16_t`'ye birleştirmek, g birimine çevirmek
5. **Eğim açısı** — `atan2` ile roll / pitch
6. **Jiroskop** — açısal hız, saturasyon, aralık seçimi (±1000 °/s)
7. **Kalibrasyon** — bias'ı ölçüp çıkarmak
8. **Integral ve tamamlayıcı filtre** — drift'i görmek ve düzeltmek
9. **Kütüphaneye geçiş** — kendi I2C kodunu SparkFun kütüphanesiyle değiştirmek (soyutlama sayesinde sadece iki fonksiyon değişti)
10. **Buton** — düşen kenar algılama, debounce, sonra OneButton ve callback'ler
11. **BLE** — sunucu, servis, karakteristik, notify, bağlantı olayları (kalıtım, `volatile`)
12. **Web** — Web Bluetooth ile bağlanmak ve three.js ile modeli döndürmek

## Kullanılan kütüphaneler

- [SparkFun LSM6DS3 Arduino Library](https://github.com/sparkfun/SparkFun_LSM6DS3_Arduino_Library)
- [OneButton](https://github.com/mathertel/OneButton) — Matthias Hertel
- ESP32 Arduino çekirdeğinin BLE kütüphanesi
- [three.js](https://threejs.org/) (GLTFLoader, MMDLoader)

## Notlar

- README'ye bir model içeren ekran görüntüsü ya da GIF eklersen, modelin yapımcısını modelin kurallarının istediği şekilde belirt.
