"""Salt okunur TA1FM AT V0-38 karşılaştırması. Seri port veya ağ erişimi yok."""
import sys, hashlib
from pathlib import Path

def main():
    if len(sys.argv)!=2:
        print('Telsizden okunan 128 KiB BIN yedegini YEDEK_KONTROL.bat uzerine surukleyin.')
        return 2
    path=Path(sys.argv[1])
    if not path.is_file() or path.stat().st_size!=131072:
        print('128 KiB BIN gerekli. EEPROM veya HEX dosyasi kullanmayin.')
        return 2
    data=path.read_bytes()
    h=hashlib.sha256(data).hexdigest()
    print('SHA256:',h)
    known={
        'c57bf506d817700c60d86ecb325bbf3cfc6d75e841b7da09b0de213532dec71b':'V0-38 TXR',
        'bcb3ac15634bbbc76ee6512592b06ce48919701c99038f4295118ea53466a700':'V0-39 DEV1',
        '8b5a3e0acaea34d02b6a49de3eff41625bb3fe17e4f935fbfe8769788a68016b':'V0-41 DEV2',
        '403f46f489098869a4e982e9ca0ff5cc6db55dbe8abf6d60202acb4f702b7ff9':'V0-42 DEV3',
        '3b926de0c0eddcd4dac5c83ef89447e8697f49ec25fa79581189acbc57213872':'V0-42 STABLE'}
    if h not in known:
        print('Bilinmeyen BIN. Yukleme yapmayin.')
        return 1
    print('ESLESTI',known[h])
    print('Bu kontrol donanim uyumlulugunu veya yukleme basarisini garanti etmez.')
    return 0
if __name__=='__main__':
    try: sys.exit(main())
    except OSError as error: sys.exit(str(error))
