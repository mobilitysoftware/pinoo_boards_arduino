/**
 * @file PCC_LiveMode.ino
 * @brief Pinoo ESP32 — Pinoo Control Center "Canlı Mod" örneği (Bluetooth BLE).
 *
 * TR: Pinoo Control Center uygulamasındaki LED, Buzzer, RGB LED, Servo, HC-SR04,
 *     LDR ve Sıcaklık-Nem ekranlarını Pinoo ESP32 kartında çalıştırır. Kart
 *     "Pinoo-Live" adıyla görünür; uygulamada kartı seçip ilgili modülü aç.
 *
 * EN: Runs the LED, Buzzer, RGB LED, Servo, HC-SR04, LDR and Temperature-Humidity
 *     screens of the Pinoo Control Center app on the Pinoo ESP32 board.
 *
 * KAPI SIRASI / DOOR ORDER
 *   Uygulama kapıyı kapı numarası olarak DEĞİL, listedeki sırayla (0, 1, 2 ...)
 *   gönderir. Aşağıdaki listeler uygulamadaki (pinoo_config.dart) ESP32 listeleriyle
 *   aynı sırada olmalıdır:
 *     LED, Buzzer : Kapı 1, 2, 3, 4, 6, 7, 8
 *     RGB LED     : Kapı 1, 2, 3, 4
 *     Servo       : Kapı 1, 2, 3, 4, 7
 *     LDR         : Kapı 5, 8, 9   (Wi-Fi açıkken de okunabilen ADC1 kapıları)
 *     Sıcaklık-Nem: Kapı 1, 2, 3, 4, 6
 *     HC-SR04     : Kapı 3, 4
 *   The app sends the position in the list, not the door number.
 *
 * KOMUTLAR / COMMANDS  (her komut '#' ile biter / each ends with '#')
 *   B<sıra><0|1>              LED aç/kapa
 *   C<sıra><frekans 4 hane><süre sn 1 hane>   Buzzer (frekans 0000 = kapat)
 *   I<sıra><açı>              Servo açısı
 *   M0<sıra> | M1<piksel 2 hane><RRGGBB> | M2   RGB LED: seç | renk | uygula
 *   DA<sıra> | DB<sıra> | DE<sıra> | DF<sıra>   LDR | mesafe | sıcaklık | nem oku
 *   Yanıt / reply: <tür><sıra><değer>#   (A=LDR 0-1023, B=cm, E=°C, F=%)
 *
 * Modüller ilk kullanıldıklarında başlatılır; böylece aynı kapıdaki farklı
 * modüller birbirinin pinini baştan kilitlemez. Aynı anda tek modül tak.
 *
 * Not: Gerçek kart ve uygulamayla denenmedi; komut biçimi uygulama kaynak kodundan alındı.
 */

#include <Pinoo.h>
#include <BLE.h>

#if !defined(ARDUINO_ARCH_ESP32)
  #error "Bu örnek yalnızca Pinoo ESP32 için geçerlidir. / This example is only for Pinoo ESP32."
#endif

BLEStream ble;

// --- Modüller, uygulamadaki liste sırasıyla / modules in the app's list order ---
Pinoo_Led leds[] = {Pinoo_Led(DOOR1), Pinoo_Led(DOOR2), Pinoo_Led(DOOR3), Pinoo_Led(DOOR4),
                    Pinoo_Led(DOOR6), Pinoo_Led(DOOR7), Pinoo_Led(DOOR8)};
Pinoo_Buzzer buzzers[] = {Pinoo_Buzzer(DOOR1), Pinoo_Buzzer(DOOR2), Pinoo_Buzzer(DOOR3), Pinoo_Buzzer(DOOR4),
                          Pinoo_Buzzer(DOOR6), Pinoo_Buzzer(DOOR7), Pinoo_Buzzer(DOOR8)};
Pinoo_RgbLed rgbs[] = {Pinoo_RgbLed(DOOR1, (uint16_t)2), Pinoo_RgbLed(DOOR2, (uint16_t)2),
                       Pinoo_RgbLed(DOOR3, (uint16_t)2), Pinoo_RgbLed(DOOR4, (uint16_t)2)};
Pinoo_Servo servos[] = {Pinoo_Servo(DOOR1), Pinoo_Servo(DOOR2), Pinoo_Servo(DOOR3),
                        Pinoo_Servo(DOOR4), Pinoo_Servo(DOOR7)};
Pinoo_Ldr ldrs[] = {Pinoo_Ldr(DOOR5), Pinoo_Ldr(DOOR8), Pinoo_Ldr(DOOR9)};
Pinoo_TempHumidity dhts[] = {Pinoo_TempHumidity(DOOR1), Pinoo_TempHumidity(DOOR2), Pinoo_TempHumidity(DOOR3),
                             Pinoo_TempHumidity(DOOR4), Pinoo_TempHumidity(DOOR6)};
Pinoo_DistanceSensor sonars[] = {Pinoo_DistanceSensor(DOOR3), Pinoo_DistanceSensor(DOOR4)};

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

// Her modül türü için "başlatıldı mı" bayrakları / lazy-init flags
bool ledOn[COUNT(leds)], buzOn[COUNT(buzzers)], rgbOn[COUNT(rgbs)], srvOn[COUNT(servos)];
bool ldrOn[COUNT(ldrs)], dhtOn[COUNT(dhts)], sonOn[COUNT(sonars)];

int rgbSecili = 0;
unsigned long buzzerBitis[COUNT(buzzers)];
String gelen;

#define HAZIRLA(bayrak, nesne, i) \
  if (!bayrak[i]) { nesne[i].begin(); bayrak[i] = true; }

void yanit(char tur, int sira, long deger) {
  ble.print(tur);
  ble.print(sira);
  ble.print(deger);
  ble.print('#');
}

// Komuttaki tek haneli sıra numarası / single-digit list position
int siraAl(const String& c, size_t konum = 1) {
  return (c.length() > konum && isDigit(c[konum])) ? c[konum] - '0' : -1;
}

void komutIsle(const String& c) {
  if (c.length() < 2) return;
  int i = siraAl(c);
  switch (c[0]) {
    case 'B':  // LED
      if (i >= 0 && i < (int)COUNT(leds) && c.length() >= 3) {
        HAZIRLA(ledOn, leds, i);
        if (c[2] == '1') leds[i].turnOn(); else leds[i].turnOff();
      }
      break;

    case 'C':  // Buzzer (aktif buzzer: frekans yok sayılır, yalnız aç/kapa)
      if (i >= 0 && i < (int)COUNT(buzzers) && c.length() >= 7) {
        HAZIRLA(buzOn, buzzers, i);
        long frekans = c.substring(2, 6).toInt();
        int sure = c[6] - '0';
        if (frekans == 0) {
          buzzers[i].turnOff();
          buzzerBitis[i] = 0;
        } else {
          buzzers[i].turnOn();
          buzzerBitis[i] = millis() + (sure > 0 ? sure : 1) * 1000UL;
        }
      }
      break;

    case 'I':  // Servo
      if (i >= 0 && i < (int)COUNT(servos) && c.length() >= 3) {
        HAZIRLA(srvOn, servos, i);
        servos[i].write(constrain(c.substring(2).toInt(), 0, 180));
      }
      break;

    case 'M':  // RGB LED
      if (c[1] == '0' && c.length() >= 3) {
        int s = siraAl(c, 2);
        if (s >= 0 && s < (int)COUNT(rgbs)) {
          rgbSecili = s;
          HAZIRLA(rgbOn, rgbs, s);
        }
      } else if (c[1] == '1' && c.length() >= 10) {
        long piksel = c.substring(2, 4).toInt();
        long renk = strtol(c.substring(4, 10).c_str(), nullptr, 16);
        rgbs[rgbSecili].setColor(piksel, (renk >> 16) & 0xFF, (renk >> 8) & 0xFF, renk & 0xFF);
      }
      // M2: renkler setColor ile zaten uygulanır / colors are applied by setColor
      break;

    case 'D': {  // Sensör okuma / sensor read
      char tur = c[1];
      int s = siraAl(c, 2);
      if (s < 0) break;
      if ((tur == 'A' || tur == 'a') && s < (int)COUNT(ldrs)) {
        HAZIRLA(ldrOn, ldrs, s);
        yanit('A', s, map(ldrs[s].readValue(), 0, 4095, 0, 1023));  // 12 bit -> 10 bit
      } else if ((tur == 'B' || tur == 'b') && s < (int)COUNT(sonars)) {
        HAZIRLA(sonOn, sonars, s);
        yanit('B', s, (long)sonars[s].getDistance());
      } else if ((tur == 'E' || tur == 'F') && s < (int)COUNT(dhts)) {
        HAZIRLA(dhtOn, dhts, s);
        if (dhts[s].read()) {
          yanit(tur, s, (long)(tur == 'E' ? dhts[s].getTemperature() : dhts[s].getHumidity()));
        }
      }
      break;
    }
  }
}

void setup() {
  Serial.begin(115200);
  BTStatus durum = ble.begin("Pinoo-Live");  // BTStatus doğru/yanlış gibi sınanır
  Serial.println(durum ? "Pinoo-Live hazir (BLE)." : "BLE baslatilamadi!");
}

void loop() {
  while (ble.available()) {
    char ch = (char)ble.read();
    if (ch == '#') {
      komutIsle(gelen);
      gelen = "";
    } else if (ch != '\r' && ch != '\n') {
      gelen += ch;
      if (gelen.length() > 24) gelen = "";  // bozuk veri / garbage guard
    }
  }

  // Süresi dolan buzzer'ları kapat / stop expired buzzers
  for (size_t i = 0; i < COUNT(buzzers); i++) {
    if (buzzerBitis[i] && (long)(millis() - buzzerBitis[i]) >= 0) {
      buzzers[i].turnOff();
      buzzerBitis[i] = 0;
    }
  }
}
