#include "ekran.h"
#include "ayarlar.h"
#include "fontlar.h"
#include "kitap.h"

TFT_eSPI tft;
static TFT_eSprite sKelime(&tft);   // büyük font
static TFT_eSprite sUzun(&tft);     // orta font: uzun kelimeler, başlıklar
static TFT_eSprite sCokUzun(&tft);  // küçük font: orta fontla da sığmayan kelimeler
static TFT_eSprite sCubuk(&tft);    // küçük font: üst/alt çubuk
static TFT_eSprite sBaglam(&tft);   // küçük font: bağlam ve bildirim
static TFT_eSprite sListe(&tft);    // orta font: menüler

constexpr int LEDC_KANAL = 0;

// ── UTF-8 ─────────────────────────────────────────────────────────────────
static int baytBoyu(uint8_t c) { return c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 1; }

static uint32_t kodNoktasi(const char* s, int* boy) {
  uint8_t c = s[0];
  int n = baytBoyu(c);
  *boy = n;
  if (n == 1) return c;
  uint32_t k = c & (0x7F >> n);
  for (int i = 1; i < n; i++) k = (k << 6) | (s[i] & 0x3F);
  return k;
}

int utf8Uzunluk(const char* s) {
  int n = 0;
  while (*s) { s += baytBoyu(*s); n++; }
  return n;
}

int utf8Bayt(const char* s, int harf) {
  const char* p = s;
  while (*p && harf-- > 0) p += baytBoyu(*p);
  return p - s;
}

static bool noktalamaMi(uint32_t k) {
  if (k < 0x80) return !isalnum((int)k);
  switch (k) {
    case 0xAB: case 0xBB: case 0xB7: case 0x2013: case 0x2014: case 0x2018: case 0x2019:
    case 0x201C: case 0x201D: case 0x201E: case 0x2026: case 0x2039: case 0x203A: return true;
    default: return false;
  }
}

// Odak harfi (ORP): hazırlayıcının önizlemesiyle aynı kural
static int odakIndeksi(int n) { return n <= 1 ? 0 : n <= 5 ? 1 : n <= 9 ? 2 : n <= 13 ? 3 : 4; }

// ── Başlatma ──────────────────────────────────────────────────────────────
static void spriteKur(TFT_eSprite& s, int g, int y, const uint8_t* font) {
  s.setColorDepth(16);
  s.createSprite(g, y);
  s.loadFont(font);
  s.setTextWrap(false);
}

namespace ekran {

void baslat() {
  tft.init();
  tft.setRotation(1);   // yatay; ters görünürse 3 yap
  tft.fillScreen(R_ZEMIN);
  ledcSetup(LEDC_KANAL, 5000, 8);
  ledcAttachPin(PIN_ARKA_ISIK, LEDC_KANAL);
  spriteKur(sKelime, EKRAN_G, KELIME_H, FONT_KELIME);
  spriteKur(sUzun, EKRAN_G, KELIME_H, FONT_ORTA);
  spriteKur(sCokUzun, EKRAN_G, KELIME_H, FONT_KUCUK);
  spriteKur(sCubuk, EKRAN_G, ALT_Y, FONT_KUCUK);
  spriteKur(sBaglam, EKRAN_G, BAGLAM_H, FONT_KUCUK);
  spriteKur(sListe, EKRAN_G, EKRAN_Y - UST_Y, FONT_ORTA);
}

void parlaklik(int yuzde) {
  yuzde = constrain(yuzde, 5, 100);
  ledcWrite(LEDC_KANAL, map(yuzde, 0, 100, 0, 255));
}

void temizle() { tft.fillScreen(R_ZEMIN); }

// ── Kelime ────────────────────────────────────────────────────────────────
static void odakCizgileri(TFT_eSprite& s, int x) {
  s.drawFastVLine(x, 0, 9, R_ODAK_SOLUK);
  s.drawFastVLine(x, KELIME_H - 9, 9, R_ODAK_SOLUK);
}

static void kelimeCiz(TFT_eSprite& s, const char* w, uint8_t kok, bool vurgu) {
  s.fillSprite(R_ZEMIN);
  int toplam = utf8Uzunluk(w);

  // baştaki ve sondaki noktalama, harf sayımına girmez
  int bas = 0, son = toplam, b;
  {
    const char* p = w;
    while (*p && noktalamaMi(kodNoktasi(p, &b))) { p += b; bas++; }
    int i = 0; son = bas;
    for (const char* q = w; *q; q += b, i++) { if (!noktalamaMi(kodNoktasi(q, &b))) son = i + 1; }
  }
  int harf = max(1, son - bas);
  int odak = min(toplam - 1, bas + odakIndeksi(harf));

  int bOdak = utf8Bayt(w, odak);
  int bOdakSon = utf8Bayt(w, odak + 1);
  String once = String(w).substring(0, bOdak);
  String odakHarf = String(w).substring(bOdak, bOdakSon);

  // textWidth son harfte ilerleme yerine çizim genişliğini sayar; ilerlemeleri toplamak için "|" ekleyip çıkar
  int gOnce = s.textWidth(once + "|") - s.textWidth("|");
  int gOdak = s.textWidth(odakHarf);
  int gTum = s.textWidth(w);
  int x0 = ODAK_X - gOnce - gOdak / 2;
  if (x0 + gTum > EKRAN_G - KENAR) x0 = EKRAN_G - KENAR - gTum;
  if (x0 < KENAR) x0 = KENAR;
  int odakOrta = x0 + gOnce + gOdak / 2;

  int yazYuk = s.gFont.maxAscent + s.gFont.maxDescent;
  int y = (KELIME_H - yazYuk) / 2;
  odakCizgileri(s, odakOrta);

  // harf harf renklendir: kök beyaz, ekler soluk, odak kırmızı
  int kokSon = (vurgu && kok > 0) ? bas + kok : -1;
  s.setCursor(x0, y);
  const char* p = w;
  int i = 0;
  while (*p) {
    int boy = baytBoyu(*p);
    uint16_t renk;
    if (i == odak) renk = R_ODAK;
    else if (kokSon < 0) renk = R_KOK;
    else renk = (i >= bas && i < kokSon) ? R_KOK : R_EK;
    // aynı renkteki ardışık harfleri tek parça yaz
    int j = i + 1;
    const char* q = p + boy;
    while (*q) {
      uint16_t r2 = (j == odak) ? R_ODAK : (kokSon < 0) ? R_KOK : (j >= bas && j < kokSon) ? R_KOK : R_EK;
      if (r2 != renk) break;
      q += baytBoyu(*q); j++;
    }
    s.setTextColor(renk, R_ZEMIN);
    s.print(String(p).substring(0, q - p));
    p = q; i = j;
  }
}

void kelime(const char* w, uint8_t kok, bool kokVurgusu) {
  const int en = EKRAN_G - 2 * KENAR;
  TFT_eSprite& s = sKelime.textWidth(w) <= en ? sKelime : sUzun.textWidth(w) <= en ? sUzun : sCokUzun;
  kelimeCiz(s, w, kok, kokVurgusu);
  s.pushSprite(0, KELIME_Y0);
}

void baslik(const char* b) {
  sUzun.fillSprite(R_ZEMIN);
  sUzun.setTextColor(R_ODAK, R_ZEMIN);
  sUzun.setTextDatum(MC_DATUM);
  String s(b);
  if (sUzun.textWidth(s) > EKRAN_G - 2 * KENAR) {
    while (s.length() > 4 && sUzun.textWidth(s + "…") > EKRAN_G - 2 * KENAR) s.remove(s.length() - 1);
    s += "…";
  }
  sUzun.drawString(s, EKRAN_G / 2, KELIME_H / 2);
  sUzun.setTextDatum(TL_DATUM);
  sUzun.pushSprite(0, KELIME_Y0);
}

// ── Çubuklar ──────────────────────────────────────────────────────────────
static String sigdir(TFT_eSprite& s, String t, int en) {
  if (s.textWidth(t) <= en) return t;
  while (t.length() > 1 && s.textWidth(t + "…") > en) {
    int i = t.length() - 1;                       // son harfi bütün olarak sil (UTF-8)
    while (i > 0 && ((uint8_t)t[i] & 0xC0) == 0x80) i--;
    t.remove(i);
  }
  return t + "…";
}

void ustCubuk(const String& sol, const String& sag) {
  sCubuk.fillSprite(R_ZEMIN);
  sCubuk.setTextColor(R_YAZI, R_ZEMIN);
  int gSag = sCubuk.textWidth(sag);
  sCubuk.setTextDatum(ML_DATUM);
  sCubuk.drawString(sigdir(sCubuk, sol, EKRAN_G - 2 * KENAR - gSag - 12), KENAR, UST_Y / 2);
  sCubuk.setTextDatum(MR_DATUM);
  sCubuk.setTextColor(R_SOLUK, R_ZEMIN);
  sCubuk.drawString(sag, EKRAN_G - KENAR, UST_Y / 2);
  sCubuk.setTextDatum(TL_DATUM);
  sCubuk.drawFastHLine(0, UST_Y - 1, EKRAN_G, R_CUBUK);
  sCubuk.pushSprite(0, 0, 0, 0, EKRAN_G, UST_Y);
}

void altCubuk(int hiz, uint32_t kalanMs, float oran, bool durdu) {
  sCubuk.fillSprite(R_ZEMIN);
  int doluluk = (int)(constrain(oran, 0.0f, 1.0f) * EKRAN_G);
  sCubuk.fillRect(0, 0, EKRAN_G, 3, R_CUBUK);
  sCubuk.fillRect(0, 0, doluluk, 3, R_VURGU);
  sCubuk.setTextDatum(ML_DATUM);
  sCubuk.setTextColor(durdu ? R_VURGU : R_YAZI, R_ZEMIN);
  sCubuk.drawString(durdu ? String("Durdu · ") + hiz + " k/dk" : String(hiz) + " k/dk", KENAR, 3 + (ALT_Y - 3) / 2);
  uint32_t dk = (kalanMs + 59999) / 60000;
  String sag = dk >= 60 ? String("bölüm sonu ") + dk / 60 + " sa " + dk % 60 + " dk" : String("bölüm sonu ") + dk + " dk";
  sCubuk.setTextDatum(MR_DATUM);
  sCubuk.setTextColor(R_SOLUK, R_ZEMIN);
  sCubuk.drawString(sag, EKRAN_G - KENAR, 3 + (ALT_Y - 3) / 2);
  sCubuk.setTextDatum(TL_DATUM);
  sCubuk.pushSprite(0, EKRAN_Y - ALT_Y);
}

// ── Bağlam ve bildirim ────────────────────────────────────────────────────
void baglam(const Kitap& k, uint32_t i) {
  sBaglam.fillSprite(R_ZEMIN);
  const int en = EKRAN_G - 2 * KENAR;
  const int satirYuk = sBaglam.gFont.yAdvance + 2;
  const int satirSayisi = BAGLAM_H / satirYuk;

  // cümlenin başından (en fazla 10 kelime geri) başlayıp satırlara sığdır
  // TFT_eSPI tek başına " " genişliğini 0 ölçer; iki harf arasındaki boşluktan hesapla
  const int bosluk1 = sBaglam.textWidth("a a") - sBaglam.textWidth("aa");
  uint32_t bas = k.cumleBasi(i);
  while (bas < i && (int)(i - bas) > 10) bas++;
  int x = 0, satir = 0;
  for (uint32_t j = bas; j < k.sayi && satir < satirSayisi; j++) {
    const Kayit& r = k.kayit(j);
    if (r.tur == TUR_PARAGRAF) { if (j > bas) { x = 0; satir++; } continue; }
    if (r.tur == TUR_BASLIK) continue;
    const char* w = k.yazi(j);
    int g = sBaglam.textWidth(w);
    int bosluk = x ? bosluk1 : 0;
    if (x && x + bosluk + g > en) { x = 0; satir++; bosluk = 0; if (satir >= satirSayisi) break; }
    sBaglam.setTextColor(j == i ? R_VURGU : (j < i ? R_SOLUK : R_YAZI), R_ZEMIN);
    sBaglam.setCursor(KENAR + x + bosluk, satir * satirYuk + 2);
    sBaglam.print(w);
    x += bosluk + g;
  }
  sBaglam.pushSprite(0, BAGLAM_Y0);
}

void baglamTemizle() {
  sBaglam.fillSprite(R_ZEMIN);
  sBaglam.pushSprite(0, BAGLAM_Y0);
}

void bildirim(const String& yazi) {
  sBaglam.fillSprite(R_ZEMIN);
  int g = sBaglam.textWidth(yazi) + 24;
  int y = (BAGLAM_H - 26) / 2;
  sBaglam.fillRoundRect((EKRAN_G - g) / 2, y, g, 26, 13, R_SECIM);
  sBaglam.setTextColor(R_KOK, R_SECIM);
  sBaglam.setTextDatum(MC_DATUM);
  sBaglam.drawString(yazi, EKRAN_G / 2, y + 13);
  sBaglam.setTextDatum(TL_DATUM);
  sBaglam.pushSprite(0, BAGLAM_Y0);
}

// ── Liste / menü ──────────────────────────────────────────────────────────
void liste(const String& baslik, const std::vector<Oge>& ogeler, int secili, bool duzenleniyor) {
  ustCubuk(baslik, ogeler.empty() ? String("") : String(secili + 1) + "/" + ogeler.size());
  sListe.fillSprite(R_ZEMIN);
  const int satirYuk = 34;
  const int gorunen = (EKRAN_Y - UST_Y) / satirYuk;
  int ilk = constrain(secili - gorunen / 2, 0, max(0, (int)ogeler.size() - gorunen));
  for (int n = 0; n < gorunen && ilk + n < (int)ogeler.size(); n++) {
    int k = ilk + n;
    const Oge& o = ogeler[k];
    int y = n * satirYuk + 2;
    bool sec = k == secili;
    uint16_t zemin = sec ? R_SECIM : R_ZEMIN;
    if (sec) sListe.fillRoundRect(4, y, EKRAN_G - 8, satirYuk - 4, 6, zemin);
    if (sec) sListe.fillRect(4, y + 6, 3, satirYuk - 16, R_VURGU);
    int gDeger = 0;
    if (o.deger.length()) {
      String d = (sec && duzenleniyor) ? String("‹ ") + o.deger + " ›" : o.deger;
      gDeger = sListe.textWidth(d);
      sListe.setTextColor(sec && duzenleniyor ? R_VURGU : R_SOLUK, zemin);
      sListe.setTextDatum(MR_DATUM);
      sListe.drawString(d, EKRAN_G - 16, y + (satirYuk - 4) / 2);
    }
    sListe.setTextColor(o.soluk ? R_SOLUK : R_KOK, zemin);
    sListe.setTextDatum(ML_DATUM);
    sListe.drawString(sigdir(sListe, o.yazi, EKRAN_G - 32 - gDeger - (gDeger ? 12 : 0)), 16, y + (satirYuk - 4) / 2);
  }
  sListe.setTextDatum(TL_DATUM);
  sListe.pushSprite(0, UST_Y);
}

// ── Mesaj ─────────────────────────────────────────────────────────────────
void mesaj(const String& baslik, const std::vector<String>& satirlar, uint16_t baslikRengi) {
  tft.fillScreen(R_ZEMIN);
  sListe.fillSprite(R_ZEMIN);
  sListe.setTextDatum(TC_DATUM);
  sListe.setTextColor(baslikRengi, R_ZEMIN);
  int y = 30;
  sListe.drawString(baslik, EKRAN_G / 2, y);
  sListe.setTextDatum(TL_DATUM);
  sListe.pushSprite(0, 0);
  sBaglam.fillSprite(R_ZEMIN);
  // açıklama satırları küçük fontla, ortada
  int satirYuk = sBaglam.gFont.yAdvance + 4;
  y = 80;
  for (const String& s : satirlar) {
    sCubuk.fillSprite(R_ZEMIN);
    sCubuk.setTextColor(R_YAZI, R_ZEMIN);
    sCubuk.setTextDatum(MC_DATUM);
    sCubuk.drawString(sigdir(sCubuk, s, EKRAN_G - 2 * KENAR), EKRAN_G / 2, ALT_Y / 2);
    sCubuk.setTextDatum(TL_DATUM);
    sCubuk.pushSprite(0, y);
    y += satirYuk + 2;
    if (y > EKRAN_Y - ALT_Y) break;
  }
}

// ── Tanı ekranı ───────────────────────────────────────────────────────────
void tani(int32_t enc, bool e, bool g, bool a, bool m, const String& sd, bool ilk) {
  if (ilk) {
    tft.fillScreen(R_ZEMIN);
    const uint16_t renk[4] = {TFT_RED, TFT_GREEN, TFT_BLUE, TFT_WHITE};
    const char* ad[4] = {"Kırmızı", "Yeşil", "Mavi", "Beyaz"};
    for (int i = 0; i < 4; i++) {
      tft.fillRect(i * 80, 0, 80, 60, renk[i]);
      sCubuk.fillSprite(R_ZEMIN);
      sCubuk.setTextColor(R_KOK, R_ZEMIN);
      sCubuk.setTextDatum(MC_DATUM);
      sCubuk.drawString(ad[i], 40, ALT_Y / 2);
      sCubuk.pushSprite(i * 80, 62, 0, 0, 80, ALT_Y);
    }
  }
  sListe.fillSprite(R_ZEMIN);
  sListe.setTextColor(R_KOK, R_ZEMIN);
  sListe.setCursor(KENAR, 4);
  sListe.printf("Encoder: %ld", (long)enc);
  auto d = [&](const char* ad, bool b, int x, int y) {
    sListe.fillRoundRect(x, y, 96, 30, 6, b ? R_VURGU : R_SECIM);
    sListe.setTextColor(R_KOK, b ? R_VURGU : R_SECIM);
    sListe.setTextDatum(MC_DATUM);
    sListe.drawString(ad, x + 48, y + 15);
    sListe.setTextDatum(TL_DATUM);
  };
  d("Enc", e, 8, 36); d("Geri", g, 112, 36); d("Alıntı", a, 216, 36);
  d("Menü", m, 8, 72);
  sListe.setTextColor(R_YAZI, R_ZEMIN);
  sListe.setCursor(112, 76);
  sListe.print(sd);
  sListe.setTextColor(R_SOLUK, R_ZEMIN);
  sListe.setCursor(KENAR, 116);
  sListe.print("Çıkış: Menü'ye uzun bas");
  sListe.pushSprite(0, 92, 0, 0, EKRAN_G, EKRAN_Y - 92);
}

}  // namespace ekran
