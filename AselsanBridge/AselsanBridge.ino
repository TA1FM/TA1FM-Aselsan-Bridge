// TA1FM Aselsan Bridge APRS Panel
// ESP32 Dev Module | 4 MB | Minimal SPIFFS (OTA)
#include <Arduino.h>
#include "src/bridge_version.h"
#include "src/bridge_main.h"

#if !defined(CONFIG_IDF_TARGET_ESP32)
#error Select ESP32 Dev Module (classic WROOM)
#endif

void setup() {
  bridgeSetup();
}

void loop() {
  bridgeLoop();
}
