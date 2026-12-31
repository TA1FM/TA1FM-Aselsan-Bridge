#include "bridge_version.h"
#include <memory>
#include <new>
#include "channel.h"
#include "web.h"
#include <Update.h>
#include <esp_random.h>
#include <WebServer.h>
#include <WiFi.h>
#include "aprs.h"
#include "aprsis.h"
#include "config.h"
#include "igate.h"
#include "json.h"
#include "leds.h"
#include "pins.h"
#include "net.h"
#include "objects.h"
#include "radio.h"
#include "radiofw.h"
#include "audio.h"
#include "ax25digi.h"
#include "pins.h"
#include "store.h"
#include "web_files.h"

namespace Web {
namespace {

WebServer server(80);
uint32_t restartAt = 0;
bool otaOk = false;
String otaErr;

long ageSec(uint32_t ms) { return ms ? (long)((millis() - ms) / 1000) : -1; }

void sendJson(const JsonW& j, int code = 200) {
  server.sendHeader("Cache-Control", "no-store");
  server.send(code, "application/json; charset=utf-8", j.s);
}

void sendErr(int code, const String& msg) {
  JsonW j;
  j.obj().kv("ok", false).kv("hata", msg).endObj();
  sendJson(j, code);
}

void sendOk(const char* msg = nullptr) {
  JsonW j;
  j.obj().kv("ok", true);
  if (msg) j.kv("mesaj", msg);
  j.endObj();
  sendJson(j);
}

bool authOk() { return server.authenticate("admin", cfg.adminPass.c_str()); }

bool auth() {
  if (authOk()) return true;
  server.requestAuthentication(BASIC_AUTH, "ASELSAN iGate", "Yetki gerekli");
  return false;
}

bool serveFile(const String& path) {
  for (size_t i = 0; i < WEB_FILES_N; i++) {
    if (path == WEB_FILES[i].path) {
      server.sendHeader("Content-Encoding", "gzip");
      server.sendHeader("Cache-Control", "no-cache");
      server.send_P(200, WEB_FILES[i].mime, (const char*)WEB_FILES[i].data, WEB_FILES[i].len);
      return true;
    }
  }
  return false;
}

void radioInfoJson(JsonW& j) {
  const Radio::Info& r = Radio::info();
  j.key("telsiz").obj();
  j.kv("sqlRaw", Audio::sqlRaw()).kv("sqlRecent",Audio::sqlRecent());
  j.kv("sonPaket", ageSec(Radio::lastLineMs()));
  j.kv("sonBayt", ageSec(Radio::lastByteMs()));
  j.kv("acilis", (unsigned long)Radio::bootFrames());
  j.kv("bozuk", (unsigned long)Radio::badLines());
  j.kv("tani", Radio::lastDiag());
  j.kv("taniYas", ageSec(Radio::lastDiagMs()));
  const Radio::TxStats& t = Radio::txStats();
  j.key("tx").obj()
      .kv("destek", (int)Radio::txSupport())
      .kv("ok", (unsigned long)t.ok)
      .kv("hata", (unsigned long)t.err)
      .kv("mesgul", (unsigned long)t.busy)
      .kv("birakilan", (unsigned long)(t.gaveUp + t.dropped))
      .kv("cevapsiz", (unsigned long)t.noReply)
      .kv("kuyruk", (int)Radio::txPending())
      .kv("sonCevap", ageSec(t.lastReplyMs))
      .kv("isRf", cfg.txOn)
      .kv("rfBeaconDk", (int)cfg.rfBeaconMin)
      .kv("sonRfBeacon", ageSec(IGate::lastRfBeaconMs()))
      .endObj();
  j.key("bilgi");
  if (!r.readMs) {
    j.nul();
  } else {
    j.obj()
        .kv("gecerli", r.valid).kv("bayrakGecerli", r.flagsValid)
        .kv("cagri", r.call)
        .key("sembol").str(String(r.symTable) + r.symCode)
        .kv("enlem", r.lat)
        .kv("boylam", r.lon)
        .kv("aralik", (int)r.interval)
        .kv("yorum", r.comment)
        .kv("aprsEkrani", r.aprsScreen)
        .kv("tr", (r.flags & Radio::F_TR) != 0)
        .kv("dg", (r.flags & Radio::F_DG) != 0)
        .kv("ig", (r.flags & Radio::F_IG) != 0)
        .kv("okunma", ageSec(r.readMs))
        .endObj();
  }
  j.endObj();
}

void hStatus() {
  JsonW j;
  j.obj();
  j.kv("surum", IGATE_SURUM);
  j.kv("kart", IGATE_KART);
  j.kv("cip", ESP.getChipModel());
  j.kv("calisma", (unsigned long)(millis() / 1000));
  j.kv("minRam",(unsigned long)ESP.getMinFreeHeap()).kv("uygulama",(unsigned long)ESP.getSketchSize());
  j.kv("bellek", (unsigned long)ESP.getFreeHeap());

  j.key("wifi").obj()
      .kv("bagli", WiFi.status() == WL_CONNECTED)
      .kv("ssid", WiFi.SSID())
      .kv("ip", WiFi.localIP().toString())
      .kv("rssi", (int)WiFi.RSSI())
      .kv("ap", Net::apActive())
      .kv("apSsid", Net::apSsid())
      .kv("apIp", WiFi.softAPIP().toString())
      .kv("host", cfg.hostname)
      .endObj();

  uint32_t since = AprsIs::connectedSinceMs();
  j.key("is").obj()
      .kv("bagli", AprsIs::connected())
      .kv("dogrulandi", AprsIs::verified())
      .kv("sunucu", AprsIs::serverName())
      .kv("sure", ageSec(since))
      .kv("filtre", cfg.isFilter)
      .endObj();

  j.key("igate").obj()
      .kv("cagri", cfg.call)
      .kv("cagriAyarli", callIsSet())
      .kv("konumAyarli", IGate::positionSet())
      .kv("lat", cfg.lat, 6)
      .kv("lon", cfg.lon, 6)
      .key("sembol").str(String(cfg.symTable) + cfg.symCode)
      .kv("yorum", cfg.comment)
      .kv("aktarma", cfg.gateOn)
      .kv("haritaIs", cfg.mapIs).kv("listIs",cfg.listIs).kv("statusText",cfg.statusText).kv("statusMin",(int)cfg.statusMin)
      .kv("beaconDk", (int)cfg.beaconMin)
      .kv("sonBeacon", ageSec(IGate::lastBeaconMs()))
      .endObj();

  const Stats& s = Store::stats;
  j.key("sayac").obj()
      .kv("rf", (unsigned long)s.rfRx)
      .kv("aktarilan", (unsigned long)s.gated)
      .kv("tekrar", (unsigned long)s.dup)
      .kv("filtre", (unsigned long)s.filtered)
      .kv("bozuk", (unsigned long)s.invalid)
      .kv("aktarilmayan", (unsigned long)s.notGated)
      .kv("beacon", (unsigned long)s.beacons)
      .kv("isRx", (unsigned long)s.isRx)
      .kv("isBaglanti", (unsigned long)s.isConnects)
      .kv("isRf", (unsigned long)s.isToRf)
      .kv("rfBeacon", (unsigned long)s.rfBeacons)
      .endObj();

  const Audio::DecStats d = Audio::stats();
  j.key("cozucu").obj()
      .kv("var", Audio::supported())
      .kv("acik", Audio::decoderOn()).kv("hata",Audio::error())
      .kv("cerceve", (unsigned long)d.frames)
      .kv("bayrak", (unsigned long)d.flags)
      .kv("fcsHata", (unsigned long)d.badFcs)
      .kv("duzeltilen", (unsigned long)d.fixed)
      .kv("aprsDegil", (unsigned long)d.notAprs)
      .kv("kayip", (unsigned long)d.dropped)
      .kv("hiz", (unsigned long)d.rate)
      .kv("seviyeMv", (long)(d.level * 3100L / 4095))
      .kv("dcd", d.dcd)
      .kv("son", ageSec(d.lastMs))
      .kv("telsiz", (unsigned long)s.rxRadio)
      .kv("esp", (unsigned long)s.rxEsp)
      .kv("ikisi", (unsigned long)s.rxBoth)
      .kv("digi", (unsigned long)s.espDigi)
      .kv("digiAcik", cfg.digiOn)
      .endObj();

  radioInfoJson(j);
  j.endObj();
  sendJson(j);
}

void hStations() {
  JsonW j;
  j.s.reserve(16384);
  static const unsigned long bootId=esp_random();
  j.obj().kv("boot",bootId).kv("quakeOn",cfg.quakeOn).kv("quakeMin",(int)cfg.quakeMin).key("k").arr();
  const Station* st = Store::stations();
  for (int i = 0; i < Store::stationCount(); i++) {
    const Station& s = st[i];
    if (!s.used) continue;
    j.obj().kv("c", s.call).kv("y", ageSec(s.lastMs)).kv("yr", ageSec(s.lastRfMs))
        .kv("rf", (int)s.rfCount).kv("is", (int)s.isCount);
    if (s.hasPos) {
      j.kv("lat", s.lat, 5).kv("lon", s.lon, 5).key("s").str(String(s.tab) + s.code);
    }
    if(s.udmStamp[0]) j.kv("udm",s.udmStamp).kv("udmRf",s.udmRf);
    if (s.object) j.kv("o", true);
    if (s.own) j.kv("n", true);
    if (s.rfCount) j.kv("d", s.direct).kv("p", s.path);
    if(s.rfRssi>=0)j.kv("rssi",(int)s.rfRssi);
    if (s.comment[0]) j.kv("m", s.comment);
    j.endObj();
  }
  j.endArr().endObj();
  sendJson(j);
}

void hLog() {
  uint32_t since = server.hasArg("since") ? strtoul(server.arg("since").c_str(), nullptr, 10) : 0;
  JsonW j;
  j.s.reserve(8192);
  j.obj().kv("son", (unsigned long)Store::lastLogId()).key("k").arr();
  for (int i = 0; i < Store::logCount(); i++) {
    const LogEntry* e = Store::logAt(i);
    if (!e || e->id <= since) continue;
    j.obj().kv("i", (unsigned long)e->id).kv("y", ageSec(e->ms)).kv("t", (int)e->kind)
        .kv("r", (int)e->res);
    if (e->via) j.kv("c", (int)e->via);
    j.kv("x", e->text).endObj();
  }
  j.endArr().endObj();
  sendJson(j);
}

void hConfigGet() {
  if (!auth()) return;
  JsonW j;
  j.obj()
      .kv("ss2",cfg.ss2).kv("ss3",cfg.ss3).kv("wifiSsid", cfg.wifiSsid)
      .kv("wifiPassVar", cfg.wifiPass.length() > 0)
      .kv("host", cfg.hostname)
      .kv("call", cfg.call)
      .kv("passcode", (int)cfg.passcode)
      .kv("passcodeHesap", aprsPasscode(cfg.call))
      .kv("lat", cfg.lat, 6)
      .kv("lon", cfg.lon, 6)
      .key("symTable").chr(cfg.symTable)
      .key("symCode").chr(cfg.symCode)
      .kv("comment", cfg.comment)
      .kv("beaconMin", (int)cfg.beaconMin)
      .kv("isServer", cfg.isServer)
      .kv("isPort", (int)cfg.isPort)
      .kv("isFilter", cfg.isFilter)
      .kv("gateOn", cfg.gateOn)
      .kv("txOn", cfg.txOn)
      .kv("rfBeaconMin", (int)cfg.rfBeaconMin)
      .kv("rfFwdCalls", cfg.rfFwdCalls)
      .kv("rfFwdMin", (int)cfg.rfFwdMin)
      .kv("txHeardMin", (int)cfg.txHeardMin)
      .kv("txMaxKm", (int)cfg.txMaxKm)
      .kv("txDirectOnly", cfg.txDirectOnly)
      .kv("quakeOn",cfg.quakeOn).kv("quakeMin",(int)cfg.quakeMin).kv("autoAck",cfg.autoAck).kv("listIs",cfg.listIs).kv("mapIs",cfg.mapIs).kv("afskOn", cfg.afskOn)
      .kv("afskFix", cfg.afskFix)
      .kv("afskVar", Audio::supported())
      .kv("digiOn", cfg.digiOn)
      .kv("digiCall", cfg.digiCall)
      .kv("telsizCagri", Radio::info().valid ? Radio::info().call : cfg.radioCall)
      .kv("varsayilanSifre", cfg.adminPass == BRIDGE_DEFAULT_PASS).kv("varsayilanAP",cfg.apKey == BRIDGE_DEFAULT_PASS).kv("statusText",cfg.statusText).kv("statusMin",(int)cfg.statusMin);
  j.kv("kart", IGATE_KART).kv("kartLed", PIN_LED);
  j.kv("radioRx", (int)cfg.radioRx).kv("radioTx", (int)cfg.radioTx)
      .kv("radioRxVars", PIN_RADIO_RX).kv("radioTxVars", PIN_RADIO_TX);
  j.key("ledler").arr();
  for (int i = 0; i < Leds::L_COUNT; i++)
    j.obj().kv("ad", Leds::name((Leds::Id)i)).kv("pin", (int)cfg.ledPin[i]).kv("ters", ((cfg.ledInv >> i) & 1) != 0).endObj();
  j.endArr();
  j.endObj();
  sendJson(j);
}

String argT(const char* n) {
  String v = server.arg(n);
  v.trim();
  return v;
}

void hConfigPost() {
  if (!auth()) return;
  if(Radio::fwActive() || Radio::fwStatus().erased) return sendErr(409,"Telsiz yazılımı yükleniyor");
  Config n = cfg;
  if(server.hasArg("listIs")&&!server.hasArg("restoreCount")) {
    if(server.arg("listIs")!="0" && server.arg("listIs")!="1") return sendErr(400,"Geçersiz seçim");
    if(!saveStationListFilter(server.arg("listIs")=="1")) return sendErr(500,"Cihaz ayarı kaydedilemedi");
    return sendOk("Kaydedildi");
  }
  if(server.hasArg("quakeOn")){
    String v=server.arg("quakeOn");
    if(v!="0"&&v!="1")return sendErr(400,"Deprem seçimi geçersiz");
    n.quakeOn=v=="1";
  }
  if(server.hasArg("quakeMin")){
    String v=argT("quakeMin");
    long q=v.toInt();
    if(String(q)!=v||q<0||q>99)return sendErr(400,"Büyüklük 0–9,9 arasında olmalı");
    n.quakeMin=q;
  }
  if(server.hasArg("statusText")) {
    n.statusText=aprsAscii(argT("statusText"));
    if(n.statusText.length()>62) return sendErr(400,"Status en çok 62 karakter");
  }
  if(server.hasArg("statusMin")) {
    String v=argT("statusMin");
    long m=v.toInt();
    if(String(m)!=v || (m!=0 && (m<1 || m>1440))) return sendErr(400,"Status aralığı 1–1440 dk veya 0 olmalı");
    if(m && !n.statusText.length()) return sendErr(400,"Status metni gerekli");
    n.statusMin=m;
  }
  if(server.arg("apKey").length()){
    n.apKey=server.arg("apKey");
    if(n.apKey.length()<8 || n.apKey.length()>63 || aprsAscii(n.apKey)!=n.apKey)
      return sendErr(400,"Kurulum şifresi 8–63 ASCII karakter olmalı");
  }
  if(server.hasArg("ss2")) n.ss2=argT("ss2");
  if(server.hasArg("ss3")) n.ss3=argT("ss3");
  if(server.arg("pw2").length()||n.ss2!=cfg.ss2)n.pw2=server.arg("pw2");
  if(server.arg("pw3").length()||n.ss3!=cfg.ss3)n.pw3=server.arg("pw3");
  if(server.hasArg("wifiSsid")) n.wifiSsid = argT("wifiSsid");
  if(n.wifiSsid!=cfg.wifiSsid)n.wifiPass="";
  if(!n.wifiSsid.length()&&(n.ss2.length()||n.ss3.length()))return sendErr(400,"Önce birinci ağı doldurun");
  if (server.hasArg("wifiPass") && server.arg("wifiPass").length()) n.wifiPass = server.arg("wifiPass");
  if (server.hasArg("wifiPassSil")) n.wifiPass = "";
  if (server.hasArg("host")) {
    n.hostname = argT("host");
    n.hostname.toLowerCase();
    if (!n.hostname.length()) n.hostname = "igate";
  }
  if (server.hasArg("call")) {
    n.call = argT("call");
    n.call.toUpperCase();
    if (!stationValid(n.call)) return sendErr(400, "Çağrı işareti geçersiz (ör. TA1FM-10)");
  }
  n.passcode = -1;
  if (server.hasArg("lat")) n.lat = argT("lat").toDouble();
  if (server.hasArg("lon")) n.lon = argT("lon").toDouble();
  if (fabs(n.lat) > 90 || fabs(n.lon) > 180) return sendErr(400, "Konum geçersiz");
  if (server.hasArg("symTable") && server.arg("symTable").length() == 1) n.symTable = server.arg("symTable")[0];
  if (server.hasArg("symCode") && server.arg("symCode").length() == 1) n.symCode = server.arg("symCode")[0];
  if (server.hasArg("comment")) {
    n.comment = argT("comment");
    if (n.comment.length() > 60) return sendErr(400, "Yorum en çok 60 karakter");
  }
  if (server.hasArg("beaconMin")) {
    long b = argT("beaconMin").toInt();
    if (b < 0 || b > 1440 || String(b)!=argT("beaconMin")) return sendErr(400,"Beacon aralığı 0–1440 dakika olmalı");
    n.beaconMin = (uint16_t)constrain(b, 0L, 1440L);
  }
  if (server.hasArg("isServer")) n.isServer = argT("isServer");
  if (server.hasArg("isPort")) n.isPort = (uint16_t)argT("isPort").toInt();
  if (server.hasArg("isFilter")) n.isFilter = argT("isFilter");
  if (server.hasArg("gateOn")) n.gateOn = server.arg("gateOn") == "1";
  if (server.hasArg("mapIs")) n.mapIs = server.arg("mapIs") == "1";
  if(server.hasArg("autoAck")) n.autoAck=server.arg("autoAck")=="1";
  if (server.hasArg("afskOn")) n.afskOn = server.arg("afskOn") == "1";
  if (server.hasArg("afskFix")) n.afskFix = server.arg("afskFix") == "1";
  if (server.hasArg("digiOn")) n.digiOn = server.arg("digiOn") == "1";
  if (server.hasArg("digiCall")) {
    String c = argT("digiCall");
    c.toUpperCase();
    uint8_t a[7];
    if (c.length() && !Ax25Digi::encodeCall(c.c_str(), a)) return sendErr(400, "Digi çağrısı geçersiz (ör. TA1FM-10)");
    n.digiCall = c;
  }
  if (server.hasArg("txOn")) n.txOn = server.arg("txOn") == "1";
  if (server.hasArg("txHeardMin")) {
    long v = argT("txHeardMin").toInt();
    if (v < 5 || v > 180) return sendErr(400, "Duyulma süresi 5-180 dakika olmalı");
    n.txHeardMin = (uint16_t)v;
  }
  if (server.hasArg("txMaxKm")) {
    long v = argT("txMaxKm").toInt();
    if (v < 0 || v > 1000) return sendErr(400, "Uzaklık 0-1000 km olmalı (0 = sınır yok)");
    n.txMaxKm = (uint16_t)v;
  }
  if (server.hasArg("txDirectOnly")) n.txDirectOnly = server.arg("txDirectOnly") == "1";
  if (server.hasArg("rfBeaconMin")) {
    long b = argT("rfBeaconMin").toInt();
    if (b < 0 || b > 1440 || String(b)!=argT("rfBeaconMin")) return sendErr(400,"Beacon aralığı 0–1440 dakika olmalı");
    n.rfBeaconMin = (uint16_t)constrain(b, 0L, 1440L);
  }
  if (server.hasArg("rfFwdCalls")) {
    String err;
    if (!IGate::fwdListNormalize(argT("rfFwdCalls"), n.rfFwdCalls, err)) return sendErr(400, err);
  }
  if (server.hasArg("rfFwdMin")) {
    long v = argT("rfFwdMin").toInt();
    if (v < 1 || v > 1440) return sendErr(400, "Tekrar aralığı 1-1440 dakika olmalı");
    n.rfFwdMin = (uint16_t)v;
  }
  if (server.hasArg("adminPass") && server.arg("adminPass").length()) {
    if (server.arg("adminPass").length() < 6) return sendErr(400, "Yönetici şifresi en az 6 karakter");
    n.adminPass = server.arg("adminPass");
  }

  // Telsiz pinleri (LED'lerden önce: LED denetimi yeni telsiz pinlerine göre yapılır)
  if (server.hasArg("radioRx") || server.hasArg("radioTx")) {
    for(const char* pinKey:{"radioRx","radioTx"}) if(server.hasArg(pinKey)){
      String pinText=argT(pinKey);
      long pinNum=pinText.toInt();
      if(pinNum<0||pinNum>39||String(pinNum)!=pinText)return sendErr(400,"Geçersiz GPIO");
    }
    if (server.hasArg("radioRx")) n.radioRx = (int8_t)argT("radioRx").toInt();
    if (server.hasArg("radioTx")) n.radioTx = (int8_t)argT("radioTx").toInt();
    String why;
    if (n.radioRx==PIN_AUDIO || (PIN_SQL>=0 && n.radioRx==PIN_SQL)) return sendErr(400,"Ses girişiyle pin çakışması");
    if (n.radioRx < 0 || !Leds::pinOk(n.radioRx, false, why))
      return sendErr(400, "Telsiz RX: GPIO " + String(n.radioRx) + " kullanılamaz" + (why.length() ? " (" + why + ")" : ""));
    if (n.radioTx < 0 || !Leds::pinOk(n.radioTx, true, why))
      return sendErr(400, "Telsiz TX: GPIO " + String(n.radioTx) + " kullanılamaz" + (why.length() ? " (" + why + ")" : ""));
    if (n.radioRx == n.radioTx) return sendErr(400, "Telsiz RX ve TX aynı pin olamaz");
  }
  if (n.digiOn && !n.afskOn) return sendErr(400,"ESP digi için çözücüyü de açın");
  bool radioChanged = n.radioRx != cfg.radioRx || n.radioTx != cfg.radioTx;

  bool ledChanged = false;
  for (int i = 0; i < Leds::L_COUNT; i++) {
    String k = "led" + String(i);
    if (!server.hasArg(k)) continue;
    ledChanged = true;
    String v = argT(k.c_str());
    if(v.length() && (String(v.toInt())!=v || v.toInt() > 39 || v.toInt() < -1))return sendErr(400,"Geçersiz LED pini");
    int pin = v.length() ? v.toInt() : -1;
    String why;
    if (pin >= 0 && (pin == n.radioRx || pin == n.radioTx)) why = "telsiz hattında";
    if (pin < -1 || why.length() || !Leds::pinOk(pin, true, why))
      return sendErr(400, String(Leds::name((Leds::Id)i)) + " LED'i: GPIO " + String(pin) + " kullanılamaz (" + why + ")");
    for (int k2 = 0; k2 < i; k2++)
      if (pin >= 0 && n.ledPin[k2] == pin)
        return sendErr(400, "GPIO " + String(pin) + " iki LED'e verilmiş");
    n.ledPin[i] = (int8_t)pin;
    if (server.arg("ters" + String(i)) == "1") n.ledInv |= (1 << i);
    else n.ledInv &= ~(1 << i);
  }

  // Yalnız telsiz pinleri değişti, LED'ler gönderilmedi: kayıtlı LED'ler yeni telsiz pinleriyle çakışmasın
  if (radioChanged)
    for (int i = 0; i < Leds::L_COUNT; i++)
      if (n.ledPin[i] >= 0 && (n.ledPin[i] == n.radioRx || n.ledPin[i] == n.radioTx))
        return sendErr(400, "GPIO " + String(n.ledPin[i]) + " " + Leds::name((Leds::Id)i) +
                                " LED'ine verilmiş. Önce LED'ler bölümünden değiştirin.");

  if(server.hasArg("restoreCount")){
    const long num=argT("restoreCount").toInt();
    if(num<0||num>Objects::MAX_OBJ||String(num)!=argT("restoreCount"))return sendErr(400,"Geçersiz nesne sayısı");
    Objects::Obj list[Objects::MAX_OBJ];
    for(int i=0;i<num;i++){
      String k="o"+String(i);
      auto val=[&](const char* field){return server.arg(k+field);};
      String name=val("ad"),sym=val("s"),desc=val("yorum");
      long minutes=val("dk").toInt();
      if(name.length()>Objects::OBJ_NAME_MAX || sym.length()!=2 || desc.length()>Objects::OBJ_COMMENT_MAX ||
          minutes<0 || minutes>1440 || String(minutes)!=val("dk"))return sendErr(400,"Nesne alanı geçersiz");
      auto& o=list[i];
      strlcpy(o.name,name.c_str(),sizeof o.name);
      strlcpy(o.comment,desc.c_str(),sizeof o.comment);
      o.tab=sym[0];o.code=sym[1];o.lat=val("lat").toDouble();o.lon=val("lon").toDouble();
      o.everyMin=minutes;o.toIs=val("is")=="1";o.toRf=val("rf")=="1";o.on=val("acik")=="1";
    }
    if(!Objects::restore(list,num))return sendErr(400,"Nesneler geçersiz veya kaydedilemedi");
    n.listIs=server.arg("listIs")=="1";
  }
  bool wifiChanged = n.apKey!=cfg.apKey || n.ss2!=cfg.ss2||n.ss3!=cfg.ss3||n.pw2!=cfg.pw2||n.pw3!=cfg.pw3|| n.wifiSsid != cfg.wifiSsid || n.wifiPass != cfg.wifiPass || n.hostname != cfg.hostname;
  bool isChanged = n.call != cfg.call || n.passcode != cfg.passcode || n.isServer != cfg.isServer ||
                   n.isPort != cfg.isPort || n.isFilter != cfg.isFilter || n.rfFwdCalls != cfg.rfFwdCalls;
  if(n.statusText!=cfg.statusText || n.statusMin!=cfg.statusMin) IGate::resetStatus();
  cfg = n;
  configSave();
  Audio::setDecoder(cfg.afskOn);
  Audio::setFixBits(cfg.afskFix);
  if (radioChanged) {
    Radio::setPins(cfg.radioRx, cfg.radioTx);
    Store::log(K_SYS, R_INFO, "Telsiz pinleri: RX GPIO " + String(cfg.radioRx) + ", TX GPIO " + String(cfg.radioTx));
  }
  if (ledChanged || radioChanged) Leds::apply();
  Store::log(K_SYS, R_INFO, "Ayarlar kaydedildi");
  if (wifiChanged) {
    restartAt = millis() + 1500;
    sendOk("Kaydedildi. WiFi ayarı değişti, cihaz yeniden başlıyor.");
    return;
  }
  if (isChanged) AprsIs::reconnect();
  sendOk("Kaydedildi.");
}

String eeTicket, flagsTicket, flagsCall;
void hRadioRead() {
  if (!auth()) return;
  flagsTicket="";
  String err;
  if (!Radio::readInfo(err)) return sendErr(502, err);
  if (Radio::info().valid && Radio::info().call != cfg.radioCall) {
    cfg.radioCall = Radio::info().call;   // ESP yeniden başlayınca da digi bu çağrıyı kullansın
    configSave();
  }
  JsonW j;
  j.obj().kv("ok", true);
  flagsCall = Radio::info().call;
  flagsTicket = String(esp_random(),HEX)+String(esp_random(),HEX);
  j.kv("flagsTicket",flagsTicket);
  radioInfoJson(j);
  j.endObj();
  sendJson(j);
}

void hRadioFlags() {
  if (!auth()) return;
  if (restartAt || Radio::fwActive() || Radio::fwStatus().erased || Radio::txPending())
    return sendErr(409,"Telsiz meşgul. Gönderimin bitmesini bekleyin.");
  if(cfg.adminPass==BRIDGE_DEFAULT_PASS)return sendErr(403,"Önce yönetici şifresini değiştirin");
  if (!flagsTicket.length() || server.arg("ticket")!=flagsTicket)
    return sendErr(409,"Önce Telsizden oku düğmesine basın.");
  flagsTicket="";
  for(const char* key : {"tr","dg","ig"}){
    String value=server.arg(key);
    if(value!="0" && value!="1")return sendErr(400,"Eksik veya geçersiz seçim");
  }
  uint8_t f = server.arg("ig")=="1" ? Radio::F_IG : 0;
  if (server.arg("tr") == "1") f |= Radio::F_TR;
  if (server.arg("dg") == "1") f |= Radio::F_DG;
  String err;
  if(!callIsSet())return sendErr(409,"Önce çağrı işaretini kaydedin");
  if(!Radio::readInfo(err))return sendErr(502,err);
  const auto& info=Radio::info();
  if(!info.valid || !info.flagsValid)return sendErr(409,"EEPROM APRS alanı doğrulanamadı. Yazılmadı.");
  if(info.call!=flagsCall || server.arg("before")!=String((int)(info.flags&7)))return sendErr(409,"Telsiz ayarları değişti. Yeniden okuyun.");
  if((info.flags&7)==f)return sendOk("Değişiklik yok. Telsiz yeniden başlatılmadı.");
  eeTicket=""; // önceki tam EEPROM yedeği artık güncel olmayabilir
  if (!Radio::setFlags(f, err)) return sendErr(502, err);
  Store::log(K_SYS, R_INFO, String("Telsiz ayarı yazıldı: TR ") + ((f & Radio::F_TR) ? "açık" : "kapalı") +
                                ", DG " + ((f & Radio::F_DG) ? "açık" : "kapalı") + ", IG " + ((f & Radio::F_IG) ? "açık" : "kapalı") + ", telsiz yeniden başlıyor");
  sendOk("Telsize yazıldı. Telsiz yeniden başlıyor (yaklaşık 10 s).");
}

void hRadioPing() {
  if (!auth()) return;
  String err;
  if (!Radio::ping(err)) return sendErr(502, err);
  sendOk("Telsiz cevap verdi.");
}

void hRadioSend() {
  if (!auth()) return;
  String info = server.arg("bilgi");
  String err;
  if (!IGate::txManual(info, err)) return sendErr(400, err);
  Store::log(K_SYS, R_INFO, "Deneme paketi telsize verildi: " + info);
  sendOk("Telsize verildi. Sonuç birkaç saniye içinde paket günlüğünde görünür.");
}

void hObjects() {
  JsonW j;
  j.obj().kv("zaman", Objects::timeValid()).kv("enCok", Objects::MAX_OBJ).key("k").arr();
  for (int i = 0; i < Objects::count(); i++) {
    const Objects::Obj& o = Objects::at(i);
    j.obj()
        .kv("i", i)
        .kv("ad", o.name)
        .kv("lat", o.lat, 6)
        .kv("lon", o.lon, 6)
        .key("s").str(String(o.tab) + o.code)
        .kv("yorum", o.comment)
        .kv("dk", (int)o.everyMin)
        .kv("is", o.toIs)
        .kv("rf", o.toRf)
        .kv("acik", o.on)
        .kv("sonIs", ageSec(Objects::lastIsMs(i)))
        .kv("sonRf", ageSec(Objects::lastRfMs(i)))
        .kv("paket", Objects::packet(o, false))
        .endObj();
  }
  j.endArr().endObj();
  sendJson(j);
}

int argIndex() { return server.hasArg("i") && server.arg("i").length() ? server.arg("i").toInt() : -1; }

void hObjectPut() {
  if (!auth()) return;
  Objects::Obj o;
  if (argT("ad").length() > Objects::OBJ_NAME_MAX) return sendErr(400, "Ad en çok 9 karakter");
  if (aprsAscii(argT("yorum")).length() > Objects::OBJ_COMMENT_MAX) return sendErr(400, "Yorum en çok 43 karakter");
  strlcpy(o.name, argT("ad").c_str(), sizeof o.name);
  o.lat = argT("lat").toDouble();
  o.lon = argT("lon").toDouble();
  String st = server.arg("symTable"), sc = server.arg("symCode");
  if (st.length() != 1 || sc.length() != 1) return sendErr(400, "Sembol geçersiz");
  o.tab = st[0];
  o.code = sc[0];
  strlcpy(o.comment, aprsAscii(argT("yorum")).c_str(), sizeof o.comment);
  o.everyMin = (uint16_t)constrain(argT("dk").toInt(), 0L, 65535L);
  o.toIs = server.arg("is") == "1";
  o.toRf = server.arg("rf") == "1";
  o.on = server.arg("acik") == "1";
  String err;
  if (!Objects::put(argIndex(), o, err)) return sendErr(400, err);
  sendOk(o.on && (o.toIs || o.toRf) ? "Kaydedildi, gönderiliyor." : "Kaydedildi.");
}

void hObjectDel() {
  if (!auth()) return;
  String err;
  if (!Objects::remove(argIndex(), err)) return sendErr(400, err);
  sendOk("Silindi. Haritalardan kalkması için silme paketi gönderildi.");
}

void hObjectSend() {
  if (!auth()) return;
  String err;
  if (!Objects::sendNow(argIndex(), err)) return sendErr(400, err);
  sendOk("Gönderiliyor. Sonuç paket günlüğünde.");
}

void hLedTest() {
  if (!auth()) return;
  Leds::test();
  sendOk("LED'ler sırayla yanıyor: güç, internet, iGate, RX, TX, sonra hepsi.");
}

void hRestart() {
  if (!auth()) return;
  if (Radio::fwActive() || Radio::fwStatus().erased) return sendErr(409, "Telsiz yazılımı yükleniyor: bitmesini bekleyin");
  restartAt = millis() + 1000;
  sendOk("Yeniden başlıyor.");
}

void hFactory() {
  if (!auth()) return;
  if (Radio::fwActive() || Radio::fwStatus().erased) return sendErr(409, "Telsiz yazılımı yükleniyor: bitmesini bekleyin");
  configFactoryReset();
  restartAt = millis() + 1000;
  sendOk("Fabrika ayarlarına dönüldü, yeniden başlıyor.");
}

// ---------------------------------------------------------------------------------------------
// Telsiz yazılımı (RadioFw): dosya yükle, denetle, telsize yaz
const char* fwPhaseName(uint8_t p) {
  switch (p) {
    case Radio::FW_CONNECT: return "bağlanıyor";
    case Radio::FW_ERASE: return "siliniyor";
    case Radio::FW_WRITE: return "yazılıyor";
    case Radio::FW_VERIFY: return "doğrulanıyor";
    case Radio::FW_RESET: return "yeniden başlatılıyor";
    case Radio::FW_CHECK: return "açılış bekleniyor";
    case Radio::FW_DONE: return "tamam";
    case Radio::FW_FAIL: return "hata";
    default: return "boşta";
  }
}

String fwTicket;
void fwJson(JsonW& j) {
  const RadioFw::Check& c = RadioFw::check();
  const Radio::FwStatus& s = Radio::fwStatus();
  j.key("dosya").obj()
      .kv("var", c.present).kv("yaz", RadioFw::canWrite()).kv("ticket",fwTicket)
      .kv("ok", c.ok)
      .kv("hata", c.error)
      .kv("ad", c.name)
      .kv("surum", c.version)
      .kv("tarih", c.date)
      .kv("metin", c.text)
      .kv("blok", (unsigned long)c.blocks)
      .kv("toplamDuzelt", c.sumFixed)
      .endObj();
  uint32_t end = s.endMs ? s.endMs : millis();
  j.key("yukleme").obj()
      .kv("etkin", Radio::fwActive())
      .kv("asama", (int)s.phase)
      .kv("asamaAd", fwPhaseName(s.phase))
      .kv("deneme", (int)s.attempt)
      .kv("tamam", (unsigned long)s.done)
      .kv("toplam", (unsigned long)s.total)
      .kv("silindi", (bool)s.erased)
      .kv("mesaj", s.msg)
      .kv("sure", s.startMs ? (long)((end - s.startMs) / 1000) : -1L)
      .endObj();
}

void hFwGet() {
  if (!auth()) return;
  JsonW j;
  j.obj();
  fwJson(j);
  j.endObj();
  sendJson(j);
}

String fwErr;
bool fwUpOk = false;

void hFwUpload() {
  HTTPUpload& u = server.upload();
  if (u.status == UPLOAD_FILE_START) {
    fwUpOk = false;
    fwErr = "";
    if (!authOk()) {
      fwErr = "Yetki yok";
      return;
    }
    if(Radio::fwActive()||Radio::fwStatus().erased){fwErr="Yazma sürüyor";return;}
    fwTicket="";
    RadioFw::uploadStart(u.filename, fwErr);
  } else if (u.status == UPLOAD_FILE_WRITE) {
    if (fwErr.length()) return;
    RadioFw::uploadChunk(u.buf, u.currentSize, fwErr);
  } else if (u.status == UPLOAD_FILE_END) {
    if (fwErr.length()) {
      RadioFw::uploadAbort();
      return;
    }
    fwUpOk = RadioFw::uploadFinish(fwErr);
    if (fwUpOk) {
      fwTicket=String(esp_random(),HEX)+String(esp_random(),HEX);
      const RadioFw::Check& c = RadioFw::check();
      Store::log(K_SYS, R_INFO, "Telsiz yazılım dosyası alındı: " + c.name + " · " + c.version + " " + c.date + " · " +
                                    String(c.blocks) + " blok" + (c.sumFixed ? " · ROM toplamı düzeltilecek" : ""));
    }
  } else if (u.status == UPLOAD_FILE_ABORTED) {
    RadioFw::uploadAbort();
    fwErr = "Yükleme yarıda kaldı";
  }
}

void hFwUploadDone() {
  if (!auth()) return;
  if (!fwUpOk) return sendErr(400, fwErr.length() ? fwErr : String("Dosya alınamadı"));
  JsonW j;
  j.obj().kv("ok", true);
  fwJson(j);
  j.endObj();
  sendJson(j);
}

std::unique_ptr<uint8_t[]> ee;

void hEeprom(){
  if(!auth())return;
  if(restartAt || Radio::fwActive() || Radio::fwStatus().erased)return sendErr(409,"Cihaz meşgul");
  eeTicket="";
  if(!ee)ee.reset(new(std::nothrow) uint8_t[Channels::Size]);
  if(!ee || !Radio::snapshot(ee.get()))return sendErr(409,"EEPROM okunamadı. TX kuyruğunu ve seri bağlantıyı kontrol edin");
  eeTicket=String(esp_random(),HEX)+String(esp_random(),HEX);
  server.sendHeader("Cache-Control","no-store");
  server.sendHeader("X-Backup",eeTicket);
  server.sendHeader("X-Valid",Channels::valid(ee.get())?"1":"0");
  server.setContentLength(Channels::Size);
  server.send(200,"application/octet-stream","");
  server.client().write(ee.get(),Channels::Size);
}
void hChannel(){
  if(!auth())return;
  if(restartAt || Radio::fwActive() || Radio::fwStatus().erased)return sendErr(409,"Cihaz meşgul");
  if(cfg.adminPass==BRIDGE_DEFAULT_PASS)return sendErr(403,"Önce yönetici şifresini değiştirin");
  if(!ee||!eeTicket.length()||server.arg("ticket")!=eeTicket||server.arg("onay")!="KANAL YAZ")
    return sendErr(400,"Önce yeniden yedek alın ve işlemi onaylayın");
  String raw=server.arg("data"),err;
  std::unique_ptr<uint8_t[]> data(new(std::nothrow) uint8_t[2048]);
  if(!data||raw.length()!=4096)return sendErr(400,"Eksik veri");
  for(int i=0;i<2048;i++){
    char pair[]={raw.c_str()[2*i],raw.c_str()[2*i+1],0};
    if(!isxdigit(pair[0])||!isxdigit(pair[1]))return sendErr(400,"Kodlama hatası");
    data[i]=strtoul(pair,nullptr,16);
  }
  eeTicket="";
  if(!Radio::applySettings(ee.get(),data.get(),err))return sendErr(409,err);
  sendOk("2048 bayt doğrulandı. Telsizi yeniden başlatıp tekrar okuyun.");
}
void hExport(){
  if(!auth())return;
  std::unique_ptr<uint8_t[]> data(new(std::nothrow) uint8_t[2048]);
  if(restartAt||!data||!Radio::exportBlock(server.arg("a").toInt(),data.get()))return sendErr(409,"Flash okunamadı");
  server.sendHeader("Cache-Control","no-store");
  server.setContentLength(2048);
  server.send(200,"application/octet-stream","");
  server.client().write(data.get(),2048);
}

void hFwWrite() {
  if (!auth()) return;
  if (restartAt || Radio::fwActive()) return sendErr(409,"Cihaz meşgul");
  if (cfg.adminPass==BRIDGE_DEFAULT_PASS) return sendErr(403,"Önce yönetici şifresini değiştirin");
  if (server.arg("onay")!="4021 YAZ" || !fwTicket.length() || server.arg("ticket")!=fwTicket)
    return sendErr(400,"Dosya değişti veya onay geçersiz");
  if(!Radio::fwStatus().erased && (!eeTicket.length() || !ee || !Channels::valid(ee.get()) || server.arg("yedek")!=eeTicket))return sendErr(409,"Önce EEPROM yedeğini indirin");
  String err;
  if(!Radio::fwStatus().erased){
    std::unique_ptr<uint8_t[]> now(new(std::nothrow) uint8_t[2048]);
    if(!now||!Radio::snapshot(now.get())||memcmp(now.get(),ee.get(),2048))
      return sendErr(409,"EEPROM değişti veya doğrulanamadı. Yeni yedek alın");
    if(!Radio::readInfo(err)||!Radio::info().valid)
      return sendErr(409,"4021 APRS kaydı doğrulanamadı. Flash silinmedi");
  }
  if (!RadioFw::startWrite(err)) return sendErr(409, err);
  eeTicket="";
  sendOk("Telsize yazılıyor. Bitene kadar telsizi ve ESP'yi KAPATMAYIN.");
}

// ---------------------------------------------------------------------------------------------
// Telsiz ses girişi (opsiyon bacak 4 -> GPIO PIN_AUDIO, bacak 10 -> PIN_SQL): seviye ve WAV kaydı
void hAudioLevel() {
  if (!auth()) return;
  if (Radio::fwActive()) return sendErr(409, "Telsiz yazılımı yükleniyor");
  String err;
  if (!Audio::start(err)) return sendErr(503, err);
  static uint16_t b[512];
  uint32_t n = 0, mn = 4095, mx = 0, sqlOpenN = 0, chunks = 0;
  double sum = 0, sum2 = 0;
  Audio::read(b, 512, 200);
  uint32_t t0 = millis();                        // ilk tampon (oturma)
  while (millis() - t0 < 700) {
    size_t k = Audio::read(b, 512, 100);
    for (size_t i = 0; i < k; i++) {
      uint32_t v = b[i];
      mn = min(mn, v);
      mx = max(mx, v);
      sum += v;
      sum2 += (double)v * v;
    }
    n += k;
    chunks++;
    sqlOpenN += Audio::sqlOpen();
  }
  Audio::stop();
  if(!n)return sendErr(503,"ADC örneği alınamadı");
  double mean = n ? sum / n : 0, rms = n ? sqrt(max(0.0, sum2 / n - mean * mean)) : 0;
  const double mv = (Audio::millivolts(3000)-Audio::millivolts(1000))/2000.0;
  JsonW j;
  j.obj()
      .kv("ok", true)
      .kv("pin", (int)PIN_AUDIO)
      .kv("sqlPin", (int)PIN_SQL)
      .kv("ornek", (unsigned long)n)
      .kv("hiz", (unsigned long)(n * 1000UL / (millis()-t0)))
      .kv("ortalamaMv", Audio::millivolts((int)mean))
      .kv("minMv", Audio::millivolts((int)mn))
      .kv("maxMv", Audio::millivolts((int)mx))
      .kv("rmsMv", rms * mv, 1)
      .kv("kirpma", mn < 40 || mx > 4055)
      .kv("susturmaPin", Audio::sqlRaw())
      .kv("susturmaAcik", chunks ? (int)(100 * sqlOpenN / chunks) : 0)
      .endObj();
  sendJson(j);
}

// WAV (stereo, 16 bit, Audio::RATE): sol = ses (ham - ortalama) x 16, sağ = susturma (açık +12000 / kapalı -12000)
void hAudioWav() {
  if (!auth()) return;
  if (Radio::fwActive()) return sendErr(409, "Telsiz yazılımı yükleniyor");
  int sn = server.hasArg("sn") ? server.arg("sn").toInt() : 10;
  sn = constrain(sn, 1, 60);
  String err;
  if (!Audio::start(err)) return sendErr(503, err);
  const uint32_t frames = Audio::RATE * sn, dataLen = frames * 4;
  uint8_t h[44];
  auto u32 = [&](int o, uint32_t v) { h[o] = v; h[o + 1] = v >> 8; h[o + 2] = v >> 16; h[o + 3] = v >> 24; };
  auto u16 = [&](int o, uint16_t v) { h[o] = v; h[o + 1] = v >> 8; };
  memcpy(h, "RIFF", 4); u32(4, 36 + dataLen); memcpy(h + 8, "WAVEfmt ", 8); u32(16, 16); u16(20, 1); u16(22, 2);
  u32(24, Audio::RATE); u32(28, Audio::RATE * 4); u16(32, 4); u16(34, 16); memcpy(h + 36, "data", 4); u32(40, dataLen);
  static uint16_t b[256];
  static int16_t o[512];
  // ortalamayı (1,65 V civarı) önce ölç
  Audio::read(b, 256, 200);
  uint32_t s0 = 0;
  size_t k0 = Audio::read(b, 256, 200);
  for (size_t i = 0; i < k0; i++) s0 += b[i];
  int32_t mid = k0 ? s0 / k0 : 2048;
  server.sendHeader("Content-Disposition", "attachment; filename=\"telsiz_ses_" + String(millis() / 1000) + ".wav\"");
  server.sendHeader("Cache-Control","no-store");
  server.setContentLength(44 + dataLen);
  server.send(200, "audio/wav", "");
  server.sendContent((const char*)h, 44);
  uint32_t sent = 0;
  while (sent < frames) {
    size_t k = Audio::read(b, min((uint32_t)256, frames - sent), 500);
    if (!k) break;
    int16_t q = Audio::sqlOpen() ? 12000 : (Audio::sqlRaw() < 0 ? 0 : -12000);
    for (size_t i = 0; i < k; i++) {
      int32_t v = ((int32_t)b[i] - mid) * 16;
      o[2 * i] = (int16_t)constrain(v, -32768, 32767);
      o[2 * i + 1] = q;
    }
    server.sendContent((const char*)o, k * 4);
    sent += k;
    if (!server.client().connected()) break;
  }
  Audio::stop();
}

void hOtaDone() {
  if (!auth()) return;
  if (otaOk) {
    restartAt = millis() + 1500;
    sendOk("Yazılım yüklendi, yeniden başlıyor.");
  } else {
    sendErr(400, otaErr.length() ? otaErr : String("Yükleme başarısız"));
  }
}

void hOtaUpload() {
  HTTPUpload& u = server.upload();
  if (u.status == UPLOAD_FILE_START) {
    otaOk = false;
    otaErr = "";
    if (!authOk()) {
      otaErr = "Yetki yok";
      return;
    }
    if (Radio::fwActive() || Radio::fwStatus().erased) {
      otaErr = "Telsiz yazılımı yükleniyor: bitmesini bekleyin";
      return;
    }
    if (!Update.begin(UPDATE_SIZE_UNKNOWN)) otaErr = Update.errorString();
  } else if (u.status == UPLOAD_FILE_WRITE) {
    if (otaErr.length()) return;
    if (Update.write(u.buf, u.currentSize) != u.currentSize) otaErr = Update.errorString();
  } else if (u.status == UPLOAD_FILE_END) {
    if (otaErr.length()) { Update.abort(); return; }
    if (Update.end(true)) {
      otaOk = true;
      Store::log(K_SYS, R_INFO, "Yeni yazılım yüklendi (" + String(u.totalSize) + " bayt)");
    } else {
      otaErr = Update.errorString();
    }
  } else if (u.status == UPLOAD_FILE_ABORTED) {
    Update.abort();
    otaErr = "Yükleme yarıda kaldı";
  }
}

// Çevredeki WiFi ağları. ?yeni=1 ya da sonuç yoksa arka planda tarama başlatır;
// tarama sürerken {"tarama":true} döner, sayfa birkaç saniye sonra yeniden sorar.
void hWifiScan() {
  if (!auth()) return;
  int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_RUNNING) {
    server.send(200, "application/json", "{\"tarama\":true}");
    return;
  }
  if (server.hasArg("yeni") || n < 0) {
    WiFi.scanDelete();
    WiFi.scanNetworks(true);
    server.send(200, "application/json", "{\"tarama\":true}");
    return;
  }
  // Aynı adlı ağlardan en güçlüsü, güçten zayıfa sıralı; gizli ağlar atlanır
  int idx[40], m = 0;
  for (int i = 0; i < n && m < 40; i++) {
    String ss = WiFi.SSID(i);
    if (!ss.length()) continue;
    int k = 0;
    while (k < m && WiFi.SSID(idx[k]) != ss) k++;
    if (k < m) {
      if (WiFi.RSSI(i) > WiFi.RSSI(idx[k])) idx[k] = i;
    } else idx[m++] = i;
  }
  for (int a = 1; a < m; a++)
    for (int b = a; b > 0 && WiFi.RSSI(idx[b]) > WiFi.RSSI(idx[b - 1]); b--) std::swap(idx[b], idx[b - 1]);
  JsonW j;
  j.obj().key("aglar").arr();
  for (int k = 0; k < m; k++) {
    int i = idx[k];
    j.obj().kv("ad", WiFi.SSID(i)).kv("rssi", (int)WiFi.RSSI(i)).kv("kanal", (int)WiFi.channel(i))
        .kv("acik", WiFi.encryptionType(i) == WIFI_AUTH_OPEN).endObj();
  }
  j.endArr().endObj();
  sendJson(j);
}

void hNotFound() {
  String uri = server.uri();
  if((uri=="/ayar.html"||uri=="/mesaj.html")&&!auth())return;
  if (serveFile(uri)) return;
  // Kurulum ağında captive portal: başka adres soran telefonu ayar sayfasına yönlendir
  if (Net::apActive()) {
    String host = server.hostHeader();
    if (host != WiFi.softAPIP().toString() && host != WiFi.localIP().toString() &&
        !host.equalsIgnoreCase(cfg.hostname + ".local")) {
      server.sendHeader("Location", "http://" + WiFi.softAPIP().toString() + "/ayar", true);
      server.send(302, "text/plain", "");
      return;
    }
  }
  server.send(404, "text/plain; charset=utf-8", "Bulunamadı");
}

}  // namespace

void begin() {
  // Test uses the actual decoder without touching either TX queue or station history.
  server.on("/api/tnc2-test",HTTP_POST,[]{
    if(!auth())return;
    String line=server.arg("line");
    Tnc2 pkt;
    if(line.length()>510||line.indexOf('\r')>=0||line.indexOf('\n')>=0||!tnc2Parse(line,pkt))
      return sendErr(400,"TNC2 satırı geçersiz");
    AprsPos pos;
    bool located=aprsDecodePos(pkt,pos);
    JsonW j;
    j.obj().kv("ok",true).kv("src",pkt.src).kv("dst",pkt.dst).kv("info",pkt.info).kv("located",located);
    if(located)j.kv("lat",pos.lat,5).kv("lon",pos.lon,5);
    j.endObj();
    sendJson(j);
  });
  server.on("/mesaj",HTTP_GET,[]{ if(auth()) serveFile("/mesaj.html"); });
  server.on("/api/mesaj",HTTP_GET,[]{
    if(!auth()) return;
    JsonW j;
    IGate::messages(j);
    sendJson(j);
  });
  server.on("/api/yayin",HTTP_POST,[]{
    if(!auth()) return;
    String route=argT("route"),err;
    if(route!="is" && route!="rf") return sendErr(400,"Kanal seçin");
    if(!IGate::publish(argT("kind"),route=="rf",argT("to"),argT("body"),err,server.arg("ack")=="1")) return sendErr(409,err);
    sendOk(route=="rf"?"RF kuyruğuna alındı. Sonuç paket günlüğünde.":"APRS-IS bağlantısına yazıldı.");
  });
  server.on("/", HTTP_GET, [] { serveFile("/index.html"); });
  server.on("/ekran", HTTP_GET, [] { serveFile("/ekran.html"); });
  server.on("/ayar", HTTP_GET, [] { if (auth()) serveFile("/ayar.html"); });
  server.on("/api/durum", HTTP_GET, hStatus);
  server.on("/api/istasyonlar", HTTP_GET, hStations);
  server.on("/api/log", HTTP_GET, hLog);
  server.on("/api/ayar", HTTP_GET, hConfigGet);
  server.on("/api/ayar", HTTP_POST, hConfigPost);
  server.on("/api/telsiz/ip", HTTP_POST, [](){
    if (!auth()) return;
    if (!Radio::showIP()) return sendErr(409,"Telsiz meşgul");
    sendOk("IP gösterimi sıraya alındı. DEV2 telsizde APRS ekranı açık olmalı.");
  });
  server.on("/api/telsiz/oku", HTTP_POST, hRadioRead);

  server.on("/api/telsiz/bayrak", HTTP_POST, hRadioFlags);
  server.on("/api/telsiz/ping", HTTP_POST, hRadioPing);
  server.on("/api/telsiz/gonder", HTTP_POST, hRadioSend);
  server.on("/api/eeprom", HTTP_GET,hEeprom);
  server.on("/api/flashoku",HTTP_GET,hExport);
  server.on("/api/kanal", HTTP_POST,hChannel);
  server.on("/api/nesneler", HTTP_GET, hObjects);
  server.on("/api/nesne", HTTP_POST, hObjectPut);
  server.on("/api/nesne/sil", HTTP_POST, hObjectDel);
  server.on("/api/nesne/gonder", HTTP_POST, hObjectSend);
  server.on("/api/led/test", HTTP_POST, hLedTest);
  server.on("/api/wifi/tara", HTTP_GET, hWifiScan);
  server.on("/api/yeniden", HTTP_POST, hRestart);
  server.on("/api/fabrika", HTTP_POST, hFactory);
  server.on("/api/guncelle", HTTP_POST, hOtaDone, hOtaUpload);
  server.on("/api/telsiz/yazilim", HTTP_GET, hFwGet);
  server.on("/api/ses", HTTP_GET, hAudioLevel);
  server.on("/api/ses/kayit", HTTP_POST, hAudioWav);
  server.on("/api/ses/kayit.wav", HTTP_GET, hAudioWav);
  server.on("/api/telsiz/yazilim", HTTP_POST, hFwUploadDone, hFwUpload);
  server.on("/api/telsiz/yazilim/yaz",HTTP_POST,hFwWrite);
  server.onNotFound(hNotFound);
  server.begin();
}

void loop() {
  server.handleClient();
  if (restartAt && (int32_t)(millis() - restartAt) > 0) ESP.restart();
}

}  // namespace Web

