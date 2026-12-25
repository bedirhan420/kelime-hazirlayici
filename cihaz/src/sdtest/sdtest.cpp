// SD kart testi — ekran olmadan. Kitapları SD karttan okur, sonuçları seri monitöre yazar.
//
// Butonlar:
//   Geri    kısa: önceki kelime      uzun: önceki cümlenin başı
//   Alıntı  kısa: sonraki kelime     uzun: cümleyi /alintilar.txt'ye kaydet
//   Menü    kısa: oynat / durdur     uzun: diğer kitaba geç
//   (Encoder takılıysa: çevirme = kelime, basma = oynat/durdur, oynarken çevirme = hız)
//
// Klavye (monitörde tuşa basman yeterli, Enter gerekmez):
//   d sonraki kelime   a önceki kelime   s önceki cümle    w oynat/durdur
//   k diğer kitap      b sonraki bölüm   v önceki bölüm    r bölümün başı   + / - hız
//   q alıntı kaydet    l kitap listesi   i bilgi           h yardım

#include <Arduino.h>
#include <SD.h>
#include <SPI.h>
#include "ayarlar.h"
#include "girdi.h"
#include "kitap.h"

static constexpr int SD_SCK = 12, SD_MOSI = 11, SD_MISO = 13;

static std::vector<KitapOzet> liste;
static int secili = 0;
static Kitap kitap;
static uint32_t idx = 0;
static int hiz = 300;
static bool oynuyor = false;
static uint32_t sonraki = 0;

static void yardim() {
  Serial.println();
  Serial.println("Butonlar:  Geri = önceki kelime (uzun: önceki cümle)");
  Serial.println("           Alıntı = sonraki kelime (uzun: alıntı kaydet)");
  Serial.println("           Menü = oynat/durdur (uzun: diğer kitap)");
  Serial.println("Klavye:    d/a kelime  s cümle  w oynat  k kitap  b/v bölüm  r bölüm başı  +/- hız  q alıntı  l liste  i bilgi");
  Serial.println();
}

// Kökü köşeli parantezle gösterir: "[kitap]lardan"
static String kokluYaz(const char* k, uint8_t kok) {
  if (!kok) return k;
  String s = "[";
  const char* p = k;
  for (int harf = 0; *p && harf < kok; harf++) {
    s += *p++;
    while ((*p & 0xC0) == 0x80) s += *p++;   // UTF-8 devam baytları (ç, ğ, ü…)
  }
  s += "]";
  s += p;
  return s;
}

static void kayitYaz(uint32_t i) {
  if (!kitap.sayi) return;
  const Kayit& k = kitap.kayit(i);
  char bas[48];
  snprintf(bas, sizeof bas, "[b%d %lu/%lu %%%d] ", kitap.bolum + 1, (unsigned long)i + 1,
           (unsigned long)kitap.sayi, (int)(kitap.kitapOrani(i) * 100));
  Serial.print(bas);
  if (k.tur == TUR_BASLIK) { Serial.print("## "); Serial.println(kitap.yazi(i)); }
  else if (k.tur == TUR_PARAGRAF) Serial.println("¶ (paragraf)");
  else Serial.println(kitap.kokVurgusu ? kokluYaz(kitap.yazi(i), k.kok) : String(kitap.yazi(i)));
}

static void ilerlemeKaydet() {
  if (kitap.acik() && kitap.sayi) kitap.ilerlemeYaz(idx, hiz);
}

static bool bolumAc(int b, uint32_t kayit) {
  uint32_t t = millis();
  if (!kitap.bolumYukle(b)) { Serial.printf("HATA: bölüm %d yüklenemedi\n", b + 1); return false; }
  idx = kitap.sayi ? min(kayit, kitap.sayi - 1) : 0;
  const BolumBilgi& bb = kitap.bolumler[b];
  Serial.printf("\n=== Bölüm %d/%d: %s  (%lu kayıt, %lu ms'de yüklendi, kalan ~%lu dk)\n", b + 1,
                (int)kitap.bolumler.size(), bb.baslik.c_str(), (unsigned long)kitap.sayi,
                (unsigned long)(millis() - t), (unsigned long)(kitap.kalanMs(idx, hiz) / 60000));
  return true;
}

static void kitapAc(int n) {
  if (liste.empty()) return;
  oynuyor = false;
  ilerlemeKaydet();
  secili = (n % (int)liste.size() + liste.size()) % liste.size();
  Serial.printf("\n##### Kitap %d/%d: %s\n", secili + 1, (int)liste.size(), liste[secili].baslik.c_str());
  if (!kitap.ac(liste[secili].klasor)) { Serial.println("HATA: kitap.json okunamadı"); return; }
  Serial.printf("      %d bölüm, %lu kelime, dil %s, kök vurgusu %s\n", (int)kitap.bolumler.size(),
                (unsigned long)kitap.toplamKelime, kitap.dil.c_str(), kitap.kokVurgusu ? "açık" : "kapalı");
  Ilerleme il = kitap.ilerlemeOku();
  if (il.hiz) hiz = constrain(il.hiz, HIZ_EN_AZ, HIZ_EN_COK);
  int b = il.bolum;
  uint32_t k = il.kayit;
  if (b < 0 || b >= (int)kitap.bolumler.size()) { b = kitap.ilkOkunacakBolum(0); k = 0; }
  else Serial.printf("      Kaldığın yer bulundu: bölüm %d, kayıt %lu\n", b + 1, (unsigned long)k + 1);
  if (b < 0) b = 0;
  if (bolumAc(b, k)) kayitYaz(idx);
}

static void ileri() {
  if (!kitap.sayi) return;
  if (idx + 1 < kitap.sayi) { idx++; kayitYaz(idx); return; }
  int b = kitap.ilkOkunacakBolum(kitap.bolum + 1);
  if (b < 0) { oynuyor = false; ilerlemeKaydet(); Serial.println("\n*** Kitap bitti ***"); return; }
  if (bolumAc(b, 0)) kayitYaz(idx);
}

static void geri() {
  if (!kitap.sayi) return;
  if (idx > 0) { idx--; kayitYaz(idx); return; }
  if (kitap.bolum > 0 && bolumAc(kitap.bolum - 1, UINT32_MAX)) kayitYaz(idx);
}

static void bolumAtla(int yon) {
  int b = kitap.bolum + yon;
  if (b < 0 || b >= (int)kitap.bolumler.size()) { Serial.println("(bölüm yok)"); return; }
  if (bolumAc(b, 0)) kayitYaz(idx);
}

static void oncekiCumle() {
  if (!kitap.sayi) return;
  idx = kitap.oncekiCumle(idx);
  Serial.println("<< önceki cümle");
  kayitYaz(idx);
}

static void alintiKaydet() {
  if (!kitap.sayi) return;
  String a = kitap.alinti(idx);
  File f = SD.open(ALINTI_DOSYASI, FILE_APPEND);
  if (!f) { Serial.println("HATA: alıntı dosyası açılamadı"); return; }
  f.printf("%s — %s\n%s\n\n", kitap.baslik.c_str(), kitap.bolumler[kitap.bolum].baslik.c_str(), a.c_str());
  f.close();
  Serial.printf("\n>> Alıntı kaydedildi: \"%s\"\n\n", a.c_str());
}

static void oynatDurdur() {
  if (!kitap.sayi) return;
  oynuyor = !oynuyor;
  if (oynuyor) {
    Serial.printf("\n> Oynatılıyor, %d kelime/dk\n", hiz);
    sonraki = millis();
  } else {
    ilerlemeKaydet();
    Serial.println("\n|| Durduruldu, kaldığın yer kaydedildi");
  }
}

static void hizDegis(int d) {
  hiz = constrain(hiz + d, HIZ_EN_AZ, HIZ_EN_COK);
  Serial.printf("   hız: %d kelime/dk\n", hiz);
}

static void bilgi() {
  Serial.printf("\nSD: %llu MB, kullanılan %llu MB\n", SD.cardSize() >> 20, SD.usedBytes() >> 20);
  Serial.printf("PSRAM boş: %u KB, RAM boş: %u KB\n", ESP.getFreePsram() / 1024, ESP.getFreeHeap() / 1024);
  if (kitap.acik())
    Serial.printf("Kitap: %s · bölüm %d · kayıt %lu/%lu · %d kel/dk · bölüm sonuna ~%lu sn\n", kitap.baslik.c_str(),
                  kitap.bolum + 1, (unsigned long)idx + 1, (unsigned long)kitap.sayi, hiz,
                  (unsigned long)(kitap.kalanMs(idx, hiz) / 1000));
}

static void listele() {
  liste = kitaplariListele();
  Serial.printf("\n%s klasöründe %d kitap:\n", KITAP_KLASORU, (int)liste.size());
  for (size_t i = 0; i < liste.size(); i++)
    Serial.printf("  %d) %s  (klasör: %s, %lu kelime)\n", (int)i + 1, liste[i].baslik.c_str(),
                  liste[i].klasor.c_str(), (unsigned long)liste[i].kelime);
}

static bool kartBaslat() {
  SPI.begin(SD_SCK, SD_MISO, SD_MOSI, PIN_SD_CS);
  const uint32_t hizlar[] = {20000000, 10000000, 4000000, 1000000};
  for (uint32_t f : hizlar) {
    Serial.printf("SD.begin @ %lu MHz ... ", (unsigned long)(f / 1000000));
    if (SD.begin(PIN_SD_CS, SPI, f)) { Serial.println("TAMAM"); return true; }
    Serial.println("olmadı");
    SD.end();
    delay(200);
  }
  return false;
}

void setup() {
  Serial.begin(115200);
  for (uint32_t t = millis(); !Serial && millis() - t < 4000;) delay(10);
  delay(300);
  Serial.println("\n\n=== Kelime · SD kart testi (ekransız) ===");
  girdiBaslat();

  while (!kartBaslat()) {
    Serial.println("\nSD KART OKUNAMADI. Kontrol et:");
    Serial.println("  - Kart takılı mı (yuvaya tık diye oturmalı)");
    Serial.println("  - VCC -> ESP 5V (3V3 DEĞİL), GND -> GND");
    Serial.println("  - CS -> 14, SCK -> 12, MOSI -> 11, MISO -> 13");
    Serial.println("  - Kart FAT32 mi");
    Serial.println("5 sn sonra tekrar denenecek...\n");
    delay(5000);
  }

  const char* tur[] = {"yok", "MMC", "SD", "SDHC", "?"};
  uint8_t t = SD.cardType();
  Serial.printf("Kart türü: %s, boyut: %llu MB\n", tur[t < 4 ? t : 4], SD.cardSize() >> 20);

  listele();
  if (liste.empty()) {
    Serial.println("\nKitap bulunamadı. Kartta şöyle olmalı:");
    Serial.println("  /kitaplar/Elminster/kitap.json, bolum01.txt ...");
    Serial.println("  /kitaplar/Sapiens/kitap.json, bolum01.txt ...");
    Serial.println("Kökte bulunanlar:");
    File kok = SD.open("/");
    for (File f = kok.openNextFile(); f; f = kok.openNextFile())
      Serial.printf("  %s%s\n", f.name(), f.isDirectory() ? "/" : "");
    return;
  }
  yardim();
  kitapAc(0);
}

void loop() {
  // seri klavye
  while (Serial.available()) {
    switch (Serial.read()) {
      case 'd': ileri(); break;
      case 'a': geri(); break;
      case 's': oncekiCumle(); break;
      case 'w': case ' ': oynatDurdur(); break;
      case 'k': kitapAc(secili + 1); break;
      case 'b': bolumAtla(+1); break;
      case 'v': bolumAtla(-1); break;
      case 'r': bolumAtla(0); break;
      case '+': hizDegis(+HIZ_ADIM * 5); break;
      case '-': hizDegis(-HIZ_ADIM * 5); break;
      case 'q': alintiKaydet(); break;
      case 'l': listele(); break;
      case 'i': bilgi(); break;
      case 'h': case '?': yardim(); break;
    }
  }

  // butonlar
  switch (dGeri.oku()) { case Olay::KISA: geri(); break; case Olay::UZUN: oncekiCumle(); break; default: break; }
  switch (dAlinti.oku()) { case Olay::KISA: ileri(); break; case Olay::UZUN: alintiKaydet(); break; default: break; }
  switch (dMenu.oku()) { case Olay::KISA: oynatDurdur(); break; case Olay::UZUN: kitapAc(secili + 1); break; default: break; }
  if (dK0.oku() == Olay::KISA) oynatDurdur();
  if (dEnc.oku() == Olay::KISA) oynatDurdur();

  int32_t adim = encoder::adimAl();
  if (adim) {
    if (oynuyor) hizDegis(adim * HIZ_ADIM);
    else {
      for (; adim > 0; adim--) ileri();
      for (; adim < 0; adim++) geri();
    }
  }

  // otomatik okuma: her kelime kendi süresi kadar
  if (oynuyor && (int32_t)(millis() - sonraki) >= 0) {
    ileri();
    if (oynuyor && kitap.sayi) {
      const Kayit& k = kitap.kayit(idx);
      uint32_t taban = 60000 / hiz;
      sonraki = millis() + (k.tur == TUR_BASLIK ? max<uint32_t>(1200, taban * 4)
                            : k.tur == TUR_PARAGRAF ? taban : taban * k.agirlik / 100);
    }
  }
  delay(2);
}
