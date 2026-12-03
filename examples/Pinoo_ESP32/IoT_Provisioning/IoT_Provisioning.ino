/**
 * @file IoT_Provisioning.ino
 * @brief Pinoo ESP32 — Wi-Fi'yi telefondan kur, iot.pinoo.io'ya bağlan.
 *
 * Kodun içine Wi-Fi adı, şifre ya da token YAZILMAZ. Kart ilk açılışta "Pinoo_XXXX" adlı bir
 * Wi-Fi ağı açar. Telefondan bu ağa bağlanınca açılan sayfada Wi-Fi'ni seçer, şifreni ve
 * iot.pinoo.io'daki cihazının erişim anahtarını (token) yazarsın. Kart bunları saklar ve
 * sonraki açılışlarda kendiliğinden bağlanır.
 *
 * Kartı Pinoo Kontrol Merkezi ile aktive ettiysen token zaten kartta kayıtlıdır: kurulum
 * sayfasında token kutusunu boş bırakabilirsin.
 *
 * Bu örnek üç parçaya bölünmüştür (Arduino IDE'de üstteki sekmeler):
 *   - WifiKurulum : Wi-Fi ve token kurulumu (SmartProv)
 *   - IotBaglanti : iot.pinoo.io bağlantısı, veri gönderme, komut alma
 *   - Proje       : Modüller ve ne yapacakları (kendi projen için burayı değiştir)
 *
 * Bağlantılar:
 *   - Işık sensörü (LDR)  → Kapı 5  (iot.pinoo.io'ya "isikSiddeti" olarak gider)
 *   - LED modülü           → Kapı 1  (iot.pinoo.io'daki "ledKontrol" komutuyla yanar/söner)
 *
 * Kartın USER LED'i kurulum durumunu gösterir: hızlı yanıp sönme = kurulum modu,
 * yavaş = bağlanıyor, sürekli = bağlandı. Kayıtlı Wi-Fi'yi silmek için kart bağlıyken
 * BOOT düğmesine 3 saniye basılı tut.
 *
 * Gerekli: Araçlar > Partition Scheme > "Huge APP (3MB No OTA/1MB SPIFFS)".
 *
 * EN: Set up Wi-Fi from your phone (SmartProv captive portal) and connect to iot.pinoo.io.
 *     No credentials in the code. Split into WifiKurulum / IotBaglanti / Proje tabs.
 */

#include <Pinoo.h>
#include "WifiKurulum.h"
#include "IotBaglanti.h"
#include "Proje.h"

void setup() {
  Serial.begin(115200);
  projeBaslat();       // modülleri hazırla
  wifiKurulumBaslat(); // Wi-Fi kurulumunu başlat (gerekirse "Pinoo_XXXX" ağını açar)
}

void loop() {
  wifiKurulumGuncelle();  // kurulum sayfası ve Wi-Fi bağlantısı

  if (!wifiBagliMi()) {
    return;  // Wi-Fi yoksa iot.pinoo.io'ya bağlanmaya çalışma
  }

  if (iotBaglan(iotToken())) {  // gerekirse iot.pinoo.io'ya (yeniden) bağlan
    iotGuncelle();              // gelen komutları işle
    projeCalistir();            // ölç ve gönder
  }
}
