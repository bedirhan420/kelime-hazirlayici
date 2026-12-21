# Kelime · Kitap Hazırlayıcı

PDF, EPUB ya da TXT kitabı ESP32 hızlı okuma cihazının SD kart paketine çeviren web sitesi.

**Yaptıkları:**
- Bölümleri, kısımları, dipnotları, sayfa numaralarını, künyeyi ve içindekiler sayfasını kendisi bulur.
- Taranmış kitaplardaki OCR hatalarını onarır.
- Türkçe kökleri **Zemberek tabanlı dil analiziyle** (zeyrek) bulur.
- Sonucu tarayıcıda önizlersin, bölüm adlarını düzeltirsin, paketi ZIP olarak indirirsin.

İstersen Mac uygulaması olarak, istersen kendi bilgisayarında site olarak çalıştırırsın, istersen bir sunucuya koyup her yerden kullanırsın.

---

## 0. Mac uygulaması (en hızlısı)

Kitaplar Mac'inin kendi işlemcisinde işlenir, internete hiçbir şey gönderilmez. Python ya da Poppler kurman gerekmez, hepsi uygulamanın içinde.

1. Deponun **Releases** bölümünden `mac-son` sürümündeki `Kelime-Hazirlayici-mac.dmg` dosyasını indir.
2. DMG'yi aç, **Kelime Hazirlayici** uygulamasını **Applications** klasörüne sürükle.
3. İlk açılışta macOS "geliştirici doğrulanamadı" der, çünkü uygulama Apple'a ücretli olarak imzalatılmadı. **Sistem Ayarları → Gizlilik ve Güvenlik** sayfasının altındaki **Yine de Aç** düğmesine bas. Bu bir kere yapılır.
   Terminal'i tercih edersen: `xattr -dr com.apple.quarantine "/Applications/Kelime Hazirlayici.app"`

Uygulama Apple Silicon (M1 ve sonrası) Mac'ler içindir. Kod `main` dalına her gönderildiğinde GitHub uygulamayı yeniden derler (`.github/workflows/mac.yml`).

Geliştirirken uygulamayı derlemeden açmak için: `pip install -r requirements-masaustu.txt && python masaustu.py`

---

## 1. Kendi bilgisayarında çalıştırma

### Windows

1. **Python 3.10 ya da üstünü** kur: python.org/downloads. Kurulumun ilk ekranında **"Add Python to PATH"** kutusunu işaretle.
2. **Poppler'ı** kur (PDF okumak için):
   - GitHub'da "oschwartz10612/poppler-windows" sayfasından son sürümün zip dosyasını (Release-xx.zip) indir.
   - `C:\poppler` klasörüne aç.
   - Başlat menüsünde "ortam değişkenleri" diye arat. **Path**'e `C:\poppler\Library\bin` yolunu ekle.
3. Proje klasöründeki **`baslat.bat`** dosyasına çift tıkla.
   - İlk açılışta gerekli paketleri kendisi kurar, bu bir iki dakika sürer.
   - Sonra tarayıcıda **http://127.0.0.1:5000** adresi açılır.

Kapatmak için siyah pencerede `Ctrl+C`'ye bas ya da pencereyi kapat.

### macOS / Linux

```sh
# Poppler
brew install poppler                 # macOS
sudo apt install poppler-utils       # Ubuntu / Debian

./baslat.sh
```

### Elle kurulum (her sistemde)

```sh
python -m venv .venv
.venv\Scripts\activate          # Windows
source .venv/bin/activate       # macOS / Linux
pip install -r requirements.txt
python app.py
```

Sayfanın üstündeki yeşil işaretler neyin kurulu olduğunu gösterir:
- **Poppler:** Yoksa PDF açılmaz. EPUB ve TXT yine çalışır.
- **zeyrek:** Yoksa kökler basit tahminle bulunur.
- **pypdf:** Yoksa PDF yer imleri okunmaz, bölümler sayfadan bulunur.

---

## 2. Sunucuya koyma (her yerden erişim)

### Docker ile (en kolayı)

Poppler ve zeyrek imajın içinde gelir:

```sh
docker build -t kelime-hazirlayici .
docker run -p 8000:8000 kelime-hazirlayici
```

Tarayıcıda `http://sunucu-adresi:8000` adresini aç.

### Render, Railway, Fly.io gibi servisler

Projeyi bir GitHub deposuna koy. Servise "Dockerfile ile yayınla" de, `Dockerfile` her şeyi kurar. Servis `PORT` ortam değişkenini kendisi verir, ayrıca bir şey yapman gerekmez.

### Kendi sunucunda (Docker olmadan)

```sh
sudo apt install poppler-utils
pip install -r requirements.txt
gunicorn -w 1 --threads 4 -b 0.0.0.0:8000 --timeout 300 app:app
```

> **Neden tek işçi (`-w 1`)?** Hazırlanan kitap 1 saat boyunca sunucunun belleğinde tutuluyor. Yükleme ve indirme aynı işçiye gitmeli. Çok kullanıcılı bir kurulum gerekirse işleri Redis'te ya da diskte tutacak şekilde genişletilebilir.

**Ayarlar (ortam değişkenleri):**
| Değişken | Varsayılan | Anlamı |
|---|---|---|
| `PORT` | 5000 (yerel), 8000 (Docker) | Dinlenecek port |
| `AZAMI_MB` | 200 | En büyük yüklenebilir dosya (MB) |
| `TARAYICI_ACMA` | boş | `1` yapılırsa `python app.py` tarayıcıyı kendisi açmaz |

---

## 3. Komut satırından kullanma (web sitesi olmadan)

Aynı çekirdek komut satırından da çalışır:

```sh
python -m hazirlayici kitap.pdf
python -m hazirlayici kitap.epub -o E:\kitaplar\sapiens --baslik "Sapiens"
python -m hazirlayici kitap.pdf --sayfa 12-380 --dipnotlari-tut
```

Seçenekler: `--dil tr|en`, `--ekleri-dahil-et`, `--yer-imi-kullanma`, `--onizleme-yok`. Liste için `python -m hazirlayici -h` yaz.

---

## 4. Proje yapısı

```
kelime-hazirlayici/
├── app.py                  Flask web sunucusu ve API
├── masaustu.py             Mac uygulaması: aynı arayüz kendi penceresinde
├── kelime.spec             Mac uygulamasının PyInstaller ayarı
├── .github/workflows/mac.yml  GitHub'da .dmg derleme
├── hazirlayici/
│   ├── cekirdek.py         kitap çözümleme: PDF/EPUB/TXT, temizlik, kökler, paket
│   ├── __init__.py
│   └── __main__.py         komut satırı (python -m hazirlayici)
├── templates/index.html    arayüz
├── static/app.js           yükleme, önizleme, bölüm düzenleme, indirme
├── static/style.css
├── requirements.txt
├── Dockerfile
├── baslat.bat              Windows başlatıcı
└── baslat.sh               macOS/Linux başlatıcı
```

### API

| İstek | Açıklama |
|---|---|
| `GET /api/durum` | Poppler, zeyrek ve pypdf kurulu mu |
| `POST /api/hazirla` | form-data: `dosya`, isteğe bağlı `baslik`, `dil` (oto/tr/en), `sayfa` (12-380), `dipnot`, `ekler`, `yerimi_yok` (1/0). Kitabın özetini ve `id` döner |
| `GET /api/is/<id>/bolum/<n>` | n. bölümün kelime kayıtları (önizleme için) |
| `POST /api/is/<id>/paket` | JSON `{"ad": "...", "bolumler": [{"baslik": "...", "atla": false}, ...]}` → SD kart paketi `.zip` |

---

## 5. Paket biçimi (cihazın okuduğu)

ZIP'in içindeki klasör SD kartta `/kitaplar/` altına kopyalanır.

| Dosya | İçerik |
|---|---|
| `kitap.json` | Kitap adı, dil, bölüm listesi (`dosya`, `baslik`, `kisim`, `kelime`, `atla`) |
| `bolumNN.txt` | Her satırda bir kayıt, sekmeyle ayrılmış |
| `rapor.txt` | Hazırlama raporu |

```
W  kelime  süre_katsayısı×100  kök_uzunluğu     → gösterilecek kelime
H  başlık                                       → ara başlık
S                                               → sahne arası (kısa boş ekran)
```

Cihaz bir kelimeyi şu süre boyunca gösterir: `60000 / hız(k/dk) × katsayı / 100` milisaniye.

---

## 6. Sınırlar

- **Sadece resimden oluşan taranmış PDF'ler** önce OCR'dan geçmeli. Örnek komut: `ocrmypdf -l tur+eng kitap.pdf kitap_ocr.pdf`
- **OCR harf hataları** ("Modern" yerine "M odem") tam düzeltilemez. Şüpheli kelimeler raporda listelenir.
- **DRM'li kitaplar** (Kindle, Google Play Kitaplar, kilitli EPUB) açılamaz.
- **Tablolar, formüller ve şiir düzeni** hızlı okumaya uygun değil, düz metin olarak akar.
