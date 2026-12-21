#!/usr/bin/env python3
"""
KİTAP HAZIRLAYICI  ·  sürüm 3.1  ·  çekirdek modül
=============================
Kitabı (PDF, EPUB ya da TXT) ESP32 hızlı okuma cihazının okuyacağı pakete çevirir.
Her kitap için ayrı ayar gerekmez: program kitabın yapısını kendisi çözer.

Kullanım (komut satırı)
    python -m hazirlayici kitap.pdf
    python -m hazirlayici kitap.epub -o SD/kitaplar/sapiens
    python -m hazirlayici kitap.pdf --sayfa 12-380 --dipnotlari-tut
Web sitesi bu modülün cozumle() ve zip_yap() işlevlerini kullanır (app.py).

Gerekenler
    Python 3.8+
    Poppler (pdftotext)        PDF için    Windows: "poppler windows" indir, bin klasörünü PATH'e ekle
    pip install pypdf          isteğe bağlı: PDF'in yer imlerinden bölüm bulur
    pip install zeyrek         isteğe bağlı: Türkçe kökleri gerçek dil analiziyle bulur (önerilir)
    ocrmypdf                   isteğe bağlı: yazı katmanı olmayan taranmış PDF için

Çıktı klasörü
    kitap.json       kitap bilgisi ve bölüm listesi (cihaz menüsü bunu okur)
    bolumNN.txt      her bölüm, satır başına bir kayıt (cihaz satır satır okur)
    rapor.txt        neyin bulunduğu, neyin atıldığı, şüpheli kelimeler
    onizleme.html    bilgisayarda tarayıcıda açılan, cihazın aynısı bir okuyucu

bolumNN.txt satırları (sekmeyle ayrılmış)
    W  kelime  süre_katsayısı(x100)  kök_uzunluğu     → gösterilecek kelime
    H  başlık metni                                   → ara başlık
    S                                                 → sahne arası (kısa boş ekran)
"""
import argparse, collections, html, json, math, os, re, shutil, statistics, subprocess, sys, unicodedata, zipfile
from html.parser import HTMLParser

SURUM = "3.1"


class HazirlayiciHatasi(Exception):
    """Kullanıcıya gösterilecek, anlaşılır hata."""


class Ayar:
    """Hazırlama seçenekleri. Komut satırı ve web sitesi aynı ayarları kullanır."""
    def __init__(self, baslik=None, dil="oto", bas=None, son=None, dipnot=False, ekler=False,
                 yer_imi_yok=False, cikis=None, onizleme_yok=False):
        self.baslik, self.dil, self.bas, self.son = baslik, dil, bas, son
        self.dipnot, self.ekler, self.yer_imi_yok = dipnot, ekler, yer_imi_yok
        self.cikis, self.onizleme_yok = cikis, onizleme_yok

    @staticmethod
    def sayfa_araligi(metin):
        """'12-380' → (12, 380). Boşsa (None, None)."""
        metin = (metin or "").strip()
        if not metin:
            return None, None
        m = re.fullmatch(r"(\d+)?\s*-\s*(\d+)?", metin)
        if not m:
            raise HazirlayiciHatasi("Sayfa aralığı 12-380 biçiminde olmalı.")
        return (int(m.group(1)) if m.group(1) else None, int(m.group(2)) if m.group(2) else None)


def kok_motoru():
    """Türkçe kök bulmada hangi yöntemin kullanıldığı."""
    return "zeyrek" if _zeyrek() else "basit"


def pdftotext_yolu():
    """Önce KELIME_PDFTOTEXT, sonra Mac uygulamasının içine gömülü Poppler, sonra PATH."""
    yol = os.environ.get("KELIME_PDFTOTEXT")
    if yol and os.path.isfile(yol):
        return yol
    if getattr(sys, "frozen", False):
        icerik = os.path.dirname(os.path.dirname(os.path.abspath(sys.executable)))  # .app/Contents
        for aday in (os.path.join(icerik, "Resources", "poppler", "pdftotext"),
                     os.path.join(os.path.dirname(sys.executable), "poppler", "pdftotext")):
            if os.path.isfile(aday):
                return aday
    return shutil.which("pdftotext")

def poppler_var():
    return pdftotext_yolu() is not None

# ════════════════════════════════════════════════════════════════════
#  Genel yardımcılar
# ════════════════════════════════════════════════════════════════════
_TR = str.maketrans("Iİ", "ıi")
def low(s, dil="tr"):
    return (s.translate(_TR) if dil == "tr" else s).lower()

def tr_upper(s, dil="tr"):
    return (s.replace("i", "İ").replace("ı", "I") if dil == "tr" else s).upper()

def harfler(s):
    return re.findall(r"[^\W\d_]+", s)

def norm(s):
    """Ligatürleri, tırnakları ve görünmez karakterleri sadeleştirir."""
    s = s.replace("\ufb01", "fi").replace("\ufb02", "fl").replace("\ufb00", "ff") \
         .replace("\ufb03", "ffi").replace("\ufb04", "ffl")
    s = s.replace("\u2018", "’").replace("\u201a", "’").replace("``", "“").replace("''", "”")
    s = s.replace("\u00a0", " ").replace("\u200b", "").replace("\ufeff", "")
    return unicodedata.normalize("NFC", s)

ROMA = re.compile(r"^(?=[MDCLXVI])M*(C[MD]|D?C{0,3})(X[CL]|L?X{0,3})(I[XV]|V?I{0,3})$")
SAYI_EN = ("one two three four five six seven eight nine ten eleven twelve thirteen fourteen fifteen "
           "sixteen seventeen eighteen nineteen twenty").split()
SAYI_TR = ("birinci ikinci üçüncü dördüncü beşinci altıncı yedinci sekizinci dokuzuncu onuncu").split()

BOLUM_KALIP = re.compile(
    r"^(bölüm|kısım|chapter|part|book|kitap)\s+([\divxlc]+|" + "|".join(SAYI_EN + SAYI_TR) + r")\b"
    r"|^([\divxlc]+|" + "|".join(SAYI_TR) + r")\.?\s+(bölüm|kısım)\b"
    r"|^(" + "|".join(SAYI_EN) + r"|prologue|prolog|prelude|epilogue|epilog|önsöz|sonsöz|giriş|introduction|afterword)$",
    re.I)

KISIM_KALIP = re.compile(
    r"^([IVXLC]+|\d+|birinci|ikinci|üçüncü|dördüncü|beşinci|altıncı|first|second|third|fourth|fifth)\.?\s*"
    r"(kısım|kisim|KISIM|bölüm|BÖLÜM|kitap|KİTAP|part|book)$|^(part|book|kısım|KISIM|kitap|KİTAP)\s+\w+$", re.I)

# Varsayılan olarak okunmayan (ama pakete konan) bölümler
EK_BASLIK = re.compile(
    r"^(teşekkür|teşekkürler|kaynakça|kaynaklar|notlar|sonnotlar|dipnotlar|dizin|indeks|görsel listesi|"
    r"resim listesi|harita listesi|yazar hakkında|yazarın diğer kitapları|içindekiler|"
    r"acknowledg(e)?ments?|bibliography|references|notes|endnotes|index|about the author|also by|"
    r"contents|table of contents|copyright|list of (illustrations|figures|maps))\b", re.I)

KUNYE = re.compile(r"isbn|©|copyright|sertifika no|yayıncı sertifika|baskı:|\bbaskı\b.*\d{4}|"
                   r"tüm hakları|all rights reserved|printed in|basım yeri|matbaa|kapak tasarımı|"
                   r"yayın yönetmeni|editör:|çeviren:|translated by|first published", re.I)

def dil_bul(metin):
    m = low(metin[:200000])
    tr = len(re.findall(r"[ğışçöü]", m)) + 3 * len(re.findall(r"\b(ve|bir|bu|da|de|için|ile|çok|ama)\b", m))
    en = 3 * len(re.findall(r"\b(the|and|of|to|was|his|that|with)\b", m))
    return "tr" if tr >= en else "en"

# ════════════════════════════════════════════════════════════════════
#  Ortak yapı:  Belge = [Bölüm(başlık, kısım, öğeler)]
#  öğe:  ("p", paragraf metni)   ("h", ara başlık)   ("s",) sahne arası
# ════════════════════════════════════════════════════════════════════
class Bolum:
    def __init__(self, baslik, kisim=""):
        self.baslik, self.kisim, self.ogeler = baslik.strip(), kisim, []
    def kelime_sayisi(self):
        return sum(len(x[1].split()) for x in self.ogeler if x[0] == "p")

class Rapor:
    def __init__(self):
        self.atilan = collections.Counter()
        self.notlar = []
    def at(self, neden, n=1):
        self.atilan[neden] += n
    def not_(self, s):
        self.notlar.append(s)

# ════════════════════════════════════════════════════════════════════
#  PDF
# ════════════════════════════════════════════════════════════════════
class _BboxOkuyucu(HTMLParser):
    """pdftotext -bbox-layout çıktısını sayfa/blok/satır/kelime olarak okur."""
    def __init__(self):
        super().__init__()
        self.sayfalar, self.sayfa, self.blok, self.satir, self.kelime = [], None, -1, None, None
    def handle_starttag(self, tag, a):
        a = dict(a)
        if tag == "page":
            self.sayfa = {"w": float(a["width"]), "h": float(a["height"]), "satirlar": []}
            self.sayfalar.append(self.sayfa)
        elif tag == "block":
            self.blok += 1
        elif tag == "line":
            self.satir = {"x0": float(a["xmin"]), "y0": float(a["ymin"]), "x1": float(a["xmax"]),
                          "y1": float(a["ymax"]), "blok": self.blok, "k": []}
        elif tag == "word":
            self.kelime = [float(a["ymax"]) - float(a["ymin"]), "", float(a["xmin"]), float(a["xmax"])]
    def handle_endtag(self, tag):
        if tag == "word" and self.kelime is not None:
            self.kelime[1] = norm(self.kelime[1])
            if self.kelime[1].strip():
                self.satir["k"].append(self.kelime)
            self.kelime = None
        elif tag == "line" and self.satir is not None:
            if self.satir["k"]:
                self.sayfa["satirlar"].append(self.satir)
            self.satir = None
    def handle_data(self, d):
        if self.kelime is not None:
            self.kelime[1] += d

def pdf_oku(yol, bas=None, son=None):
    komut = [pdftotext_yolu() or "pdftotext", "-bbox-layout"]
    if bas: komut += ["-f", str(bas)]
    if son: komut += ["-l", str(son)]
    try:
        out = subprocess.run(komut + [yol, "-"], capture_output=True, text=True, check=True).stdout
    except FileNotFoundError:
        raise HazirlayiciHatasi("pdftotext bulunamadı. Poppler kurulu olmalı (kılavuza bak).")
    except subprocess.CalledProcessError as e:
        raise HazirlayiciHatasi("PDF okunamadı. Şifreli ya da bozuk olabilir.\n" + e.stderr[-400:])
    p = _BboxOkuyucu(); p.feed(out)
    ilk = bas or 1
    for i, s in enumerate(p.sayfalar):
        s["no"] = ilk + i
        for l in s["satirlar"]:
            l["h"] = statistics.median(k[0] for k in l["k"])
            l["t"] = " ".join(k[1] for k in l["k"]).strip()
    return p.sayfalar

def pdf_yer_imleri(yol):
    """PDF'in yer imleri (bookmark) varsa: [(sayfa, başlık, kısım)]"""
    try:
        import pypdf
    except ImportError:
        return []
    try:
        r = pypdf.PdfReader(yol)
        cikti = []
        def gez(liste, ust=""):
            onceki = None
            for x in liste:
                if isinstance(x, list):
                    gez(x, onceki.title if onceki is not None else ust)
                else:
                    onceki = x
                    try:
                        cikti.append([r.get_destination_page_number(x) + 1, norm(x.title).strip(), ust, x])
                    except Exception:
                        pass
        gez(r.outline)
        # alt öğesi olan girişler "kısım"dır, yaprak girişler bölüm
        ustler = {c[2] for c in cikti if c[2]}
        yapraklar = [(c[0], c[1], c[2]) for c in cikti if c[1] not in ustler]
        return sorted(yapraklar, key=lambda c: c[0])
    except Exception:
        return []

class PdfCozumleyici:
    def __init__(self, yol, ayar, rapor):
        self.yol, self.ayar, self.r = yol, ayar, rapor

    # ---- sayfa düzeyi temizlik ----
    def _govde_boyutu(self, sayfalar):
        c = collections.Counter()
        for s in sayfalar:
            for l in s["satirlar"]:
                c[round(l["h"], 1)] += len(l["t"])
        return c.most_common(1)[0][0]

    def _tekrar_eden_kenar(self, sayfalar):
        """Sayfa başlıkları / altlıkları: her sayfada tekrar eden üst-alt satırlar ve sayfa numaraları."""
        anahtar = lambda t: re.sub(r"\d+", "#", low(t)).strip()
        sayac = collections.Counter()
        for s in sayfalar:
            for l in s["satirlar"]:
                if l["y0"] < 0.10 * s["h"] or l["y1"] > 0.90 * s["h"]:
                    sayac[anahtar(l["t"])] += 1
        esik = max(3, 0.08 * len(sayfalar))
        tekrar = {k for k, v in sayac.items() if v >= esik and len(k) < 80}
        for s in sayfalar:
            kalan = []
            for l in s["satirlar"]:
                kenar = l["y0"] < 0.10 * s["h"] or l["y1"] > 0.90 * s["h"]
                t = l["t"].strip()
                if kenar and (re.fullmatch(r"[\W_]*(\d{1,4}|[ivxlcdm]{1,6})[\W_]*", low(t)) or anahtar(t) in tekrar):
                    self.r.at("sayfa numarası / sayfa başlığı")
                    continue
                kalan.append(l)
            s["satirlar"] = kalan

    def _ozel_sayfalar(self, sayfalar):
        """Künye (ISBN, ©) ve içindekiler sayfalarını atar."""
        n = len(sayfalar)
        for i, s in enumerate(sayfalar):
            metin = " ".join(l["t"] for l in s["satirlar"])
            if not metin:
                continue
            on = i < 0.15 * n or i < 15
            arka = i > 0.85 * n
            if (on or arka) and len(KUNYE.findall(metin)) >= 2 and len(metin.split()) < 400:
                self.r.at("künye sayfası"); s["satirlar"] = []; continue
            sat = s["satirlar"]
            sayi_sonlu = sum(bool(re.search(r"(\.{3,}|…|\s)\s*\d{1,4}$", l["t"])) for l in sat)
            if on and len(sat) >= 5 and sayi_sonlu >= 0.5 * len(sat):
                self.r.at("içindekiler sayfası"); s["satirlar"] = []; continue
            if on and sat and re.match(r"^(içindekiler|contents)$", low(sat[0]["t"]).strip()):
                self.r.at("içindekiler sayfası"); s["satirlar"] = []

    # ---- ana çözümleme ----
    def coz(self):
        sayfalar = pdf_oku(self.yol, self.ayar.bas, self.ayar.son)
        if not sayfalar:
            raise HazirlayiciHatasi("PDF'te sayfa yok.")
        dolu = sum(1 for s in sayfalar if sum(len(l["t"]) for l in s["satirlar"]) > 200)
        if dolu < 0.2 * len(sayfalar):
            raise HazirlayiciHatasi("Bu PDF'te yazı katmanı yok (sayfalar sadece resim). Önce OCR gerekli:\n"
                     "    ocrmypdf -l tur+eng kitap.pdf kitap_ocr.pdf\nsonra kitap_ocr.pdf ile tekrar çalıştır.")
        self.sayfa_sayisi = len(sayfalar)
        self.r.not_(f"{len(sayfalar)} sayfa, {len(sayfalar) - dolu} sayfa yazısız ya da çok az yazılı (kapak, resim, boş sayfa).")
        govde = self._govde_boyutu(sayfalar)
        self.govde = govde
        self._tekrar_eden_kenar(sayfalar)
        self._ozel_sayfalar(sayfalar)

        # kelime sıklığı (OCR düzeltme, kök, bölme için)
        self.sozluk = collections.Counter()
        tum = []
        for s in sayfalar:
            for l in s["satirlar"]:
                if abs(l["h"] - govde) < 0.15 * govde:
                    tum.append(l["t"])
        self.dil = self.ayar.dil if self.ayar.dil != "oto" else dil_bul(" ".join(tum))
        for t in tum:
            self.sozluk.update(low(x, self.dil) for x in harfler(t))

        # başlık boyutları: benzer boyutları kümele (OCR ölçümü oynar), bölüm başlığı genelde sayfa başındadır
        buyukler = []
        for s_ in sayfalar:
            for j, l in enumerate(s_["satirlar"]):
                if l["h"] >= 1.25 * govde and harfler(l["t"]) and len(l["t"]) < 120:
                    buyukler.append((l["h"], j <= 1 or l["y0"] < 0.35 * s_["h"], l["t"]))
        kumeler = []
        for h, ilk, t in sorted(buyukler):
            if kumeler and h <= kumeler[-1]["lo"] * 1.08:
                k = kumeler[-1]
            else:
                k = {"lo": h, "hi": h, "n": 0, "ilk": 0, "ornek": []}; kumeler.append(k)
            k["hi"] = h; k["n"] += 1; k["ilk"] += ilk; k["ornek"].append(t)
        gecerli = [k for k in kumeler if k["n"] >= 3 and k["ilk"] >= 0.6 * k["n"]]
        self.bolum_kume = self.kisim_kume = None
        if gecerli:
            self.bolum_kume = max(gecerli, key=lambda k: (k["n"], k["lo"]))
            ustler = [k for k in kumeler if k["lo"] > self.bolum_kume["hi"] and
                      (k["n"] >= 3 or any(re.search(r"kısım|part\b|book\b|kitap\b", low(t)) for t in k["ornek"]))]
            if ustler:
                self.kisim_kume = min(ustler, key=lambda k: k["lo"])
        self.bolum_boyu = self.bolum_kume["lo"] if self.bolum_kume else None

        yer_imi = [] if self.ayar.yer_imi_yok else pdf_yer_imleri(self.yol)
        if self.ayar.bas:
            yer_imi = [y for y in yer_imi if y[0] >= self.ayar.bas]
        if len(yer_imi) >= 3:
            self.r.not_(f"Bölümler PDF'in yer imlerinden alındı ({len(yer_imi)} giriş).")
            return self._yer_imiyle(sayfalar, yer_imi)
        if self.bolum_boyu:
            self.r.not_("Bölümler başlıkların yazı boyutundan bulundu.")
        else:
            self.r.not_("Bölümler metin kalıplarından bulundu (Bölüm 1, Chapter One…).")
        return self._satirlardan(sayfalar, None)

    def _yer_imiyle(self, sayfalar, yer_imi):
        bas_sayfalari = {}
        for sayfa, baslik, kisim in yer_imi:
            bas_sayfalari.setdefault(sayfa, (baslik, kisim))
        return self._satirlardan(sayfalar, bas_sayfalari)

    def _satirlardan(self, sayfalar, bas_sayfalari):
        g = self.govde
        self.kisim = ""
        if not hasattr(self, "kisim_kume"):
            self.kisim_kume = None
        bolumler, bolum = [], Bolum("Giriş")
        bolumler.append(bolum)
        par, onceki, par_son = [], None, None
        drop_cap = ""
        bekleyen_baslik = None  # kalıpla bulunan "One" gibi satırdan sonra gelen başlık için

        def kapat():
            nonlocal par
            if par:
                metin = paragraf_birlestir(par, self.sozluk, self.dil)
                if metin:
                    bolum.ogeler.append(("p", metin))
            par = []

        def yeni_bolum(baslik, kisim=""):
            nonlocal bolum
            kapat()
            bolum = Bolum(baslik, kisim); bolumler.append(bolum)

        for s in sayfalar:
            if bas_sayfalari and s["no"] in bas_sayfalari:
                baslik, kisim = bas_sayfalari[s["no"]]
                yeni_bolum(baslik_duzelt(baslik, self.sozluk, self.dil), kisim)
                bolum.kisim_kesin = True
                bas_baslik = low(re.sub(r"\W", "", baslik))
            else:
                bas_baslik = None
            sag_kenar = statistics.median([l["x1"] for l in s["satirlar"]] or [s["w"]])
            for i, l in enumerate(s["satirlar"]):
                t, h = l["t"], l["h"]
                lt = low(t, self.dil).strip()

                # yer imli bölümün ilk sayfasında başlığın kendisi metne karışmasın
                if bas_baslik is not None and l["y0"] < 0.5 * s["h"] and h >= 0.95 * g and len(t) < 80:
                    tt = low(re.sub(r"\W", "", t))
                    if tt and (tt in bas_baslik or re.fullmatch(r"\d+|[ivxlc]+", tt) or
                               BOLUM_KALIP.match(lt) or (h >= 1.2 * g)):
                        self.r.at("başlık satırı (yer iminden)"); continue

                # drop cap: tek harf, çok büyük → sonraki satıra eklenir
                if len(t) == 1 and t.isalpha() and h >= 1.5 * g:
                    drop_cap = t; continue

                # büyük yazı → başlık
                if h >= 1.25 * g and not bas_sayfalari:
                    if not anlamli_baslik(t, self.sozluk, self.dil):
                        self.r.at("resim içi yazı"); continue
                    t2 = baslik_duzelt(t, self.sozluk, self.dil)
                    ayni_kisim = onceki is not None and onceki.get("kisim") and s["no"] == onceki["sayfa"]
                    if KISIM_KALIP.match(t.strip()) or (ayni_kisim and t.isupper()):
                        kapat()
                        if ayni_kisim:
                            self.kisim += (": " if KISIM_KALIP.match(self.kisim) else " ") + t2
                        else:
                            self.kisim = t2
                        onceki = {"kisim": True, "sayfa": s["no"]}
                        continue
                    if self.bolum_boyu and h >= 0.97 * self.bolum_boyu:
                        if not bolum.ogeler and bolum.baslik != "Giriş" and onceki is not None \
                                and onceki.get("baslik") and s["no"] - onceki["sayfa"] <= 1:
                            bolum.baslik += " " + t2          # iki satıra yayılan başlık
                        else:
                            yeni_bolum(t2, self.kisim)
                            bolum.buyuk = t.isupper()
                        onceki = {"baslik": True, "sayfa": s["no"]}
                    else:
                        kapat(); bolum.ogeler.append(("h", t2))
                        onceki = {"baslik": False, "sayfa": s["no"]}
                    continue
                if h >= 1.25 * g and bas_sayfalari:
                    kapat(); bolum.ogeler.append(("h", baslik_duzelt(t, self.sozluk, self.dil))); continue

                # kalıpla bölüm başlığı (gövde boyutunda yazılmış başlıklar)
                if not bas_sayfalari and not self.bolum_boyu and len(t) < 60:
                    if bekleyen_baslik is not None:
                        if t.isupper() or (len(t.split()) <= 8 and t[:1].isupper() and not re.search(r"[.,;:!?…][\"”’']*$", t)):
                            yeni_bolum(f"{bekleyen_baslik}: {baslik_duzelt(t, self.sozluk, self.dil)}")
                            bekleyen_baslik = None; continue
                        yeni_bolum(bekleyen_baslik); bekleyen_baslik = None
                    if BOLUM_KALIP.match(lt) or (ROMA.match(t) and i < 3):
                        kapat(); bekleyen_baslik = t; continue

                # sahne arası
                if re.fullmatch(r"([*#~•·◆◇✦❖]\s*){1,5}|[-–—_]{3,}|(\*\s*){3,}", t):
                    kapat(); bolum.ogeler.append(("s",)); continue

                # harf aralıklı açılış satırı
                if harf_aralikli(t):
                    t = harf_araligini_duzelt(t, self.sozluk, self.dil)
                    self.r.at("harf aralıklı açılış satırı düzeltildi")
                else:
                    if h < 0.85 * g and not self.ayar.dipnot:
                        self.r.at("dipnot / resim altı yazısı"); continue
                    # gövde: üst simge dipnot numaralarını kelime boyundan ayıkla
                    kel = []
                    for k in l["k"]:
                        if k[0] < 0.75 * g and re.fullmatch(r"[\W]*(\d{1,3}|[*†‡§])[\W]*", k[1]) and len(l["k"]) > 2:
                            self.r.at("dipnot numarası"); continue
                        kel.append(k[1])
                    t = " ".join(kel)
                if not t:
                    continue
                if drop_cap:
                    t = drop_cap + t; drop_cap = ""

                # paragraf sınırı: blok değişimi, girinti ya da kısa biten satır
                if par and onceki_satir_bitti(par_son, l, s, g, sag_kenar):
                    kapat()
                par.append(t)
                par_son = l
            # sayfa bitti: paragraf devam edebilir
        kapat()
        return [b for b in bolumler]

def onceki_satir_bitti(onceki, l, s, g, sag_kenar):
    """Yeni paragraf mı? Blok değişimi + boşluk, girinti, ya da önceki satırın sağ kenara varmadan bitmesi."""
    if onceki is None:
        return False
    if l["blok"] != onceki["blok"] and abs(l["y0"] - onceki["y1"]) > 0.9 * g and l["y0"] > onceki["y0"]:
        return True
    girinti = 0.9 * g < l["x0"] - onceki["x0"] < 6 * g
    noktali = re.search(r"[.!?:”\"’…]$", onceki["t"].strip())
    kisa = onceki["x1"] < sag_kenar - 2.5 * g
    return bool(girinti and noktali) or bool(kisa and (noktali or girinti or len(onceki["t"]) < 45))

# ════════════════════════════════════════════════════════════════════
#  Metin onarımı (OCR, heceleme, harf aralığı, başlık)
# ════════════════════════════════════════════════════════════════════
def paragraf_birlestir(satirlar, sozluk, dil):
    out = ""
    for t in satirlar:
        t = t.strip()
        if not out:
            out = t; continue
        if out.endswith("\u00ad"):
            out = out[:-1] + t
        elif re.search(r"[^\W\d_]-$", out) and t[:1].islower():
            sol = re.findall(r"[^\W\d_]+$", out[:-1]); sag = re.findall(r"^[^\W\d_]+", t)
            birlesik = low((sol[0] if sol else "") + (sag[0] if sag else ""), dil)
            sol_k, sag_k = low(sol[0] if sol else "", dil), low(sag[0] if sag else "", dil)
            if sozluk.get(birlesik, 0) >= 1 or sozluk.get(sol_k, 0) == 0 or sozluk.get(sag_k, 0) == 0:
                out = out[:-1] + t                                   # heceleme: birleştir
            elif dil == "en" and (sag_k in EN_ISLEV or sol_k in EN_ISLEV):
                out = out[:-1] + "— " + t                            # uzun tire kısa tireye dönmüş
            else:
                out = out + t                                        # gerçek tireli kelime
        else:
            out = out + " " + t
    return out.replace("\u00ad", "").strip()

def harf_aralikli(t):
    toks = t.split()
    return len(toks) >= 6 and sum(len(x) <= 2 and x.isupper() for x in toks) / len(toks) > 0.5

def kelime_bol(s, sozluk):
    """Boşluksuz harf dizisini kitabın kelime sıklığıyla kelimelere ayırır."""
    toplam = sum(sozluk.values()) + 1
    en = [(0.0, [])] + [(-1e18, None)] * len(s)
    for i in range(1, len(s) + 1):
        for j in range(max(0, i - 24), i):
            if en[j][1] is None:
                continue
            w = s[j:i]
            c = sozluk.get(w, 0)
            puan = math.log(c / toplam) if c else (-30 - 4 * len(w))
            if en[j][0] + puan > en[i][0]:
                en[i] = (en[j][0] + puan, en[j][1] + [w])
    return en[-1][1] or [s]

def harf_araligini_duzelt(t, sozluk, dil):
    toks, bas = t.split(), []
    while toks and not re.search(r"[a-zçğıöşüâîû]", toks[0]):
        bas.append(toks.pop(0))
    birlesik = "".join(f" {x} " if re.search(r"\d", x) else x for x in bas)
    out = []
    for parca in re.findall(r"[^\W\d_]+|\d+(?:[.,]\d+)?|[^\w\s]", birlesik):
        out += kelime_bol(low(parca, dil), sozluk) if parca[0].isalpha() else [parca]
    s = re.sub(r" ([,.;:!?])", r"\1", " ".join(out))
    s = s[:1].upper() + s[1:]
    return (s + " " + " ".join(toks)).strip()

def anlamli_baslik(t, sozluk, dil):
    ks = [low(x, dil) for x in harfler(t)]
    if any(sozluk.get(k, 0) >= 2 for k in ks if len(k) >= 2):
        return True
    return any(len(k) >= 4 and re.search(r"[aeıioöuüâîû]", k) for k in ks)

def baslik_duzelt(t, sozluk, dil):
    """OCR başlık bozuklukları: 'P ira m itleri' 'D inin' 'Bilim le'. Büyük harfli başlığı düzgün yazar."""
    toks = t.split()
    # harf aralıklı büyük harf başlık: "İ N SA N O Ğ LU N U N" → kitabın sözlüğüyle kelimelere böl
    if len(toks) >= 3 and sum(len(x) <= 2 for x in toks) >= 0.5 * len(toks) and t.isupper():
        toks = [tr_upper(w, dil) for w in kelime_bol(low("".join(toks), dil), sozluk)]
    degisti = True
    while degisti and len(toks) > 1:
        degisti = False
        for i in range(len(toks) - 1):
            a, b = toks[i], toks[i + 1]
            la, lb, ab = low(a, dil), low(b, dil), low(a + b, dil)
            if not (a[-1:].isalpha() and b[:1].isalpha()):
                continue
            if (len(a) == 1 and b[:1].islower()) or \
               (sozluk.get(ab, 0) >= 1 and (sozluk.get(la, 0) == 0 or sozluk.get(lb, 0) == 0 or min(len(a), len(b)) <= 2)) or \
               (sozluk.get(la, 0) == 0 and len(ab) >= 6 and any(w.startswith(ab[:len(la) + 3]) for w in sozluk)):
                toks[i:i + 2] = [a + b]; degisti = True; break
    t = " ".join(toks)
    if t.isupper() and len(t) > 3:
        kucuk = {"ve", "ile", "de", "da", "ki", "and", "of", "the", "in", "to", "a", "an", "is"}
        kel = []
        for j, w in enumerate(t.split()):
            lw = low(w, dil)
            if ROMA.match(re.sub(r"\W", "", w)):
                kel.append(w); continue
            ilk_harf = not any(re.search(r"[^\W\d_]", x) for x in kel)
            kel.append(lw if (lw in kucuk and not ilk_harf) else tr_upper(lw[:1], dil) + lw[1:])
        t = " ".join(kel)
    return t

def ocr_bosluk_onar(kelimeler, sozluk, dil, rapor):
    """'kabullenm ek' → 'kabullenmek'. Sadece sözlükte olmayan parça + sözlükte olan birleşik."""
    out, i = [], 0
    while i < len(kelimeler):
        a = kelimeler[i]
        if i + 1 < len(kelimeler):
            b = kelimeler[i + 1]
            ka, kb = low(re.sub(r"[^\w]", "", a), dil), low(re.sub(r"[^\w]", "", b), dil)
            if ka.isalpha() and kb.isalpha() and not re.search(r"[^\w]$", a) and \
               sozluk.get(ka, 0) == 0 and sozluk.get(ka + kb, 0) >= 2:
                out.append(a + b); rapor.at("OCR boşluk onarımı"); i += 2; continue
        out.append(a); i += 1
    return out

EN_ISLEV = set("and but or so the a an he she it i ye you we they then not if as that what who no yes "
               "aye nay this there his her him me my our your their".split())
def tire_onar_en(s):
    """İngilizce PDF'lerde uzun tire (—) kısa tireye dönmüşse: 'it-and' → 'it— and'."""
    def deg(m):
        a, b = m.group(1), m.group(2)
        return f"{a}— {b}" if a.lower() in EN_ISLEV or b.lower() in EN_ISLEV or a.lower() == b.lower() \
            else m.group(0)
    return re.sub(r"\b([A-Za-z']+)-([A-Za-z']+)\b", deg, s)

# ════════════════════════════════════════════════════════════════════
#  Türkçe kök (yaklaşık biçimbilim)
# ════════════════════════════════════════════════════════════════════
EKLER = sorted(set("""
lar ler ı i u ü a e yı yi yu yü sı si su sü ın in un ün nın nin nun nün dan den tan ten ndan nden
da de ta te nda nde a e ya ye na ne la le yla yle ca ce ça çe ki ın in un ün dır dir dur dür tır tir tur tür
lık lik luk lük cı ci cu cü çı çi çu çü sız siz suz süz lı li lu lü mak mek ma me yor ıyor iyor uyor
üyor acak ecek yacak yecek mış miş muş müş dı di du dü tı ti tu tü sa se ar er ır ir ur ür
abil ebil yabil yebil ken yken ıp ip up üp yıp yip arak erek yarak yerek ınca ince unca ünce
dık dik duk dük tık tik tuk tük an en yan yen ış iş uş üş ım im um üm ız iz uz üz sın sin sun sün
mız miz muz müz nız niz nuz nüz ları leri sal sel ımız imiz umuz ümüz ınız iniz unuz ünüz
""".split()), key=len, reverse=True)
YUMUSAMA = {"b": "p", "c": "ç", "d": "t", "ğ": "k", "g": "k"}

_ZEYREK = None
def _zeyrek():
    """Zemberek'in Python sürümü (pip install zeyrek) varsa gerçek biçimbilim analizi yapılır."""
    global _ZEYREK
    if _ZEYREK is None:
        try:
            import logging
            logging.disable(logging.WARNING)
            import zeyrek
            _ZEYREK = zeyrek.MorphAnalyzer()
        except Exception:
            _ZEYREK = False
    return _ZEYREK

_KOK_ONBELLEK = {}
def kok_zeyrek(k, z):
    if k in _KOK_ONBELLEK:
        return _KOK_ONBELLEK[k]
    n = 0
    try:
        r = z.analyze(k)
        if r and r[0]:
            lemma = low(r[0][0].lemma)
            if r[0][0].pos == "Verb" and lemma.endswith(("mak", "mek")):
                lemma = lemma[:-3]
            # ünsüz yumuşaması: kitap → kitab-ı
            ortak = 0
            for a, b in zip(lemma, k):
                if a == b or (YUMUSAMA.get(b) == a):
                    ortak += 1
                else:
                    break
            n = ortak if ortak == len(lemma) and 3 <= ortak < len(k) else 0
    except Exception:
        n = 0
    _KOK_ONBELLEK[k] = n
    return n

def kok_uzunlugu(kelime, sozluk, dil):
    if dil != "tr":
        return 0
    if "’" in kelime or "'" in kelime:                       # Afrika’ya → Afrika
        n = len(re.split(r"[’']", kelime)[0])
        return n if n >= 3 and n < len(kelime.rstrip(".,;:!?…”\"")) else 0
    k = low(re.sub(r"[^\w]", "", kelime))
    if len(k) < 8 or not k.isalpha():
        return 0
    z = _zeyrek()
    if z:
        return kok_zeyrek(k, z)
    def var(st):
        esik = 5 if len(st) == 3 else 2
        if sozluk.get(st, 0) >= esik:
            return True
        return st[-1:] in YUMUSAMA and sozluk.get(st[:-1] + YUMUSAMA[st[-1]], 0) >= esik
    # sondan ek soy, kalan kök sözlükte mi bak; en kısa geçerli kökü al
    adaylar, govde = [], k
    for _ in range(8):
        for e in EKLER:
            if govde.endswith(e) and len(govde) - len(e) >= 3:
                govde = govde[: -len(e)]
                if var(govde):
                    adaylar.append(len(govde))
                break
        else:
            break
    return min(adaylar) if adaylar else 0

# ════════════════════════════════════════════════════════════════════
#  EPUB
# ════════════════════════════════════════════════════════════════════
class _XhtmlMetin(HTMLParser):
    BLOK = {"p", "div", "li", "blockquote", "h1", "h2", "h3", "h4", "h5", "h6", "tr", "dd", "dt", "section", "br"}
    ATLA = {"script", "style", "nav", "aside", "sup", "figcaption", "head", "title", "rt", "rp"}
    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.ogeler, self.buf, self.atla, self.baslik_seviye = [], [], 0, None
    def _bosalt(self):
        t = re.sub(r"\s+", " ", "".join(self.buf)).strip()
        self.buf = []
        if not t:
            return
        if self.baslik_seviye:
            self.ogeler.append(("h" + self.baslik_seviye, t))
        elif re.fullmatch(r"([*#~•·◆◇✦❖]\s*){1,5}|[-–—_]{3,}", t):
            self.ogeler.append(("s",))
        else:
            self.ogeler.append(("p", t))
    def handle_starttag(self, tag, a):
        a = dict(a)
        tur = (a.get("epub:type", "") + " " + a.get("role", "") + " " + a.get("class", "")).lower()
        if tag in self.ATLA or re.search(r"noteref|footnote|endnote|doc-noteref|pagebreak|page-number", tur):
            self.atla += 1; self._etiket_yigini.append((tag, True)); return
        self._etiket_yigini.append((tag, False))
        if tag in self.BLOK:
            self._bosalt()
            if re.fullmatch(r"h[1-6]", tag):
                self.baslik_seviye = tag[1]
        if tag == "hr":
            self._bosalt(); self.ogeler.append(("s",))
    def handle_endtag(self, tag):
        while self._etiket_yigini:
            t, atla = self._etiket_yigini.pop()
            if atla:
                self.atla -= 1
            if t == tag:
                break
        if tag in self.BLOK:
            self._bosalt()
            if re.fullmatch(r"h[1-6]", tag):
                self.baslik_seviye = None
    def handle_startendtag(self, tag, a):
        if tag == "br":
            self.buf.append(" ")
        elif tag == "hr":
            self._bosalt(); self.ogeler.append(("s",))
    def handle_data(self, d):
        if not self.atla:
            self.buf.append(d)
    def feed(self, d):
        self._etiket_yigini = []
        super().feed(d); self._bosalt()

def epub_coz(yol, ayar, rapor):
    import posixpath
    z = zipfile.ZipFile(yol)
    oku = lambda p: z.read(p).decode("utf-8", "replace")
    try:
        konteyner = oku("META-INF/container.xml")
    except KeyError:
        raise HazirlayiciHatasi("Geçerli bir EPUB değil.")
    # Not: encryption.xml yalnızca yazı tiplerini gizliyorsa (font obfuscation) DRM değildir
    sifreli = "META-INF/rights.xml" in z.namelist()
    if "META-INF/encryption.xml" in z.namelist():
        sifreli = sifreli or any(re.search(r"x?html?$", u, re.I) for u in
                                 re.findall(r'CipherReference[^>]*URI="([^"]+)"', oku("META-INF/encryption.xml")))
    if sifreli:
        raise HazirlayiciHatasi("Bu EPUB DRM ile kilitli. Kilitli kitaplar açılamaz.")
    opf_yol = re.search(r'full-path="([^"]+)"', konteyner).group(1)
    opf, kok = oku(opf_yol), posixpath.dirname(opf_yol)
    ogeler = {m.group(1): (m.group(2), m.group(3)) for m in re.finditer(
        r'<item\b[^>]*?id="([^"]+)"[^>]*?href="([^"]+)"[^>]*?media-type="([^"]+)"', opf)}
    for m in re.finditer(r'<item\b[^>]*?href="([^"]+)"[^>]*?id="([^"]+)"[^>]*?media-type="([^"]+)"', opf):
        ogeler.setdefault(m.group(2), (m.group(1), m.group(3)))
    omurga = re.findall(r'<itemref\b[^>]*?idref="([^"]+)"[^>]*?(?:linear="(no)")?', opf)
    # içindekiler: dosya → başlık
    basliklar = {}
    for _id, (href, tur) in ogeler.items():
        if tur == "application/x-dtbncx+xml" or href.endswith(".ncx"):
            ncx = oku(posixpath.join(kok, href))
            for m in re.finditer(r"<navPoint.*?<text>(.*?)</text>.*?<content[^>]*src=\"([^\"#]+)", ncx, re.S):
                basliklar.setdefault(posixpath.normpath(posixpath.join(posixpath.dirname(href), m.group(2))),
                                     html.unescape(m.group(1)).strip())
    bolumler = []
    for idref, linear in omurga:
        if idref not in ogeler:
            continue
        href = ogeler[idref][0]
        p = _XhtmlMetin(); p.feed(oku(posixpath.join(kok, href)))
        if not any(o[0] == "p" for o in p.ogeler) and not any(o[0].startswith("h") for o in p.ogeler):
            continue
        baslik = basliklar.get(posixpath.normpath(href))
        b = Bolum(baslik or "")
        for o in p.ogeler:
            if o[0] in ("h1", "h2") and not b.baslik:
                b.baslik = o[1]
            elif o[0].startswith("h"):
                if baslik and low(re.sub(r"\W", "", o[1])) in low(re.sub(r"\W", "", baslik)):
                    continue
                b.ogeler.append(("h", o[1]))
            else:
                b.ogeler.append(o)
        if not b.baslik:
            b.baslik = f"Bölüm {len(bolumler) + 1}"
        if b.kelime_sayisi() < 30 and bolumler and not b.ogeler:
            continue
        bolumler.append(b)
    rapor.not_(f"EPUB: {len(omurga)} dosya, {len(bolumler)} bölüm.")
    return bolumler

# ════════════════════════════════════════════════════════════════════
#  TXT
# ════════════════════════════════════════════════════════════════════
def txt_coz(yol, ayar, rapor):
    ham = open(yol, "rb").read()
    for kod in ("utf-8", "cp1254", "iso-8859-9", "latin-1"):
        try:
            metin = ham.decode(kod); break
        except UnicodeDecodeError:
            continue
    metin = norm(metin.replace("\r\n", "\n"))
    paragraflar = [re.sub(r"\s*\n\s*", " ", p).strip() for p in re.split(r"\n\s*\n", metin)]
    if sum(len(p) > 2000 for p in paragraflar) > 0.5 * len(paragraflar):   # boş satır yoksa her satır paragraf
        paragraflar = [l.strip() for l in metin.split("\n")]
    bolumler, b = [], Bolum("Giriş")
    bolumler.append(b)
    for p in paragraflar:
        if not p:
            continue
        if len(p) < 70 and (BOLUM_KALIP.match(low(p)) or (p.isupper() and len(p.split()) <= 8)):
            b = Bolum(p); b.buyuk = p.isupper(); bolumler.append(b); continue
        if re.fullmatch(r"([*#~•·]\s*){1,5}|[-–—_]{3,}", p):
            b.ogeler.append(("s",)); continue
        b.ogeler.append(("p", p))
    rapor.not_(f"TXT: {len(paragraflar)} paragraf.")
    return bolumler

# ════════════════════════════════════════════════════════════════════
#  Kelimelere çevirme, süre, paket
# ════════════════════════════════════════════════════════════════════
OZEL_ISIM = collections.Counter()   # cümle ortasında büyük harfle başlayan kelimeler (özel isim ipucu)
def ozel_isimleri_say(bolumler, dil):
    OZEL_ISIM.clear()
    for b in bolumler:
        for o in b.ogeler:
            if o[0] != "p":
                continue
            ks = o[1].split()
            for a, w in zip(ks, ks[1:]):
                if w[:1].isupper() and not w.isupper() and not re.search(r"[.!?…:”\"]$", a):
                    OZEL_ISIM[low(re.sub(r"[’'].*$", "", re.sub(r"[^\w’']", "", w)), dil)] += 1

def kelimelere(bolum, sozluk, dil, rapor):
    kayitlar = []   # ("W", kelime, katsayı, kök) / ("H", metin) / ("S",)
    for o in bolum.ogeler:
        if o[0] == "s":
            if kayitlar and kayitlar[-1][0] != "S":
                kayitlar.append(("S",))
            continue
        if o[0] == "h":
            kayitlar.append(("H", o[1])); continue
        t = o[1]
        t = re.sub(r"(?<=[^\W\d_])([.,;:!?”’\"…])\d{1,3}(?=\s|$)", r"\1", t)   # yapışık dipnot no
        t = re.sub(r"(?<=[^\W\d_]{4})\d{1,3}(?=[\s.,;:!?]|$)", "", t)                 # OCR'de yapışmış dipnot no
        if dil == "en":
            t = tire_onar_en(t)
        t = re.sub(r"\s+([,.;:!?…])", r"\1", t)
        t = re.sub(r"\s+", " ", t).strip()
        ks = ocr_bosluk_onar(t.split(), sozluk, dil, rapor)
        # bölüm açılışında BÜYÜK HARFLE basılmış ilk kelimeler: "BİR İSPANYOL KÖYLÜSÜ" → "Bir İspanyol köylüsü"
        j = 0
        while j < len(ks) and ((harfler(ks[j]) and ks[j].isupper() and len(re.sub(r"\W", "", ks[j])) > 1)
                               or (re.fullmatch(r"[\d.,]+", ks[j]) and j + 1 < len(ks) and ks[j + 1].isupper())):
            j += 1
        if j >= 2 and j < len(ks):
            for x in range(j):
                w = low(ks[x], dil)
                ozel = OZEL_ISIM.get(w, 0) > 0.5 * sozluk.get(w, 0)
                ks[x] = (tr_upper(w[:1], dil) + w[1:]) if x == 0 or ozel else w
            rapor.at("büyük harfli açılış düzeltildi")
        # yalnız noktalama işaretlerini önceki kelimeye yapıştır
        temiz = []
        for k in ks:
            if temiz and re.fullmatch(r"[\W_]+", k) and k not in ("—", "–"):
                temiz[-1] += k
            elif temiz and k in ("—", "–"):
                temiz[-1] += "—"
            else:
                temiz.append(k)
        for j, k in enumerate(temiz):
            kat = sure_katsayisi(k, sozluk, dil)
            if j == len(temiz) - 1:
                kat *= 1.3                                       # paragraf sonu
            kayitlar.append(("W", k, round(kat, 2), kok_uzunlugu(k, sozluk, dil)))
    return kayitlar

def sure_katsayisi(k, sozluk, dil):
    kat = 1 + max(0, len(k) - 6) * 0.07
    c = sozluk.get(low(re.sub(r"[^\w]", "", k), dil), 0)
    if len(k) >= 6 and c <= 1:
        kat *= 1.15                                              # nadir kelime
    if re.search(r"\d", k):
        kat *= 1.3
    if re.search(r"[,;:—–]$", k):
        kat *= 1.6
    elif re.search(r"[.!?…][”\"’»)]*$", k):
        kat *= 2.3
    return kat

def supheli_kelimeler(bolumler_kayit, sozluk, dil):
    """Olası OCR hataları: harfin içine karışmış rakam, üçlü harf, Türkçede q/w/x ya da 5 sessiz harf yan yana."""
    c = collections.Counter()
    for kay in bolumler_kayit:
        for r in kay:
            if r[0] != "W":
                continue
            w = r[1].strip(".,;:!?…“”\"'()[]—–")
            if re.search(r"[^\W\d_]\d|\d[^\W\d_’']", w) and not re.search(r"\d+[’']", w) or \
               re.search(r"([^\W\d_])\1\1", w) or \
               (dil == "tr" and (re.search(r"[qwx]", low(w)) and w[:1].islower() or
                                 re.search(r"[bcçdfgğhjklmnprsştvyz]{5,}", low(w)))):
                c[w] += 1
    return c.most_common(30)

def yaz_paket(cikis, kitap_adi, kaynak, dil, bolumler, kayitlar, rapor, ayar, tur):
    os.makedirs(cikis, exist_ok=True)
    for f in os.listdir(cikis):
        if re.fullmatch(r"bolum\d+\.txt", f):
            os.remove(os.path.join(cikis, f))
    liste, toplam, okunan = [], 0, 0
    for i, (b, kay) in enumerate(zip(bolumler, kayitlar), 1):
        n = sum(1 for r in kay if r[0] == "W")
        ad = f"bolum{i:02d}.txt"
        with open(os.path.join(cikis, ad), "w", encoding="utf-8") as f:
            for r in kay:
                if r[0] == "W":
                    f.write(f"W\t{r[1]}\t{int(r[2] * 100)}\t{r[3]}\n")
                elif r[0] == "H":
                    f.write(f"H\t{r[1]}\n")
                else:
                    f.write("S\n")
        ek = bool(EK_BASLIK.match(low(b.baslik, dil).strip()))
        liste.append({"dosya": ad, "baslik": b.baslik, "kisim": b.kisim, "kelime": n, "atla": ek and not ayar.ekler})
        toplam += n
        if not (ek and not ayar.ekler):
            okunan += n
    bilgi = {"surum": SURUM, "baslik": kitap_adi, "kaynak": os.path.basename(kaynak), "tur": tur, "dil": dil,
             "kelime": okunan, "bolumler": liste, "kok_vurgusu": dil == "tr"}
    with open(os.path.join(cikis, "kitap.json"), "w", encoding="utf-8") as f:
        json.dump(bilgi, f, ensure_ascii=False, indent=1)
    return bilgi, toplam

def yaz_rapor(cikis, bilgi, rapor, supheli):
    dk = lambda n, h: f"{int(n / h // 60)} sa {int(n / h % 60)} dk"
    s = []
    s.append(f"KİTAP HAZIRLAYICI {SURUM} RAPORU")
    s.append("=" * 44)
    s.append(f"Kitap:  {bilgi['baslik']}")
    s.append(f"Kaynak: {bilgi['kaynak']}   ({bilgi['tur']}, dil: {bilgi['dil']})")
    s.append(f"Okunacak kelime: {bilgi['kelime']:,}".replace(",", "."))
    s.append(f"Süre: 250 k/dk {dk(bilgi['kelime'], 250)} · 350 k/dk {dk(bilgi['kelime'], 350)} · 500 k/dk {dk(bilgi['kelime'], 500)}")
    s.append("")
    for n in rapor.notlar:
        s.append("• " + n)
    s.append("")
    s.append("BÖLÜMLER")
    for b in bilgi["bolumler"]:
        isaret = "  (varsayılan olarak atlanır)" if b["atla"] else ""
        kisim = f"[{b['kisim']}] " if b["kisim"] else ""
        s.append(f"  {b['dosya']}  {b['kelime']:>6}  {kisim}{b['baslik']}{isaret}")
    s.append("")
    s.append("METİNDEN ÇIKARILANLAR / ONARILANLAR")
    for k, v in sorted(rapor.atilan.items(), key=lambda x: -x[1]):
        s.append(f"  {v:>6}  {k}")
    if supheli:
        s.append("")
        s.append("ŞÜPHELİ KELİMELER (olası OCR hataları, kontrol etmek istersen)")
        s.append("  " + ", ".join(f"{k}" for k, _ in supheli))
    open(os.path.join(cikis, "rapor.txt"), "w", encoding="utf-8").write("\n".join(s) + "\n")
    return "\n".join(s)

# ════════════════════════════════════════════════════════════════════
#  Önizleme: tarayıcıda açılan, cihazın aynısı okuyucu
# ════════════════════════════════════════════════════════════════════
ONIZLEME = r"""<!DOCTYPE html><html lang="tr"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Önizleme · __AD__</title>
<style>
body{margin:0;background:#15171b;color:#e8ebf0;font:16px/1.5 system-ui,sans-serif;display:grid;place-items:center;min-height:100vh}
main{width:min(720px,96vw)}h1{font-size:20px;margin:0 0 12px}
.ekran{position:relative;aspect-ratio:4/3;background:#0b0c0f;border:14px solid #222429;border-radius:14px;overflow:hidden;font-family:"Atkinson Hyperlegible",Verdana,sans-serif}
.ust{position:absolute;inset:0 0 auto;padding:8px 14px;font-size:13px;color:#8b929c;display:flex;justify-content:space-between;border-bottom:1px solid #1d2026}
.k{position:absolute;left:0;right:0;top:42%;display:flex;font-size:clamp(28px,7vw,52px);font-weight:700;white-space:nowrap}
.k .l{width:41%;text-align:right}.k .o{color:#e0342b}.k b{font-weight:700}.k i{font-style:normal;font-weight:400;color:#c3c8d0}
.c{position:absolute;left:41%;width:2px;height:12px;background:#4b5160}.c1{top:calc(42% - 16px)}.c2{top:calc(42% + 76px)}.dur .c,.dur .h{display:none}
.h{position:absolute;left:0;right:0;top:20%;text-align:center;color:#93c5fd;font-size:15px}
.alt{position:absolute;inset:auto 14px 10px;font-size:12px;color:#8b929c}
.bar{height:3px;background:#2a2e36;margin-top:5px}.bar i{display:block;height:100%;background:#e0342b;width:0}
.par{position:absolute;inset:40px 16px 34px;overflow:auto;font-size:15px;color:#7c838e;display:none}.par .s{color:#f3f4f6}.par mark{background:#e0342b;color:#fff}
.kontrol{display:flex;flex-wrap:wrap;gap:8px;margin-top:12px;align-items:center}
button,select{background:#2a2e36;color:#e8ebf0;border:0;border-radius:8px;padding:10px 14px;font-size:15px;min-height:44px}
input{accent-color:#e0342b}small{color:#8b929c}
</style></head><body><main>
<h1>__AD__ <small>· önizleme</small></h1>
<div class="ekran"><div class="ust"><span id="bb"></span><span id="hz"></span></div>
<span class="c c1"></span><span class="c c2"></span><div class="h" id="h"></div>
<div class="k" id="k"><span class="l"></span><span class="o"></span><span class="r"></span></div>
<div class="par" id="par"></div>
<div class="alt"><span id="kal"></span><div class="bar"><i id="bar"></i></div></div></div>
<div class="kontrol"><button id="oy">Oynat</button><button id="gr">Cümle başı</button>
<label><input type="range" id="hiz" min="150" max="700" step="25" value="300"> <span id="hzs">300</span> k/dk</label>
<select id="bs"></select></div>
<p><small>Boşluk: oynat/durdur · ←: cümle başı · ↑↓: hız. Cihazdaki zamanlama ve kök vurgusu aynen uygulanır.</small></p>
</main><script>
{const K=__VERI__;const $=i=>document.getElementById(i);let b=0,i=0,oyn=false,t=null,hiz=300;
const sec=$("bs");sec.innerHTML=K.bolumler.map((x,j)=>`<option value="${j}">${x.atla?"(ek) ":""}${x.baslik.replace(/</g,"&lt;")} · ${x.kelime}</option>`).join("");
const W=()=>K.bolumler[b].k;const orp=n=>n<=1?0:n<=5?1:n<=9?2:n<=13?3:4;
const esc=s=>s.replace(/&/g,"&amp;").replace(/</g,"&lt;");
function ciz(){const r=W()[i];if(!r){dur();return}
 if(r[0]=="H"){$("h").textContent=r[1];return}
 if(r[0]=="S"){for(const e of $("k").children)e.textContent="";return}
 const w=r[1],kok=r[3],temiz=w.replace(/[^\p{L}\p{N}]/gu,""),o=Math.min(orp(temiz.length),w.length-1);
 const parca=[w.slice(0,o),w[o],w.slice(o+1)];let p=0;
 const seg=s=>{const a=p;p+=s.length;if(!kok)return esc(s);const n=Math.max(0,Math.min(s.length,kok-a));return `<b>${esc(s.slice(0,n))}</b><i>${esc(s.slice(n))}</i>`};
 const el=$("k");el.style.fontSize=w.length>14?"32px":"";[0,1,2].forEach(j=>el.children[j].innerHTML=seg(parca[j]));
 $("bar").style.width=(i/W().length*100)+"%";const kalan=W().slice(i).filter(x=>x[0]=="W").length;$("kal").textContent=`${K.bolumler[b].baslik} · ${Math.ceil(kalan/hiz)} dk kaldı`;}
function adim(){const r=W()[i];let ms=60000/hiz;if(r&&r[0]=="W")ms*=r[2]/100;else if(r&&r[0]=="S")ms*=4;else ms*=0;
 i++;if(i>=W().length){dur();return}ciz();t=setTimeout(adim,ms)}
function oynat(){oyn=true;document.querySelector(".ekran").classList.remove("dur");$("oy").textContent="Durdur";$("par").style.display="none";$("k").style.display="";t=setTimeout(adim,300)}
function dur(){oyn=false;clearTimeout(t);$("oy").textContent="Oynat";paragraf()}
function paragraf(){let a=i,z=i;const W_=W();while(a>0&&W_[a-1][0]=="W"&&!/[.!?…][”"’»)]*$/.test(W_[a-1][1]))a--;while(z<W_.length-1&&W_[z][0]=="W"&&!/[.!?…][”"’»)]*$/.test(W_[z][1]))z++;
 $("par").innerHTML=W_.slice(Math.max(0,a-40),Math.min(W_.length,z+40)).map((r,j)=>{const n=j+Math.max(0,a-40);if(r[0]!="W")return r[0]=="H"?`<br><b>${esc(r[1])}</b><br>`:"<br>";const x=esc(r[1]);return n==i?`<mark>${x}</mark>`:(n>=a&&n<=z?`<span class="s">${x}</span>`:x)}).join(" ");
 $("par").style.display="block";$("k").style.display="none";document.querySelector(".ekran").classList.add("dur")}
function basla(){i=0;$("h").textContent="";$("bb").textContent=K.baslik;ciz()}
$("oy").onclick=()=>oyn?dur():oynat();
$("gr").onclick=()=>{const W_=W();while(i>0&&!(W_[i-1][0]=="W"&&/[.!?…][”"’»)]*$/.test(W_[i-1][1])))i--;ciz();if(!oyn)paragraf()};
$("hiz").oninput=e=>{hiz=+e.target.value;$("hzs").textContent=hiz;$("hz").textContent=hiz+" k/dk"};
sec.onchange=e=>{dur();b=+e.target.value;basla();$("par").style.display="none";$("k").style.display=""};
addEventListener("keydown",e=>{if(e.key==" "){e.preventDefault();$("oy").click()}if(e.key=="ArrowLeft")$("gr").click();if(e.key=="ArrowUp"||e.key=="ArrowDown"){hiz=Math.max(150,Math.min(700,hiz+(e.key=="ArrowUp"?25:-25)));$("hiz").value=hiz;$("hiz").oninput({target:$("hiz")})}});
const ilk=K.bolumler.findIndex(x=>!x.atla&&x.kelime>200);b=ilk<0?0:ilk;sec.value=b;$("hz").textContent="300 k/dk";basla();}
</script></body></html>"""

def yaz_onizleme(cikis, bilgi, kayitlar):
    veri = {"baslik": bilgi["baslik"], "bolumler": []}
    for b, kay in zip(bilgi["bolumler"], kayitlar):
        veri["bolumler"].append({"baslik": b["baslik"], "kelime": b["kelime"], "atla": b["atla"],
                                 "k": [list(r) for r in kay]})
    js = json.dumps(veri, ensure_ascii=False).replace("</", "<\\/")
    sayfa = ONIZLEME.replace("__AD__", html.escape(bilgi["baslik"])).replace("__VERI__", js)
    open(os.path.join(cikis, "onizleme.html"), "w", encoding="utf-8").write(sayfa)

# ════════════════════════════════════════════════════════════════════
#  Ana akış
# ════════════════════════════════════════════════════════════════════
def kitap_adi_bul(yol):
    ad = os.path.splitext(os.path.basename(yol))[0]
    ad = re.sub(r"^[0-9a-f]{8}-", "", ad)
    return re.sub(r"[_]+", " ", ad).strip()

def cozumle(yol, ayar, kaynak_adi=None):
    """Kitabı çözümler. Dosyaya bir şey yazmaz; sonucu sözlük olarak döndürür."""
    rapor = Rapor()
    _KOK_ONBELLEK.clear()
    uzanti = os.path.splitext(kaynak_adi or yol)[1].lower()
    if uzanti == ".pdf":
        if not poppler_var():
            raise HazirlayiciHatasi("pdftotext bulunamadı. PDF okumak için Poppler kurulu olmalı (README'ye bak).")
        c = PdfCozumleyici(yol, ayar, rapor)
        bolumler = c.coz()
        sozluk, dil, tur = c.sozluk, c.dil, "PDF"
        try:
            uretici = subprocess.run(["pdfinfo", yol], capture_output=True, text=True).stdout
        except FileNotFoundError:
            uretici = ""
        if re.search(r"abbyy|finereader|tesseract|ocr", uretici, re.I):
            rapor.not_("PDF taranmış ve OCR ile yazıya çevrilmiş. Küçük harf hataları kalabilir.")
    elif uzanti == ".epub":
        bolumler, tur = epub_coz(yol, ayar, rapor), "EPUB"
    elif uzanti in (".txt", ".text", ".md"):
        bolumler, tur = txt_coz(yol, ayar, rapor), "TXT"
    else:
        raise HazirlayiciHatasi(f"{uzanti or 'Bu'} dosya türü desteklenmiyor. PDF, EPUB ya da TXT ver. "
                                "MOBI/AZW için önce Calibre ile EPUB'a çevir.")
    if uzanti != ".pdf":
        tum = " ".join(o[1] for b in bolumler for o in b.ogeler if o[0] == "p")
        dil = ayar.dil if ayar.dil != "oto" else dil_bul(tum)
        sozluk = collections.Counter(low(x, dil) for x in harfler(tum))

    # boş bölümleri at; büyük harfli kısa bölümler kısım adıdır; ilk gerçek bölümden önceki kısa sayfalar ön sayfadır
    bolumler = [b for b in bolumler if b.kelime_sayisi() > 0 or getattr(b, "buyuk", False)]
    ilk_buyuk = next((i for i, b in enumerate(bolumler) if b.kelime_sayisi() >= 500), 0)
    son, bekleyen_kisim, tasinan = [], "", []
    for i, b in enumerate(bolumler):
        n, ek = b.kelime_sayisi(), bool(EK_BASLIK.match(low(b.baslik, dil)))
        bolum_adi = bool(BOLUM_KALIP.match(low(b.baslik, dil)))
        if n < 150 and not ek and not bolum_adi and getattr(b, "buyuk", False) and i >= ilk_buyuk - 1:
            bekleyen_kisim = b.baslik; tasinan += b.ogeler          # metni sonraki bölümün başına taşınır
            rapor.at("kısım sayfası (sonraki bölümlere bağlandı)"); continue
        if n == 0:
            continue
        if n < 60 and not ek and not bolum_adi and i < ilk_buyuk:
            rapor.at("ön sayfa (kitap adı, ithaf, epigraf)"); continue
        if bekleyen_kisim:
            b.kisim, bekleyen_kisim = bekleyen_kisim, ""
        if tasinan:
            b.ogeler, tasinan = tasinan + b.ogeler, []
        son.append(b)
    gecerli = ""
    for b in (son if not any(getattr(x, "kisim_kesin", False) for x in son) else []):
        if b.kisim:
            gecerli = b.kisim
        elif gecerli and not EK_BASLIK.match(low(b.baslik, dil)):
            b.kisim = gecerli
    bolumler = son or bolumler
    if not bolumler:
        raise HazirlayiciHatasi("Kitapta okunacak metin bulunamadı.")
    if dil == "en":
        for b in bolumler:
            b.baslik = tire_onar_en(b.baslik)

    ozel_isimleri_say(bolumler, dil)
    kayitlar = [kelimelere(b, sozluk, dil, rapor) for b in bolumler]
    return {
        "surum": SURUM, "ad": ayar.baslik or kitap_adi_bul(kaynak_adi or yol),
        "kaynak": os.path.basename(kaynak_adi or yol), "tur": tur, "dil": dil, "kok_motoru": kok_motoru() if dil == "tr" else None,
        "notlar": list(rapor.notlar), "atilan": rapor.atilan.most_common(),
        "supheli": [k for k, _ in supheli_kelimeler(kayitlar, sozluk, dil)],
        "bolumler": [{"baslik": b.baslik, "kisim": b.kisim, "kelime": sum(1 for r in kay if r[0] == "W"),
                      "atla": bool(EK_BASLIK.match(low(b.baslik, dil).strip())) and not ayar.ekler,
                      "kayit": [list(r) for r in kay]} for b, kay in zip(bolumler, kayitlar)],
    }


def okunan_kelime(sonuc):
    return sum(b["kelime"] for b in sonuc["bolumler"] if not b["atla"])


def rapor_metni(sonuc):
    dk = lambda n, h: f"{int(n / h // 60)} sa {int(n / h % 60)} dk"
    n = okunan_kelime(sonuc)
    s = [f"KİTAP HAZIRLAYICI {sonuc['surum']} RAPORU", "=" * 44,
         f"Kitap:  {sonuc['ad']}", f"Kaynak: {sonuc['kaynak']}   ({sonuc['tur']}, dil: {sonuc['dil']})",
         f"Okunacak kelime: {n:,}".replace(",", "."),
         f"Süre: 250 k/dk {dk(n, 250)} · 350 k/dk {dk(n, 350)} · 500 k/dk {dk(n, 500)}"]
    if sonuc.get("kok_motoru"):
        s.append(f"Türkçe kök analizi: {'zeyrek (Zemberek)' if sonuc['kok_motoru'] == 'zeyrek' else 'basit tahmin (pip install zeyrek önerilir)'}")
    s.append("")
    s += ["• " + x for x in sonuc["notlar"]]
    s += ["", "BÖLÜMLER"]
    for i, b in enumerate(sonuc["bolumler"], 1):
        s.append(f"  bolum{i:02d}.txt  {b['kelime']:>6}  {('[' + b['kisim'] + '] ') if b['kisim'] else ''}{b['baslik']}"
                 f"{'  (varsayılan olarak atlanır)' if b['atla'] else ''}")
    s += ["", "METİNDEN ÇIKARILANLAR / ONARILANLAR"]
    s += [f"  {v:>6}  {k}" for k, v in sorted(sonuc["atilan"], key=lambda x: -x[1])]
    if sonuc["supheli"]:
        s += ["", "ŞÜPHELİ KELİMELER (olası OCR hataları)", "  " + ", ".join(sonuc["supheli"])]
    return "\n".join(s) + "\n"


def paket_dosyalari(sonuc):
    """Cihaz paketinin dosyaları: {dosya_adı: metin}"""
    dosyalar, liste = {}, []
    for i, b in enumerate(sonuc["bolumler"], 1):
        ad = f"bolum{i:02d}.txt"
        satir = []
        for r in b["kayit"]:
            if r[0] == "W":
                satir.append(f"W\t{r[1]}\t{int(r[2] * 100)}\t{r[3]}")
            elif r[0] == "H":
                satir.append(f"H\t{r[1]}")
            else:
                satir.append("S")
        dosyalar[ad] = "\n".join(satir) + "\n"
        liste.append({"dosya": ad, "baslik": b["baslik"], "kisim": b["kisim"], "kelime": b["kelime"], "atla": b["atla"]})
    bilgi = {"surum": sonuc["surum"], "baslik": sonuc["ad"], "kaynak": sonuc["kaynak"], "tur": sonuc["tur"],
             "dil": sonuc["dil"], "kelime": okunan_kelime(sonuc), "bolumler": liste, "kok_vurgusu": sonuc["dil"] == "tr"}
    dosyalar["kitap.json"] = json.dumps(bilgi, ensure_ascii=False, indent=1)
    dosyalar["rapor.txt"] = rapor_metni(sonuc)
    return dosyalar


def klasor_adi(ad):
    return (re.sub(r"[^\w\- ]", "", ad)[:40].strip() or "kitap")


def zip_yap(sonuc):
    """Paketi bellekte ZIP olarak üretir (web sitesi indirmesi için)."""
    import io
    tampon = io.BytesIO()
    kok = klasor_adi(sonuc["ad"])
    with zipfile.ZipFile(tampon, "w", zipfile.ZIP_DEFLATED) as z:
        for ad, metin in paket_dosyalari(sonuc).items():
            z.writestr(f"{kok}/{ad}", metin)
    return tampon.getvalue(), kok + ".zip"


def paket_yaz(sonuc, cikis, onizleme=True):
    os.makedirs(cikis, exist_ok=True)
    for f in os.listdir(cikis):
        if re.fullmatch(r"bolum\d+\.txt", f):
            os.remove(os.path.join(cikis, f))
    for ad, metin in paket_dosyalari(sonuc).items():
        with open(os.path.join(cikis, ad), "w", encoding="utf-8") as f:
            f.write(metin)
    if onizleme:
        bilgi = {"baslik": sonuc["ad"], "bolumler": [{"baslik": b["baslik"], "kelime": b["kelime"], "atla": b["atla"]} for b in sonuc["bolumler"]]}
        yaz_onizleme(cikis, bilgi, [b["kayit"] for b in sonuc["bolumler"]])


def hazirla(yol, ayar):
    """Komut satırı için: çözümle ve klasöre yaz."""
    sonuc = cozumle(yol, ayar)
    cikis = ayar.cikis or os.path.join(os.path.dirname(os.path.abspath(yol)), klasor_adi(kitap_adi_bul(yol)))
    paket_yaz(sonuc, cikis, onizleme=not ayar.onizleme_yok)
    return cikis, rapor_metni(sonuc)


def main(argv=None):
    a = argparse.ArgumentParser(prog="python -m hazirlayici", description="Kitabı hızlı okuma cihazı paketine çevirir.")
    a.add_argument("kitap", help="PDF, EPUB ya da TXT dosyası")
    a.add_argument("-o", "--cikis", help="çıktı klasörü (varsayılan: kitabın yanında, kitap adıyla)")
    a.add_argument("--baslik", help="cihazda görünecek kitap adı")
    a.add_argument("--dil", default="oto", choices=["oto", "tr", "en"], help="metnin dili (varsayılan: otomatik)")
    a.add_argument("--sayfa", help="sadece bu sayfalar, örn. 12-380 (PDF)")
    a.add_argument("--dipnotlari-tut", dest="dipnot", action="store_true", help="dipnotları ve resim yazılarını atma")
    a.add_argument("--ekleri-dahil-et", dest="ekler", action="store_true", help="Kaynakça, Dizin, Notlar gibi bölümleri de okut")
    a.add_argument("--yer-imi-kullanma", dest="yer_imi_yok", action="store_true", help="PDF yer imlerini yok say")
    a.add_argument("--onizleme-yok", dest="onizleme_yok", action="store_true", help="onizleme.html üretme")
    g = a.parse_args(argv)
    try:
        bas, son = Ayar.sayfa_araligi(g.sayfa)
        if not os.path.exists(g.kitap):
            raise HazirlayiciHatasi(f"{g.kitap} bulunamadı.")
        ayar = Ayar(baslik=g.baslik, dil=g.dil, bas=bas, son=son, dipnot=g.dipnot, ekler=g.ekler,
                    yer_imi_yok=g.yer_imi_yok, cikis=g.cikis, onizleme_yok=g.onizleme_yok)
        cikis, metin = hazirla(g.kitap, ayar)
    except HazirlayiciHatasi as e:
        sys.exit("HATA: " + str(e))
    print(metin)
    print(f"Paket hazır: {cikis}")
    print("Önizleme için onizleme.html dosyasını tarayıcıda aç. SD karta klasörün tamamını kopyala.")


if __name__ == "__main__":
    main()
