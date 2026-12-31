#include "bridge_version.h"
#include <memory>
#include <new>
#include "channel.h"
#include <driver/gpio.h>
#include "config.h"
#include "radio.h"
#include "store.h"
#include <WiFi.h>
#include "net.h"

// Seri protokol ayrıntıları: ASELSAN_4000/disasm/seri_protokol.md, disasm/sim/seri_istemci.js
//   çerçeve  16 10 02 <gövde, 0x10 baytları ikilenir> 10 03 00 00
//   tip 1    bağlan (telsiz açılışta gönderir; PC gönderince sıra no 1'e döner, telsiz ACK verir)
//   tip 2    ACK: 02 ss 01 00 (ss = beklenen sonraki sıra no)
//   tip 4    veri: 04 ss 01 00 <komut ...>  (telsizin her veri çerçevesine ACK verilir)
// APRS ayarları: EEPROM 0x733 = 0xA0 | bitler, sağlamaya girmez; firmware açılışta okur.

namespace Radio {
namespace {

// ESP32 WROOM UART2
HardwareSerial& S = Serial2;
const uint8_t SYN = 0x16, DLE = 0x10, STX = 0x02, ETX = 0x03;
const uint16_t EE_APRS = 0x6E0, EE_APRS_LEN = 0x54;   // 0x6E0..0x733
const uint16_t EE_PAGE = 0x730;                       // 0x730 sağlama, 0x732 mod, 0x733 ayar

struct Frame {
  uint8_t d[192];
  size_t n = 0;
};

// alma durumu
uint8_t fst = 1;
Frame fcur;
uint32_t fStartMs = 0;
char lbuf[320];
size_t llen = 0;
bool lbad = false;

Frame q[4];
uint8_t qHead = 0, qCount = 0;

LineCallback lineCb = nullptr;
uint8_t seq = 1;
uint32_t tLastByte = 0, tLastLine = 0, nBoot = 0, nBad = 0, tDiag = 0;
String diagLine;
bool inOp = false;
volatile bool fwOn = false;              // telsiz yazılımı yükleniyor
FwStatus fws;
bool ipRequested=false, pwRequested=false;
int16_t pendingRssi=-1, callbackRssi=-1;
uint32_t rssiAt=0, pwRequestedAt=0;
uint8_t pwPhase=0;
int hexDigit(char c) { if(c>='0'&&c<='9')return c-'0'; if(c>='A'&&c<='F')return c-'A'+10; return -1; }
Info inf;

// seri gönderme kuyruğu
struct TxItem {
  String info;
  bool raw = false;                       // TXR: (info onaltılık çerçeve)
  uint8_t tag = 0;
  uint8_t tries = 0;
  uint32_t notBefore = 0;
};
const uint8_t TXQ_N = 8;
const uint32_t TX_REPLY_MS = 15000;      // kanal meşgulse telsiz göndermeden önce bekler
const uint32_t TX_GAP_MS = 1500;         // iki satır arası
const uint8_t TX_MAX_TRIES = 8;          // MEŞGUL cevabından sonra tekrar
TxItem txq[TXQ_N];
uint8_t txHead = 0, txCount = 0;
bool txInFlight = false;
uint32_t txSentMs = 0, txLastSendMs = 0;
TxStats txs;
TxCallback txCb = nullptr;

void sendFrame(const uint8_t* body, size_t n) {
  uint8_t out[400];
  size_t k = 0;
  out[k++] = SYN;
  out[k++] = DLE;
  out[k++] = STX;
  for (size_t i = 0; i < n && k < sizeof(out) - 6; i++) {
    out[k++] = body[i];
    if (body[i] == DLE) out[k++] = DLE;
  }
  out[k++] = DLE;
  out[k++] = ETX;
  out[k++] = 0;
  out[k++] = 0;
  S.write(out, k);
  S.flush();
}

void pushFrame(const Frame& f) {
  if (qCount == 4) {                       // dolu: en eskisini at
    qHead = (qHead + 1) & 3;
    qCount--;
  }
  q[(qHead + qCount) & 3] = f;
  qCount++;
}

bool popFrame(Frame& f) {
  if (!qCount) return false;
  f = q[qHead];
  qHead = (qHead + 1) & 3;
  qCount--;
  return true;
}

void onFrame() {
  pendingRssi=-1;
  if (fcur.n == 0) return;
  if (fcur.d[0] == 4 && fcur.n >= 2) {     // telsizin her veri çerçevesine ACK
    uint8_t ack[4] = {2, (uint8_t)(fcur.d[1] + 1), 1, 0};
    sendFrame(ack, 4);
  }
  if (fcur.d[0] == 1 && !inOp) { nBoot++; inf = Info(); pendingRssi=-1; pwPhase=0; pwRequested=false; }    // telsiz açıldı / yeniden başladı
  if (inOp) pushFrame(fcur);
}

void txDone(TxResult r) {
  TxItem it = txq[txHead];
  txHead = (txHead + 1) % TXQ_N;
  txCount--;
  txInFlight = false;
  if (txCb) txCb(it.tag, it.info, r);
}

// Telsizin TX: cevabı. true: satır cevaptı (APRS paketi değil)
bool txReply(const char* l) {
  int r;
  if (!strcmp(l, "TX:OK")) r = 0;
  else if (!strcmp(l, "TX:MESGUL")) r = 1;
  else if (!strcmp(l, "TX:HATA")) r = 2;
  else return false;
  txs.lastReplyMs = millis();
  if (!txInFlight) return true;            // zaman aşımından sonra gelen geç cevap
  if (r == 0) {
    txs.ok++;
    txDone(TX_OK);
  } else if (r == 2) {
    txs.err++;
    txDone(TX_ERR);
  } else {
    txs.busy++;
    TxItem& it = txq[txHead];
    txInFlight = false;
    if (++it.tries >= TX_MAX_TRIES) {
      txs.gaveUp++;
      txDone(TX_GAVEUP);
    } else {
      it.notBefore = millis() + 1000UL * it.tries;
    }
  }
  return true;
}

// Tanı satırı: DBG:K=kkkk B=bbbb C=cc O=oo M=mm S=ss H=<16 x 4 hane>
//   H: tam periyot dağılımı, kutu i = 96 + 32*i .. 127 + 32*i sayım (504 kHz); eşik 326
bool diagLineIn(const char* l) {
  if (strncmp(l, "DBG:", 4)) return false;
  unsigned k, b, c, o, m, s;
  const char* h = strstr(l, " H=");
  if (sscanf(l, "DBG:K=%x B=%x C=%x O=%x M=%x S=%x", &k, &b, &c, &o, &m, &s) != 6 || !h || strlen(h + 3) < 64) {
    Store::log(K_SYS, R_WARN, String("Telsiz tanı satırı anlaşılamadı: ") + l);
    return true;
  }
  diagLine = l;
  tDiag = millis();
  // AT V0-38 tanı 2: U (sinyal yok), A (iptal), Z (hizasız / kısa çerçeve); eski satırda yok
  unsigned u = 0, a = 0, z = 0;
  const char* q = strstr(l, " U=");
  bool ek = q && sscanf(q, " U=%x A=%x Z=%x", &u, &a, &z) == 3;
  uint32_t bin[16], tot = 0;
  for (int i = 0; i < 16; i++) {
    char t[5] = {h[3 + 4 * i], h[4 + 4 * i], h[5 + 4 * i], h[6 + 4 * i], 0};
    bin[i] = strtoul(t, nullptr, 16);
    tot += bin[i];
  }
  // 2200 tarafı: kutu 0..6 (< 320), eşik kutusu 7 (320..351), 1200 tarafı: 8..15
  auto part = [&](int a, int z, uint32_t& n) {
    double sum = 0;
    n = 0;
    for (int i = a; i <= z; i++) {
      n += bin[i];
      sum += (double)bin[i] * (112 + 32 * i);
    }
    return n ? sum / n : 0.0;
  };
  uint32_t nS, nM, nT = bin[7];
  double aS = part(0, 6, nS), aM = part(8, 15, nM);
  auto pct = [&](uint32_t n) { return tot ? (int)((n * 100 + tot / 2) / tot) : 0; };
  char buf[420], kop[90] = "", pk[150] = "";
  if (ek) snprintf(kop, sizeof(kop), ", kopma: %u sinyal yok / %u iptal / %u kayık çerçeve", u, a, z);
  // AT V0-38 tanı 3: P = ön ekten sonraki çerçevelerin sonu (sebep harfi + bayt)
  const char* pp = strstr(l, " P=");
  if (pp) {
    pp += 3;
    size_t w = snprintf(pk, sizeof(pk), " · ön ekli çerçeve: ");
    if (*pp == '-') snprintf(pk + w, sizeof(pk) - w, "yok (ön ek yakalanmadı)");
    while (*pp && *pp != ' ' && *pp != '-' && w < sizeof(pk) - 40) {
      char r = *pp;
      unsigned n = 0;
      if (!pp[1] || !pp[2] || sscanf(pp + 1, "%2x", &n) != 1) break;
      const char* ne = r == 'O' ? "sağlam" : r == 'C' ? "FCS hatalı" : r == 'Z' ? "bit kayması" : r == 'U' ? "sinyal kesildi"
                       : r == 'A' ? "bit hatası (iptal)" : "?";
      w += snprintf(pk + w, sizeof(pk) - w, r == 'O' ? "%s%u bayt %s" : "%s%u. baytta %s", pk[w - 2] == ':' ? "" : ", ", n, ne);
      pp += 3;
      if (*pp == ',') pp++;
    }
  }
  snprintf(buf, sizeof(buf),
           "Telsiz çözücü: %u periyot, %u bayrak, çerçeve: %u sağlam / %u FCS hatalı, en uzun %u bayt%s, "
           "kısa darbe %u · 2200 tarafı %%%d (ort. %.0f Hz), 1200 tarafı %%%d (ort. %.0f Hz), eşik yakını %%%d",
           k, b, o, c, m, kop, s, pct(nS), aS ? 504000.0 / aS : 0.0, pct(nM), aM ? 504000.0 / aM : 0.0, pct(nT));
  Store::log(K_SYS, o ? R_INFO : R_WARN, String(buf) + pk + " · " + l);
  return true;
}

void emitLine() {
  if (fwOn) {                              // yükleme görevinde: IGate / kayıt ana döngüye ait
    llen = 0;
    lbad = false;
    return;
  }
  if (!llen)pendingRssi=-1;
  if (llen > 0) {
    lbuf[llen] = 0;
    const int16_t rssi = (!lbad && millis()-rssiAt<1200)?pendingRssi:-1;
    pendingRssi=-1;
    if (!lbad && llen==4 && lbuf[0]=='R' && lbuf[1]==':') {
      int a=hexDigit(lbuf[2]),b=hexDigit(lbuf[3]);
      if(a>=0 && b>=0 && !inOp) { pendingRssi=(a<<4)|b; rssiAt=millis(); }
    } else if (!lbad && !strcmp(lbuf,"PW?")) {
      if(!inOp && !fws.erased) { pwRequested=true; pwRequestedAt=millis(); }
    } else if (!lbad && !strcmp(lbuf,"IP?")) {
      if (!inOp) ipRequested=true;
    } else if (!lbad && diagLineIn(lbuf)) {
      // tanı satırı (APRS paketi değil)
    } else if (!lbad && llen <= 9 && txReply(lbuf)) {
      // cevap satırı
    } else if (!lbad && lineCb) {
      tLastLine = millis();
      callbackRssi=rssi;
      lineCb(String(lbuf));
      callbackRssi=-1;
    } else if (lbad) {
      nBad++;
      // neyin bozuk geldiği kayıtta görünsün (yazdırılamayan baytlar \xNN)
      String t;
      for (size_t i = 0; i < llen && t.length() < 160; i++) {
        uint8_t c = (uint8_t)lbuf[i];
        if (c >= 0x20 && c < 0x7f) t += (char)c;
        else {
          char h[5];
          snprintf(h, sizeof(h), "\\x%02X", c);
          t += h;
        }
      }
      Store::log(K_SYS, R_INVALID, "Telsizden bozuk satır (" + String(llen) + " bayt): " + t);
    }
  }
  llen = 0;
  lbad = false;
}

void lineByte(uint8_t b) {
  if (b == '\n') {
    emitLine();
  } else if (b == '\r') {
    // CR LF: satırı LF bitirir
  } else {
    // Mic-E bilgi alanında 0x1C-0x1F ve 0x7F olağandır; APRS-IS de yalnız NUL / CR / LF'yi yasaklar
    if (b == 0) lbad = true;
    if (llen < sizeof(lbuf) - 1) lbuf[llen++] = (char)b;
    else lbad = true;
  }
}

void byteIn(uint8_t b) {
  switch (fst) {
    case 1:
      if (b == SYN) {
        fst = 2;
        fcur.n = 0;
        fStartMs = millis();
      } else {
        lineByte(b);
      }
      break;
    case 2: fst = (b == DLE) ? 3 : 1; break;
    case 3: fst = (b == STX) ? 4 : 1; break;
    case 4:
      if (b == DLE) fst = 5;
      else if (fcur.n < sizeof(fcur.d)) fcur.d[fcur.n++] = b;
      else fst = 1;                        // gövde en çok 139 bayt: bozuk çerçeve
      break;
    case 5:
      if (b == DLE) {
        if (fcur.n < sizeof(fcur.d)) fcur.d[fcur.n++] = b;
        fst = 4;
      } else if (b == ETX) {
        fst = 6;
      } else {
        fst = 1;
      }
      break;
    case 6: fst = 7; break;
    case 7:
      fst = 1;
      onFrame();
      break;
  }
}

void poll() {
  for (unsigned budget = 512; budget && S.available(); --budget) {
    byteIn((uint8_t)S.read());
    tLastByte = millis();
  }
  // yarım kalmış çerçeve (kayıp bayt): satır okumaya dön
  if (fst != 1 && millis() - fStartMs > 500) fst = 1;
}

template <typename Pred>
bool waitFrame(Pred pred, uint32_t ms, Frame& out) {
  uint32_t t0 = millis();
  for (;;) {
    Frame f;
    while (popFrame(f)) {
      if (pred(f)) {
        out = f;
        return true;
      }
    }
    if (millis() - t0 > ms) return false;
    poll();
    delay(2);
  }
}

void clearQueue() { qCount = 0; }

void txLoop() {
  if(!cfg.call.length())return;
  uint32_t now = millis();
  if (txInFlight) {
    if (now - txSentMs > TX_REPLY_MS) {
      txs.noReply++;
      txDone(TX_NOREPLY);
    }
    return;
  }
  if (!txCount || inOp) return;
  TxItem& it = txq[txHead];
  if ((int32_t)(now - it.notBefore) < 0 || (txLastSendMs && now - txLastSendMs < TX_GAP_MS)) return;
  // telsiz bir satır yazarken gönderme: zaten MEŞGUL derdi
  if (llen || fst != 1 || now - tLastByte < 30) return;
  if (it.raw && (!cfg.digiOn || !cfg.afskOn || !inf.valid || !inf.flagsValid || !inf.aprsScreen ||
      (inf.flags & (F_IG|F_DG)) != (F_IG|F_DG) ||
      (cfg.digiCall.length() && !cfg.digiCall.equalsIgnoreCase(inf.call)))) {
    txDone(TX_ERR);
    return;
  }
  String out = (it.raw ? "TXR:" : "TX:") + it.info + "\r\n";
  S.write((const uint8_t*)out.c_str(), out.length());
  txInFlight = true;
  txSentMs = txLastSendMs = now;
}

bool connect() {
  for (int i = 0; i < 5; i++) {
    clearQueue();
    uint8_t b[1] = {1};
    sendFrame(b, 1);
    Frame f;
    if (waitFrame([](const Frame& x) { return x.n >= 1 && x.d[0] == 2; }, 800, f)) {
      seq = 1;
      return true;
    }
  }
  return false;
}

// Veri çerçevesi, dur-bekle. reply: yanıtın komut kısmı (veri çerçevesinin 5. baytından)
bool request(const uint8_t* payload, size_t n, bool wantReply, Frame* reply) {
  for (int t = 0; t < 4; t++) {
    clearQueue();
    uint8_t body[160];
    body[0] = 4;
    body[1] = seq;
    body[2] = 1;
    body[3] = 0;
    memcpy(body + 4, payload, n);
    sendFrame(body, n + 4);
    Frame ack;
    if (!waitFrame([](const Frame& x) { return x.n >= 2 && x.d[0] == 2; }, 1500, ack)) continue;
    uint8_t want = (uint8_t)(seq + 1);
    seq = ack.d[1];
    if (ack.d[1] != want) continue;
    if (!wantReply) return true;
    Frame r;
    if (waitFrame([](const Frame& x) { return x.n >= 5 && x.d[0] == 4; }, 1500, r)) {
      if (reply) {
        reply->n = r.n - 4;
        memcpy(reply->d, r.d + 4, reply->n);
      }
      return true;
    }
  }
  return false;
}

bool readEeprom(uint16_t addr, uint8_t n, uint8_t* out) {
  for (int t = 0; t < 3; t++) {
    uint8_t p[7] = {3, 1, 1, 0, (uint8_t)(addr >> 8), (uint8_t)addr, n};
    Frame r;
    if (!request(p, sizeof p, true, &r)) return false;
    if (r.n >= (size_t)6 + n && r.d[0] == 3 && r.d[1] == 4 && r.d[2] == 1 &&
        (uint16_t)(r.d[4] << 8 | r.d[5]) == addr) {
      memcpy(out, r.d + 6, n);
      return true;
    }
  }
  return false;
}

bool writeEeprom(uint16_t addr, const uint8_t* data, uint8_t n) {
  uint8_t p[6 + 16];
  if (n > 16) return false;
  p[0] = 3; p[1] = 3; p[2] = 1; p[3] = 0;
  p[4] = (uint8_t)(addr >> 8);
  p[5] = (uint8_t)addr;
  memcpy(p + 6, data, n);
  return request(p, 6 + n, false, nullptr);
}

String cstr(const uint8_t* b, size_t n) {
  String s;
  for (size_t i = 0; i < n && b[i]; i++) s += (char)b[i];
  return s;
}

struct OpGuard {
  OpGuard() { inOp = true; clearQueue(); }
  ~OpGuard() { inOp = false; clearQueue(); }
};

}  // namespace

void begin(int rxPin, int txPin) {
  pendingRssi=callbackRssi=-1; pwPhase=0; pwRequested=false;
  S.setRxBufferSize(8192);                 // APRS-IS bağlanırken döngü birkaç saniye durabilir
  S.begin(9600, SERIAL_8N1, rxPin, txPin);
  if (rxPin >= 0 && rxPin < 34) gpio_pullup_en((gpio_num_t)rxPin);
}

void setPins(int rxPin, int txPin) {
  inf = Info();
  S.end();
  llen = 0;
  begin(rxPin, txPin);
}

bool showIP() {
  if (fwOn || fws.erased || inOp) return false;
  ipRequested=true;
  return true;
}

// DEV2. Three independent short LCD pages. Never reserve the radio between pages.
static void ipLoop() {
  static uint32_t nextCheck=0, due=0, boot=0, started=millis();
  static uint8_t page=0;
  static String current;
  static bool initialized=false;
  const uint32_t now=millis();
  if (fws.erased || inOp) { page=0; ipRequested=false; return; }
  if(ipRequested || boot!=nBoot || int32_t(now-nextCheck)>=0) {
    nextCheck=now+1000;
    String addr;
    if(WiFi.status()==WL_CONNECTED) addr=WiFi.localIP().toString();
    else if(Net::apActive()) addr=WiFi.softAPIP().toString();
    if(addr=="0.0.0.0") addr="";
    if(boot!=nBoot){ boot=nBoot; initialized=false; started=now; page=0; }
    if(ipRequested || (initialized && addr!=current) || (!initialized && now-started>=11000)) {
      initialized=true;
      current=addr;
      page=1;
      due=now;
      ipRequested=false;
    }
  }
  if(!page || txCount || llen || fst!=1 || now-tLastByte<70 || int32_t(now-due)<0) return;
  unsigned a,b,c,d;
  char display[12]={};
  if(sscanf(current.c_str(),"%u.%u.%u.%u",&a,&b,&c,&d)!=4 || a>255 || b>255 || c>255 || d>255) {
    strcpy(display,"OOKKKKKK"); // reserved WIFI YOK
    page=3;
  } else {
    char txt[12]="  IP    ";
    if(page==2) snprintf(txt,sizeof(txt),"%03u %03u-",a,b);
    if(page==3) snprintf(txt,sizeof(txt),"%03u %03u ",c,d);
    const char *alphabet="0123456789 IP-OK";
    for(int i=0;i<8;i++) display[i]='A'+(strchr(alphabet,txt[i])-alphabet);
  }
  char out[18];
  int n=snprintf(out,sizeof(out),"\r\nIP:%s\r\n",display);
  S.write((const uint8_t*)out,n);
  due=now+(page==1?1200:2500);
  page=page==3?0:page+1;
}

// Long-9 is the only trigger. No password is copied into HTTP, logs or RF packets.
// LCD only has reliable capital letters/digits. Mark lowercase groups and encode other bytes as hex.
static bool pwTagged(const String& s) {
  for(size_t i=0;i<s.length();i++) {
    char c=s[i]; if(!((c>='A'&&c<='Z')||(c>='0'&&c<='9')))return true;
  }
  return false;
}
static uint8_t pwKind(uint8_t c){
  if(c>='a'&&c<='z')return 1;
  if((c>='A'&&c<='Z')||(c>='0'&&c<='9'))return 0;
  return 2;
}
static uint32_t pwHash(const String& s){
  uint32_t h=2166136261u;for(size_t i=0;i<s.length();i++)h=(h^(uint8_t)s[i])*16777619u;return h;
}
static void sendPwPage(const char *p) {
  char out[16]="\r\nIP:AAAAAAAA\r\n";
  for(int i=0;i<4;i++) {
    uint8_t v=(uint8_t)p[i]; if(!i)v|=0x80;
    out[5+2*i]='A'+(v>>4); out[6+2*i]='A'+(v&15);
  }
  S.write((const uint8_t*)out,15);
  memset(out,0,sizeof out);
}
static bool pwNumeric(const String& s) {
  if(!s.length())return false;
  for(size_t i=0;i<s.length();i++)if(s[i]<'0'||s[i]>'9')return false;
  return true;
}
static void sendPwDigits(const String& pw,size_t& offset) {
  char out[16]="\r\nIP:KKKKKKKK\r\n";
  for(int i=0;i<8&&offset<pw.length();i++,offset++)out[5+i]='A'+pw[offset]-'0';
  S.write((const uint8_t*)out,15);
  memset(out,0,sizeof out);
}
static bool pwLoop() {
  static uint32_t due=0, started=0;
  static size_t offset=0;
  static bool tagged=false,labelSent=false;
  static uint32_t hash=0;
  const uint32_t now=millis();
  if(inOp||fws.erased) {pwPhase=0;pwRequested=false;return false;}
  if(pwRequested) {
    if(now-pwRequestedAt<5000){pwPhase=1;offset=0;due=now;started=now;}
    pwRequested=false;
  }
  if(!pwPhase)return false;
  if(pwPhase==5){if(int32_t(now-due)<0)return true;pwPhase=0;return false;}
  if(now-started>600000){pwPhase=0;return false;}
  if(txCount||llen||fst!=1||now-tLastByte<70||int32_t(now-due)<0)return true;
  char page[5]="    ";
  const String& pw=(pwPhase<=2)?cfg.adminPass:cfg.apKey;
  if(pwPhase==1||pwPhase==3) {
    tagged=pwTagged(pw); offset=0;labelSent=false;hash=pwHash(pw);
    memcpy(page,pwPhase==1?"PNL ":"AP  ",4);
    ++pwPhase;
  } else {
    if(pwHash(pw)!=hash){pwPhase=0;return false;}
    if(offset>=pw.length()){pwPhase=(pwPhase==2)?3:5;return true;}
    if(!tagged&&pwNumeric(pw)){
      sendPwDigits(pw,offset);
      if(offset>=pw.length())pwPhase=(pwPhase==2)?3:5;
      due=now+2700;
      return true;
    }
    uint8_t kind=pwKind((uint8_t)pw[offset]);
    if(tagged&&!labelSent) {
      memcpy(page,kind==1?"KCK ":(kind==2?"HEX ":"BYK "),4);
      labelSent=true;
    } else {
      const char* hex="0123456789ABCDEF";
      size_t j=0;
      while(offset<pw.length()&&j<4&&pwKind((uint8_t)pw[offset])==kind){
        uint8_t c=(uint8_t)pw[offset++];
        if(kind==2){page[j++]=hex[c>>4];page[j++]=hex[c&15];}
        else page[j++]=kind==1?char(c-'a'+'A'):char(c);
      }
      labelSent=false;
      if(offset>=pw.length())pwPhase=(pwPhase==2)?3:5;
    }
  }
  if(page[0]!=' ')sendPwPage(page);
  memset(page,0,sizeof page);
  due=now+2700;
  return true;
}

int16_t rfRssi(){return callbackRssi;}

void loop() {
  if (fwOn) return;                        // seri hat yükleme görevinde
  poll();
  txLoop();
  if(!pwLoop())ipLoop();
}

void onLine(LineCallback cb) { lineCb = cb; }

namespace {
bool dumpEeprom(uint8_t* buf){
  for(int a=0;a<Channels::Size;a+=16){
    if(!readEeprom(a,16,buf+a))return false;
    delay(1);
  }
  return true;
}
bool changePages(const uint8_t* from,const uint8_t* to,bool force){
  for(int a=Channels::First&~15;a<Channels::Size;a+=16){
    if(!memcmp(from+a,to+a,16))continue;
    uint8_t back[16];
    bool verified=false;
    for(int attempt=0;attempt<2 && !verified;attempt++){
      writeEeprom(a,to+a,16);
      delay(12);
      verified=readEeprom(a,16,back)&&!memcmp(back,to+a,16);
    }
    if(!verified && !force)return false;
  }
  return true;
}
}
bool snapshot(uint8_t* data){
  if(fwOn||inOp||txCount)return false;
  OpGuard op;
  return connect() && dumpEeprom(data);
}
bool applySettings(const uint8_t* backup,const uint8_t* data,String& err){
  if(!Channels::allowed(backup,data)){err="Korunan alan, kanal veya sağlama hatası";return false;}
  if(fwOn||inOp||txCount){err="Telsiz meşgul";return false;}
  std::unique_ptr<uint8_t[]> tmp(new(std::nothrow) uint8_t[Channels::Size*2]);
  if(!tmp){err="RAM yetersiz";return false;}
  auto current=tmp.get(),target=current+Channels::Size;
  OpGuard op;
  if(!connect()||!dumpEeprom(current)||memcmp(current,backup,Channels::Size)){
    err="EEPROM yeniden okunamadı veya yedekten farklı. Yazılmadı";return false;
  }
  memcpy(target,data,Channels::Size);
  inf=Info();
  if(changePages(backup,target,false)&&dumpEeprom(current)&&!memcmp(current,target,Channels::Size))return true;
  changePages(target,backup,true);
  err=dumpEeprom(current)&&!memcmp(current,backup,Channels::Size)?
      "Doğrulama başarısız. Önceki içerik geri yüklendi":"EEPROM doğrulanamadı. Yedeği koruyun, telsizi kullanmadan önce kontrol ettirin";
  return false;
}

bool readInfo(String& err) {
  inf = Info();
  if (fwOn) {
    err = "Telsiz yazılımı yükleniyor";
    return false;
  }
  OpGuard g;
  if (!connect()) {
    err = "Telsiz cevap vermiyor (ESP32 TX -> telsiz RX hattını ve 9600 baud'u kontrol edin)";
    return false;
  }
  uint8_t e[EE_APRS_LEN];
  if (!readEeprom(EE_APRS, EE_APRS_LEN, e)) {
    err = "EEPROM okunamadı";
    return false;
  }
  Info n;
  uint16_t sum = 0;
  for (int i = 0; i < 0x50; i++) sum += e[i];
  n.valid = e[0] == 'A' && e[1] == 'P' && e[2] == 1 && sum == (uint16_t)(e[0x50] << 8 | e[0x51]);
  if (n.valid) {
    n.call = cstr(e + 4, 10);
    n.symTable = (char)e[14];
    n.symCode = (char)e[15];
    n.lat = cstr(e + 16, 8);
    n.lon = cstr(e + 24, 9);
    n.interval = e[34] << 8 | e[35];
    n.comment = cstr(e + 36, 0x50 - 36);
  } else {                                 // firmware varsayılanları
    n.call = "TC19MK-10";
    n.symTable = '/';
    n.symCode = 'b';
    n.lat = "3955.52N";
    n.lon = "03250.22E";
    n.comment = "ASELSAN 4000";
  }
  n.flagsValid = (e[0x53] & 0xF8) == 0xA0;
  n.flags = n.flagsValid ? (e[0x53] & 0x07) : (F_TR | F_IG);
  n.aprsScreen = e[0x52] == 0xA5;
  n.readMs = millis();
  inf = n;
  return true;
}

bool setFlags(uint8_t flags, String& err) {
  if (fwOn) {
    err = "Telsiz yazılımı yükleniyor";
    return false;
  }
  OpGuard g;
  if (!connect()) {
    err = "Telsiz cevap vermiyor (ESP32 TX -> telsiz RX hattını kontrol edin)";
    return false;
  }
  uint8_t page[16];
  if (!readEeprom(EE_PAGE, 16, page)) {
    err = "EEPROM okunamadı";
    return false;
  }
  if (!inf.flagsValid || page[3] != (0xA0 | inf.flags)) {
    err = "Telsiz ayarı değişti. Yeniden okuyun.";
    return false;
  }
  uint8_t want = 0xA0 | (flags & 0x07);
  if (page[3] != want) {
    page[3] = want;
    bool ok = false;
    for (int t = 0; t < 3 && !ok; t++) {
      uint8_t back[16];
      if (writeEeprom(EE_PAGE, page, 16) && readEeprom(EE_PAGE, 16, back))
        ok = memcmp(back, page, 16) == 0;
    }
    if (!ok) {
      err = "EEPROM yazılamadı / doğrulanamadı";
      return false;
    }
  }
  // Firmware ayarı açılışta okur: yazılım reseti (04 01). EE[0x732] = A5 olduğundan telsiz
  // yeniden APRS ekranında açılır.
  // Tek sefer gönderilir: telsiz ACK vermeden yeniden başlarsa tekrar denemek, yeni açılmış
  // telsizi ikinci kez resetleyebilir.
  uint8_t rst[6] = {4, seq, 1, 0, 4, 1};
  clearQueue();
  sendFrame(rst, sizeof rst);
  Frame ack;
  waitFrame([](const Frame& x) { return x.n >= 1 && x.d[0] == 2; }, 1500, ack);
  inf.flags = flags & 0x07;
  inf.flagsValid = true;
  return true;
}

bool ping(String& err) {
  if (fwOn) {
    err = "Telsiz yazılımı yükleniyor";
    return false;
  }
  OpGuard g;
  if (!connect()) {
    err = "Telsiz cevap vermiyor";
    return false;
  }
  uint8_t p[1] = {0x0C};
  Frame r;
  if (!request(p, 1, true, &r) || r.n < 1 || r.d[0] != 0x0C) {
    err = "Ping yanıtı yok";
    return false;
  }
  return true;
}

// ---------------------------------------------------------------------------------------------
// Telsiz yazılımı güncelleme
namespace {

void fwSay(const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(fws.msg, sizeof fws.msg, fmt, ap);
  va_end(ap);
}

// 03 01 02 bb hh ll n -> 03 04 02 bb hh ll <n bayt>
bool readMem(uint32_t addr, uint8_t n, uint8_t* out) {
  for (int t = 0; t < 4; t++) {
    uint8_t p[7] = {3, 1, 2, (uint8_t)(addr >> 16), (uint8_t)(addr >> 8), (uint8_t)addr, n};
    Frame r;
    if (!request(p, sizeof p, true, &r)) return false;
    if (r.n >= (size_t)6 + n && r.d[0] == 3 && r.d[1] == 4 && r.d[2] == 2 &&
        ((uint32_t)r.d[3] << 16 | r.d[4] << 8 | r.d[5]) == addr) {
      memcpy(out, r.d + 6, n);
      return true;
    }
  }
  return false;
}

inline bool blockUsed(const uint8_t* used, uint32_t i) { return used[i >> 3] & (1 << (i & 7)); }

}  // namespace

bool exportBlock(uint32_t addr,uint8_t* dest){
  if(fwOn||inOp||txCount||fws.erased||addr<0x2000||addr>=0x20000||addr%2048)return false;
  OpGuard op;
  if(!connect())return false;
  for(int k=0;k<2048;k+=128){
    if(!readMem(addr+k,128,dest+k))return false;
    delay(1);
  }
  return true;
}
bool fwActive() { return fwOn; }
const FwStatus& fwStatus() { return fws; }

bool reserveFw() {
  if(fwOn || inOp || txCount) return false;
  inf=Info();
  pwRequested=false; pwPhase=0; pendingRssi=-1;
  fwOn=true;
  return true;
}
void cancelFw(){fwOn=false;}
bool fwWrite(FwReader reader, const uint8_t* used) {
  if (!fwOn) return false;
  const bool recovery=fws.erased && fws.phase==FW_FAIL;
  fws.phase = FW_CONNECT;
  fws.attempt = 0;
  fws.done = fws.total = 0;
  fws.erased = recovery;
  fws.startMs = millis();
  fws.endMs = 0;
  fwSay("Telsize bağlanılıyor");
  bool ok = false;
  {
    OpGuard g;
    const uint32_t nBlk = (FW_HI - FW_LO) / FW_BLOCK;
    uint32_t nUsed = 0;
    for (uint32_t i = 0; i < nBlk; i++) nUsed += blockUsed(used, i);
    uint8_t buf[FW_BLOCK], back[FW_BLOCK];
    if (!connect()) {
      fwSay("Telsiz cevap vermiyor (kablo, 9600 baud; telsiz açık olmalı). Hiçbir şey yazılmadı.");
      goto son;
    }
    // Silmeden önce: telsizdeki seri yükleyici (0D 03'te RAM'e kopyalanıp çalışacak olan) dosyadakiyle
    // aynı mı. Değilse dur: silindikten sonra bilinmeyen bir yükleyiciye kalmayalım. (Telsiz zaten
    // yükleyicideyse, ör. yarım kalmış bir yüklemeden sonra, flash silinmiştir: atlanır.)
    {
      bool erasedRadio = true, same = true;
      for (uint32_t a = 0x010100; a < 0x0105C8; a += FW_BLOCK) {
        uint8_t n = (uint8_t)min((uint32_t)FW_BLOCK, (uint32_t)(0x0105C8 - a));
        if (!readMem(a, n, back) || !reader(a, buf, n)) {
          fwSay("Telsizin yükleyicisi okunamadı. Hiçbir şey yazılmadı.");
          goto son;
        }
        for (uint8_t k = 0; k < n; k++) {
          if (back[k] != 0xFF) erasedRadio = false;
          if (back[k] != buf[k]) same = false;
        }
      }
      if (!same && !(recovery && erasedRadio)) {
        fwSay("Telsizdeki seri yükleyici dosyadakinden farklı: güvenli değil, durduruldu. Hiçbir şey yazılmadı.");
        goto son;
      }
    }
    for (uint8_t attempt = 1; attempt <= 3; attempt++) {
      fws.attempt = attempt;
      fws.phase = FW_ERASE;
      fws.done = 0;
      fws.total = nUsed * 2;
      fwSay(attempt > 1 ? "Flash yeniden siliniyor (deneme %u/3)" : "Telsiz yükleyiciye geçiyor, flash siliniyor", attempt);
      {
        uint8_t p[2] = {0x0D, 0x03};
        if (!request(p, 2, false, nullptr)) {
          fwSay(fws.erased ? "Yükleyici cevap vermiyor. Telsizi KAPATMAYIN, yüklemeyi yeniden başlatın."
                           : "Telsiz güncelleme komutuna cevap vermedi. Hiçbir şey yazılmadı.");
          goto son;
        }
      }
      fws.erased = true;
      delay(300);
      {
        uint32_t t0 = millis();
        for (;;) {
          uint8_t d[16];
          if (readMem(FW_LO, 16, d)) {
            bool ff = true;
            for (int i = 0; i < 16; i++) ff &= d[i] == 0xFF;
            if (ff) break;
          }
          if (millis() - t0 > 30000) {
            fwSay("Flash 30 s'de silinmedi. Telsizi KAPATMAYIN, yüklemeyi yeniden başlatın.");
            goto son;
          }
          delay(250);
        }
      }
      fws.phase = FW_WRITE;
      fwSay("Yazılıyor: %u blok", (unsigned)nUsed);
      for (uint32_t i = 0; i < nBlk; i++) {
        if (!blockUsed(used, i)) continue;
        uint32_t a = FW_LO + i * FW_BLOCK;
        if (!reader(a, buf, FW_BLOCK)) {
          fwSay("ESP görüntüyü okuyamadı (0x%05X). Telsizi KAPATMAYIN, yüklemeyi yeniden başlatın.", (unsigned)a);
          goto son;
        }
        uint8_t p[6 + FW_BLOCK] = {3, 3, 2, (uint8_t)(a >> 16), (uint8_t)(a >> 8), (uint8_t)a};
        memcpy(p + 6, buf, FW_BLOCK);
        if (!request(p, sizeof p, false, nullptr)) {
          fwSay("Yazma cevapsız (0x%05X). Telsizi KAPATMAYIN, yüklemeyi yeniden başlatın.", (unsigned)a);
          goto son;
        }
        fws.done++;
      }
      fws.phase = FW_VERIFY;
      fwSay("Doğrulanıyor");
      uint32_t bad = 0, firstBad = 0;
      for (uint32_t i = 0; i < nBlk; i++) {
        if (!blockUsed(used, i)) continue;
        uint32_t a = FW_LO + i * FW_BLOCK;
        if (!reader(a, buf, FW_BLOCK) || !readMem(a, FW_BLOCK, back)) {
          fwSay("Geri okuma cevapsız (0x%05X). Telsizi KAPATMAYIN, yüklemeyi yeniden başlatın.", (unsigned)a);
          goto son;
        }
        for (uint32_t k = 0; k < FW_BLOCK; k++)
          if (back[k] != buf[k]) {
            if (!bad) firstBad = a + k;
            bad++;
          }
        fws.done++;
      }
      if (!bad) {
        ok = true;
        break;
      }
      fwSay("Doğrulama: %u bayt farklı (ilk 0x%05X)", (unsigned)bad, (unsigned)firstBad);
      if (attempt == 3) {
        fwSay("3 denemede de doğrulanamadı (%u bayt farklı). Telsizi KAPATMAYIN, kabloyu kontrol edip yeniden başlatın.",
              (unsigned)bad);
        goto son;
      }
    }
    // yeni yazılımı aç (tek sefer: ACK gelmeden açılabilir)
    fws.phase = FW_RESET;
    fwSay("Yazıldı ve doğrulandı; telsiz yeniden başlatılıyor");
    {
      uint8_t rst[6] = {4, seq, 1, 0, 4, 1};
      clearQueue();
      sendFrame(rst, sizeof rst);
      Frame ack;
      waitFrame([](const Frame& x) { return x.n >= 1 && x.d[0] == 2; }, 1500, ack);
    }
    fws.erased = false;
    fws.phase = FW_CHECK;
    fwSay("Yeni yazılım açılıyor");
    delay(9000);                             // yATOLYE açılış ekranı ~5,5 s
    {
      uint8_t h[16];
      bool seen = false;
      for (int t = 0; t < 5 && !seen; t++) {
        if (connect() && readMem(0x10000, 16, h)) seen = true;
        else delay(2000);
      }
      if (seen)
        fwSay("Tamam: telsiz yeni yazılımla açıldı (%c%c %c%u-%u, %02u.%02u.%u)", h[9], h[10], h[0], h[1], h[2], h[5],
              h[6], (unsigned)(h[7] | h[8] << 8));
      else
        fwSay("Yazıldı ve doğrulandı, ama telsiz açılıştan sonra cevap vermedi. Telsizi kapatıp açın.");
    }
  }
son:
  fws.endMs = millis();
  fws.phase = ok ? FW_DONE : FW_FAIL;
  fwOn = false;
  return ok;
}

const Info& info() { return inf; }
uint32_t lastByteMs() { return tLastByte; }
uint32_t lastLineMs() { return tLastLine; }
uint32_t bootFrames() { return nBoot; }
uint32_t badLines() { return nBad; }
const String& lastDiag() { return diagLine; }
uint32_t lastDiagMs() { return tDiag; }
bool busy() { return inOp; }

bool txValid(const String& info) {
  if (info.length() == 0 || info.length() > TX_MAX_INFO) return false;
  for (size_t i = 0; i < info.length(); i++)
    if ((uint8_t)info[i] < 0x20 || (uint8_t)info[i] > 0x7e) return false;
  return true;
}

bool txQueue(const String& info, uint8_t tag) {
  if (fwOn || fws.erased || !callIsSet() || !txValid(info)) return false;
  if (txCount == TXQ_N) {
    txs.dropped++;
    return false;
  }
  TxItem& it = txq[(txHead + txCount) % TXQ_N];
  it.info = info;
  it.raw = false;
  it.tag = tag;
  it.tries = 0;
  it.notBefore = 0;
  txCount++;
  return true;
}

bool txQueueRaw(const uint8_t* frame, size_t n, uint8_t tag) {
  if (fwOn || fws.erased || !callIsSet() || n < 16 || n > 138) return false;
  if (txCount == TXQ_N) {
    txs.dropped++;
    return false;
  }
  static const char H[] = "0123456789ABCDEF";
  String hex;
  hex.reserve(n * 2);
  for (size_t i = 0; i < n; i++) {
    hex += H[frame[i] >> 4];
    hex += H[frame[i] & 15];
  }
  TxItem& it = txq[(txHead + txCount) % TXQ_N];
  it.info = hex;
  it.raw = true;
  it.tag = tag;
  it.tries = 0;
  it.notBefore = 0;
  txCount++;
  return true;
}

void onTx(TxCallback cb) { txCb = cb; }
const TxStats& txStats() { return txs; }
uint8_t txPending() { return txCount; }
int8_t txSupport() {
  if (txs.lastReplyMs) return 1;
  return txs.noReply ? 0 : -1;
}

}  // namespace Radio

