"""
Cihaz ekranının bilgisayarda önizlemesi (320×240). ekran.cpp ile aynı düzen ve font verisini kullanır.

Kullanım:  python araclar/onizleme.py [çıktı_klasörü]
"""
import os
import sys

from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import font_uret  # noqa: E402

# ── ayarlar.h ile aynı değerler ─────────────────────────────────────────────
G, Y = 320, 240
UST_Y, ALT_Y = 26, 28
KELIME_Y0, KELIME_H = 62, 76
BAGLAM_Y0 = KELIME_Y0 + KELIME_H + 4
BAGLAM_H = Y - ALT_Y - BAGLAM_Y0 - 6
ODAK_X, KENAR = 118, 8


def rgb(c565):
    return (((c565 >> 11) & 31) * 255 // 31, ((c565 >> 5) & 63) * 255 // 63, (c565 & 31) * 255 // 31)


ZEMIN, KOK, EK, ODAK, ODAK_SOLUK = rgb(0), rgb(0xFFFF), rgb(0x9CF3), rgb(0xF8C3), rgb(0x6000)
YAZI, SOLUK, CUBUK, VURGU, SECIM = rgb(0xCE79), rgb(0x6B4D), rgb(0x18E3), rgb(0xF8C3), rgb(0x2124)


class Font:
    """TFT_eSPI Smooth_font okuma kurallarının kopyası."""

    def __init__(self, veri):
        import struct
        n, _, _, _, ascent, descent = struct.unpack(">6i", veri[:24])
        self.g, ofs, bit = {}, 24, 24 + 28 * n
        self.max_ascent, self.max_descent = ascent, descent
        for _ in range(n):
            u, h, w, adv, dy, dx, _ = struct.unpack(">7i", veri[ofs:ofs + 28])
            ofs += 28
            self.g[u] = (h, w, adv, dy, dx, veri[bit:bit + w * h])
            bit += w * h
            if h - dy > self.max_descent and ((0x20 < u < 0xA0 and u != 0x7F) or u > 0xFF):
                self.max_descent = h - dy
        self.y_advance = self.max_ascent + self.max_descent
        self.space = self.g.get(32, (0, 0, self.y_advance // 4, 0, 0, b""))[2]

    def genislik(self, s):
        t = 0
        for i, ch in enumerate(s):
            g = self.g.get(ord(ch))
            if not g:
                t += self.space + 1
            elif i < len(s) - 1:
                t += g[2]
            else:
                t += g[4] + g[1]
        return t

    def yaz(self, img, x, y, s, renk, zemin=ZEMIN):
        px = img.load()
        for ch in s:
            g = self.g.get(ord(ch))
            if not g:
                x += self.space + 1
                continue
            h, w, adv, dy, dx, bm = g
            ust = y + self.max_ascent - dy
            for j in range(h):
                for i in range(w):
                    a = bm[j * w + i]
                    X, Yy = x + dx + i, ust + j
                    if a and 0 <= X < img.width and 0 <= Yy < img.height:
                        px[X, Yy] = tuple((renk[k] * a + zemin[k] * (255 - a)) // 255 for k in range(3))
            x += adv
        return x


FONTLAR = {ad: Font(font_uret.vlw(boy, kal)[0]) for ad, boy, kal in font_uret.FONTLAR}
BUYUK, ORTA, KUCUK = FONTLAR["FONT_KELIME"], FONTLAR["FONT_ORTA"], FONTLAR["FONT_KUCUK"]
NOKTALAMA = set("«»·–—‘’“”„…‹›")


def noktalama(ch):
    return (ord(ch) < 0x80 and not ch.isalnum()) or ch in NOKTALAMA


def odak_indeksi(n):
    return 0 if n <= 1 else 1 if n <= 5 else 2 if n <= 9 else 3 if n <= 13 else 4


def kelime(img, w, kok, vurgu=True):
    en = G - 2 * KENAR
    f = BUYUK if BUYUK.genislik(w) <= en else ORTA if ORTA.genislik(w) <= en else KUCUK
    bas = 0
    while bas < len(w) and noktalama(w[bas]):
        bas += 1
    son = max([i + 1 for i, ch in enumerate(w) if not noktalama(ch)] or [bas])
    odak = min(len(w) - 1, bas + odak_indeksi(max(1, son - bas)))
    g_once = f.genislik(w[:odak] + "|") - f.genislik("|")
    g_odak, g_tum = f.genislik(w[odak]), f.genislik(w)
    x0 = ODAK_X - g_once - g_odak // 2
    x0 = max(KENAR, min(x0, G - KENAR - g_tum))
    orta = x0 + g_once + g_odak // 2
    for yy in list(range(KELIME_Y0, KELIME_Y0 + 9)) + list(range(KELIME_Y0 + KELIME_H - 9, KELIME_Y0 + KELIME_H)):
        img.putpixel((orta, yy), ODAK_SOLUK)
    y = KELIME_Y0 + (KELIME_H - f.y_advance) // 2
    kok_son = bas + kok if vurgu and kok else -1
    x = x0
    for i, ch in enumerate(w):
        renk = ODAK if i == odak else KOK if kok_son < 0 or bas <= i < kok_son else EK
        x = f.yaz(img, x, y, ch, renk)


def sigdir(f, t, en):
    if f.genislik(t) <= en:
        return t
    while len(t) > 1 and f.genislik(t + "…") > en:
        t = t[:-1]
    return t + "…"


def ust_cubuk(img, sol, sag):
    yuk = (UST_Y - KUCUK.y_advance) // 2
    sol = sigdir(KUCUK, sol, G - 2 * KENAR - KUCUK.genislik(sag) - 12)
    KUCUK.yaz(img, KENAR, yuk, sol, YAZI)
    KUCUK.yaz(img, G - KENAR - KUCUK.genislik(sag), yuk, sag, SOLUK)
    for x in range(G):
        img.putpixel((x, UST_Y - 1), CUBUK)


def alt_cubuk(img, hiz, dk, oran, durdu):
    y0 = Y - ALT_Y
    for x in range(G):
        for y in range(3):
            img.putpixel((x, y0 + y), VURGU if x < oran * G else CUBUK)
    yy = y0 + 3 + (ALT_Y - 3 - KUCUK.y_advance) // 2
    KUCUK.yaz(img, KENAR, yy, f"Durdu · {hiz} k/dk" if durdu else f"{hiz} k/dk", VURGU if durdu else YAZI)
    sag = f"bölüm sonu {dk} dk"
    KUCUK.yaz(img, G - KENAR - KUCUK.genislik(sag), yy, sag, SOLUK)


def baglam(img, kelimeler, simdi):
    en, satir_yuk = G - 2 * KENAR, KUCUK.y_advance + 2
    x = satir = 0
    for j, w in enumerate(kelimeler):
        g = KUCUK.genislik(w)
        bos = (KUCUK.genislik("a a") - KUCUK.genislik("aa")) if x else 0
        if x and x + bos + g > en:
            x, satir, bos = 0, satir + 1, 0
            if satir >= BAGLAM_H // satir_yuk:
                break
        KUCUK.yaz(img, KENAR + x + bos, BAGLAM_Y0 + satir * satir_yuk + 2, w,
                  VURGU if j == simdi else SOLUK if j < simdi else YAZI)
        x += bos + g


def menu(img, baslik, ogeler, secili, duzen=False):
    ust_cubuk(img, baslik, f"{secili + 1}/{len(ogeler)}")
    for n, (yazi, deger) in enumerate(ogeler[:6]):
        y = UST_Y + n * 34 + 2
        if n == secili:
            for yy in range(y, y + 30):
                for xx in range(4, G - 4):
                    img.putpixel((xx, yy), SECIM)
            for yy in range(y + 6, y + 20):
                for xx in range(4, 7):
                    img.putpixel((xx, yy), VURGU)
        z = SECIM if n == secili else ZEMIN
        ty = y + (30 - ORTA.y_advance) // 2
        if deger:
            d = f"‹ {deger} ›" if (n == secili and duzen) else deger
            ORTA.yaz(img, G - 16 - ORTA.genislik(d), ty, d, VURGU if (n == secili and duzen) else SOLUK, z)
        ORTA.yaz(img, 16, ty, yazi, KOK, z)


def main():
    cikis = sys.argv[1] if len(sys.argv) > 1 else "onizleme"
    os.makedirs(cikis, exist_ok=True)
    cumle = "Kitaplarımızı okurken gözlerimiz satırlar arasında gidip gelir; bu cihaz kelimeleri tek tek gösterir.".split()
    kokler = [5, 0, 3, 5, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0]

    a = Image.new("RGB", (G, Y), ZEMIN)
    ust_cubuk(a, "I. Kısım · Bölüm 1: Bir Hayvan", "12%")
    kelime(a, cumle[0], kokler[0])
    alt_cubuk(a, 320, 14, 0.18, False)
    a.save(f"{cikis}/1_okuma.png")

    b = Image.new("RGB", (G, Y), ZEMIN)
    ust_cubuk(b, "I. Kısım · Bölüm 1: Bir Hayvan", "12%")
    kelime(b, cumle[2], kokler[2])
    baglam(b, cumle, 2)
    alt_cubuk(b, 320, 14, 0.18, True)
    b.save(f"{cikis}/2_durdu.png")

    c = Image.new("RGB", (G, Y), ZEMIN)
    menu(c, "Hızlı Okuma Örneği", [("Okumaya dön", ""), ("Bölümler", "22"), ("Kitaplık", ""), ("Hız", "320 k/dk"),
                                   ("Parlaklık", "%80"), ("Kök vurgusu", "Açık")], 3, True)
    c.save(f"{cikis}/3_menu.png")

    d = Image.new("RGB", (G, Y), ZEMIN)
    ust_cubuk(d, "Çekoslovakyalılaştıramadıklarımızdan", "47%")
    kelime(d, "Çekoslovakyalılaştıramadıklarımızdan", 13)
    alt_cubuk(d, 450, 3, 0.9, False)
    d.save(f"{cikis}/4_uzun_kelime.png")

    # 2× büyütülmüş tek görsel
    tum = Image.new("RGB", (G * 2 + 12, Y * 2 + 12), (40, 40, 40))
    for i, im in enumerate([a, b, c, d]):
        tum.paste(im, ((i % 2) * (G + 12), (i // 2) * (Y + 12)))
    tum = tum.resize((tum.width * 2, tum.height * 2), Image.NEAREST)
    tum.save(f"{cikis}/ekranlar.png")
    print("yazıldı:", cikis)


if __name__ == "__main__":
    main()
