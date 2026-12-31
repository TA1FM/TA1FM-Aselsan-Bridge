"""TA1FM-DERMAN STABLE. Yerel derleme ve doğrulama. Seri port açılmaz."""
from pathlib import Path
import sys,os,hashlib,tempfile,json
root=Path(__file__).resolve().parent
os.chdir(root)
sys.dont_write_bytecode=True
sys.path.insert(0,str(root/'disasm/tools'))
import yama
name='TA1FM-DERMAN_V0-42_STABLE'
def check(cond,msg):
    if not cond: raise SystemExit(msg)
def digest(b):return hashlib.sha256(b).hexdigest()
def image(m):return bytes(m.get(i,255) for i in range(131072))
def load(path):
    records,mem,eol=yama.read_srec(str(path))
    for line in records:
        b=bytes.fromhex(line[2:])
        check(len(b)==1+b[0] and sum(b)%256==255,'S-record hatasi: '+str(path))
    return records,mem,eol
records,base,eol=load('YA4000S.HEX')
out=root/'CIKTI'
out.mkdir(exist_ok=True)
with tempfile.TemporaryDirectory(dir=out) as t:
    temp=Path(t)
    listing=temp/(name+'.lst')
    mem,report=yama.patch(base,['ozel_firmware/ornekler/frekans_yatolye.asm'],str(listing))
    data=image(mem)
    cfg='ozel_firmware/surum.json'
    meta=json.loads(Path(cfg).read_text(encoding='utf-8'))
    sig=digest(data[8192:65536]+data[65664:])[:16]
    check(sig==meta['kayitlar'][name+'.HEX']['imza'],'STABLE kaynak imzasi degisti.')
    version=yama.stamp_header(mem,cfg,name+'.HEX')
    total=yama.rom_sum(mem)
    mem[65539],mem[65540]=divmod(total,256)
    result=image(mem)
    check(result[0x12040:0x12048]==b' DERMAN ','LCD metni hatali')
    check(result[65536:65539]==b'V\0\x2a' and result[65545:65547]==b'AT','Surum hatali')
    check(result[65549:].startswith(b'TA1FM-DERMAN STABLE'),'Kimlik hatali')
    check(digest(result)=='3b926de0c0eddcd4dac5c83ef89447e8697f49ec25fa79581189acbc57213872','STABLE BIN degisti')
    hx=temp/(name+'.HEX')
    yama.write_srec(records,mem,str(hx),eol)
    check(image(load(hx)[1])==result,'HEX/BIN uyusmuyor')
    (temp/(name+'.bin')).write_bytes(result)
    (temp/'SHA256.txt').write_text(''.join(digest(p.read_bytes())+'  '+p.name+'\n' for p in sorted(temp.iterdir()) if p.suffix in ('.bin','.HEX')),encoding='ascii')
    for p in temp.iterdir():os.replace(p,out/p.name)
    print(version,'ROM %04X'%total)
    print('OK',len(result),'bytes, SHA256',digest(result))
    sim=root/'disasm/sim/firmware.js'
    content='window.FIRMWARE_HEX='+json.dumps({hx.name:(out/hx.name).read_text(encoding='ascii')})+';\n'
    content+='window.FIRMWARE_TIME='+json.dumps({hx.name:version})+';\n'
    sim.write_text(content,encoding='utf8')
