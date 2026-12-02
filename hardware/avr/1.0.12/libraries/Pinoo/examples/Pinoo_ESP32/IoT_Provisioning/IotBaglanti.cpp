// iot.pinoo.io (ThingsBoard) bağlantısı. / Connection to iot.pinoo.io (ThingsBoard).

#include <WiFi.h>
#include <Arduino_MQTT_Client.h>
#include <ThingsBoard.h>
#include "IotBaglanti.h"
#include "Proje.h"

static const char* SUNUCU = "iot.pinoo.io";
static const uint16_t PORT = 1883;

static WiFiClient wifiIstemcisi;
static Arduino_MQTT_Client mqttIstemcisi(wifiIstemcisi);
static ThingsBoard tb(mqttIstemcisi);

static unsigned long sonDeneme = 0;

// iot.pinoo.io'daki panodan gelen komutlar. Komut adları Proje.h'de tanımlıdır.
static RPC_Response ledKomutu(const RPC_Data& veri) {
  bool ac = veri.as<bool>();
  ledKomutuGeldi(ac);  // ne yapılacağı Proje.cpp'de
  return RPC_Response("ledStatus", ac);
}

static const std::array<RPC_Callback, 1U> komutlar = {
  RPC_Callback{ "ledKontrol", ledKomutu }
};

bool iotBaglan(const String& token) {
  if (tb.connected()) {
    return true;
  }
  if (token.length() == 0) {
    return false;  // kurulum sayfasında token girilmemiş
  }
  if (millis() - sonDeneme < 3000) {
    return false;  // başarısız denemeden sonra biraz bekle
  }
  sonDeneme = millis();

  Serial.println("iot.pinoo.io'ya bağlanılıyor...");
  if (!tb.connect(SUNUCU, token.c_str(), PORT)) {
    Serial.println("Bağlanamadı. Token'ı kontrol et (BOOT'a 3 sn basılı tutup kurulumu yenileyebilirsin).");
    return false;
  }
  tb.RPC_Subscribe(komutlar.cbegin(), komutlar.cend());
  Serial.println("iot.pinoo.io'ya bağlandı!");
  return true;
}

void iotGuncelle() {
  tb.loop();
}

void iotGonder(const char* ad, float deger) {
  tb.sendTelemetryData(ad, deger);
}
