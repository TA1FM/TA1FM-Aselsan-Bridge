# TA1FM Aselsan Bridge Aprs iGate ,Digi
# Aselsan4000 Aprs & Esp32 Kontrol Panel Köprüsü
**ESP32 1.0.4 STABLE · ASELSAN 4021 AT V0-42 STABLE · Serhat Derman / TA1FM**

144.800 MHz APRS trafiğini web panelinden izleyin. ESP32, telsizin seri çıkışını dinler ve isteğe bağlı olarak ses çıkışından Bell 202 AFSK paketlerini de çözer. İki çözücü aynı paketi aldığında yinelenen kopyayı süzer. AFSK bölümündeki “yalnız ESP” sayacı telsizin kaçırdığı paketleri gösterir.

[Web Flasher USB ile kur](https://ta1fm.github.io/TA1FM-Aselsan-Bridge/) · [Sürümler](https://github.com/TA1FM/TA1FM-Aselsan-Bridge/releases) · [Donanım ve pin bağlantıları](DONANIM.md) · [Kurulum ve kullanım](KILAVUZ.md) · [Ekran görüntüleri](Ekran%20Görüntüleri/)

## Özellikler

- Harita, çevrimdışı radar, son duyulan istasyonlar, paket günlüğü ve tam ekran izleme
- RF → APRS-IS iGate, filtreli mesaj köprüsü, ACK takibi, beacon, status ve nesneler
- Aprs Mesajlaşma
- AFSK çözme, isteğe bağlı bit düzeltme, Telsiz ses çıkışının seviye ölçümü ve uygunluk kontrolü, ses kaydı yapıp indirilmesi
- Üç Wi-Fi profili, kurulum ağı, JSON yedek ve ESP32 OTA güncellemesi
- YM2UDM deprem nesneleri için bildirim ve son 15 kayıt haritada yerinin gösterilmsi.
- Aselsan 4000 serisi Telsize kablosuz panel üzerinden yazılım yükleme.
- Aselsan 4000 serisi telsize kablosuz panel üzerinden kanla yükleme, kanal düzenleme, frekans ve ton bilgisi girme değiştirme.
- Aselsan 4000 serisi telsiz yazılım ve kanal (EEPROM) dosyalarını indirip yedekleme yüklenecek firwareyi test etme
- Aprs igate,digi,tracker modlarını panelden açıp kapatma.
- Telsiz üzerindeki APRS ayarlarını düzenleme ve kaydetme.
- Panel IP adresinin telsiz ekranında göstrimi (telsiz üzerinen 0 tuşukısa basma)
- Panel giriş ve AP şifrelerini telsiz ekranından görüntülenmesi ( telsiz üzerinde 9 tuşu 3sn basılı tut)
- Telsizin çözemediği hatalı paketlerin düzeltilmesi ve aktarımı
- Aprs haritasına Nesne yerleştirme
- RF üzerinden gelen istasyonların bilgi bandında (S-Metre) sinyal seviyesi gösterimi

## Hangi dosyayı kullanmalıyım?

| Dosya | Kullanım |
|---|---|
| AselsanBridge.ino.merged.bin | Klasik ESP32 WROOM 4 MB için USB üzerinden tam kurulum, adres 0x0. Ayarları siler. |
| AselsanBridge.ino.bin | Aynı bölüm düzenindeki kartta ESP32 OTA güncellemesi |
| TA1FM-DERMAN_V0-42_STABLE.bin veya .HEX | Yalnızca uyumlu 4021 telsiz için. Web Flasher bu dosyaları kullanmaz. |

AT V0-42 DEV3 yüklüyse telsizi yeniden programlamanız gerekmez. STABLE dosyasındaki değişiklik kimlik etiketidir. ESP32 sürümü DEV3.2 ile aynı işlevleri korur.

## Kaynaklar ve katkılar

[Furkan Esmeyar / TA1XF](https://github.com/furkanesmeyar/aselsan-igate) · [Barış Dinç / yATOLYE](https://github.com/barisdinc/ASELSAN_4000) · [ESP Web Tools](https://esphome.github.io/esp-web-tools/)

[ESP32 lisansı](AselsanBridge/LICENSE) · [Telsiz lisansı](TA1FM-DERMAN/LICENSE) · [TXR lisansı](TA1FM-DERMAN/LICENSE-TXR.txt)
