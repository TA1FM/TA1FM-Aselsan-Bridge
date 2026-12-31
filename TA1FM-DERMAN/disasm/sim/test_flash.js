// Only uses an in-memory M37732 model. No physical serial device.
const fs=require('fs'),B=require('./board.js'),V=require('./radio_view.js'),U=require('./updater.js');
const {Board,parseHex,FCLK}=B;
const base=parseHex(fs.readFileSync('../../YA4000S.HEX','utf8'));
const next=parseHex(fs.readFileSync(process.argv[2],'utf8'));
const b=new Board(base),ee=B.defaultEeprom();B.eeFixSums(ee);b.eeprom.mem.set(ee);
b.run(FCLK*2.6);
const u=new U.FlashUpdater(b,next,{verify:true});
while(!u.done && b.now<FCLK*600){b.run(FCLK*.01);u.tick()}
if(!u.done||u.error)throw Error(u.error||'timeout');
const font=V.buildFont(b.rom);
const seen=[];
for(let i=0;i<85;i++){b.run(FCLK*.1);const t=V.decodeLcd(b,font).text;if(seen.at(-1)!==t)seen.push(t)}
console.log('Simulator flash',u.log.slice(-1)[0],seen);
if(!seen.includes(' DERMAN ')||!seen.includes('AT V0-42'))throw Error('Boot test failed');
