// iot.pinoo.io (ThingsBoard) bağlantısı. / Connection to iot.pinoo.io (ThingsBoard).
#pragma once
#include <Arduino.h>

bool iotBaglan(const String& token);           // bağlı değilse bağlanır; bağlıysa true döner
void iotGuncelle();                            // loop() içinde çağır: gelen komutları işler
void iotGonder(const char* ad, float deger);   // iot.pinoo.io'ya bir değer gönderir
