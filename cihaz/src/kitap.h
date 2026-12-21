#pragma once
#include <Arduino.h>
#include <vector>

// SD karttaki paket (Kitap Hazırlayıcı çıktısı):
//   /kitaplar/<Kitap>/kitap.json
//   /kitaplar/<Kitap>/bolumNN.txt   satırları:  W<TAB>kelime<TAB>süre×100<TAB>kök_uzunluğu  |  H<TAB>başlık  |  S
//   /kitaplar/<Kitap>/ilerleme.txt  (cihaz yazar: bölüm kayıt hız)

enum : uint8_t { TUR_KELIME = 0, TUR_BASLIK = 1, TUR_PARAGRAF = 2 };

struct Kayit {
  uint32_t ofs;        // metin tamponundaki yeri (sıfırla biten UTF-8)
  uint16_t agirlik;    // süre çarpanı × 100
  uint8_t kok;         // kök uzunluğu (harf), 0 = vurgu yok
  uint8_t tur;
};

struct KitapOzet {
  String klasor, baslik;
  uint32_t kelime = 0;
};

struct BolumBilgi {
  String dosya, baslik, kisim;
  uint32_t kelime = 0;
  bool atla = false;
};

struct Ilerleme {
  int bolum = -1;
  uint32_t kayit = 0;
  int hiz = 0;
};

std::vector<KitapOzet> kitaplariListele();

class Kitap {
public:
  bool ac(const String& klasor);          // kitap.json okunur
  bool bolumYukle(int i);                 // bölüm PSRAM'e alınır
  void kapat();

  bool acik() const { return !klasor.isEmpty(); }
  String klasor, baslik, dil;
  bool kokVurgusu = false;
  uint32_t toplamKelime = 0;
  std::vector<BolumBilgi> bolumler;

  // yüklü bölüm
  int bolum = -1;
  uint32_t sayi = 0;
  const Kayit& kayit(uint32_t i) const { return kayitlar_[i]; }
  const char* yazi(uint32_t i) const { return metin_ + kayitlar_[i].ofs; }

  // gezinme yardımcıları
  uint32_t cumleBasi(uint32_t i) const;   // i'nin içinde bulunduğu cümlenin ilk kelimesi
  uint32_t oncekiCumle(uint32_t i) const; // bir önceki cümlenin başı
  uint32_t paragrafBasi(uint32_t i) const;
  uint32_t oncekiParagraf(uint32_t i) const;
  uint32_t kalanMs(uint32_t i, int hiz) const;    // bölüm sonuna kalan süre
  float kitapOrani(uint32_t i) const;             // 0..1
  int ilkOkunacakBolum(int baslangic) const;      // "atla" işaretlileri geçer, yoksa -1
  String alinti(uint32_t i) const;                // i'nin cümlesi (çok kısaysa komşularıyla)

  Ilerleme ilerlemeOku() const;
  void ilerlemeYaz(uint32_t kayit, int hiz) const;

private:
  char* metin_ = nullptr;
  Kayit* kayitlar_ = nullptr;
  uint32_t* onEk_ = nullptr;              // kelime ağırlıklarının birikimli toplamı
  bool cumleSonu(uint32_t i) const;
  void bolumBosalt();
};

bool cumleBitiyorMu(const char* kelime);
