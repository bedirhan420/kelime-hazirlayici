# Kelime · cihaz yazılımı (1. aşama)

ESP32-S3 N16R8 + 2,4" ST7789 ekran + EC11 encoder + SD kart + 3 buton.
Kitaplar [Kitap Hazırlayıcı](../README.md) ile hazırlanır; cihaz kelimeleri tek tek gösterir.

![ekranlar](onizleme/ekranlar.png)

## Bağlantılar

| Parça | Parça pini | ESP32-S3 |
|---|---|---|
| **Ekran** | VCC | **5V** (modülde regülatör var; 3V3 ile ekran açılmıyor) |
| | GND | GND |
| | SCL / SCK | 12 |
| | SDA / MOSI | 11 |
| | CS | 10 |
| | DC | 9 |
| | RES / RST | 8 |
| | BL / BLK | 7 |
| **SD modülü** | VCC | **5V** |
| | GND | GND |
| | SCK | 12 (ekranla ortak) |
| | MOSI | 11 (ekranla ortak) |
| | MISO | 13 |
| | CS | 14 |
| **Encoder** (ekran modülünde) | A | 4 |
| | B | 5 |
| | PUSH | 6 |
| **K0 tuşu** (ekran modülünde, Menü ile aynı) | K0 | 18 |
| **Butonlar** (bir bacak pine, çaprazdaki bacak GND'ye) | Geri | 15 |
| | Alıntı | 16 |
| | Menü | 17 |

Butonlara direnç gerekmez, yazılım içteki pull-up dirençlerini açar.

## Yükleme (Mac, PlatformIO)

1. VS Code'da **File → Open Folder** ile bu `cihaz` klasörünü aç.
2. Kartı **"USB"** yazan soketten bağla.
3. Alttaki mavi çubukta **→ (Upload)** düğmesine bas. İlk derleme araçları indirdiği için birkaç dakika sürer.
4. Yükleme takılırsa: karttaki **BOOT** düğmesini basılı tut, **RST**'ye bas ve bırak, BOOT'u bırak, tekrar yükle.

Seri ekran (hata ayıklama): alttaki **🔌 (Monitor)** düğmesi, 115200.

## SD kart

```
/kitaplar/Sapiens/kitap.json
/kitaplar/Sapiens/bolum01.txt …
/alintilar.txt          ← cihaz yazar
```

Hazırlayıcıdan indirdiğin ZIP'i aç, içindeki klasörü kartın `kitaplar` klasörüne kopyala. Kart FAT32 olmalı.

## Kullanım

| | Okurken | Dururken | Menüde |
|---|---|---|---|
| **Encoder çevir** | hız ±10 kelime/dk | kelime kelime ileri/geri | seç / değeri değiştir |
| **Encoder bas** | durdur | başlat | aç / değiştir |
| **Geri** | cümle başına (uzun: paragraf başına) | aynı | — |
| **Alıntı** | cümleyi `/alintilar.txt`'ye kaydet | aynı | — |
| **Menü** ya da **K0** | menüyü aç | menüyü aç | geri |

- İlerleme her kitabın klasöründeki `ilerleme.txt`'ye kaydedilir. Cihaz açılınca son kitaptan devam eder.
- Durdurunca altta cümlenin geri kalanı görünür.
- Kelimenin kökü beyaz, ekleri soluk, odak harfi kırmızı. Gözün hep kırmızı harfe bakar, kelime ona göre hizalanır.
- Noktalama, uzun ve nadir kelimelerde süre kendiliğinden uzar (hazırlayıcı hesaplar).

## Sorun giderme

**Test ekranı:** cihazı **Menü**'ye basılı tutarak aç ya da **Menü → Ekran ve buton testi**. Renk şeritleri, encoder sayacı, butonlar ve SD kart durumu görünür. Çıkmak için Menü'ye uzun bas.

| Belirti | Çözüm (`platformio.ini`) |
|---|---|
| Zemin beyaz, renkler ters | `-DTFT_INVERSION_ON=1` satırının başına `;` koy |
| Kırmızı ile mavi yer değiştirmiş | `; -DTFT_RGB_ORDER=TFT_BGR` satırındaki `;` işaretini kaldır |
| Görüntü baş aşağı | `src/ekran.cpp` içinde `setRotation(1)` → `setRotation(3)` |
| Encoder ters dönüyor | `-DENCODER_TERS=1` |
| Encoder bir tıkta iki adım atıyor | `-DENCODER_ADIM=2` |
| Ekran beyaz kalıyor | Kabloları kontrol et: CS 10, DC 9, RST 8, SCK 12, MOSI 11 |
| "SD kart okunamadı" | Kart FAT32 mi? SD modülü VCC'si 5V'ta mı? CS 14, MISO 13 |

## Geliştirme

- `araclar/font_uret.py`: Türkçe karakterli fontları üretir (`src/fontlar.h`). Font: Atkinson Hyperlegible Next (OFL).
- `araclar/onizleme.py`: ekranın bilgisayarda önizlemesi (`onizleme/`).
- Her gönderimde GitHub derler (`.github/workflows/cihaz.yml`); derlenmiş dosya Actions sayfasında.
