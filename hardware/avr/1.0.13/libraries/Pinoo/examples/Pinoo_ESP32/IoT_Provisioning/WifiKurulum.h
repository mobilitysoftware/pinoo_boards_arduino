// Wi-Fi ve token kurulumu (SmartProv). / Wi-Fi and token setup (SmartProv).
#pragma once
#include <Arduino.h>

void   wifiKurulumBaslat();    // setup() içinde bir kez çağır
void   wifiKurulumGuncelle();  // loop() içinde her seferinde çağır
bool   wifiBagliMi();          // Wi-Fi'ye bağlı mı?
String iotToken();             // iot.pinoo.io token'ı: kurulum sayfasından ya da aktivasyondan
