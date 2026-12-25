// Ekran testi · kütüphanesiz, en yavaş ve en güvenli yoldan
//
// Ekran kütüphanesini (TFT_eSPI) kullanmaz: komutları pinleri tek tek açıp kapatarak gönderir.
// Adım adım ilerler ve her adımda ekranda ne görmen gerektiğini seri monitöre yazar:
//   A) Sadece komutlar: ekran siyah/beyaz yanıp sönmeli  → komutlar ulaşıyor mu?
//   B) Ekranın kimliğini okur                              → SDA iki yönlü çalışıyor mu?
//   C) Renk doldurma (iki farklı SPI modunda)             → veri (DC) ulaşıyor mu?
//   D) ILI9341 olarak renk doldurma
//
// Yükleme:  pio run -e ekrantest -t upload   ardından   pio device monitor

#include <Arduino.h>

int SCL_ = 12, SDA_ = 11, CS_ = 10, DC_ = 9, RES_ = 8, BLK_ = 7;
static bool mod3 = false;   // false: SPI mod 0 (saat boşta LOW), true: mod 3 (saat boşta HIGH)

inline void bayt(uint8_t b) {
  for (int i = 7; i >= 0; i--) {
    if (mod3) digitalWrite(SCL_, LOW);
    digitalWrite(SDA_, (b >> i) & 1);
    digitalWrite(SCL_, HIGH);
    if (!mod3) digitalWrite(SCL_, LOW);
  }
}

void komut(uint8_t c) { digitalWrite(DC_, LOW);  digitalWrite(CS_, LOW); bayt(c); digitalWrite(CS_, HIGH); }
void veri(uint8_t d)  { digitalWrite(DC_, HIGH); digitalWrite(CS_, LOW); bayt(d); digitalWrite(CS_, HIGH); }

void sifirla() {
  digitalWrite(SCL_, mod3 ? HIGH : LOW);
  digitalWrite(RES_, HIGH); delay(20);
  digitalWrite(RES_, LOW);  delay(30);
  digitalWrite(RES_, HIGH); delay(150);
}

// ST7789 kimlik okuma (RDDID 0x04): SDA hattı okuma için yön değiştirir
uint32_t kimlikOku() {
  digitalWrite(SCL_, LOW);
  digitalWrite(DC_, LOW);
  digitalWrite(CS_, LOW);
  bool eski = mod3; mod3 = false;
  bayt(0x04);
  mod3 = eski;
  pinMode(SDA_, INPUT_PULLUP);
  digitalWrite(DC_, HIGH);
  digitalWrite(SCL_, HIGH); digitalWrite(SCL_, LOW);   // boş saat
  uint32_t v = 0;
  for (int i = 0; i < 24; i++) {
    digitalWrite(SCL_, HIGH);
    v = (v << 1) | digitalRead(SDA_);
    digitalWrite(SCL_, LOW);
  }
  digitalWrite(CS_, HIGH);
  pinMode(SDA_, OUTPUT);
  return v;
}

void doldur(uint16_t renk, const char* ad) {
  Serial.printf("    ekran %s olmalı\n", ad);
  komut(0x2A); veri(0); veri(0); veri(0); veri(239);
  komut(0x2B); veri(0); veri(0); veri(319 >> 8); veri(319 & 0xFF);
  komut(0x2C);
  digitalWrite(DC_, HIGH);
  digitalWrite(CS_, LOW);
  for (uint32_t i = 0; i < 240UL * 320UL; i++) { bayt(renk >> 8); bayt(renk & 0xFF); }
  digitalWrite(CS_, HIGH);
  delay(1500);
}

void st7789Ac() {
  sifirla();
  komut(0x01); delay(150);   // yazılımla sıfırla
  komut(0x11); delay(120);   // uykudan çık
  komut(0x3A); veri(0x55);   // 16 bit renk
  komut(0x36); veri(0x00);   // yön
  komut(0x20);               // renkleri ters çevirme (bu panelde gerekmiyor)
  komut(0x13);
  komut(0x29); delay(50);    // ekranı aç
}

void setup() {
  Serial.begin(115200);
  uint32_t t0 = millis();
  while (!Serial && millis() - t0 < 4000) delay(10);
  for (int p : {SCL_, SDA_, CS_, DC_, RES_, BLK_}) pinMode(p, OUTPUT);
  digitalWrite(CS_, HIGH);
  digitalWrite(SCL_, LOW);
  digitalWrite(BLK_, HIGH);
  Serial.println("\n=== Ekran testi (kütüphanesiz) ===");
}

// Kablolar karışmış olabilir diye pinleri farklı eşleşmelerle dener
struct Esleme { int scl, sda, dc, cs; const char* ad; };
const Esleme ESLEMELER[] = {
  {12, 11, 9, 10, "normal"},
  {11, 12, 9, 10, "SCL ile SDA yer değiştirmiş"},
  {12, 11, 10, 9, "DC ile CS yer değiştirmiş"},
  {11, 12, 10, 9, "SCL-SDA ve DC-CS ikisi de yer değiştirmiş"},
};

void loop() {
  for (int n = 0; n < 4; n++) {
    const Esleme& e = ESLEMELER[n];
    SCL_ = e.scl; SDA_ = e.sda; DC_ = e.dc; CS_ = e.cs;
    for (int p : {SCL_, SDA_, CS_, DC_}) pinMode(p, OUTPUT);
    digitalWrite(CS_, HIGH);
    mod3 = false;
    Serial.printf("\n======== DENEME %d: %s (SCL=%d SDA=%d DC=%d CS=%d) ========\n", n + 1, e.ad, SCL_, SDA_, DC_, CS_);
    Serial.println("  Sadece komutlar: ekran beyaz/siyah YANIP SÖNMELİ");
    sifirla();
    komut(0x11); delay(120);
    komut(0x29); delay(200);
    for (int i = 0; i < 3; i++) { komut(0x21); delay(700); komut(0x20); delay(700); }
    Serial.println("  Renkler:");
    st7789Ac();
    doldur(0xF800, "KIRMIZI");
    doldur(0x07E0, "YEŞİL");
    doldur(0x001F, "MAVİ");
  }
}
