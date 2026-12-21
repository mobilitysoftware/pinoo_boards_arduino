/**
 * @file PCC_Activation.ino
 * @brief Pinoo ESP32 — Pinoo Kontrol Merkezi (PCC) ile kart aktivasyonu: Bluetooth VE Wi-Fi.
 *
 * Bu yazılım yüklüyken Pinoo Kontrol Merkezi karta iki yoldan bağlanabilir; hangisini kullanacağını
 * aktivasyon sırasında sen seçersin. Her ikisi de aynı anda açıktır:
 *
 *   1) Bluetooth (BLE)  Kart "Pinoo-XXXX" adıyla görünür. BLE servisi Nordic UART (6E400001-...).
 *   2) Wi-Fi (HTTP)     Kart 8080 numaralı portta dinler. Telefon ile kart aynı Wi-Fi ağındaysa
 *                       http://pinoo-xxxx.local:8080 ya da kartın IP adresi, kartın kurulum ağına
 *                       ("Pinoo_XXXX") bağlıysan http://192.168.4.1:8080 kullanılır.
 *
 * Wi-Fi kurulumu (provisioning): kartta kayıtlı Wi-Fi yoksa kart "Pinoo_XXXX" adlı bir ağ açar.
 * Telefondan bu ağa bağlanınca kurulum sayfası açılır (açılmazsa tarayıcıda 192.168.4.1);
 * Wi-Fi'ni seçip şifreni yazarsın. Kart bunu saklar ve aktivasyondan sonra kendiliğinden bağlanır.
 * Aynı kurulum IoT_Provisioning örneğinde de kullanılır; kayıtlı Wi-Fi ortaktır.
 *
 * Komutlar (Bluetooth'ta '#' ile biter; Wi-Fi'da  GET/POST  /cmd?c=<komut>  ile gönderilir):
 *   Z          -> Z<seri>          seri = eFuse MAC, 12 büyük harf hex
 *   K<token>   -> KOK / KERR       token'ı kalıcı belleğe (NVS) yazar
 *   K?         -> K1 / K0          kartta token var mı
 *   S          -> S<wifi>,<ip>,<ağ> Wi-Fi durumu: wifi = 1 bağlı, 0 değil, 2 kurulum modu
 * Wi-Fi'da yanıtın sonunda da '#' bulunur: örnek  http://192.168.4.1:8080/cmd?c=Z  ->  Z8AB2F6E3C4D1#
 * Ayrıca  GET /  kartın adını, seri numarasını ve durumunu düz metin olarak verir.
 *
 * Token iki yere yazılır:
 *   a) Preferences "pinoo" / "iot_token" (ThingsBoard örneği buradan okur)
 *   b) SmartProv'un "iot_token" alanı (IoT_Provisioning örneği buradan okur)
 *
 * Gerekli: Araçlar > Partition Scheme > "Huge APP (3MB No OTA/1MB SPIFFS)".
 *
 * EN: Board activation with the Pinoo Control Center app over Bluetooth (BLE) or Wi-Fi (HTTP, port 8080);
 *     you pick the connection in the app. Wi-Fi provisioning (SmartProv captive portal "Pinoo_XXXX") is
 *     included, so after activation the board joins your Wi-Fi. Then upload IoT_Provisioning or ThingsBoard.
 */

#include <Arduino.h>
#include <BLE.h>
#include <Preferences.h>
#include <WebServer.h>
#include <ESPmDNS.h>

#define SP_AP_PREFIX "Pinoo"  // kurulum ağının adı: Pinoo_XXXX
#include <SmartProv.h>

// Pinoo ESP32'de durum LED'i USER LED (GPIO 13), sıfırlama düğmesi BOOT (GPIO 0).
// SmartProv'un varsayılan LED pini (GPIO 2) bu kartta Motor 1'e bağlı olduğu için kullanılmaz.
static const uint8_t DURUM_LED = 13;
static const uint8_t SIFIRLAMA_DUGMESI = 0;
static const uint16_t HTTP_PORTU = 8080;

BLEStream ble;
SmartProv kurulum;
WebServer http(HTTP_PORTU);
String gelen;
String seri;
String ad;
bool httpAcik = false;
bool mdnsAcik = false;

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

// ------------------------------------------------------------------ komutlar (Bluetooth ve Wi-Fi ortak)

String wifiDurumu() {
  if (kurulum.isConnected()) return "S1," + kurulum.getIP() + "," + kurulum.getSSID();
  if (kurulum.isSetupMode()) return "S2,192.168.4.1," + kurulum.getAPName();
  return "S0,,";
}

// '#' olmadan yanıt verir; tanınmayan komutta boş döner.
String komutIsle(const String& k) {
  if (k.length() == 0) return "";
  if (k == "Z") return "Z" + seri;
  if (k == "K?") return tokenVar() ? "K1" : "K0";
  if (k == "S") return wifiDurumu();
  if (k[0] == 'K') return tokenYaz(k.substring(1)) ? "KOK" : "KERR";
  return "";
}

// ------------------------------------------------------------------ Bluetooth

void bluetoothYanitla(const String& s) {
  if (s.length() == 0) return;
  ble.print(s);
  ble.print('#');
}

void bluetoothOku() {
  while (ble.available()) {
    char c = (char)ble.read();
    if (c == '#') {
      bluetoothYanitla(komutIsle(gelen));
      gelen = "";
    } else if (c == '\n' || c == '\r') {
      gelen = "";
    } else if (gelen.length() < 80) {
      gelen += c;
    }
  }
}

// ------------------------------------------------------------------ Wi-Fi (HTTP)

void corsEkle() {
  http.sendHeader("Access-Control-Allow-Origin", "*");
  http.sendHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
  http.sendHeader("Access-Control-Allow-Headers", "Content-Type");
  http.sendHeader("Access-Control-Allow-Private-Network", "true");
  http.sendHeader("Cache-Control", "no-store");
}

void httpKomut() {
  corsEkle();
  String k = http.arg("c");  // GET ?c=... ya da POST c=... (token adreste kalmasın diye POST önerilir)
  k.trim();
  if (k.endsWith("#")) k.remove(k.length() - 1);
  String yanit = komutIsle(k);
  if (yanit.length() == 0) {
    http.send(400, "text/plain", "ERR#");
    return;
  }
  http.send(200, "text/plain", yanit + "#");
}

void httpBilgi() {
  corsEkle();
  String s = "Pinoo ESP32 PCC aktivasyon\nad=" + ad + "\nseri=" + seri + "\ntoken=" + (tokenVar() ? "1" : "0") + "\n" +
             wifiDurumu() + "\n";
  http.send(200, "text/plain", s);
}

void httpSecenek() {  // tarayıcı ön isteği (CORS preflight)
  corsEkle();
  http.send(204);
}

void httpBaslat() {
  http.on("/", HTTP_GET, httpBilgi);
  http.on("/cmd", HTTP_ANY, httpKomut);
  http.onNotFound([]() {
    if (http.method() == HTTP_OPTIONS) httpSecenek();
    else { corsEkle(); http.send(404, "text/plain", "ERR#"); }
  });
  http.begin();
  httpAcik = true;
  Serial.printf("Wi-Fi komut sunucusu: port %u\n", HTTP_PORTU);
}

void mdnsBaslat() {
  String host = ad;
  host.toLowerCase();  // pinoo-xxxx
  if (MDNS.begin(host.c_str())) {
    MDNS.addService("pinoo", "tcp", HTTP_PORTU);
    mdnsAcik = true;
    Serial.printf("mDNS: %s.local\n", host.c_str());
  }
}

// ------------------------------------------------------------------

void setup() {
  Serial.begin(115200);
  seri = seriNumarasi();
  ad = "Pinoo-" + seri.substring(8);

  // Wi-Fi kurulumu (SmartProv): kayıtlı ağ yoksa "Pinoo_XXXX" kurulum ağını açar.
  kurulum.addField("iot_token", "iot.pinoo.io cihaz erişim anahtarı (token)", "Aktivasyonda otomatik yazılır");
  kurulum.begin(SIFIRLAMA_DUGMESI, DURUM_LED);
  kurulum.onConnected([]() {
    Serial.print("Wi-Fi'ye bağlandı. IP: ");
    Serial.println(kurulum.getIP());
    mdnsBaslat();
  });

  BTStatus st = ble.begin(ad);
  Serial.printf("Pinoo ESP32 aktivasyon. Seri: %s, BLE adi: %s (%s), token: %s\n",
                seri.c_str(), ad.c_str(), st ? "OK" : st.toString(), tokenVar() ? "var" : "yok");
}

void loop() {
  kurulum.update();  // Wi-Fi kurulum sayfası ve bağlantısı
  bluetoothOku();
  if (!httpAcik && WiFi.getMode() != WIFI_OFF) httpBaslat();  // Wi-Fi ayağa kalkınca başlar
  if (httpAcik) http.handleClient();
  delay(2);
}
