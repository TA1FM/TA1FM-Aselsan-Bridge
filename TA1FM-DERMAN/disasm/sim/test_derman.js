/* test_tx.js - aprs_tx.inc: seri porttan "TX:<bilgi alanı>" -> kendi çağrımızla AFSK paketi + cevap satırı
 *   node test_tx.js ../../ozel_firmware/YA4000S_FREKANS.HEX
 * Not: simülatörün AFSK çözücüsü birden çok yayını tek kayıtta çözerken şaşırabiliyor; kayıt yayınlara bölünüp çözülür. */
'use strict';
const B = require('./board.js'), V = require('./radio_view.js');
globalThis.AFSK = require('./afsk.js'); globalThis.P4000 = require('./p4000.js');
const AFSK = globalThis.AFSK, P = globalThis.P4000;
const { Board, parseHex, FCLK } = B;
const rom = parseHex(require('fs').readFileSync(process.argv[2], 'utf8'));
let fails = 0;
const check = (n, ok, info) => { console.log((ok ? 'ok   ' : 'FAIL ') + n + (info ? '  (' + info + ')' : '')); if (!ok) fails++; };
const KP = '*0#q789p456s123m';
function radio(eeMod) { const b = new Board(rom), ee = B.defaultEeprom(); if (eeMod) eeMod(ee); B.eeFixSums(ee); b.eeprom.mem.set(ee); b.font = V.buildFont(b.rom); return b; }
const lcd = b => V.decodeLcd(b, b.font).text;
function keys(b, seq) { for (const k of seq) { const i = KP.indexOf(k); b.keypad.press(i, true, b); b.run(FCLK * 0.15); b.keypad.press(i, false, b); b.run(FCLK * 0.5); } }
function aprsEkrani(b) { b.run(FCLK * (2.5 + (b.rom[0xE0E1] === 0x5C ? 5.5 : 0))); for (let k = 0; k < 12 && lcd(b) !== 'APRS    '; k++) keys(b, 'm'); keys(b, 's'); }

/* ses kaydını yayınlara (50 ms'den uzun sessizlikle ayrılan parçalar) bölüp her birini ayrı çöz */
function coz(L) {
  const out = []; let st = 0;
  const parca = g => { for (const f of AFSK.decode(g, FCLK)) out.push((f.fcsOk ? '' : '[FCS] ') + f.text); };
  for (let k = 2; k < L.length; k += 2) if (L[k] - L[k - 2] > FCLK * 0.05) { parca(L.slice(st, k)); st = k; }
  if (st < L.length) parca(L.slice(st));
  return out;
}
/* bir telsiz + yardımcılar */
function istasyon(b) {
  const T = { b, seri: [] };
  const ub = b.uartByte.bind(b); b.uartByte = (n, v) => { if (n === 0) T.seri.push(v); return ub(n, v); };
  T.kalan = '';      /* yarım kalan satır bir sonraki okumaya */
  T.satirlar = () => { const s = T.kalan + String.fromCharCode(...T.seri); T.seri = []; const p = s.split('\r\n'); T.kalan = p.pop(); return p.filter(Boolean); };
  T.kayit = () => { const log = [], push = b.pushAudio; b.pushAudio = (buf, v) => { if (buf === b.audio.ta1) log.push(b.now, v); push.call(b, buf, v); };
    return () => { b.pushAudio = push; return coz(log); }; };
  T.yaz = t => b.serialIn(Array.from(t, c => c.charCodeAt(0)));
  T.duyur = (text, ortada) => { const e = AFSK.edges(AFSK.encode(text), {}), t = b.now, sure = e[e.length - 1];
    b.selIn.setEdges(e.map(x => t + Math.round(x * FCLK))); b.inputs.P5 |= 0x80;
    if (ortada) { b.run(FCLK * sure * 0.5); ortada(); b.run(FCLK * (sure * 0.5 + 0.05)); } else b.run(FCLK * (sure + 0.05));
    b.inputs.P5 &= ~0x80; };
  /* satır gönder, sn saniye çalıştır: { tx: çözülen paketler, cevap: TX: cevapları, ig: diğer seri satırları } */
  T.yolla = (satir, sn) => { T.satirlar(); const bitir = T.kayit(); T.yaz(satir); b.run(FCLK * (sn || 4)); const tx = bitir(), s = T.satirlar();
    return { tx, cevap: s.filter(x => x.startsWith('TX:')), ig: s.filter(x => !x.startsWith('TX:')) }; };
  return T;
}
const BAS = 'TA2APL-10>APIZCI,WIDE2-1:';
const temiz = r => r.every(x => !x.startsWith('[FCS]'));
const J = x => JSON.stringify(x);

const b=radio(ee=>{
  P.aprsSet(ee,{cagri:'TA1FM-11',enlem:'4058.61N',boylam:'02730.52E',yorum:'TEST',tablo:'I',kod:'#',aralik:0});
  P.aprsAyarSet(ee,{tr:false,dg:false,ig:true});
});
const screens=[];
for(let k=0;k<80;k++){
 b.run(FCLK/10);
 const s=lcd(b); if(s!==screens[screens.length-1])screens.push(s);
}
const ix=screens.indexOf(' DERMAN ');
check('LCD DERMAN > AT V0-42',ix>=0&&screens[ix+1]==='AT V0-42', screens.join('|'));
for(let k=0;k<12&&lcd(b)!=='APRS    ';k++)keys(b,'m');
keys(b,'s');
check('APRS',/APRS/.test(lcd(b)),lcd(b));
const S=istasyon(b),raw='TA1FM-8>APRS,TA1FM-11*:>SIM TEST';

S.satirlar();keys(b,'0');
check('0 requests IP, ESP absent',S.satirlar().includes('IP?') && lcd(b)==='APRS AKT',lcd(b));
const ip=(data,display)=>{S.yaz('\r\nIP:'+data+'\r\n');b.run(FCLK*.25);check(data,lcd(b)===display,lcd(b))};
ip('KKLMKKKK','  IP    ');
ip('BJCKBGI'+'N','192 168-');
ip('AABKBGEK','001 164 ');
b.run(FCLK*4);check('return',lcd(b)==='APRS AKT',lcd(b));
ip('OOKKKKKK','WIFI YOK');
b.run(FCLK*4);
ip('AAA','APRS AKT');
ip('AAAAAAAAA','APRS AKT');
ip('ZZZZZZZZ','APRS AKT');
S.yaz('\r\nIP:ABC\r\n');
keys(b,'9');check('short 9 no request',!S.satirlar().includes('PW?'),lcd(b));
b.keypad.press(KP.indexOf('9'),true,b);b.run(FCLK*2.4);b.keypad.press(KP.indexOf('9'),false,b);b.run(FCLK*.4);
check('long 9',S.satirlar().filter(x=>x==='PW?').length===1,lcd(b));
const pw=s=>Array.from(s.padEnd(4,' '),(c,i)=>c.charCodeAt(0)|(i===0?128:0)).flatMap(n=>[String.fromCharCode(65+(n>>4)),String.fromCharCode(65+(n&15))]).join('');
ip(pw('PNL'),'PNL     ');ip('BCDEFGHI','12345678');ip('JAKKKKKK','90      ');ip(pw('AP'),'AP      ');ip(pw('KCK'),'KCK     ');ip(pw('ABC'),'ABC     ');
b.run(FCLK*4);
S.satirlar(); b.analog[5]=0xa5; S.duyur('TA1FM-8>APRS:>RSSI TEST'); b.run(FCLK*.5);
const rs=S.satirlar();check('RSSI frame',rs.includes('R:A5')&&rs.includes('TA1FM-8>APRS:>RSSI TEST'),JSON.stringify(rs));
const frame=Buffer.from(AFSK.encode(raw).slice(0,-2)).toString('hex').toUpperCase();
let r=S.yolla('TXR:'+frame+'\r\n');
check('TXR',r.tx.length===1&&r.tx[0]===raw&&r.cevap[0]==='TX:OK',J(r));
r=S.yolla('TX:>TEST\r\n');
check('TX',r.tx.length===1&&r.tx[0].startsWith('TA1FM-11>')&&r.cevap[0]==='TX:OK',J(r));
process.exit(fails?1:0);
