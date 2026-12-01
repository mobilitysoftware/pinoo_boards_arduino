// Projenin kendisi: modüller ve ne yapacakları. / The project itself: modules and what they do.
// Kendi projen için yalnız bu dosyayı değiştirmen yeterli.

#include <Pinoo.h>
#include "Proje.h"
#include "IotBaglanti.h"

Pinoo_Ldr isikSensoru(DOOR5);  // Işık sensörü Kapı 5'te (Wi-Fi açıkken DOOR5, 8 ya da 9 kullan)
Pinoo_Led led(DOOR1);          // LED Kapı 1'de

static unsigned long sonGonderim = 0;

void projeBaslat() {
  isikSensoru.begin();
  led.begin();
}

void projeCalistir() {
  // 2 saniyede bir ışık şiddetini gönder
  if (millis() - sonGonderim < 2000) {
    return;
  }
  sonGonderim = millis();

  int isikSiddeti = isikSensoru.getLightPercentage();  // 0-100
  iotGonder("isikSiddeti", isikSiddeti);
  Serial.print("Işık şiddeti: %");
  Serial.println(isikSiddeti);
}

void ledKomutuGeldi(bool ac) {
  if (ac) led.turnOn(); else led.turnOff();
  Serial.println(ac ? "LED yandı" : "LED söndü");
}
