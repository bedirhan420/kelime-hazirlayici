// Ekran testi · kütüphanesiz, en yavaş ve en güvenli yoldan
//
// Ekran kütüphanesini (TFT_eSPI) kullanmaz: komutları pinleri tek tek açıp kapatarak gönderir.
// Sırayla iki farklı ekran denetleyicisi dener ve ekranı renklerle doldurur:
//   1) ST7789  → kırmızı, yeşil, mavi
//   2) ILI9341 → kırmızı, yeşil, mavi
// Hangisinde renk görürsen ekran o denetleyiciye sahiptir ve kablolar doğrudur.
// Hiçbirinde renk yoksa sorun kablolarda ya da pin başlığının temasındadır.
//
// Yükleme:  pio run -e ekrantest -t upload   ardından   pio device monitor

#include <Arduino.h>

const int SCL_ = 12, SDA_ = 11, CS_ = 10, DC_ = 9, RES_ = 8, BLK_ = 7;

inline void bayt(uint8_t b) {
  for (int i = 7; i >= 0; i--) {
    digitalWrite(SDA_, (b >> i) & 1);
    digitalWrite(SCL_, HIGH);
    digitalWrite(SCL_, LOW);
  }
}

void komut(uint8_t c) { digitalWrite(DC_, LOW);  digitalWrite(CS_, LOW); bayt(c); digitalWrite(CS_, HIGH); }
void veri(uint8_t d)  { digitalWrite(DC_, HIGH); digitalWrite(CS_, LOW); bayt(d); digitalWrite(CS_, HIGH); }

void sifirla() {
  digitalWrite(RES_, HIGH); delay(20);
  digitalWrite(RES_, LOW);  delay(30);
  digitalWrite(RES_, HIGH); delay(150);
}

void baslatST7789() {
  sifirla();
  komut(0x01); delay(150);          // yazılımla sıfırla
  komut(0x11); delay(120);          // uykudan çık
  komut(0x3A); veri(0x55);          // 16 bit renk
  komut(0x36); veri(0x00);          // yön
  komut(0x21);                      // renkleri ters çevir (ST7789 IPS için gerekli)
  komut(0x13);
  komut(0x29); delay(50);           // ekranı aç
}

void baslatILI9341() {
  sifirla();
  komut(0x01); delay(150);
  komut(0x11); delay(120);
  komut(0x3A); veri(0x55);
  komut(0x36); veri(0x48);
  komut(0x29); delay(50);
}

void doldur(uint16_t renk, const char* ad) {
  Serial.printf("  ekran %s olmalı\n", ad);
  komut(0x2A); veri(0); veri(0); veri(0); veri(239);           // sütun 0..239
  komut(0x2B); veri(0); veri(0); veri(319 >> 8); veri(319 & 0xFF); // satır 0..319
  komut(0x2C);
  digitalWrite(DC_, HIGH);
  digitalWrite(CS_, LOW);
  for (uint32_t i = 0; i < 240UL * 320UL; i++) { bayt(renk >> 8); bayt(renk & 0xFF); }
  digitalWrite(CS_, HIGH);
  delay(1200);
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

void loop() {
  Serial.println("\n[1] ST7789 olarak deneniyor:");
  baslatST7789();
  doldur(0xF800, "KIRMIZI");
  doldur(0x07E0, "YEŞİL");
  doldur(0x001F, "MAVİ");

  Serial.println("\n[2] ILI9341 olarak deneniyor:");
  baslatILI9341();
  doldur(0xF800, "KIRMIZI");
  doldur(0x07E0, "YEŞİL");
  doldur(0x001F, "MAVİ");
}
