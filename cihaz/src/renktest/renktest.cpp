// Renk testi · ekran kütüphanesiyle (TFT_eSPI, tam başlatma)
// Ekranı sırayla kırmızı, yeşil, mavi, beyaz yapar. Yazı ya da font kullanmaz.
// Yükleme:  pio run -e renktest -t upload

#include <Arduino.h>
#include <TFT_eSPI.h>

TFT_eSPI tft;

void setup() {
  Serial.begin(115200);
  for (uint32_t t = millis(); !Serial && millis() - t < 3000;) delay(10);
  pinMode(14, OUTPUT); digitalWrite(14, HIGH);   // SD kart hattı meşgul etmesin
  pinMode(7, OUTPUT);  digitalWrite(7, HIGH);    // arka ışık
  Serial.println("\n=== Renk testi (TFT_eSPI) ===");
  tft.init();
  Serial.println("tft.init() bitti");
}

void loop() {
  struct { uint16_t c; const char* ad; } R[] = {
    {TFT_RED, "KIRMIZI"}, {TFT_GREEN, "YEŞİL"}, {TFT_BLUE, "MAVİ"}, {TFT_WHITE, "BEYAZ"}};
  for (auto& r : R) {
    Serial.printf("ekran %s olmalı\n", r.ad);
    tft.fillScreen(r.c);
    delay(1500);
  }
  Serial.println("ters renk açık/kapalı:");
  tft.invertDisplay(false); delay(1500);
  tft.invertDisplay(true);  delay(1500);
}
