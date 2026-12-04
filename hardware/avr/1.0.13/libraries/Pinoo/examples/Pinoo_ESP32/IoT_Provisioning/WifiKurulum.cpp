// Wi-Fi ve token kurulumu (SmartProv). / Wi-Fi and token setup (SmartProv).
//
// Kart, kayıtlı Wi-Fi yoksa "Pinoo_XXXX" adlı bir ağ açar. Telefondan bu ağa bağlanınca kurulum
// sayfası açılır (açılmazsa tarayıcıda 192.168.4.1). Wi-Fi ve token orada girilir, kartta saklanır.

#define SP_AP_PREFIX "Pinoo"  // kurulum ağının adı: Pinoo_XXXX
#include <SmartProv.h>
#include "WifiKurulum.h"
#include <Preferences.h>

// Pinoo ESP32'de durum LED'i USER LED (GPIO 13), sıfırlama düğmesi BOOT (GPIO 0).
// SmartProv'un varsayılan LED pini (GPIO 2) bu kartta Motor 1'e bağlı olduğu için kullanılmaz.
static const uint8_t DURUM_LED = 13;
static const uint8_t SIFIRLAMA_DUGMESI = 0;

static SmartProv kurulum;

void wifiKurulumBaslat() {
  // Kurulum sayfasına iot.pinoo.io token'ı için bir kutu ekle
  kurulum.addField("iot_token", "iot.pinoo.io cihaz erişim anahtarı (token)", "Token'ı buraya yapıştır");
  kurulum.begin(SIFIRLAMA_DUGMESI, DURUM_LED);
  kurulum.onConnected([]() {
    Serial.print("Wi-Fi'ye bağlandı. IP: ");
    Serial.println(kurulum.getIP());
  });
}

void wifiKurulumGuncelle() {
  kurulum.update();
}

bool wifiBagliMi() {
  return kurulum.isConnected();
}

// Token önce kurulum sayfasından (SmartProv) okunur. Orada yoksa Pinoo Kontrol Merkezi ile
// aktivasyonda karta yazılan kopyaya bakılır. Böylece BOOT ile kurulum sıfırlansa da token kaybolmaz.
// Token from the setup page first; otherwise the copy written at activation by Pinoo Control Center.
String iotToken() {
  String t = kurulum.getField("iot_token");
  if (t.length() > 0) return t;
  Preferences p;
  if (p.begin("pinoo", true)) {
    t = p.getString("iot_token", "");
    p.end();
  }
  return t;
}
