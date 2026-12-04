// Projenin kendisi: modüller ve ne yapacakları. / The project itself: modules and what they do.
#pragma once
#include <Arduino.h>

void projeBaslat();               // setup() içinde: modülleri hazırla
void projeCalistir();             // loop() içinde: ölç ve gönder
void ledKomutuGeldi(bool ac);     // iot.pinoo.io'dan "ledKontrol" komutu gelince çağrılır
