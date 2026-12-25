// Pin izleme: buton ve encoder pinlerinin anlık durumunu sürekli yazar.
// 1 = boşta (yukarıda), 0 = GND'ye değiyor. Bir şeye bastığında ilgili sayı 0'a dönmeli.
// Yükleme:  pio run -e pinler -t upload   ardından   pio device monitor
#include <Arduino.h>

struct P { int pin; const char* ad; };
const P PINLER[] = {{17, "Menü"}, {16, "Alıntı"}, {15, "Geri"}, {18, "K0"},
                    {6, "PUSH"}, {5, "B"}, {4, "A"}};

void setup() {
  Serial.begin(115200);
  for (uint32_t t = millis(); !Serial && millis() - t < 3000;) delay(10);
  for (auto& p : PINLER) pinMode(p.pin, INPUT_PULLUP);
  Serial.println("\n=== Pin izleme · 1 = boşta, 0 = GND'ye değiyor ===");
}

void loop() {
  for (auto& p : PINLER) Serial.printf("%s(%d)=%d  ", p.ad, p.pin, digitalRead(p.pin));
  Serial.println();
  delay(250);
}
