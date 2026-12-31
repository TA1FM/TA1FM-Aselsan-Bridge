#include "bridge_version.h"
#include "net.h"
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <WiFi.h>
#include "config.h"
#include "store.h"

namespace Net {
namespace {

DNSServer dns;
bool ap = false;
bool staWasUp = false;
uint32_t tStart = 0, tStaUp = 0, tRetry = 0;
String ssidAp;
const uint32_t STA_WAIT_MS = 20000;      // bu süre bağlanamazsa AP açılır

// Birçok ESP32-C3 Super Mini kartında anten hatalı: tam güçte yayın yapınca
// ağ görünmüyor ya da bağlanamıyor. Gücü 8,5 dBm'e düşürmek bilinen çözüm.
void txPower() {
#if CONFIG_IDF_TARGET_ESP32C3
  WiFi.setTxPower(WIFI_POWER_8_5dBm);
#endif
}

void startAp() {
  if (ap) return;
  Serial.println("[WiFi] AP mode"); Serial.flush();
  WiFi.mode(cfg.wifiSsid.length() ? WIFI_AP_STA : WIFI_AP);
  txPower();
  Serial.println("[WiFi] softAP"); Serial.flush();
  if (!WiFi.softAP(ssidAp.c_str(), AP_PASS())) { Serial.println("[WiFi] AP failed"); return; }
  txPower();
  Serial.printf("AP: %s http://%s/\n",ssidAp.c_str(),WiFi.softAPIP().toString().c_str());
  dns.start(53, "*", WiFi.softAPIP());
  // Bulunamayan ağı durmadan aramak radyoyu kanal kanal gezdirir; kurulum ağı o sırada
  // telefona cevap veremez (bağlanır ama IP alamaz). Kendiliğinden yeniden bağlanma
  // kapatılır, deneme loop()'ta seyrek ve yalnız kurulum ağında kimse yokken yapılır.
  WiFi.setAutoReconnect(false);
  if (cfg.wifiSsid.length()) WiFi.disconnect();
  tRetry = millis();
  ap = true;
  Store::log(K_SYS, R_INFO, "Kurulum ağı açıldı: " + ssidAp + ", http://" +
                                WiFi.softAPIP().toString());
}

void stopAp() {
  if (!ap) return;
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  txPower();
  ap = false;
  Store::log(K_SYS, R_INFO, "Kurulum ağı kapatıldı");
}

}  // namespace

const char* AP_PASS() { return cfg.apKey.c_str(); }
bool apActive() { return ap; }
String apSsid() { return ssidAp; }

void begin() {
  uint8_t mac[6];
  Serial.println("[WiFi] STA init"); Serial.flush();
  WiFi.persistent(false); WiFi.mode(WIFI_STA); WiFi.macAddress(mac);
  char b[32];
  snprintf(b, sizeof b, "TA1FM-Bridge-%02X%02X", mac[4], mac[5]);
  ssidAp = b;
  WiFi.persistent(false);
  WiFi.setAutoReconnect(true);
  WiFi.setHostname(cfg.hostname.c_str());
  tStart = millis();
  if (cfg.wifiSsid.length()) {
    WiFi.mode(WIFI_STA);
    txPower();
    // Sorun giderme: kartın gördüğü ağlar (seriye)
    int n = WiFi.scanNetworks();
    Serial.printf("[STA] %d ağ görüldü, aranan: \"%s\"\n", n, cfg.wifiSsid.c_str());
    for (int i = 0; i < n && i < 15; i++)
      Serial.printf("[STA]   %-32s kanal %2d  %4d dBm  %s\n", WiFi.SSID(i).c_str(), WiFi.channel(i), WiFi.RSSI(i),
                    WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "açık" : "şifreli");
    WiFi.scanDelete();
    WiFi.begin(cfg.wifiSsid.c_str(), cfg.wifiPass.c_str());
  } else {
    startAp();
  }
}

void loop() {
  if (ap) dns.processNextRequest();
  bool up = WiFi.status() == WL_CONNECTED;
  if (up && !staWasUp) {
    staWasUp = true;
    tStaUp = millis();
    WiFi.setAutoReconnect(true);
    Store::log(K_SYS, R_INFO, "WiFi bağlandı: " + WiFi.SSID() + " " + WiFi.localIP().toString());
    Serial.printf("Panel: http://%s/\n",WiFi.localIP().toString().c_str());
    MDNS.end();
    if (MDNS.begin(cfg.hostname.c_str())) MDNS.addService("http", "tcp", 80);
  } else if (!up && staWasUp) {
    staWasUp = false;
    tStart = millis();
    Store::log(K_SYS, R_WARN, "WiFi bağlantısı koptu");
  }
  if (!cfg.wifiSsid.length()) return;
  // STA bağlanamadı: AP aç (STA denemesi arka planda sürer)
  if (!up && !ap && millis() - tStart > STA_WAIT_MS) startAp();
  // STA 60 s'dir bağlı ve AP'de kimse yok: AP'yi kapat
  if (up && ap && millis() - tStaUp > 60000 && WiFi.softAPgetStationNum() == 0) stopAp();
  // AP açıkken STA'yı ara ara yeniden dene (kurulum ağına bağlı biri varsa dokunma)
  if (!up && ap && millis() - tRetry > 30000 && WiFi.softAPgetStationNum() == 0) {
    tRetry = millis();
    static int idx=0;
    String* names[]={&cfg.wifiSsid,&cfg.ss2,&cfg.ss3};
    String* passwords[]={&cfg.wifiPass,&cfg.pw2,&cfg.pw3};
    do { idx=(idx+1)%3; } while(idx && !names[idx]->length());
    WiFi.disconnect();
    WiFi.begin(names[idx]->c_str(),passwords[idx]->c_str());
  }
}

}  // namespace Net

