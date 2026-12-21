/**
 * @file ESP01_ThingsBoard_Firmware.ino
 * @brief Pinoo Moto için Akıllı Yapılandırmalı (SmartProv) Şeffaf IoT Köprüsü
 * 
 * Bu yazılım ESP-01 (ESP8266) modülüne yüklenir.
 * 
 * ÖZELLİKLER:
 * 1. SmartProv Captive Portal:
 *    - İlk açılışta veya ağa bağlanamadığında "Pinoo_Moto_IoT_XXXX" adında bir Wi-Fi erişim noktası (AP) açar.
 *    - Kullanıcı telefon/bilgisayarla bağlanarak Wi-Fi ağını, şifresini ve ThingsBoard Token / Sunucu bilgilerini girer.
 *    - Kod içine hiçbir Wi-Fi veya API bilgisi sabit (hardcoded) yazılmaz!
 * 
 * 2. Şeffaf "Al - Ver - Gönder" İletişim Hattı:
 *    - ESP-01 üzerinde hiçbir sensör ya da motor mantığı barındırmaz.
 *    - Pinoo Moto'dan seri port üzerinden gelen telemetri satırlarını (JSON formatında) doğrudan ThingsBoard'a basar.
 *    - ThingsBoard'dan gelen uzaktan kontrol (RPC) emirlerini doğrudan seri porttan Pinoo Moto'ya iletir.
 *    - Pinoo Moto'dan "SYS:RESET_WIFI" komutu geldiğinde kayıtlı ağ bilgilerini silip tekrar kurulum moduna geçer.
 *    - Kart Pinoo Kontrol Merkezi ile aktive edildiyse Pinoo Moto token'ı "SYS:TOKEN:<token>" ile verir.
 *      Bu durumda kurulum sayfasında token kutusu boş bırakılabilir. Aktivasyon token'ı varsa
 *      kurulum sayfasındaki token'dan önce gelir (eski bir token sayfada kalmış olabilir).

 * 
 * 3. Pinoo Kontrol Merkezi (PCC) ile Wi-Fi üzerinden aktivasyon (Bluetooth'suz Pinoo Moto varyantları):
 *    - ESP-01 ağdayken (ya da kendi "Pinoo_Moto_IoT_XXXX" kurulum ağındayken) 8080 numaralı portta dinler.
 *    - GET/POST  /cmd?c=Z  (seri numarası), c=K?  (token var mı), c=K<token>  (token'ı kaydet) komutlarını
 *      Pinoo Moto'ya "Z#" biçiminde iletir ve gelen yanıtı ("Z<seri>#") PCC'ye döner.
 *      c=S  Wi-Fi durumunu verir.  GET /  kart bilgisi.  Adres: http://pinoo-moto-xxxx.local:8080 ya da IP.
 *    - Pinoo Moto'da PinooMoto_ThingsBoard_Client yüklü olmalıdır (aktivasyon komutlarını o yanıtlar).
 *
 * Donanım:
 *   - ESP-01 (ESP8266, 1MB Flash)
 *   - Seri Port: 9600 Baud (Pinoo Moto ile uyumlu)
 * 
 * Kütüphaneler (hepsi "Pinoo ESP8266 Boards" paketiyle birlikte gelir, ayrıca kurulmaz):
 *   - SmartProv (v2.1.3+)
 *   - PubSubClient (TBPubSubClient)
 * Arduino IDE kartı: Araçlar > Kart > Pinoo ESP8266 Boards > Pinoo ESP-01 (ESP8266)
 * 
 * @author Pinoo Robotics
 */

#define SP_AP_PREFIX        "Pinoo_Moto_IoT" // Kurulum AP adı: Pinoo_Moto_IoT_XXXX
#define SP_RESET_PIN        0                // GPIO0 (Fabrika sıfırlama butonu)
#define SP_LED_PIN          2                // GPIO2 (Durum LED'i)
#define SP_RESET_HOLD_MS    3000             // Sıfırlama için basılı tutma süresi

#define MQTT_MAX_PACKET_SIZE 512             // ThingsBoard için yeterli MQTT paket boyutu

#include <ESP8266WiFi.h>
#include <PubSubClient.h>
#include <SmartProv.h>
#include <ESP8266WebServer.h>
#include <ESP8266mDNS.h>

// =============================================================================
// NESNELER VE TANIMLAMALAR
// =============================================================================
SmartProv prov;
WiFiClient espClient;
PubSubClient mqttClient(espClient);

#define SERIAL_BAUD 9600

// ThingsBoard Yapılandırma Parametreleri
String tbServer = "iot.pinoo.io";
int    tbPort   = 1883;
String tbToken  = "";
bool   tokenFromBoard  = false;  // Pinoo Moto aktivasyon token'ı verdi mi? (verdiyse o kullanılır)

// PCC aktivasyonu için Wi-Fi (HTTP) komut sunucusu
#define HTTP_PORT 8080
ESP8266WebServer http(HTTP_PORT);
bool httpAcik = false;
String bekleyenOn = "";     // Pinoo Moto'dan beklenen yanıtın öneki (Z ya da K)
String bekleyenYanit = "";  // gelen yanıt ('#' olmadan)
bool yanitGeldi = false;

unsigned long lastMqttRetry = 0;
bool tbConnectedLast = false;

// =============================================================================
// THINGSBOARD RPC (UZAKTAN KONTROL) GERİ ÇAĞIRMA (CALLBACK)
// =============================================================================
// ThingsBoard'dan gelen RPC komutlarını olduğu gibi Pinoo Moto'ya iletir (Şeffaf Köprü).
void onMqttMessage(char* topic, byte* payload, unsigned int length) {
  String message = "";
  for (unsigned int i = 0; i < length; i++) {
    message += (char)payload[i];
  }

  // Topic formatı: v1/devices/me/rpc/request/{requestId}
  String topicStr = String(topic);
  String requestId = "";
  int lastSlash = topicStr.lastIndexOf('/');
  if (lastSlash != -1) {
    requestId = topicStr.substring(lastSlash + 1);
  }

  // Pinoo Moto'ya iletilen format:
  // RPC:<requestId>:<payload_json>
  // Örn: RPC:1:{"method":"setMotor","params":180}
  Serial.print("RPC:");
  Serial.print(requestId);
  Serial.print(":");
  Serial.println(message);
}

// =============================================================================
// THINGSBOARD MQTT BAĞLANTISI
// =============================================================================
boolean connectThingsBoard() {
  if (tbToken.length() == 0) {
    Serial.println("[ERROR:TB_TOKEN_EMPTY]");
    return false;
  }

  Serial.println("[STATUS:TB_CONNECTING]");
  // ThingsBoard MQTT'de kullanıcı adı Device Token'dır, şifre boştur.
  if (mqttClient.connect("PinooMoto_Bridge", tbToken.c_str(), NULL)) {
    Serial.println("[STATUS:TB_CONNECTED]");
    // RPC komutlarını dinle
    mqttClient.subscribe("v1/devices/me/rpc/request/+");
    tbConnectedLast = true;
    return true;
  } else {
    Serial.print("[ERROR:TB_CONNECT_FAILED:");
    Serial.print(mqttClient.state());
    Serial.println("]");
    tbConnectedLast = false;
    return false;
  }
}

// =============================================================================
// PINOO MOTO'DAN GELEN SATIRLAR (ŞEFFAF KÖPRÜ)
// =============================================================================
void seriOku() {
  if (Serial.available()) {
    String line = Serial.readStringUntil('\n');
    line.trim();

    if (line.length() > 0) {
      // PCC aktivasyonunda Pinoo Moto'ya sorulan komutun yanıtı ("Z<seri>#", "KOK#", "K1#"...)
      if (bekleyenOn.length() > 0 && line.endsWith("#") && line.startsWith(bekleyenOn)) {
        bekleyenYanit = line.substring(0, line.length() - 1);
        yanitGeldi = true;
      }
      // TELEMETRİ GÖNDERİMİ:
      // Pinoo Moto doğrudan JSON satırı gönderdiyse {"temp":25,...} veya TELEMETRY:{...}
      if (line.startsWith("{") && line.endsWith("}")) {
        if (mqttClient.connected()) {
          mqttClient.publish("v1/devices/me/telemetry", line.c_str());
          Serial.println("[STATUS:TELEMETRY_SENT]");
        } else {
          Serial.println("[ERROR:TB_NOT_CONNECTED]");
        }
      }
      else if (line.startsWith("TELEMETRY:") || line.startsWith("telemetry:")) {
        String payload = line.substring(line.indexOf(':') + 1);
        payload.trim();
        if (mqttClient.connected()) {
          mqttClient.publish("v1/devices/me/telemetry", payload.c_str());
          Serial.println("[STATUS:TELEMETRY_SENT]");
        } else {
          Serial.println("[ERROR:TB_NOT_CONNECTED]");
        }
      }
      // ATTRIBUTE (ÖZNİTELİK) GÖNDERİMİ:
      // Pinoo Moto kart özellikleri göndermek isterse (örn: ATTR:{"firmware":"1.0"})
      else if (line.startsWith("ATTR:") || line.startsWith("attr:")) {
        String payload = line.substring(line.indexOf(':') + 1);
        payload.trim();
        if (mqttClient.connected()) {
          mqttClient.publish("v1/devices/me/attributes", payload.c_str());
          Serial.println("[STATUS:ATTR_SENT]");
        }
      }
      // RPC YANITI:
      // ThingsBoard'a RPC sonucu dönmek gerekirse (örn: RPC_RESP:1:{"status":"ok"})
      else if (line.startsWith("RPC_RESP:")) {
        int firstColon = line.indexOf(':');
        int secondColon = line.indexOf(':', firstColon + 1);
        if (secondColon != -1) {
          String reqId = line.substring(firstColon + 1, secondColon);
          String respPayload = line.substring(secondColon + 1);
          String topic = "v1/devices/me/rpc/response/" + reqId;
          if (mqttClient.connected()) {
            mqttClient.publish(topic.c_str(), respPayload.c_str());
          }
        }
      }
      // AKTİVASYON TOKEN'I:
      // Pinoo Moto, Pinoo Kontrol Merkezi aktivasyonunda kaydedilen token'ı gönderir
      // (SYS:TOKEN:<token>). Kurulum sayfasındaki token'dan önce gelir.
      // Token is kept in RAM only; Pinoo Moto sends it again after every restart.
      else if (line.startsWith("SYS:TOKEN:")) {
        String t = line.substring(10);
        t.trim();
        if (t.length() > 0 && t.length() < 64 && t != tbToken) {
          tbToken = t;
          tokenFromBoard = true;
          Serial.println("[STATUS:TOKEN_FROM_BOARD]");
          if (mqttClient.connected()) mqttClient.disconnect();
          lastMqttRetry = 0;  // hemen yeniden bağlan / reconnect right away
        }
      }
      // SİSTEM / AYAR SIFIRLAMA EMRİ:
      // Pinoo Moto üzerindeki bir buton ile Wi-Fi/Token sıfırlanmak istenirse
      else if (line == "SYS:RESET_WIFI" || line == "RESET_WIFI") {
        Serial.println("[ACTION:RESETTING_CREDENTIALS]");
        prov.resetCredentials();
      }
      // DURUM SORGUSU
      else if (line == "SYS:STATUS?" || line == "STATUS?") {
        Serial.print("[STATUS:WIFI=");
        Serial.print(prov.isConnected() ? "CONNECTED" : (prov.isSetupMode() ? "SETUP_MODE" : "DISCONNECTED"));
        Serial.print(",TB=");
        Serial.print(mqttClient.connected() ? "CONNECTED" : "DISCONNECTED");
        Serial.println("]");
      }
    }
  }
}

// =============================================================================
// PCC AKTİVASYONU: Wi-Fi (HTTP) KOMUT SUNUCUSU
// =============================================================================
String wifiDurumu() {
  if (prov.isConnected()) return "S1," + prov.getIP() + "," + prov.getSSID();
  if (prov.isSetupMode()) return "S2,192.168.4.1," + prov.getAPName();
  return "S0,,";
}

void corsEkle() {
  http.sendHeader("Access-Control-Allow-Origin", "*");
  http.sendHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
  http.sendHeader("Access-Control-Allow-Headers", "Content-Type");
  http.sendHeader("Access-Control-Allow-Private-Network", "true");
  http.sendHeader("Cache-Control", "no-store");
}

// Komutu Pinoo Moto'ya "<komut>#" olarak iletir ve yanıtını bekler (en çok 3 sn).
bool motoyaSor(const String& komut, String& yanit) {
  bekleyenOn = komut.substring(0, 1);
  bekleyenYanit = "";
  yanitGeldi = false;
  Serial.print(komut);
  Serial.print("#\n");
  unsigned long t0 = millis();
  while (!yanitGeldi && millis() - t0 < 3000) {
    seriOku();
    prov.update();
    delay(1);
  }
  bekleyenOn = "";
  yanit = bekleyenYanit;
  return yanitGeldi;
}

void httpKomut() {
  corsEkle();
  String k = http.arg("c");  // GET ?c=... ya da POST c=... (token adreste kalmasın diye POST önerilir)
  k.trim();
  if (k.endsWith("#")) k.remove(k.length() - 1);
  if (k == "S") {
    http.send(200, "text/plain", wifiDurumu() + "#");
  } else if (k == "Z" || k == "K?" || (k.length() > 1 && k[0] == 'K')) {
    String yanit;
    if (motoyaSor(k, yanit)) {
      http.send(200, "text/plain", yanit + "#");
    } else {
      http.send(504, "text/plain", "ERR#");  // Pinoo Moto yanıt vermedi (Client yüklü mü?)
    }
  } else {
    http.send(400, "text/plain", "ERR#");
  }
}

void httpBaslat() {
  http.on("/", HTTP_GET, []() {
    corsEkle();
    http.send(200, "text/plain", "board=pinoo_moto\nad=Pinoo-Moto-ESP01\n" + wifiDurumu() + "\n");
  });
  http.on("/cmd", HTTP_ANY, httpKomut);
  http.onNotFound([]() {
    corsEkle();
    if (http.method() == HTTP_OPTIONS) http.send(204);
    else http.send(404, "text/plain", "ERR#");
  });
  http.begin();
  httpAcik = true;
}

// =============================================================================
// SETUP
// =============================================================================
void setup() {
  Serial.begin(SERIAL_BAUD);
  delay(100);

  Serial.println("\n[PINOO_MOTO_ESP01_SMARTPROV_START]");

  // SmartProv Kurulum Sayfasına Özel Form Alanları Ekleme
  // Bu alanlar captive portal sayfasında kullanıcının karşısına çıkar:
  prov.addField("tb_token",  "ThingsBoard Cihaz Token (Access Token)", "Token yapistiriniz");
  prov.addField("tb_server", "ThingsBoard Sunucu Adresi",              "iot.pinoo.io");
  prov.addField("tb_port",   "ThingsBoard Port (Standart: 1883)",      "1883");

  // SmartProv Başlat
  prov.begin(SP_RESET_PIN, SP_LED_PIN);

  // Wi-Fi bağlandığında çalışacak callback
  prov.onConnected([]() {
    Serial.println("[STATUS:WIFI_CONNECTED]");
    char host[24];
    snprintf(host, sizeof(host), "pinoo-moto-%04x", (unsigned)(ESP.getChipId() & 0xFFFF));
    if (MDNS.begin(host)) MDNS.addService("pinoo", "tcp", HTTP_PORT);
    Serial.print("[INFO:IP:");
    Serial.print(prov.getIP());
    Serial.println("]");

    // Kayıtlı ThingsBoard parametrelerini flash'tan oku
    String savedServer = prov.getField("tb_server");
    String savedPort   = prov.getField("tb_port");
    String savedToken  = prov.getField("tb_token");

    if (savedServer.length() > 0) tbServer = savedServer;
    if (savedPort.length() > 0)   tbPort   = savedPort.toInt();
    if (savedToken.length() > 0 && !tokenFromBoard) tbToken = savedToken;

    Serial.print("[INFO:TB_SERVER:");
    Serial.print(tbServer);
    Serial.println("]");

    mqttClient.setServer(tbServer.c_str(), tbPort);
    mqttClient.setCallback(onMqttMessage);

    connectThingsBoard();
  });
}

// =============================================================================
// LOOP
// =============================================================================
void loop() {
  // 1. SmartProv Durum Makinesini Güncelle (Captive Portal / Wi-Fi bağlantısı)
  prov.update();

  // Kurulum modunda ise (AP açık)
  if (prov.isSetupMode()) {
    // Kurulum modunda olduğunu Pinoo Moto'ya periyodik bildirebiliriz
    static unsigned long lastSetupNotify = 0;
    if (millis() - lastSetupNotify > 5000) {
      lastSetupNotify = millis();
      Serial.println("[STATUS:SETUP_MODE]");
    }
  }

  // 2. Wi-Fi ve MQTT Yönetimi
  if (prov.isConnected()) {
    if (!mqttClient.connected()) {
      if (tbConnectedLast) {
        Serial.println("[STATUS:TB_DISCONNECTED]");
        tbConnectedLast = false;
      }

      unsigned long now = millis();
      if (now - lastMqttRetry > 5000) {
        lastMqttRetry = now;
        connectThingsBoard();
      }
    } else {
      mqttClient.loop();
    }
  }

  // 3. ŞEFFAF KÖPRÜ: Pinoo Moto'dan seri porttan gelen satırlar
  seriOku();

  // 4. PCC aktivasyonu (Wi-Fi)
  if (!httpAcik && WiFi.getMode() != WIFI_OFF) httpBaslat();
  if (httpAcik) http.handleClient();
  if (prov.isConnected()) MDNS.update();
}
