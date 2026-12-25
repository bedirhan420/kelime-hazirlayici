// Kelime · hızlı okuma cihazı — 1. aşama
// Ekran + SD kart + encoder + 3 buton. Kitaplar "Kitap Hazırlayıcı" ile hazırlanır.
//
// Okurken:   encoder bas → başlat/durdur · çevir → hız (okurken) ya da kelime kelime gez (dururken)
//            Geri → cümle başına (uzun: paragraf başına) · Alıntı → cümleyi kaydet · Menü → menü
// Menüde:    çevir → seç · bas → aç/değiştir · Menü → geri

#include <Arduino.h>
#include <Preferences.h>
#include <SD.h>
#include <SPI.h>
#include <functional>

#include "ayarlar.h"
#include "ekran.h"
#include "girdi.h"
#include "kitap.h"

static Preferences tercih;
static Kitap kitap;

// ── Ayarlar (kalıcı) ────────────────────────────────────────────────────────
static int hiz = 300;
static int isik = 80;
static bool kokAcik = true;

// ── Okuma durumu ────────────────────────────────────────────────────────────
static uint32_t idx = 0;              // yüklü bölümde gösterilen kayıt
static bool oynuyor = false;
static uint32_t sonraki = 0;          // bir sonraki kelimenin zamanı (ms)
static int rampa = 0;                 // başlatınca ilk kelimeler biraz yavaş
static bool ilkiBekliyor = false;     // bölüm başlığından sonra idx artırılmadan gösterilecek
static uint32_t sonKayit = 0, sonCubuk = 0, bildirimBitis = 0;

enum class Mod { ACILIS, HATA, OKUMA, LISTE, TANI };
static Mod mod = Mod::ACILIS;

// ── Liste (menü) altyapısı ─────────────────────────────────────────────────
struct Liste {
  String baslik;
  std::function<std::vector<ekran::Oge>()> ogeler;
  std::function<void(int)> sec;             // bas
  std::function<bool(int, int)> ayarla;     // düzenlenebilir satırda çevirme; true dönerse düzenleme modu var
  std::function<void()> geri;
  int secili = 0;
  bool duzenleniyor = false;
};
static Liste liste;

static void listeCiz() { ekran::liste(liste.baslik, liste.ogeler(), liste.secili, liste.duzenleniyor); }
static void listeAc(Liste l) { liste = l; mod = Mod::LISTE; ekran::temizle(); listeCiz(); }

static void anaMenu();
static void kitaplikMenu();
static void okumayaDon(bool baslat);
static void taniAc();

// Menü butonu ya da ekran modülündeki K0 tuşu
static Olay menuOlay() {
  Olay a = dMenu.oku(), b = dK0.oku();
  return a != Olay::YOK ? a : b;
}
static bool menuBasili() { return dMenu.basili() || dK0.basili(); }

// ── Yardımcılar ────────────────────────────────────────────────────────────
static void ayarKaydet() {
  tercih.putInt("hiz", hiz);
  tercih.putInt("isik", isik);
  tercih.putBool("kok", kokAcik);
}

static void ilerlemeKaydet() {
  if (kitap.acik() && kitap.bolum >= 0) kitap.ilerlemeYaz(idx, hiz);
  sonKayit = millis();
}

static String bolumAdi(int b) {
  if (b < 0 || b >= (int)kitap.bolumler.size()) return "";
  const BolumBilgi& bb = kitap.bolumler[b];
  return bb.kisim.length() ? bb.kisim + " · " + bb.baslik : bb.baslik;
}

static void ustCubukCiz() {
  ekran::ustCubuk(bolumAdi(kitap.bolum), String((int)(kitap.kitapOrani(idx) * 100 + 0.5f)) + "%");
}

static void altCubukCiz() {
  float oran = kitap.sayi ? (float)idx / kitap.sayi : 0;
  ekran::altCubuk(hiz, kitap.kalanMs(idx, hiz), oran, !oynuyor);
  sonCubuk = millis();
}

static void kayitGoster(uint32_t i) {
  const Kayit& k = kitap.kayit(i);
  if (k.tur == TUR_KELIME) ekran::kelime(kitap.yazi(i), k.kok, kokAcik && kitap.kokVurgusu);
  else if (k.tur == TUR_BASLIK) ekran::baslik(kitap.yazi(i));
}

static uint32_t kelimeyeIlerle(uint32_t i) {       // i ya da sonraki ilk kelime
  while (i < kitap.sayi && kitap.kayit(i).tur != TUR_KELIME) i++;
  return i < kitap.sayi ? i : (kitap.sayi ? kitap.sayi - 1 : 0);
}

static void bildir(const String& s) {
  ekran::bildirim(s);
  bildirimBitis = millis() + 1400;
}

static void durgunEkran() {          // duraklatılmış okuma görünümü
  kayitGoster(idx);
  ekran::baglam(kitap, idx);
  ustCubukCiz();
  altCubukCiz();
}

// ── Kitap ve bölüm açma ────────────────────────────────────────────────────
static bool bolumAc(int b, uint32_t kayit) {
  ekran::bildirim("Bölüm yükleniyor…");
  if (!kitap.bolumYukle(b)) return false;
  idx = kelimeyeIlerle(min(kayit, kitap.sayi ? kitap.sayi - 1 : 0));
  return true;
}

static bool kitapAc(const String& klasor) {
  if (!kitap.ac(klasor)) return false;
  tercih.putString("son", klasor);
  Ilerleme il = kitap.ilerlemeOku();
  int b = il.bolum;
  uint32_t k = il.kayit;
  if (b < 0 || b >= (int)kitap.bolumler.size()) { b = kitap.ilkOkunacakBolum(0); k = 0; }
  if (b < 0) b = 0;
  return bolumAc(b, k);
}

// ── Okuma ──────────────────────────────────────────────────────────────────
static void durdur() {
  if (!oynuyor) return;
  oynuyor = false;
  ilerlemeKaydet();
  ayarKaydet();
  durgunEkran();
}

static void baslat() {
  if (!kitap.sayi) return;
  oynuyor = true;
  ilkiBekliyor = false;
  rampa = 3;
  ekran::baglamTemizle();
  kayitGoster(idx);
  altCubukCiz();
  uint32_t taban = 60000 / hiz;
  sonraki = millis() + taban * kitap.kayit(idx).agirlik / 100 * 2;   // ilk kelimede biraz bekle
}

static void okumayaDon(bool hemenBaslat) {
  mod = Mod::OKUMA;
  ekran::temizle();
  durgunEkran();
  if (hemenBaslat) baslat();
}

static void kitapBitti() {
  oynuyor = false;
  ilerlemeKaydet();
  ekran::mesaj("Kitap bitti", {kitap.baslik, "", "Tebrikler. Kitaplık açılıyor…"}, R_VURGU);
  delay(2500);
  kitaplikMenu();
}

static void kayitZamanla(uint32_t simdi) {
  const Kayit& k = kitap.kayit(idx);
  uint32_t taban = 60000 / hiz;
  if (k.tur == TUR_PARAGRAF) { sonraki = simdi; return; }   // duraklama önceki kelimenin ağırlığında
  kayitGoster(idx);
  if (k.tur == TUR_BASLIK) { sonraki = simdi + max<uint32_t>(1200, taban * 4); return; }
  uint32_t sure = taban * k.agirlik / 100;
  if (rampa > 0) { sure = sure * (rampa == 3 ? 160 : rampa == 2 ? 135 : 115) / 100; rampa--; }
  sonraki = simdi + sure;
}

static void sonrakiKayit() {
  uint32_t simdi = millis();
  if (ilkiBekliyor) { ilkiBekliyor = false; kayitZamanla(simdi); return; }
  if (idx + 1 < kitap.sayi) { idx++; kayitZamanla(simdi); return; }

  // bölüm sonu: "atla" işaretli bölümleri geçerek sonrakine
  int b = kitap.ilkOkunacakBolum(kitap.bolum + 1);
  if (b < 0) { kitapBitti(); return; }
  if (!bolumAc(b, 0)) { oynuyor = false; durgunEkran(); bildir("Bölüm açılamadı"); return; }
  ilerlemeKaydet();
  ekran::baglamTemizle();
  ustCubukCiz();
  ekran::baslik(bolumAdi(b).c_str());       // bölüm adı 1,8 sn görünür
  sonraki = simdi + 1800;
  rampa = 3;
  ilkiBekliyor = true;                       // bolumAc idx'i ilk kelimeye koydu
}

static void okumaDongusu() {
  // encoder çevirme
  int32_t d = encoder::adimAl();
  if (d) {
    if (oynuyor) {
      hiz = constrain(hiz + d * HIZ_ADIM, HIZ_EN_AZ, HIZ_EN_COK);
      bildir(String("Hız ") + hiz + " kelime/dk");
      altCubukCiz();
    } else if (kitap.sayi) {
      int32_t yeni = idx;
      int adim = d > 0 ? 1 : -1;
      for (int n = 0; n < abs(d); n++) {
        do { yeni += adim; } while (yeni > 0 && yeni < (int32_t)kitap.sayi && kitap.kayit(yeni).tur != TUR_KELIME);
      }
      idx = constrain(yeni, 0, (int32_t)kitap.sayi - 1);
      idx = kelimeyeIlerle(idx);
      durgunEkran();
    }
  }

  // butonlar
  if (dEnc.oku() == Olay::KISA) { if (oynuyor) durdur(); else baslat(); }

  Olay g = dGeri.oku();
  if (g != Olay::YOK && kitap.sayi) {
    uint32_t cb = kitap.cumleBasi(idx);
    if (g == Olay::UZUN) idx = kitap.oncekiParagraf(idx);
    else idx = (idx - cb < 3) ? kitap.oncekiCumle(idx) : cb;
    if (oynuyor) { rampa = 3; kayitGoster(idx); sonraki = millis() + 60000 / hiz * 2; bildir(g == Olay::UZUN ? "Paragraf başı" : "Cümle başı"); }
    else durgunEkran();
  }

  if (dAlinti.oku() == Olay::KISA && kitap.sayi) {
    File f = SD.open(ALINTI_DOSYASI, FILE_APPEND);
    if (f) {
      f.printf("— %s · %s\n%s\n\n", kitap.baslik.c_str(), bolumAdi(kitap.bolum).c_str(), kitap.alinti(idx).c_str());
      f.close();
      bildir("Alıntı kaydedildi");
    } else bildir("Alıntı yazılamadı");
  }

  if (menuOlay() == Olay::KISA) { durdur(); anaMenu(); return; }

  // zamanlama
  uint32_t simdi = millis();
  if (oynuyor && (int32_t)(simdi - sonraki) >= 0) {
    sonrakiKayit();
    if (!oynuyor) return;
  }
  if (bildirimBitis && (int32_t)(simdi - bildirimBitis) >= 0) {
    bildirimBitis = 0;
    if (oynuyor) ekran::baglamTemizle(); else ekran::baglam(kitap, idx);
  }
  if (oynuyor && simdi - sonCubuk > 1000) { altCubukCiz(); ustCubukCiz(); }
  if (oynuyor && simdi - sonKayit > KAYIT_ARALIGI_MS) ilerlemeKaydet();
}

// ── Menüler ────────────────────────────────────────────────────────────────
static void bolumlerMenu() {
  Liste l;
  l.baslik = "Bölümler";
  l.ogeler = [] {
    std::vector<ekran::Oge> v;
    for (size_t i = 0; i < kitap.bolumler.size(); i++) {
      const BolumBilgi& b = kitap.bolumler[i];
      ekran::Oge o;
      o.yazi = b.baslik.length() ? b.baslik : String("Bölüm ") + (i + 1);
      o.deger = b.atla ? String("atlanır") : String(b.kelime) + " k";
      o.soluk = b.atla;
      v.push_back(o);
    }
    return v;
  };
  l.sec = [](int i) {
    if (bolumAc(i, 0)) { ilerlemeKaydet(); okumayaDon(false); }
    else bildir("Bölüm açılamadı");
  };
  l.geri = [] { anaMenu(); };
  l.secili = max(0, kitap.bolum);
  listeAc(l);
}

static void kitaplikMenu() {
  static std::vector<KitapOzet> kitaplar;
  ekran::mesaj("Kitaplık", {"SD kart taranıyor…"});
  kitaplar = kitaplariListele();
  if (kitaplar.empty()) {
    mod = Mod::HATA;
    ekran::mesaj("Kitap bulunamadı", {"SD kartta /kitaplar klasörü olmalı.", "Hazırlayıcıdan indirdiğin ZIP'i aç,",
                                      "klasörü kitaplar klasörüne kopyala.", "", "Yeniden denemek için encoder'a bas."}, R_VURGU);
    return;
  }
  Liste l;
  l.baslik = "Kitaplık";
  l.ogeler = [] {
    std::vector<ekran::Oge> v;
    for (auto& k : kitaplar) {
      ekran::Oge o;
      o.yazi = k.baslik;
      o.deger = k.kelime >= 1000 ? String(k.kelime / 1000) + "b k" : String(k.kelime) + " k";
      o.soluk = k.klasor == kitap.klasor;
      v.push_back(o);
    }
    return v;
  };
  l.sec = [](int i) {
    ilerlemeKaydet();
    if (kitapAc(kitaplar[i].klasor)) okumayaDon(false);
    else { kitap.kapat(); bildir("Kitap açılamadı"); }
  };
  l.geri = [] { if (kitap.acik() && kitap.sayi) okumayaDon(false); };
  for (size_t i = 0; i < kitaplar.size(); i++) if (kitaplar[i].klasor == kitap.klasor) l.secili = i;
  listeAc(l);
}

static void anaMenu() {
  Liste l;
  l.baslik = kitap.acik() ? kitap.baslik : String("Kelime");
  l.ogeler = [] {
    return std::vector<ekran::Oge>{
        {"Okumaya dön", "", !kitap.sayi},
        {"Bölümler", kitap.acik() ? String(kitap.bolumler.size()) : String(""), !kitap.acik()},
        {"Kitaplık", "", false},
        {"Hız", String(hiz) + " k/dk", false},
        {"Parlaklık", String("%") + isik, false},
        {"Kök vurgusu", kokAcik ? "Açık" : "Kapalı", false},
        {"Ekran ve buton testi", "", false},
    };
  };
  l.sec = [](int i) {
    switch (i) {
      case 0: if (kitap.sayi) okumayaDon(false); break;
      case 1: if (kitap.acik()) bolumlerMenu(); break;
      case 2: kitaplikMenu(); break;
      case 3: case 4: liste.duzenleniyor = !liste.duzenleniyor; if (!liste.duzenleniyor) ayarKaydet(); listeCiz(); break;
      case 5: kokAcik = !kokAcik; ayarKaydet(); listeCiz(); break;
      case 6: taniAc(); break;
    }
  };
  l.ayarla = [](int i, int d) {
    if (i == 3) hiz = constrain(hiz + d * HIZ_ADIM, HIZ_EN_AZ, HIZ_EN_COK);
    else if (i == 4) { isik = constrain(isik + d * 5, 5, 100); ekran::parlaklik(isik); }
    else return false;
    return true;
  };
  l.geri = [] { if (kitap.sayi) okumayaDon(false); };
  listeAc(l);
}

static void listeDongusu() {
  int32_t d = encoder::adimAl();
  // butonlarla da gezinilebilsin: Geri = yukarı, Alıntı = aşağı, Alıntı uzun = seç
  Olay g = dGeri.oku(), a = dAlinti.oku();
  if (g == Olay::KISA) d -= 1;
  if (a == Olay::KISA) d += 1;
  bool butonlaSec = (a == Olay::UZUN);
  if (d) {
    if (liste.duzenleniyor && liste.ayarla) liste.ayarla(liste.secili, d);
    else {
      int n = liste.ogeler().size();
      if (n) liste.secili = constrain(liste.secili + d, 0, n - 1);
    }
    listeCiz();
  }
  if ((dEnc.oku() == Olay::KISA || butonlaSec) && liste.sec) {
    std::function<void(int)> sec = liste.sec;   // sec yeni bir liste açabilir
    sec(liste.secili);
    return;
  }
  if (menuOlay() == Olay::KISA) {
    if (liste.duzenleniyor) { liste.duzenleniyor = false; ayarKaydet(); listeCiz(); return; }
    if (liste.geri) { std::function<void()> gr = liste.geri; gr(); }
  }
  if (bildirimBitis && (int32_t)(millis() - bildirimBitis) >= 0) { bildirimBitis = 0; listeCiz(); }
}

// ── Tanı ekranı ────────────────────────────────────────────────────────────
static String sdBilgi() {
  if (SD.cardType() == CARD_NONE) return "SD kart yok";
  size_t n = kitaplariListele().size();
  return String("SD ") + (uint32_t)(SD.cardSize() / (1024 * 1024 * 1024ULL)) + " GB · " + n + " kitap";
}

static String taniSd;
static void taniAc() {
  mod = Mod::TANI;
  taniSd = sdBilgi();
  ekran::tani(encoder::toplam(), dEnc.basili(), dGeri.basili(), dAlinti.basili(), menuBasili(), taniSd, true);
}

static void taniDongusu() {
  static uint32_t son = 0;
  dEnc.oku(); dGeri.oku(); dAlinti.oku();
  if (menuOlay() == Olay::UZUN) {
    while (menuBasili()) { dMenu.oku(); dK0.oku(); delay(5); }   // bırakılmasını bekle
    encoder::adimAl();
    anaMenu();
    return;
  }
  if (millis() - son > 50) {
    son = millis();
    ekran::tani(encoder::toplam(), dEnc.basili(), dGeri.basili(), dAlinti.basili(), menuBasili(), taniSd, false);
  }
}

// ── Açılış ─────────────────────────────────────────────────────────────────
// Kart beslemesi zayıfsa (ör. modül 3V3'ten besleniyorsa) yüksek hız tutmayabilir: yavaşlayarak dene
static bool sdBaslat() {
  const uint32_t hizlar[] = {20000000, 10000000, 4000000, 1000000};
  for (int tur = 0; tur < 2; tur++) {
    for (uint32_t f : hizlar) {
      if (SD.begin(PIN_SD_CS, tft.getSPIinstance(), f)) {
        Serial.printf("SD kart açıldı @ %lu MHz\n", (unsigned long)(f / 1000000));
        return true;
      }
      SD.end();
      delay(100);
    }
  }
  Serial.println("SD kart açılamadı");
  return false;
}

static void acilisDene() {
  if (!sdBaslat()) {
    mod = Mod::HATA;
    ekran::mesaj("SD kart okunamadı", {"Kart takılı ve FAT32 biçimli mi?", "SD modülü: CS 14, MISO 13, VCC 5V",
                                       "", "Yeniden denemek için encoder'a bas.", "Test ekranı: Menü'ye bas."}, R_VURGU);
    return;
  }
  String son = tercih.getString("son", "");
  if (son.length() && kitapAc(son)) { okumayaDon(false); return; }
  kitaplikMenu();
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_SD_CS, OUTPUT);
  digitalWrite(PIN_SD_CS, HIGH);        // SD, ekran açılırken hattı meşgul etmesin
  girdiBaslat();
  tercih.begin("kelime", false);
  hiz = tercih.getInt("hiz", 300);
  isik = tercih.getInt("isik", 80);
  kokAcik = tercih.getBool("kok", true);

  ekran::baslat();
  ekran::parlaklik(isik);
  ekran::mesaj("Kelime", {"hızlı okuma"}, R_VURGU);
  Serial.printf("Kelime başladı · PSRAM %u KB boş\n", ESP.getFreePsram() / 1024);

  delay(200);
  if (menuBasili()) { taniAc(); return; }   // açılışta Menü basılıysa test ekranı
  delay(500);
  acilisDene();
}

void loop() {
  switch (mod) {
    case Mod::OKUMA: okumaDongusu(); break;
    case Mod::LISTE: listeDongusu(); break;
    case Mod::TANI:  taniDongusu(); break;
    case Mod::HATA:
      encoder::adimAl();
      if (dEnc.oku() == Olay::KISA) { SD.end(); acilisDene(); }
      if (menuOlay() == Olay::KISA) taniAc();
      dGeri.oku(); dAlinti.oku();
      break;
    case Mod::ACILIS: break;
  }
  delay(1);
}
