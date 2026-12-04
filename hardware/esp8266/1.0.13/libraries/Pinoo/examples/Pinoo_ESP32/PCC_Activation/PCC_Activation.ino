/**
 * @file PCC_Activation.ino
 * @brief Pinoo ESP32 — Pinoo Kontrol Merkezi (PCC) ile kart aktivasyonu.
 *
 * Bu yazılım yüklüyken Pinoo Kontrol Merkezi karta Bluetooth (BLE) ile bağlanır,
 * kartın seri numarasını okur, kartı e-posta hesabına bağlar ve iot.pinoo.io
 * anahtarını (cihaz token'ı) karta yazar. Aktivasyondan sonra IoT_Provisioning ya da
 * ThingsBoard örneğini yükle: token'ı kartın belleğinden kendileri okur.
 * Wi-Fi aktivasyonda kullanılmaz; yalnız IoT verisi göndermek içindir.
 *
 * Kart "Pinoo-XXXX" adıyla görünür. BLE servisi Nordic UART (6E400001-...).
 * Komutlar '#' ile biter:
 *   Z#         -> Z<seri>#      seri = eFuse MAC, 12 büyük harf hex
 *   K<token>#  -> KOK# / KERR#  token'ı kalıcı belleğe (NVS) yazar
 *   K?#        -> K1# / K0#     kartta token var mı
 *
 * Token iki yere yazılır:
 *   a) Preferences "pinoo" / "iot_token" (ThingsBoard örneği buradan okur)
 *   b) SmartProv'un "iot_token" alanı (IoT_Provisioning örneği buradan okur)
 *
 * Board activation with the Pinoo Control Center app over Bluetooth: the app reads
 * the board serial, links the board to your account and writes the iot.pinoo.io
 * device token to the board. Then upload IoT_Provisioning or ThingsBoard.
 */

#include <Arduino.h>
#include <BLE.h>
#include <Preferences.h>

BLEStream ble;
String gelen;
String seri;

String seriNumarasi() {
  uint64_t mac = ESP.getEfuseMac();  // bayt sırası: ilk bayt en düşük 8 bitte
  char buf[13];
  for (int i = 0; i < 6; i++) {
    sprintf(buf + i * 2, "%02X", (uint8_t)(mac >> (8 * i)));
  }
  buf[12] = '\0';
  return String(buf);
}

// ------------------------------------------------------------------ token

bool smartProvAlaninaYaz(const String& token) {
  // SmartProv alanları "smartprov" ad alanında fk<i>/fv<i>/ff<i> olarak durur (en çok 4).
  Preferences p;
  if (!p.begin("smartprov", false)) return false;
  int yuva = -1;
  for (int i = 0; i < 4 && yuva < 0; i++) {
    String k = "fk" + String(i);
    if (p.getBool(("ff" + String(i)).c_str(), false) && p.getString(k.c_str(), "") == "iot_token") yuva = i;
  }
  for (int i = 0; i < 4 && yuva < 0; i++) {
    if (!p.getBool(("ff" + String(i)).c_str(), false)) yuva = i;
  }
  bool ok = false;
  if (yuva >= 0) {
    ok = p.putString(("fk" + String(yuva)).c_str(), "iot_token") > 0 &&
         p.putString(("fv" + String(yuva)).c_str(), token) > 0 &&
         p.putBool(("ff" + String(yuva)).c_str(), true) > 0;
  }
  p.end();
  return ok;
}

bool tokenYaz(const String& token) {
  if (token.length() == 0 || token.length() > 63) return false;
  Preferences p;
  if (!p.begin("pinoo", false)) return false;
  bool ok = p.putString("iot_token", token) == token.length();
  p.end();
  if (!ok) return false;
  smartProvAlaninaYaz(token);  // olmazsa da ana kayıt yeterli
  Serial.println("Token karta yazildi.");
  return true;
}

bool tokenVar() {
  Preferences p;
  if (!p.begin("pinoo", true)) return false;
  bool var = p.getString("iot_token", "").length() > 0;
  p.end();
  return var;
}

// ------------------------------------------------------------------ Bluetooth

void yanitla(const String& s) {
  ble.print(s);
  ble.print('#');
}

void komutIsle(const String& k) {
  if (k.length() == 0) return;
  if (k == "Z") {
    yanitla("Z" + seri);
  } else if (k == "K?") {
    yanitla(tokenVar() ? "K1" : "K0");
  } else if (k[0] == 'K') {
    yanitla(tokenYaz(k.substring(1)) ? "KOK" : "KERR");
  }
}

// ------------------------------------------------------------------

void setup() {
  Serial.begin(115200);
  seri = seriNumarasi();
  String ad = "Pinoo-" + seri.substring(8);
  BTStatus st = ble.begin(ad);
  Serial.printf("Pinoo ESP32 aktivasyon. Seri: %s, BLE adi: %s (%s), token: %s\n",
                seri.c_str(), ad.c_str(), st ? "OK" : st.toString(), tokenVar() ? "var" : "yok");
}

void loop() {
  while (ble.available()) {
    char c = (char)ble.read();
    if (c == '#') {
      komutIsle(gelen);
      gelen = "";
    } else if (c == '\n' || c == '\r') {
      gelen = "";
    } else if (gelen.length() < 80) {
      gelen += c;
    }
  }
  delay(2);
}
