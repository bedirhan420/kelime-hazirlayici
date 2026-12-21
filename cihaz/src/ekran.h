#pragma once
#include <Arduino.h>
#include <TFT_eSPI.h>
#include <vector>

class Kitap;

extern TFT_eSPI tft;

namespace ekran {
void baslat();
void parlaklik(int yuzde);                       // 5..100
void temizle();

// okuma görünümü
void kelime(const char* w, uint8_t kok, bool kokVurgusu);
void baslik(const char* b);                      // bölüm içi başlık ya da bölüm geçişi
void ustCubuk(const String& sol, const String& sag);
void altCubuk(int hiz, uint32_t kalanMs, float bolumOrani, bool durdu);
void baglam(const Kitap& k, uint32_t i);         // duraklatınca çevredeki kelimeler
void baglamTemizle();
void bildirim(const String& yazi);               // bağlam alanında kısa mesaj

// menü / liste
struct Oge {
  String yazi, deger;
  bool soluk;
  Oge(const String& y = "", const String& d = "", bool s = false) : yazi(y), deger(d), soluk(s) {}
};
void liste(const String& baslik, const std::vector<Oge>& ogeler, int secili, bool duzenleniyor);

// tam ekran mesaj (hata, açılış, kitap bitti)
void mesaj(const String& baslik, const std::vector<String>& satirlar, uint16_t baslikRengi = 0xFFFF);

// tanı: renkler, butonlar, encoder, SD
void tani(int32_t enc, bool e, bool g, bool a, bool m, const String& sd, bool ilkCizim);
}

// UTF-8 yardımcıları
int utf8Uzunluk(const char* s);
int utf8Bayt(const char* s, int harf);           // ilk "harf" kod noktasının bayt uzunluğu
