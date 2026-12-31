#include "bridge_version.h"
#include "config.h"
#include "aprs.h"
#include <Preferences.h>
#include "pins.h"

Config cfg;
static Preferences prefs;

void configLoad() {
  prefs.begin("ta1bridge", false);
  Config d;
  cfg.ss2=prefs.getString("ss2",""); cfg.ss3=prefs.getString("ss3","");
  cfg.pw2=prefs.getString("pw2",""); cfg.pw3=prefs.getString("pw3","");
  cfg.apKey = prefs.getString("apkey", BRIDGE_DEFAULT_PASS);
  if (!cfg.apKey.length()) cfg.apKey = BRIDGE_DEFAULT_PASS;
  cfg.quakeOn=prefs.getBool("quakeOn",true);
  cfg.quakeMin=prefs.getUShort("quakeMin",30);
  cfg.listIs = prefs.getBool("listIs", false);
  cfg.statusText = prefs.getString("statusText", "");
  cfg.statusMin = prefs.getUShort("statusMin", 0);
  cfg.wifiSsid = prefs.getString("wSsid", d.wifiSsid);
  cfg.wifiPass = prefs.getString("wPass", d.wifiPass);
  cfg.hostname = prefs.getString("host", d.hostname);
  cfg.call = prefs.getString("call", d.call);
  cfg.passcode = prefs.getInt("pass", d.passcode);
  cfg.lat = prefs.getDouble("lat", d.lat);
  cfg.lon = prefs.getDouble("lon", d.lon);
  cfg.symTable = (char)prefs.getUChar("symT", d.symTable);
  cfg.symCode = (char)prefs.getUChar("symC", d.symCode);
  cfg.comment = prefs.getString("cmt", d.comment);
  cfg.beaconMin = prefs.getUShort("bcn", d.beaconMin);
  cfg.isServer = prefs.getString("isSrv", d.isServer);
  cfg.isPort = prefs.getUShort("isPort", d.isPort);
  cfg.isFilter = prefs.getString("isFlt", d.isFilter);
  cfg.gateOn = prefs.getBool("gate", d.gateOn);
  cfg.txOn = prefs.getBool("txOn", d.txOn);
  cfg.rfBeaconMin = prefs.getUShort("rfBcn", d.rfBeaconMin);
  cfg.rfFwdCalls = prefs.getString("fwdC", d.rfFwdCalls);
  cfg.rfFwdMin = prefs.getUShort("fwdM", d.rfFwdMin);
  cfg.txHeardMin = prefs.getUShort("txMin", d.txHeardMin);
  cfg.txMaxKm = prefs.getUShort("txKm", d.txMaxKm);
  cfg.txDirectOnly = prefs.getBool("txDir", d.txDirectOnly);
  cfg.adminPass = prefs.getString("admin", BRIDGE_DEFAULT_PASS);
  if (!cfg.adminPass.length()) cfg.adminPass = BRIDGE_DEFAULT_PASS;
  cfg.mapIs = prefs.getBool("mapIs", d.mapIs);
  cfg.autoAck = prefs.getBool("autoAck",false);
  cfg.afskOn = prefs.getBool("afsk32", d.afskOn);
  cfg.afskFix = prefs.getBool("afskF32", d.afskFix);
  cfg.digiOn = prefs.getBool("digi32", d.digiOn);
  cfg.digiCall = prefs.getString("digiC", d.digiCall);
  cfg.radioCall = prefs.getString("rCall", d.radioCall);
  cfg.radioRx = prefs.getChar("rRx", d.radioRx);
  cfg.radioTx = prefs.getChar("rTx", d.radioTx);
  if (prefs.getBytesLength("ledP") == sizeof cfg.ledPin) {
    prefs.getBytes("ledP", cfg.ledPin, sizeof cfg.ledPin);
    cfg.ledInv = prefs.getUChar("ledI", 0);
  } else {                            // hiç ayarlanmadı: kart LED'i = RX
    ledDefaults(cfg);
  }
  prefs.end();
}

void configSave() {
  prefs.begin("ta1bridge", false);
  prefs.putString("ss2",cfg.ss2); prefs.putString("ss3",cfg.ss3);
  prefs.putString("pw2",cfg.pw2); prefs.putString("pw3",cfg.pw3);
  prefs.putString("wSsid", cfg.wifiSsid);
  prefs.putString("wPass", cfg.wifiPass);
  prefs.putString("host", cfg.hostname);
  prefs.putString("call", cfg.call);
  prefs.putInt("pass", cfg.passcode);
  prefs.putDouble("lat", cfg.lat);
  prefs.putDouble("lon", cfg.lon);
  prefs.putUChar("symT", (uint8_t)cfg.symTable);
  prefs.putUChar("symC", (uint8_t)cfg.symCode);
  prefs.putString("cmt", cfg.comment);
  prefs.putUShort("bcn", cfg.beaconMin);
  prefs.putString("isSrv", cfg.isServer);
  prefs.putUShort("isPort", cfg.isPort);
  prefs.putString("isFlt", cfg.isFilter);
  prefs.putBool("gate", cfg.gateOn);
  prefs.putBool("txOn", cfg.txOn);
  prefs.putUShort("rfBcn", cfg.rfBeaconMin);
  prefs.putString("fwdC", cfg.rfFwdCalls);
  prefs.putUShort("fwdM", cfg.rfFwdMin);
  prefs.putUShort("txMin", cfg.txHeardMin);
  prefs.putUShort("txKm", cfg.txMaxKm);
  prefs.putBool("txDir", cfg.txDirectOnly);
  prefs.putString("apkey",cfg.apKey);
  prefs.putBool("quakeOn",cfg.quakeOn);
  prefs.putUShort("quakeMin",cfg.quakeMin);
  prefs.putBool("listIs",cfg.listIs);
  prefs.putString("statusText",cfg.statusText);
  prefs.putUShort("statusMin",cfg.statusMin);
  prefs.putString("admin", cfg.adminPass);
  prefs.putBool("mapIs", cfg.mapIs);
  prefs.putBool("autoAck",cfg.autoAck);
  prefs.putBool("afsk32", cfg.afskOn);
  prefs.putBool("afskF32", cfg.afskFix);
  prefs.putBool("digi32", cfg.digiOn);
  prefs.putString("digiC", cfg.digiCall);
  prefs.putString("rCall", cfg.radioCall);
  prefs.putChar("rRx", cfg.radioRx);
  prefs.putChar("rTx", cfg.radioTx);
  prefs.putBytes("ledP", cfg.ledPin, sizeof cfg.ledPin);
  prefs.putUChar("ledI", cfg.ledInv);
  prefs.end();
}

void configFactoryReset() {
  prefs.begin("ta1bridge", false);
  prefs.clear();
  prefs.end();
  prefs.begin("abobj32", false);
  prefs.clear();
  prefs.end();
  prefs.begin("abobj", false);      // objects.cpp: nesne listesi
  prefs.clear();
  prefs.end();
  cfg = Config();
  ledDefaults(cfg);
}

void ledDefaults(Config& c) {
  for (auto& p : c.ledPin) p = -1;
  c.ledPin[3] = PIN_LED;              // RX
  c.ledInv = (PIN_LED >= 0 && LED_ON == LOW) ? (1 << 3) : 0;
}

// APRS-IS passcode: çağrı işaretinin (SSID'siz, büyük harf) 15 bit özeti
int aprsPasscode(const String& callIn) {
  String c = callIn;
  c.toUpperCase();
  int dash = c.indexOf('-');
  if (dash >= 0) c = c.substring(0, dash);
  uint16_t h = 0x73e2;
  for (size_t i = 0; i < c.length(); i += 2) {
    h ^= (uint16_t)((uint8_t)c[i]) << 8;
    if (i + 1 < c.length()) h ^= (uint8_t)c[i + 1];
  }
  return h & 0x7fff;
}

int32_t effectivePasscode() {
  return aprsPasscode(cfg.call);
}

bool callIsSet(){return stationValid(cfg.call);}
bool stationValid(String c) {
  int pos=c.indexOf('-'), n=pos<0?c.length():pos;
  if(n<3||n>6) return false;
  bool digit=false,letter=false;
  for(int i=0;i<n;i++){digit|=isDigit(c[i]);letter|=isAlpha(c[i]);}
  if(!digit||!letter)return false;
  if(pos>=0){String suffix=c.substring(pos+1);if(suffix.length()>2||String(suffix.toInt())!=suffix||suffix.toInt()>15)return false;}
  c.toUpperCase();
  if (c.startsWith("N0CALL") || c.startsWith("NOCALL")) return false;
  return aprsCallValid(c);
}


bool saveStationListFilter(bool enabled) {
  if (!prefs.begin("ta1bridge", false)) return false;
  bool ok = prefs.putBool("listIs", enabled) != 0;
  prefs.end();
  if (ok) cfg.listIs = enabled;
  return ok;
}
