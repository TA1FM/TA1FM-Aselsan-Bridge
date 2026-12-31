#include "bridge_main.h"
#include "bridge_version.h"
// ASELSAN 4021 / 4025 (yATOLYE AT V0-35+) için ESP32 APRS iGate
//
// Telsiz APRS ekranında ve "APRS IG*" açıkken çözdüğü her paketi seri porttan (RS232,
// 9600 8N1) TNC2 metni olarak verir. ESP32 bu satırları MAX3232 üzerinden okur, süzer ve
// WiFi ile APRS-IS'e aktarır. İsteğe bağlı AFSK çözücü ve TXR destekli digi.

#include <Arduino.h>
#include "afsk.h"
#include "aprsis.h"
#include "digi.h"
#include "audio.h"
#include "config.h"
#include "igate.h"
#include "leds.h"
#include "net.h"
#include "objects.h"
#include "radio.h"
#include "radiofw.h"
#include "store.h"
#include "web.h"

#include "pins.h"

static uint32_t lastBoots = 0;
static uint32_t bootDownSince = 0;

// via: 1 telsiz, 2 ESP; fixed: ESP bit düzeltmesiyle kurtardı (kayıtta 4 olarak işaretlenir)
static bool rfLine(const String& line, uint8_t via, bool fixed = false) {
  if (via == 1) Store::stats.rxRadio++;
  else Store::stats.rxEsp++;
  int16_t rssi=via==1?Radio::rfRssi():-1;
  Leds::pulse(Leds::L_RX, 500);
  if (!Digi::firstCopy(line, via)) {if(via==1)IGate::duplicateRssi(line,rssi);return false;}
  IGate::handleRfLine(line, fixed ? 4 : via,rssi);
  return true;
}

static void onRfLine(const String& line) { rfLine(line, 1); }

void bridgeSetup() {
  Serial.begin(115200);
  delay(450);
  Serial.println("TA1FM Aselsan Bridge " IGATE_SURUM);
  pinMode(PIN_BOOT, INPUT_PULLUP);
  configLoad();
  Leds::begin();
  Store::log(K_SYS, R_INFO, String("TA1FM Bridge ") + IGATE_SURUM + " açıldı");
  #define BOOT_STEP(label, action) do { Serial.println("[BOOT] " label " ..."); Serial.flush(); action; Serial.println("[BOOT] " label " OK"); delay(10); } while (0)
  BOOT_STEP("UART2", Radio::begin(cfg.radioRx, cfg.radioTx));
  Radio::onLine(onRfLine);
  BOOT_STEP("RadioFw", RadioFw::begin());
  BOOT_STEP("Audio", Audio::begin());
  Audio::setDecoder(cfg.afskOn);
  Audio::setFixBits(cfg.afskFix);
  AprsIs::onLine(IGate::handleIsLine);
  BOOT_STEP("WiFi", Net::begin());
  BOOT_STEP("Web", Web::begin());
  BOOT_STEP("IGate", IGate::begin());
  BOOT_STEP("Objects", Objects::begin());
  #undef BOOT_STEP
  Serial.printf("[BOOT] READY heap=%u\n", (unsigned)ESP.getFreeHeap());
  Serial.flush();
}

void bridgeLoop() {
  Audio::sampleSql();
  Radio::loop();
  Net::loop();
  AprsIs::loop();
  Radio::loop();
  IGate::loop();
  Objects::loop();
  Web::loop();
  RadioFw::loop();
  // Digi is enabled explicitly. Revalidate after either device restarts.
  static uint32_t nextProbe=15000;
  if(cfg.digiOn && Audio::decoderOn() && !Radio::info().readMs && !Radio::fwActive() &&
     !Radio::fwStatus().erased && !Radio::txPending() && (int32_t)(millis()-nextProbe)>=0){
    String err;
    if(!Radio::readInfo(err)) Store::log(K_SYS,R_WARN,"Digi · "+err);
    else if(Radio::info().valid && cfg.radioCall!=Radio::info().call){
      cfg.radioCall=Radio::info().call;
      configSave();
    }
    nextProbe=millis()+120000;
  }
  String sw;
  static uint8_t swf[Afsk::MAX_FRAME];
  size_t swn = 0;
  bool swFix = false;
  while (Audio::poll(sw, swf, swn, &swFix))
    if (rfLine(sw, 2, swFix)) Digi::schedule(swf, swn, Digi::lineKey(sw));
  Digi::loop();

  if (Radio::bootFrames() != lastBoots) {
    nextProbe=millis()+15000;
    lastBoots = Radio::bootFrames();
    Store::log(K_SYS, R_INFO, "Telsiz açıldı / yeniden başladı");
  }
  Leds::loop();
  if (digitalRead(PIN_BOOT) == LOW) {
    if (!bootDownSince) bootDownSince = millis();
    Leds::resetWarning(millis() - bootDownSince > 1000);
    if (millis() - bootDownSince > 8000 && !Radio::fwActive() && !Radio::fwStatus().erased) {
      configFactoryReset();
      Serial.println("Fabrika ayarları: yeniden başlıyor");
      delay(200);
      ESP.restart();
    }
  } else {
    bootDownSince = 0;
    Leds::resetWarning(false);
  }
  delay(1);
}

