#include "kitap.h"
#include "ayarlar.h"
#include <ArduinoJson.h>
#include <SD.h>
#include <algorithm>

static void* buyukBellek(size_t n) {
  void* p = psramFound() ? ps_malloc(n) : malloc(n);
  return p;
}

// ── Kitaplık ────────────────────────────────────────────────────────────────
std::vector<KitapOzet> kitaplariListele() {
  std::vector<KitapOzet> liste;
  File kok = SD.open(KITAP_KLASORU);
  if (!kok || !kok.isDirectory()) return liste;
  JsonDocument suzgec;
  suzgec["baslik"] = true;
  suzgec["kelime"] = true;
  for (File d = kok.openNextFile(); d; d = kok.openNextFile()) {
    if (!d.isDirectory()) continue;
    String ad = d.name();
    if (ad.startsWith(".")) continue;
    String yol = String(KITAP_KLASORU) + "/" + ad + "/kitap.json";
    File f = SD.open(yol);
    if (!f) continue;
    JsonDocument doc;
    if (deserializeJson(doc, f, DeserializationOption::Filter(suzgec)) == DeserializationError::Ok) {
      KitapOzet k;
      k.klasor = ad;
      k.baslik = doc["baslik"] | ad.c_str();
      k.kelime = doc["kelime"] | 0;
      liste.push_back(k);
    }
    f.close();
  }
  std::sort(liste.begin(), liste.end(), [](const KitapOzet& a, const KitapOzet& b) { return a.baslik < b.baslik; });
  return liste;
}

// ── Kitap ───────────────────────────────────────────────────────────────────
bool Kitap::ac(const String& k) {
  kapat();
  File f = SD.open(String(KITAP_KLASORU) + "/" + k + "/kitap.json");
  if (!f) return false;
  JsonDocument doc;
  DeserializationError h = deserializeJson(doc, f);
  f.close();
  if (h) return false;
  klasor = k;
  baslik = doc["baslik"] | k.c_str();
  dil = doc["dil"] | "tr";
  kokVurgusu = doc["kok_vurgusu"] | (dil == "tr");
  toplamKelime = 0;
  for (JsonObject b : doc["bolumler"].as<JsonArray>()) {
    BolumBilgi bb;
    bb.dosya = b["dosya"] | "";
    bb.baslik = b["baslik"] | "";
    bb.kisim = b["kisim"] | "";
    bb.kelime = b["kelime"] | 0;
    bb.atla = b["atla"] | false;
    toplamKelime += bb.kelime;
    bolumler.push_back(bb);
  }
  return !bolumler.empty();
}

void Kitap::bolumBosalt() {
  free(metin_); free(kayitlar_); free(onEk_);
  metin_ = nullptr; kayitlar_ = nullptr; onEk_ = nullptr;
  sayi = 0; bolum = -1;
}

void Kitap::kapat() {
  bolumBosalt();
  klasor = ""; baslik = ""; bolumler.clear(); toplamKelime = 0;
}

bool Kitap::bolumYukle(int i) {
  if (i < 0 || i >= (int)bolumler.size()) return false;
  bolumBosalt();
  File f = SD.open(String(KITAP_KLASORU) + "/" + klasor + "/" + bolumler[i].dosya);
  if (!f) return false;
  size_t boy = f.size();
  metin_ = (char*)buyukBellek(boy + 1);
  if (!metin_) { f.close(); return false; }
  size_t okunan = f.read((uint8_t*)metin_, boy);
  f.close();
  metin_[okunan] = 0;

  uint32_t satir = 0;
  for (size_t j = 0; j < okunan; j++) if (metin_[j] == '\n') satir++;
  satir++;
  kayitlar_ = (Kayit*)buyukBellek(sizeof(Kayit) * satir);
  onEk_ = (uint32_t*)buyukBellek(sizeof(uint32_t) * (satir + 1));
  if (!kayitlar_ || !onEk_) { bolumBosalt(); return false; }

  // Satırları yerinde böl: sekme ve satır sonları sıfıra çevrilir
  uint32_t n = 0, toplam = 0;
  char* p = metin_;
  char* son = metin_ + okunan;
  while (p < son) {
    char* bitis = (char*)memchr(p, '\n', son - p);
    if (!bitis) bitis = son;
    *bitis = 0;
    if (bitis > p && bitis[-1] == '\r') bitis[-1] = 0;
    char tur = *p;
    char* alan[4] = {nullptr, nullptr, nullptr, nullptr};
    int a = 0;
    for (char* q = p; *q && a < 4; ) {
      alan[a++] = q;
      char* t = strchr(q, '\t');
      if (!t) break;
      *t = 0; q = t + 1;
    }
    Kayit k{};
    if (tur == 'W' && alan[1]) {
      k.tur = TUR_KELIME;
      k.ofs = alan[1] - metin_;
      k.agirlik = alan[2] ? (uint16_t)constrain(atoi(alan[2]), 30, 1500) : 100;
      k.kok = alan[3] ? (uint8_t)atoi(alan[3]) : 0;
    } else if (tur == 'H' && alan[1]) {
      k.tur = TUR_BASLIK;
      k.ofs = alan[1] - metin_;
      k.agirlik = 0;
    } else if (tur == 'S') {
      k.tur = TUR_PARAGRAF;
      k.ofs = p - metin_;
      *p = 0;              // boş metin
    } else {
      p = bitis + 1;
      continue;
    }
    onEk_[n] = toplam;
    if (k.tur == TUR_KELIME) toplam += k.agirlik;
    kayitlar_[n++] = k;
    p = bitis + 1;
  }
  onEk_[n] = toplam;
  sayi = n;
  bolum = i;
  return n > 0;
}

// ── Cümle ve paragraf sınırları ────────────────────────────────────────────
bool cumleBitiyorMu(const char* w) {
  int n = strlen(w);
  // sondaki kapanış işaretlerini geç: " ” ’ » ) ]
  while (n > 0) {
    unsigned char c = w[n - 1];
    if (c == '"' || c == ')' || c == ']' || c == '\'') { n--; continue; }
    if (n >= 3 && (unsigned char)w[n - 3] == 0xE2 && (unsigned char)w[n - 2] == 0x80 &&
        ((unsigned char)w[n - 1] == 0x9D || (unsigned char)w[n - 1] == 0x99)) { n -= 3; continue; }   // ” ’
    if (n >= 2 && (unsigned char)w[n - 2] == 0xC2 && (unsigned char)w[n - 1] == 0xBB) { n -= 2; continue; } // »
    break;
  }
  if (n <= 0) return false;
  char c = w[n - 1];
  if (c == '.' || c == '!' || c == '?') return true;
  return n >= 3 && (unsigned char)w[n - 3] == 0xE2 && (unsigned char)w[n - 2] == 0x80 && (unsigned char)w[n - 1] == 0xA6; // …
}

bool Kitap::cumleSonu(uint32_t i) const {
  const Kayit& k = kayitlar_[i];
  if (k.tur != TUR_KELIME) return true;
  return cumleBitiyorMu(yazi(i));
}

uint32_t Kitap::cumleBasi(uint32_t i) const {
  if (sayi == 0) return 0;
  if (i >= sayi) i = sayi - 1;
  while (i > 0 && !cumleSonu(i - 1)) i--;
  while (i < sayi && kayitlar_[i].tur != TUR_KELIME) i++;   // başlık/paragraf işaretini atla
  return i < sayi ? i : sayi - 1;
}

uint32_t Kitap::oncekiCumle(uint32_t i) const {
  uint32_t b = cumleBasi(i);
  if (b == 0) return 0;
  uint32_t j = b - 1;
  while (j > 0 && kayitlar_[j].tur != TUR_KELIME) j--;
  return cumleBasi(j);
}

uint32_t Kitap::paragrafBasi(uint32_t i) const {
  if (sayi == 0) return 0;
  if (i >= sayi) i = sayi - 1;
  while (i > 0 && kayitlar_[i - 1].tur == TUR_KELIME) i--;
  while (i < sayi && kayitlar_[i].tur != TUR_KELIME) i++;
  return i < sayi ? i : sayi - 1;
}

uint32_t Kitap::oncekiParagraf(uint32_t i) const {
  uint32_t b = paragrafBasi(i);
  if (b == 0) return 0;
  uint32_t j = b - 1;
  while (j > 0 && kayitlar_[j].tur != TUR_KELIME) j--;
  return paragrafBasi(j);
}

uint32_t Kitap::kalanMs(uint32_t i, int hiz) const {
  if (sayi == 0 || hiz <= 0) return 0;
  if (i > sayi) i = sayi;
  uint64_t kalan = onEk_[sayi] - onEk_[i];
  return (uint32_t)(kalan * 600ULL / hiz);   // 60000/hız × ağırlık/100
}

float Kitap::kitapOrani(uint32_t i) const {
  if (toplamKelime == 0 || bolum < 0) return 0;
  uint32_t once = 0;
  for (int b = 0; b < bolum; b++) once += bolumler[b].kelime;
  float icinde = sayi ? (float)i / sayi : 0;
  return std::min(1.0f, (once + icinde * bolumler[bolum].kelime) / toplamKelime);
}

int Kitap::ilkOkunacakBolum(int b) const {
  for (int i = std::max(0, b); i < (int)bolumler.size(); i++)
    if (!bolumler[i].atla && bolumler[i].kelime > 0) return i;
  return -1;
}

String Kitap::alinti(uint32_t i) const {
  if (sayi == 0) return "";
  uint32_t bas = cumleBasi(i);
  uint32_t son = i;
  while (son + 1 < sayi && !cumleSonu(son)) son++;
  // çok kısa cümlede ("Hayır." gibi) bir önceki cümleyi de al
  if (son - bas < 4 && bas > 0) bas = oncekiCumle(bas);
  if (son - bas > 120) son = bas + 120;
  String s;
  for (uint32_t j = bas; j <= son; j++) {
    if (kayitlar_[j].tur != TUR_KELIME) continue;
    if (s.length()) s += ' ';
    s += yazi(j);
  }
  return s;
}

// ── İlerleme ───────────────────────────────────────────────────────────────
Ilerleme Kitap::ilerlemeOku() const {
  Ilerleme il;
  File f = SD.open(String(KITAP_KLASORU) + "/" + klasor + "/" + ILERLEME_DOSYASI);
  if (!f) return il;
  String s = f.readString();
  f.close();
  int b = -1; unsigned long k = 0; int h = 0;
  if (sscanf(s.c_str(), "%d %lu %d", &b, &k, &h) >= 2) {
    il.bolum = b; il.kayit = k; il.hiz = h;
  }
  return il;
}

void Kitap::ilerlemeYaz(uint32_t kayit, int hiz) const {
  if (!acik() || bolum < 0) return;
  String yol = String(KITAP_KLASORU) + "/" + klasor + "/" + ILERLEME_DOSYASI;
  File f = SD.open(yol, FILE_WRITE);   // ESP32'de FILE_WRITE dosyayı baştan yazar
  if (!f) return;
  f.printf("%d %lu %d\n", bolum, (unsigned long)kayit, hiz);
  f.close();
}
