#include <Arduino.h>
#include <Wire.h>
#include "SparkFunLSM6DS3.h"
#include <OneButton.h>

// BLE
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLE2902.h>

// --- Pinler ---
#define SDA_PIN    8
#define SCL_PIN    9
#define BUTON_PIN  4

// --- Sensör ---
#define LSM_ADRES   0x6B
#define KALIB_SAYI  200

// --- Zamanlama ---
#define DONGU_MS    10         // Sensör 100 Hz'de okunur
#define YAZMA_MS    100        // Ekrana 10 Hz'de yazılır
#define BLE_MS      20         // BLE ile 50 Hz'de gönderilir
#define UZUN_BASMA  800        // ms: bundan uzun basış = uzun basış

// --- Filtre ---
#define ALFA 0.98f             // %98 jiroskop, %2 ivmeölçer

// --- BLE ---
#define CIHAZ_ADI          "Bernkastel"
#define SERVIS_UUID        "cec3a8f0-e026-4e4b-afbb-00897031988b"
#define KARAKTERISTIK_UUID "627e368f-edbf-4189-b948-be65d29602f4"

LSM6DS3   imu(I2C_MODE, LSM_ADRES);
OneButton buton(BUTON_PIN, true, true);   // pin, aktif LOW, iç pull-up

BLEServer*         sunucu           = nullptr;
BLECharacteristic* aciKarakteristik = nullptr;
volatile bool      bagli            = false;  // BLE görevi yazar, loop okur

bool yaziyor = false;

float biasX = 0, biasY = 0, biasZ = 0;

float gyroRoll = 0, gyroPitch = 0, gyroYaw = 0;   // Sadece jiroskop
float roll = 0, pitch = 0;                        // Filtrelenmiş
float rollSifir = 0, pitchSifir = 0;              // Tare: "düz" kabul edilen açı

unsigned long oncekiZaman = 0;
unsigned long sonYazma    = 0;
unsigned long sonGonderim = 0;

// ---------- Sensör fonksiyonları ----------

void ivmeOku(float &ax, float &ay, float &az) {   // g cinsinden
  ax = imu.readFloatAccelX();
  ay = imu.readFloatAccelY();
  az = imu.readFloatAccelZ();
}

void gyroOku(float &gx, float &gy, float &gz) {   // °/s cinsinden
  gx = imu.readFloatGyroX();
  gy = imu.readFloatGyroY();
  gz = imu.readFloatGyroZ();
}

void gyroKalibre() {
  Serial.println("Kalibrasyon: modulu kipirdatma...");
  float toplamX = 0, toplamY = 0, toplamZ = 0;
  for (int i = 0; i < KALIB_SAYI; i++) {
    float gx, gy, gz;
    gyroOku(gx, gy, gz);
    toplamX += gx;
    toplamY += gy;
    toplamZ += gz;
    delay(5);
  }
  biasX = toplamX / KALIB_SAYI;
  biasY = toplamY / KALIB_SAYI;
  biasZ = toplamZ / KALIB_SAYI;
  Serial.printf("Bias -> X: %.2f  Y: %.2f  Z: %.2f\n", biasX, biasY, biasZ);
}

// ---------- BLE olayları (callback sınıfı) ----------

class SunucuOlaylari : public BLEServerCallbacks {
  void onConnect(BLEServer* s) override {
    bagli = true;
    Serial.println(">> BLE baglandi");
  }

  void onDisconnect(BLEServer* s) override {
    bagli = false;
    Serial.println(">> BLE koptu, yeniden yayin...");
    BLEDevice::startAdvertising();
  }
};

void bleBaslat() {
  BLEDevice::init(CIHAZ_ADI);

  sunucu = BLEDevice::createServer();
  sunucu->setCallbacks(new SunucuOlaylari());

  BLEService* servis = sunucu->createService(SERVIS_UUID);
  aciKarakteristik = servis->createCharacteristic(
    KARAKTERISTIK_UUID,
    BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY
  );
  aciKarakteristik->addDescriptor(new BLE2902());
  servis->start();

  BLEAdvertising* reklam = BLEDevice::getAdvertising();
  reklam->addServiceUUID(SERVIS_UUID);
  BLEDevice::startAdvertising();

  Serial.println("BLE yayini basladi.");
}

// ---------- Buton olayları (callback) ----------

void yazdirmayiDegistir() {   // Tek tıklama
  yaziyor = !yaziyor;
}

void sifirla() {              // Çift tıklama
  rollSifir  = roll;
  pitchSifir = pitch;
  gyroYaw    = 0;
  Serial.println(">> Acilar sifirlandi");
}

void bleSifirla() {           // Uzun basış
  Serial.println(">> BLE sifirlaniyor...");
  if (bagli) {
    sunucu->disconnect(sunucu->getConnId());   // onDisconnect yayını yeniden başlatır
  } else {
    BLEDevice::startAdvertising();             // Bağlı değilse yayını tazele
  }
}

// ---------- Ana program ----------

void setup() {
  Serial.begin(115200);
  delay(2000);
  Wire.begin(SDA_PIN, SCL_PIN);

  // Buton
  buton.attachClick(yazdirmayiDegistir);
  buton.attachDoubleClick(sifirla);
  buton.attachLongPressStart(bleSifirla);
  buton.setPressMs(UZUN_BASMA);

  // Sensör ayarları (begin'den ÖNCE)
  imu.settings.accelRange      = 2;      // ±2g
  imu.settings.accelSampleRate = 104;    // Hz
  imu.settings.gyroRange       = 1000;   // ±1000 °/s
  imu.settings.gyroSampleRate  = 104;    // Hz

  if (imu.begin() != 0) {
    Serial.println("HATA: Sensor bulunamadi! Kablolari kontrol et.");
    while (true) delay(1000);
  }
  Serial.println("Sensor hazir.");
  delay(100);

  gyroKalibre();

  // Başlangıç açısını ivmeölçerden al (0'dan başlamasın)
  float ax, ay, az;
  ivmeOku(ax, ay, az);
  roll  = gyroRoll  = atan2(ay, az) * RAD_TO_DEG;
  pitch = gyroPitch = atan2(-ax, sqrt(ay * ay + az * az)) * RAD_TO_DEG;

  bleBaslat();

  oncekiZaman = micros();
}

void loop() {
  buton.tick();   // Butonu kontrol et, gerekirse callback'leri çağır

  // 1. Geçen süre (saniye)
  unsigned long simdi = micros();
  float dt = (simdi - oncekiZaman) / 1000000.0f;
  oncekiZaman = simdi;

  // 2. Sensörleri oku
  float ax, ay, az, gx, gy, gz;
  ivmeOku(ax, ay, az);
  gyroOku(gx, gy, gz);
  gx -= biasX;
  gy -= biasY;
  gz -= biasZ;

  // 3. İvmeölçerden açı
  float ivmeRoll  = atan2(ay, az) * RAD_TO_DEG;
  float ivmePitch = atan2(-ax, sqrt(ay * ay + az * az)) * RAD_TO_DEG;

  // 4. Sadece jiroskoptan açı (integral)
  gyroRoll  += gx * dt;
  gyroPitch += gy * dt;
  gyroYaw   += gz * dt;

  // 5. Tamamlayıcı filtre
  roll  = ALFA * (roll  + gx * dt) + (1 - ALFA) * ivmeRoll;
  pitch = ALFA * (pitch + gy * dt) + (1 - ALFA) * ivmePitch;

  // 6. Sıfır noktasına göre açı (filtrenin kendisi değişmiyor)
  float sonRoll  = roll  - rollSifir;
  float sonPitch = pitch - pitchSifir;

  // 7. Seri porta yazdır (10 Hz, sadece butonla açıksa)
  if (yaziyor && millis() - sonYazma >= YAZMA_MS) {
    sonYazma = millis();
    Serial.printf("ROLL  ivme:%7.1f gyro:%7.1f FILTRE:%7.1f  |  "
                  "PITCH ivme:%7.1f gyro:%7.1f FILTRE:%7.1f  |  YAW:%7.1f\n",
                  ivmeRoll, gyroRoll, sonRoll,
                  ivmePitch, gyroPitch, sonPitch,
                  gyroYaw);
  }

  // 8. BLE ile gönder (50 Hz, sadece bağlıyken)
  if (bagli && millis() - sonGonderim >= BLE_MS) {
    sonGonderim = millis();
    float acilar[3] = { sonRoll, sonPitch, gyroYaw };
    aciKarakteristik->setValue((uint8_t*)acilar, sizeof(acilar));
    aciKarakteristik->notify();
  }

  delay(DONGU_MS);
}