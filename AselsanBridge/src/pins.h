#pragma once

// Bağlantılar: platformio.ini'de karta göre (-DPIN_RADIO_RX=... ). Varsayılan ESP32 DevKit.
#ifndef PIN_RADIO_RX
#define PIN_RADIO_RX 16   // MAX3232 R1OUT  <- telsiz Tx Veri (opsiyon 7 / mikrofon 6)
#endif
#ifndef PIN_RADIO_TX
#define PIN_RADIO_TX 17   // MAX3232 T1IN   -> telsiz Rx Veri (opsiyon 15 / mikrofon 7)
#endif
#ifndef PIN_LED
#define PIN_LED 2         // paket gelince yanıp söner; -1 = yok
#endif
#ifndef LED_ON
#define LED_ON HIGH
#endif
#ifndef PIN_BOOT
#define PIN_BOOT 0        // BOOT düğmesi: 8 s basılı tut = fabrika ayarları
#endif

// Telsizin ses çıkışı (opsiyon konektörü bacak 4: 600 Ω, 770 mVrms) ve susturma bilgisi (bacak 10,
// açık kollektör, aktif düşük). Ses: 100 nF + 10 kΩ seri, 3,3 V ve GND'ye 10 kΩ + 10 kΩ ile 1,65 V'a
// oturtulur (BASLA.txt).
#define PIN_AUDIO 34   // WROOM ADC1_CH6
#ifndef PIN_SQL
#define PIN_SQL 35     // İsteğe bağlı GPIO35, harici pull-up gerekir
#endif
