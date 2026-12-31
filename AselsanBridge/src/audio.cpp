#include "bridge_version.h"
#include "audio.h"
#include "afsk.h"
#include "pins.h"

#include "config.h"
#include <esp_adc/adc_continuous.h>
#include <esp_adc/adc_cali.h>
#include <esp_adc/adc_cali_scheme.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <freertos/stream_buffer.h>

namespace Audio {
namespace {

struct Frame {
  uint16_t n;
  bool fixed;
  uint8_t d[Afsk::MAX_FRAME];
};

TaskHandle_t task = nullptr;
bool adcOk = false;
String adcErr;
volatile bool decOn = false;
volatile bool tapOn = false;
StreamBufferHandle_t tap = nullptr;   // görev -> web (seviye / WAV)
QueueHandle_t frameQ = nullptr;       // görev -> ana döngü (çözülen çerçeveler)
Afsk::Demod demod;
uint8_t dma[1024];
uint16_t smp[256];
Frame fTask;                          // yalnız görevde (onFrame)
Frame fLoop;                          // yalnız ana döngüde (poll)
volatile uint32_t nDropped = 0, nNotAprs = 0, tLast = 0;
volatile uint32_t rateNow = 0;        // ölçülen örnek / s (son ~1 s)
uint32_t winN = 0, winT = 0;

void onFrame(const uint8_t* d, size_t n, int, void*) {
  fTask.n = (uint16_t)n;
  fTask.fixed = demod.lastFixed;
  memcpy(fTask.d, d, n);
  if (xQueueSend(frameQ, &fTask, 0) != pdTRUE) nDropped++;
}

adc_continuous_handle_t adc = nullptr;
adc_cali_handle_t calibration = nullptr;
static_assert(PIN_AUDIO == 34 && SOC_ADC_DIGI_RESULT_BYTES == 2, "WROOM GPIO34 TYPE1");
bool adcStart(String& err) {
  adc_continuous_handle_cfg_t hc = {};
  hc.max_store_buf_size = 4096;
  hc.conv_frame_size = 512;
  esp_err_t e = adc_continuous_new_handle(&hc, &adc);
  if (e != ESP_OK) { err = esp_err_to_name(e); return false; }
  adc_digi_pattern_config_t pat = {};
  pat.atten = ADC_ATTEN_DB_12;
  pat.channel = ADC_CHANNEL_6;
  pat.unit = ADC_UNIT_1;
  pat.bit_width = SOC_ADC_DIGI_MAX_BITWIDTH;
  adc_continuous_config_t dc = {};
  dc.sample_freq_hz = RATE * 2;
  dc.conv_mode = ADC_CONV_SINGLE_UNIT_1;
  dc.format = ADC_DIGI_OUTPUT_FORMAT_TYPE1;
  dc.pattern_num = 1;
  dc.adc_pattern = &pat;
  e = adc_continuous_config(adc, &dc);
  if (e == ESP_OK) e = adc_continuous_start(adc);
  if (e == ESP_OK) return true;
  err = esp_err_to_name(e);
  adc_continuous_deinit(adc);
  adc = nullptr;
  return false;
}

void taskFn(void*) {
  int prev = -1;
  for (;;) {
    uint32_t len = 0;
    esp_err_t e = adc_continuous_read(adc, dma, sizeof dma, &len, 100);
    if (e != ESP_OK) { prev = -1; rateNow = 0; delay(5); continue; }
    size_t k = 0;
    for (uint32_t i = 0; i + 2 <= len; i += 2) {
      uint16_t w;
      memcpy(&w, dma+i, 2);
      if ((w >> 12) != ADC_CHANNEL_6) continue;
      if (prev < 0) prev = w & 4095;
      else { smp[k++] = (prev + (w & 4095) + 1) / 2; prev = -1; }
    }
    if (!k) continue;
    winN += k;
    uint32_t now = millis();
    if (now - winT >= 1000) {
      rateNow = winT ? winN * 1000 / (now - winT) : 0;
      winN = 0;
      winT = now;
    }
    if (decOn) demod.process(smp, k);
    if (tapOn) xStreamBufferSend(tap, smp, k * 2, 0);   // yer yoksa atılır (web yavaş)
  }
}

}  // namespace

bool supported() { return true; }
int millivolts(int raw) {
  int value=0;
  if(calibration && adc_cali_raw_to_voltage(calibration,raw,&value)==ESP_OK)return value;
  return raw*3100L/4095;
}

void begin() {
#if PIN_SQL >= 0
  pinMode(PIN_SQL, INPUT);
#endif
}
const String& error() { return adcErr; }
static bool ensureAudio() {
  if (task) return true;
  adcErr = "";
  if (cfg.radioRx == PIN_AUDIO || cfg.radioTx == PIN_AUDIO) {
    adcErr = "GPIO34 telsiz portuna atanmış";
    return false;
  }
  frameQ = xQueueCreate(6, sizeof(Frame));
  demod.begin(RATE, onFrame, nullptr);
  if (frameQ && adcStart(adcErr)) {
    if (xTaskCreatePinnedToCore(taskFn, "ses", 6144, nullptr, 2, &task, xPortGetCoreID()) == pdPASS) {
      adc_cali_line_fitting_config_t cal = {};
      cal.unit_id=ADC_UNIT_1;
      cal.atten=ADC_ATTEN_DB_12;
      cal.bitwidth=ADC_BITWIDTH_12;
      cal.default_vref=1100;
      if(adc_cali_create_scheme_line_fitting(&cal,&calibration)!=ESP_OK)calibration=nullptr;
      adcOk = true;
      return true;
    }
    adc_continuous_stop(adc);
    adc_continuous_deinit(adc);
    adc = nullptr;
    task = nullptr;
  }
  if (frameQ) vQueueDelete(frameQ);
  frameQ = nullptr;
  if (!adcErr.length()) adcErr = "Ses için RAM yetersiz";
  return false;
}

// Display latch only. Decoder, WAV and RF control keep the physical input.
static bool heldSql=false;
static uint32_t lastSql=0;
void sampleSql(){
  if(sqlOpen()){lastSql=millis(); heldSql=true;}
  else if(heldSql && millis()-lastSql>=3000)heldSql=false;
}
bool sqlRecent(){sampleSql();return heldSql;}
int sqlRaw() { return PIN_SQL >= 0 ? digitalRead(PIN_SQL) : -1; }
bool sqlOpen() { return PIN_SQL >= 0 && digitalRead(PIN_SQL) == LOW; }
bool running() { return tapOn; }

bool start(String& err) {
  if (!ensureAudio()) {
    err = adcErr;
    return false;
  }
  if (!tap) tap = xStreamBufferCreate(16384, 2);
  if (!tap) { err = "Kayıt tamponu için RAM yetersiz"; return false; }
  tapOn = false;
  delay(30);                                        // görev son parçayı bıraksın
  xStreamBufferReset(tap);
  tapOn = true;
  return true;
}

void stop() {
  tapOn = false;
  // Producer is higher priority and runs on the loop core.
  delay(30);
  if(tap){vStreamBufferDelete(tap);tap=nullptr;}
}

size_t read(uint16_t* out, size_t n, uint32_t timeoutMs) {
  if (!tapOn) return 0;
  size_t got = 0;
  uint32_t t0 = millis();
  while (got < n) {
    uint32_t elapsed = millis() - t0;
    uint32_t left = elapsed < timeoutMs ? timeoutMs - elapsed : 0;
    size_t b = xStreamBufferReceive(tap, out + got, (n - got) * 2, pdMS_TO_TICKS(left));
    got += b / 2;
    if (!b || millis() - t0 >= timeoutMs) break;
  }
  return got;
}

void setDecoder(bool on) {
  if(!on){decOn=false;return;}
  if(!decOn && ensureAudio()){xQueueReset(frameQ);decOn=true;}
}
void setFixBits(bool on) { demod.fixBits = on; }
bool decoderOn() { return adcOk && decOn; }

bool poll(String& line, uint8_t* frame, size_t& n, bool* fixed) {
  if (!frameQ || !decOn) return false;
  static char buf[600];
  while (xQueueReceive(frameQ, &fLoop, 0) == pdTRUE) {
    if (Afsk::toTnc2(fLoop.d, fLoop.n, buf, sizeof buf) < 0) {
      nNotAprs++;
      continue;
    }
    tLast = millis();
    line = buf;
    memcpy(frame, fLoop.d, fLoop.n);
    n = fLoop.n;
    if (fixed) *fixed = fLoop.fixed;
    return true;
  }
  return false;
}

DecStats stats() {
  DecStats s = {};
  s.frames = demod.frames;
  s.flags = demod.flags;
  s.badFcs = demod.badFcs;
  s.fixed = demod.fixed;
  s.notAprs = nNotAprs;
  s.dropped = nDropped;
  s.rate = rateNow;
  for (int i = 0; i < Afsk::SLICERS && i < 7; i++) s.perSlicer[i] = demod.perSlicer[i];
  s.level = demod.level;
  s.dcd = demod.dcd();
  s.lastMs = tLast;
  return s;
}

}  // namespace Audio
