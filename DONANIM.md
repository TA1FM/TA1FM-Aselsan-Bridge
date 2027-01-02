# Donanım ve pin bağlantıları

**TA1FM Aselsan Bridge · ASELSAN 4021 · ESP32-WROOM 30 pin / 4 MB**

[Kurulum ve kullanım](KILAVUZ.md) · [Ana sayfa](README.md) · [LED ayarlarına geç](#ledler)

İlk deneme için ESP32, USB beslemesi ve bir MAX3232 modülü yeterli. Telsizin çözdüğü paketler seri porttan gelir. ESP32'nin ayrıca ses üzerinden paket çözmesi için GPIO34 devresini ekleyin. Susturma ve LED bağlantıları isteğe bağlıdır.

> [!CAUTION]
> Montajı enerji kesikken yapın. OPTION numaraları telsizin konnektörüne, GPIO numaraları kart üzerindeki baskıya aittir. Lehim tarafında görünüm aynalanabilir. Fişteki numaraları kontrol edin. RS-232, 5 V veya 13,2 V hatlarını doğrudan GPIO'lara bağlamayın.

## 1. Bağlantı tablosu

| 4021 OPTION | Yön ve işlev | Aradaki devre | ESP32 üzerinde |
|---|---|---|---|
| 1 | Ortak eksi | Tüm devrelerin GND hattı | GND |
| 7 · TX Veri | Telsizden ESP'ye | MAX3232 R1IN → R1OUT | GPIO16 / RX2 |
| 15 · RX Veri | ESP'den telsize | MAX3232 T1OUT ← T1IN | GPIO17 / TX2 |
| 4 · Ses | Telsizden AFSK ses | 100 nF ve 3 × 10 kΩ | GPIO34 / ADC1_CH6 |
| 10 · SQL | Susturma bilgisi | Aktif düşük, 10 kΩ ile 3V3'e çekme | GPIO35 |
| +13,2 V çıkış | İsteğe bağlı besleme | Mini360 çıkışı 5,0 V | Kartın 5 V giriş pini |
| — | MAX3232 modül beslemesi | VCC | 3V3 |
| — | Güç / Wi-Fi / RX / TX | Her LED için ayrı 470 Ω | 18 / 19 / 21 / 22 |
| — | APRS-IS LED’i (isteğe bağlı) | 470 Ω seri direnç | GPIO23 |

**Besleme pininin numarası teyit edilmedi.** OPTION 1'e göre pozitif gerilimi ölçün ve çıkışın besleme için ayrıldığını servis kılavuzundan doğrulayın. Emin değilseniz ESP32'yi USB'den besleyin. Diğer OPTION uçlarını bu proje için boş bırakın. 4025 veya farklı kartlarda aynı pin dizilimini varsaymayın.

## 2. Ana devre · MAX3232 modülü

![MAX3232 ve Mini360 ana bağlantı şeması](images/01_MAX3232_Mini360.png)

[Vektörel şemayı aç (SVG)](images/01_MAX3232_Mini360.svg)

3,3 V ile çalışan RS-232 ↔ UART modülü seçin. Aynı kanalın giriş ve çıkışlarını kullanın. Aşağıdaki oklar veri yönünü gösterir.

```mermaid
flowchart LR
  A["OPTION 7 · TX"] --> B["R1IN → R1OUT"] --> C["GPIO16 · RX2"]
  D["GPIO17 · TX2"] --> E["T1IN → T1OUT"] --> F["OPTION 15 · RX"]
  G["ESP32 3V3"] --> H["MAX3232 VCC"]
  I["OPTION 1"] --- J["MAX3232 GND"] --- K["ESP32 GND"]
  classDef rx fill:#093f48,color:#fff,stroke:#35d7c7
  classDef tx fill:#54320c,color:#fff,stroke:#ffbf56
  classDef power fill:#502035,color:#fff,stroke:#ff889a
  class A,B,C rx
  class D,E,F tx
  class G,H power
```

| Modül tarafı | Uç | Bağlanacağı yer |
|---|---|---|
| RS-232 | R1IN | OPTION 7 |
| RS-232 | T1OUT | OPTION 15 |
| TTL | R1OUT | ESP32 GPIO16 |
| TTL | T1IN | ESP32 GPIO17 |
| Besleme | VCC ve GND | ESP32 3V3 ve GND |

Modüllerde TX/RX baskıları farklı yönleri ifade edebilir. Modül şemasında **TTL çıkışı** GPIO16'ya, **TTL girişi** GPIO17'ye gider. DB9 bacak numaralarını OPTION numaralarıyla karıştırmayın. Hazır modülde şarj pompası kondansatörleri genellikle takılıdır.

## 3. Besleme · Mini360

```mermaid
flowchart LR
  A["Doğrulanmış +13,2 V"] --> B["Mini360 IN+"] 
  C["OPTION 1 · GND"] --- D["IN− / OUT−"] --- E["Ortak GND"]
  B --> F["OUT+ · 5,0 V"] --> G["ESP32 5V / uygun VIN"]
  G --> H["Kartın 3V3 çıkışı"] --> I["MAX3232 VCC"]
  style A fill:#85243b,color:#fff
  style F fill:#915411,color:#fff
  style I fill:#116052,color:#fff
```

1. ESP32 ve dönüştürücü modülünü çıkıştan ayırın. Mini360 giriş polaritesini kontrol edin.
2. Multimetreyi DC voltaja alın. Siyah prob OUT−, kırmızı prob OUT+ üzerinde olacak şekilde çıkışı **5,0 V** ayarlayın.
3. Enerjiyi kesin. Çıkışı kartın 5 V kabul ettiği doğrulanmış girişine bağlayın. 3V3 pinine 5 V vermeyin.
4. Yük altında çıkışı tekrar ölçün. USB ile programlarken harici 5 V'u ayırın. Telsiz, ESP32 ve dönüştürücü aynı GND'yi paylaşmalıdır.

## 4. AFSK ses girişi · GPIO34

![AFSK ses girişi ve SQL bağlantı şeması](images/02_AFSK_SQL.png)

[Vektörel şemayı aç (SVG)](images/02_AFSK_SQL.svg)

| Parça | Bir uç | Diğer uç |
|---|---|---|
| C1 · 100 nF kutupsuz | OPTION 4 ses | R1 girişi |
| R1 · 10 kΩ seri | C1 çıkışı | GPIO34 |
| R2 · 10 kΩ | 3V3 | GPIO34 |
| R3 · 10 kΩ | GPIO34 | GND |

```mermaid
flowchart LR
 A["OPTION 4"] --- B["100 nF"] --- C["10 kΩ"] --- N(("●")) --- D["GPIO34"]
 V["3V3"] --- R["10 kΩ"] --- N
 N --- S["10 kΩ"] --- G["GND"]
 style D fill:#075a57,color:#fff
 style N fill:#f2b84c,color:#111
 style V fill:#80203b,color:#fff
```

Sarı nokta üç direncin GPIO34'te birleştiği yerdir. Seri kondansatör ile R1'in sırası değişebilir. İki eşit direnç girişin dinlenme seviyesini yaklaşık 1,65 V'a taşır. **Ayarlar → AFSK ve Ses → Seviyeyi ölç** ile kontrol edin. Örnek cihazda ortalama 1672 mV ölçüldü. Sesin RMS değeri gelen sinyale göre değişir.

## 5. Susturma · GPIO35

OPTION 10 ile GPIO35'i bağlamadan önce çıkışın açık kolektör ve 3,3 V uyumlu olduğunu doğrulayın. GPIO35 ile 3V3 arasına bir adet 10 kΩ bağlayın. Bu direnç sinyal yoluna seri girmez. Çıkış yüksek gerilim sürüyorsa yalnızca çekme direnci koruma sağlamaz.

- Yaklaşık 3,3 V → susturma kapalı.
- Yaklaşık 0 V → susturma açık. Panel son aktiviteyi yaklaşık 3 saniye gösterir.
- SQL bağlı olmasa da AFSK çözücü çalışır. Boşta kalan girişin durumuna güvenmeyin.

<a id="ledler"></a>
## 6. LED bağlantıları · Dört veya beş LED

**Ayarlar → Sistem → LED'ler** bölümünde aşağıdaki değerleri girin. “Önerilen pinler” düğmesi farklı GPIO değerleri doldurur. Bu montajda değerleri elle yazın, kaydedin ve “LED'leri sına” düğmesine basın.

| Gösterge | GPIO | Örnek renk | Ters | Ne zaman yanar? |
|---|---|---|---|---|
| Güç | 18 | 🔴 Kırmızı | Kapalı | Yazılım çalışırken sabit, BOOT basılıyken hızlı yanıp söner |
| Wi-Fi | 19 | 🔵 Mavi | Kapalı | Bağlıyken sabit, kurulum ağında yanıp söner |
| APRS-IS | **23** (isteğe bağlı) | 🟠 Turuncu | Kapalı | APRS-IS bağlantısı doğrulandığında sabit yanar |
| RX | 21 | 🟢 Yeşil | Kapalı | RF alımında 0,5 sn, başarılı AFSK → APRS-IS aktarımında 1 sn |
| TX | 22 | 🟡 Sarı | Kapalı | APRS-IS gönderiminde kısa, telsiz RF gönderiminde uzun |

```mermaid
flowchart LR
 A["GPIO18"] --- B["470 Ω"] --- C["Güç · + LED −"] --- G["GND"]
 D["GPIO19"] --- E["470 Ω"] --- F["Wi-Fi · + LED −"] --- G
 H["GPIO21"] --- I["470 Ω"] --- J["RX · + LED −"] --- G
 K["GPIO22"] --- L["470 Ω"] --- M["TX · + LED −"] --- G
 style C fill:#ae2541,color:#fff
 style F fill:#1852a1,color:#fff
 style J fill:#14714b,color:#fff
 N["GPIO23 · isteğe bağlı"] --- O["470 Ω"] --- P["APRS-IS · + LED −"] --- G
 style P fill:#ed8724,color:#111
 style M fill:#efbc36,color:#111
```

TA1FM örnek cihazında dört LED takılıdır. Beşinci LED için GPIO23 boşsa GPIO23 → 470 Ω → LED anot (+), LED katot (−) → GND bağlantısını yapın. Panelde APRS-IS alanına 23 girin. Bu LED’i takmıyorsanız alanı boş bırakın.

Her LED için ayrı 470 Ω seri direnç kullanın. 330 Ω da kullanılabilir. Uzun bacak anot (+), kısa bacak veya gövdedeki düz kenar katot (−) tarafıdır. Renkleri istediğiniz gibi seçebilirsiniz. Kart üzerindeki GPIO2 LED'i ve BOOT (GPIO0) için ek kablo gerekmez.

## 7. Alternatif devre · MAX232N (DIP-16, 5 V)

![MAX232N alternatif bağlantı şeması](images/03_MAX232N.png)

[Vektörel şemayı aç (SVG)](images/03_MAX232N.svg)

Bu bölüm yalnızca MAX3232 modülü yerine MAX232N kullananlar içindir. İkisini aynı veri hatlarına birlikte bağlamayın. Entegreye üstten bakarken çentik yukarıdaysa sol üst 1, sol alt 8, sağ alt 9, sağ üst 16'dır.

```mermaid
flowchart LR
 A["OPTION 7"] --> B["13 R1IN → 12 R1OUT"] --> R["1 kΩ"] --> N(("●")) --> C["GPIO16 RX"]
 N --- T["2 kΩ"] --- G["GND"]
 D["GPIO17 TX"] --> E["11 T1IN → 14 T1OUT"] --> F["OPTION 15"]
 V["5 V"] --> P["16 VCC"]
 G --- Q["15 GND"]
 style N fill:#ffc554,color:#111
 style V fill:#99253b,color:#fff
 style C fill:#075a57,color:#fff
 style D fill:#704909,color:#fff
```

| MAX232N pini | Bağlantı |
|---|---|
| 1 C1+ ve 3 C1− | 1 µF, artı 1'e, eksi 3'e |
| 4 C2+ ve 5 C2− | 1 µF, artı 4'e, eksi 5'e |
| 2 V+ | 1 µF artısı pin 2, eksisi GND |
| 6 V− | 1 µF artısı **GND**, eksisi **pin 6** |
| 7, 8, 9, 10 | İkinci kanal bu projede kullanılmaz. Çıkışları boş bırakın. |
| 11 T1IN | GPIO17 |
| 12 R1OUT | Gerilim bölücü üzerinden GPIO16 |
| 13 R1IN | OPTION 7 |
| 14 T1OUT | OPTION 15 |
| 15 GND | Ortak GND |
| 16 VCC | Regüle 5 V. Pin 16 ile 15 arasına entegreye yakın besleme kondansatörü yerleştirin. |

**Gerilim bölücü** için pin 12 ile birleşim noktası arasına 1 kΩ, birleşim noktası ile GND arasına 2 kΩ bağlayın. 2 kΩ için iki adet 1 kΩ seri kullanılabilir. GPIO16 yalnızca birleşim noktasına bağlanır. Regüle 5,0 V girişte teorik çıkış 3,33 V'tur. ESP32'yi bağlamadan önce boşta yüksek seviyeyi ölçün. Örnek devrede 3,1 V görüldü.

Dört adet 1 µF / 50 V elektrolitik kullanılabilir. Besleme için üreticinin örnek devresindeki 1 µF bypass kondansatörünü kullanın. Ek olarak 100 nF seramik paralel bağlanabilir. Entegrenizin tam modeline göre [TI MAX232 veri sayfasını](https://www.ti.com/lit/ds/symlink/max232.pdf) kontrol edin. [MAX3232 veri sayfası](https://www.ti.com/lit/ds/symlink/max3232.pdf).

## 8. Alışveriş ve ilk çalıştırma kontrolü

| Adet | Parça |
|---|---|
| 1 | ESP32-WROOM 30 pin 4 MB, veri taşıyan USB kablosu |
| 1 | 3,3 V uyumlu MAX3232 modülü veya yukarıdaki MAX232N devresi |
| 1 | OPTION fişi ve uygun kablo |
| 1 | Telsizden besleme için Mini360 |
| 3 + 1 | Ses için üç, SQL için bir adet 10 kΩ |
| 1 | Ses için 100 nF kutupsuz kondansatör |
| 4 veya 5 takım | Her gösterge için bir LED ve bir 470 Ω direnç |

1. Enerjisizken GND sürekliliğini ve besleme hatlarında kısa devre olmadığını kontrol edin.
2. Beslemeyi ölçün. MAX232N kullanıyorsanız siyah probu pin 15'e sabitleyin. Pin 16 yaklaşık +5 V, pin 2 pozitif, pin 6 negatif olmalıdır. Örnek devrede pin 2 +9,4 V ve pin 6 −8,9 V ölçüldü. Bunlar GPIO seviyeleri değildir.
3. **Telsiz** sekmesinde RX 16, TX 17 seçin. Seri bağlantı 9600 baud, 8N1. Önce “Bağlantıyı sına”, ardından “Telsizden oku” ile doğrulayın.
4. Telsizin APRS ekranında IG açıkken gelen paketleri izleyin. İlk denemede DG ve TR kapalı kalabilir. AFSK ve Ses bölümündeki “yalnız ESP” sayacı ek çözülen paketleri gösterir.
5. LED testini çalıştırın. Kabloları ve beslemeyi doğruladıktan sonra kutuyu kapatın.

| Belirti | İlk kontrol |
|---|---|
| Telsizden oku yanıt vermiyor | Ortak GND, OPTION 7 ve 15 yönü, dönüştürücü beslemesi |
| Paket geliyor ama komut gitmiyor | GPIO17 → T1IN → T1OUT → OPTION 15 |
| Telsiz okunuyor ama seri paket yok | APRS ekranı ve IG seçimi |
| Ses ortalaması sıfıra veya 3,3 V'a yakın | GPIO34'teki iki adet 10 kΩ ve ortak GND |
| SQL hep kapalı | OPTION 10 çıkış türü, harici çekme direnci ve aktif düşük seviyesi |
| LED yanmıyor | GPIO alanı, polarite, direnç, Ters ayarı ve Kaydet |
| TX LED yandı ama RF duyulmadı | Kısa yanma APRS-IS trafiği de olabilir. Paket günlüğünde RF TX sonucuna bakın. |
