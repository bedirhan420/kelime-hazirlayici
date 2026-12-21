"""
TFT_eSPI için Türkçe karakterli yumuşak (anti-aliased) fontlar üretir → src/fontlar.h

Kullanım:  python araclar/font_uret.py        (cihaz klasöründe; Pillow gerekir)

Font: Atkinson Hyperlegible Next (SIL Open Font License, fontlar/OFL.txt).
Okunabilirlik için tasarlandı; harfler (I/l/1, O/0) birbirine benzemez.

Çıktı biçimi TFT_eSPI'nin .vlw biçimidir (büyük-endian):
  başlık:  glif_sayısı, sürüm(11), boyut, 0, ascent, descent        (6 × int32)
  her glif: unicode, yükseklik, genişlik, ilerleme, dY, dX, 0       (7 × int32)
  sonra tüm gliflerin 8 bitlik alfa bitmapleri sırayla
"""
import os
import struct

from PIL import Image, ImageDraw, ImageFont

KOK = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TTF = os.path.join(KOK, "fontlar", "AtkinsonHyperlegibleNext.ttf")
CIKIS = os.path.join(KOK, "src", "fontlar.h")

# ad, piksel boyu, kalınlık (200–800)
FONTLAR = [
    ("FONT_KELIME", 42, 560),   # okunan kelime
    ("FONT_ORTA", 24, 520),     # uzun kelimeler, başlıklar, menü
    ("FONT_KUCUK", 16, 480),    # durum çubukları, bağlam
]

KARAKTERLER = (
    list(range(0x20, 0x7F))          # ASCII
    + list(range(0xA0, 0x180))       # Latin-1 + Latin Genişletilmiş-A (ç ğ ı İ ö ş ü, é à ñ ...)
    + [0x2010, 0x2011, 0x2012, 0x2013, 0x2014, 0x2015, 0x2018, 0x2019, 0x201A, 0x201C, 0x201D,
       0x201E, 0x2020, 0x2022, 0x2026, 0x2030, 0x2039, 0x203A, 0x20AC, 0x20BA, 0x2122, 0x2192]
)


def vlw(boyut, kalinlik):
    font = ImageFont.truetype(TTF, boyut)
    font.set_variation_by_axes([kalinlik])
    from fontTools.ttLib import TTFont
    cmap = TTFont(TTF).getBestCmap()
    ascent, descent = font.getmetrics()

    metrik, bitmapler = [], []
    for kod in KARAKTERLER:
        if kod not in cmap:
            continue
        ch = chr(kod)
        ilerleme = max(0, round(font.getlength(ch)))
        if kod == 0x20 or kod == 0xA0:
            metrik.append((kod, 0, 0, ilerleme, 0, 0))
            bitmapler.append(b"")
            continue
        sol, ust, sag, alt = font.getbbox(ch, anchor="ls")   # taban çizgisine göre
        gen, yuk = max(0, sag - sol), max(0, alt - ust)
        if gen == 0 or yuk == 0:
            metrik.append((kod, 0, 0, ilerleme, 0, 0))
            bitmapler.append(b"")
            continue
        img = Image.new("L", (gen, yuk), 0)
        ImageDraw.Draw(img).text((-sol, -ust), ch, font=font, fill=255, anchor="ls")
        assert gen < 256 and yuk < 256 and ilerleme < 256
        metrik.append((kod, yuk, gen, ilerleme, -ust, sol))
        bitmapler.append(img.tobytes())

    veri = struct.pack(">6i", len(metrik), 11, boyut, 0, ascent, descent)
    for kod, yuk, gen, ilr, dy, dx in metrik:
        veri += struct.pack(">7i", kod, yuk, gen, ilr, dy, dx, 0)
    veri += b"".join(bitmapler)
    return veri, len(metrik)


def main():
    parcalar = ["// Otomatik üretildi: araclar/font_uret.py — elle düzenleme.",
                "// Font: Atkinson Hyperlegible Next, SIL Open Font License 1.1 (fontlar/OFL.txt)",
                "#pragma once", "#include <Arduino.h>", ""]
    toplam = 0
    for ad, boyut, kal in FONTLAR:
        veri, glif = vlw(boyut, kal)
        toplam += len(veri)
        satirlar = [", ".join(f"0x{b:02X}" for b in veri[i:i + 24]) for i in range(0, len(veri), 24)]
        parcalar.append(f"// {boyut}px, kalınlık {kal}, {glif} glif, {len(veri)} bayt")
        parcalar.append(f"const uint8_t {ad}[] PROGMEM = {{\n  " + ",\n  ".join(satirlar) + "\n};\n")
        print(f"{ad}: {boyut}px, {glif} glif, {len(veri) / 1024:.0f} KB")
    with open(CIKIS, "w", encoding="utf-8") as f:
        f.write("\n".join(parcalar))
    print(f"Toplam {toplam / 1024:.0f} KB → {CIKIS}")


if __name__ == "__main__":
    main()
