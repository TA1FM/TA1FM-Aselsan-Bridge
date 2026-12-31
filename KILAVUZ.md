# Kurulum ve kullanım kılavuzu

[Donanım ve pin bağlantıları · MAX3232, MAX232N, ses, SQL ve LED şemaları](DONANIM.md)

## 1. ESP32 kurulumu

İlk denemeyi telsizden ayırdığınız klasik ESP32 WROOM 4 MB kart ve veri taşıyan USB kablosuyla yapın. S3 ve C3 bu dosyayla uyumlu değildir. Mevcut ayarlarınızı Sistem bölümünden JSON olarak indirin. Parolalar yedeğe dahil değildir.

[Web Flasher](https://ta1fm.github.io/TA1FM-Aselsan-Bridge/) sayfasını bilgisayarda Chrome veya Edge ile açın. Seri monitörü kapatın, kurulum düğmesine basın, kartın seri portunu seçin ve Install adımını onaylayın. 4 MB birleşik dosya mevcut ayarları siler. Bağlanamazsa bağlantı kurulurken BOOT tuşunu basılı tutup bağlantı kurulunca bırakın. Kurulum tamamlanana kadar kabloyu çekmeyin.

Mevcut cihazda aynı Minimal SPIFFS düzeni varsa Ayarlar → Sistem → ESP32 güncelleme üzerinden AselsanBridge.ino.bin kullanın. Sonrasında Ctrl+F5 ile yenileyin.

## 2. İlk bağlantı

TA1FM-Bridge-XXXX ağına bağlanıp http://192.168.4.1 adresini açın. İlk kurulumda kullanıcı adı admin, yönetici ve kurulum ağı parolası 1234567890. İkisini de Sistem sayfasından değiştirin. Paneli yalnızca güvenilen yerel ağda kullanın. İnternete port açmayın. Telsize fiziksel erişimi olanlar APRS ekranında 9 tuşuna 3 saniye basarak parolaları görebilir.

Wi-Fi ağını kaydedin. Yeniden başladıktan sonra IP adresini seri monitörden (115200) veya bağlı AT V0-42 telsizin APRS ekranında 0 tuşuyla öğrenin. Bağlantı kurulamazsa yaklaşık 20 saniye sonra kurulum ağı açılır.

## 3. Bağlantılar

Enerjiyi keserek çalışın. Konnektör yönünü ve modelinizi doğrulayın. ESP32 GPIO girişlerine RS-232 veya 5 V uygulamayın.

| 4021 OPTION | Seviye dönüştürücü / devre | ESP32 |
|---|---|---|
| 7 TX | 3,3 V MAX3232 R1IN → R1OUT | GPIO16 RX |
| 15 RX | MAX3232 T1OUT ← T1IN | GPIO17 TX |
| 1 GND | Ortak GND | GND |
| 4 ses | 100 nF ve 10 kΩ seri | GPIO34 |
| 10 susturma | Yalnızca 3,3 V uyumlu aktif düşük çıkış doğrulandıysa | GPIO35, 3,3 V’a 10 kΩ pull-up |

GPIO34 ile 3,3 V arasına ve GPIO34 ile GND arasına ayrı ayrı 10 kΩ bağlayın. Durgun DC seviyesi yaklaşık 1,65 V olmalı. Susturma isteğe bağlıdır. 5 V MAX232N kullanıyorsanız alıcı çıkışını ESP32 için 3,3 V seviyesine dönüştürün. Kartın beslemesine doğrudan 13,2 V vermeyin.

## 4. İlk paket ve kullanım

Önce Genel → TNC2 testi ile örnek paketi yerel olarak çözün. Telsiz sekmesinde 9600 8N1, RX16 ve TX17 bağlantısını sınayın. Telsizden oku ile IG durumunu kontrol edin. IG seri paket çıkışını açar. DG tekrarlama, TR konum yayını yapabilir. Önce yalnız dinleyin. RF yayını için geçerli yetki, çağrı işareti ve uygun frekans kullanın.

- Genel bölümünde kendi çağrınızı, başka cihazın kullanmadığı bir SSID ve konumunuzu girin. APRS-IS bağlantısının doğrulandığını kontrol edin. Her kartı kendi düğmesiyle kaydedin.
- AFSK ve Ses bölümünde seviyeyi ölçün. Çözücüyü açıp paket günlüğünü kontrol edin. WAV kaydı sırasında paket kaçabilir. ESP digi için telsizde IG ve DG açık, çağrı işaretleri uyumlu olmalıdır.
- Mesajlar ekranında alıcının SSID dahil çağrısını ve kanalı seçin. TX OK telsizin komutu kabul ettiğini, ACK alıcının onayını gösterir.
- Telsiz kanal ve APRS ayarları aynı EEPROM taslağını kullanır. Önce EEPROM yedeğini indirin. Telsiz yazılımı ayrı bir yedektir. Yazarken enerjiyi kesmeyin.
- Telsiz üzerinden 0 (sıfır) tuşuna basarsanız Esp32 nin IP adresini telsiz ekranında görüntüler.
- Telsiz üzerinden 9 (dokuz) tuşuna 3sn basılı tutarsanız panel ve AP şifrelerini sırayla Telsiz ekranında görüntüler.
- Esp32 kartı üzerindeki BOOT tuşuyla sıfırlama son çaredir. Cihaz çalışırken 8 saniye basılı tutmak tüm ESP ayarlarını siler.
- Tuş ile IP ve Şifre gösterimi için "APRS AKT" açık olmalıdır.
- Telsiz kullanımı bilgileri için [AselsanTelsiz_KULLANIM_KILAVUZU.pdf](pdf/AselsanTelsiz_KULLANIM_KILAVUZU.pdf) ye bakabilirsiniz

## 5. Derleme ve ayrıntılar

ESP32 Arduino çekirdeği 3.3.8, ESP32 Dev Module, 4 MB, Minimal SPIFFS (OTA), PSRAM kapalı. AselsanBridge klasörünü tümüyle koruyun. Windows için DERLE_KONTROL.bat kullanabilirsiniz. Web dosyalarını değiştirdiyseniz önce PANEL_GZIP.bat çalıştırın.

[ESP32 ayrıntıları](AselsanBridge/BASLA.txt) · [Telsiz ve simülatör](TA1FM-DERMAN/BASLA.txt)
