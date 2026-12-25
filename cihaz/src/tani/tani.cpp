// Kablo tanı programı · ekran gerekmez
//
// ESP'nin pinlerini tarar ve Serial Monitor'e yazar:
//   - hangi pin GND'ye, hangisi 3V3'e bağlı
//   - hangi pinler birbirine kısa devre (aynı satıra ya da aynı hatta takılmış)
//   - sonra canlı: bir butona basınca ya da encoder'ı çevirince hangi pin değişiyor
//
// Yükleme:  pio run -e tani -t upload   ardından   pio device monitor

#include <Arduino.h>

struct Pin { int no; const char* ad; };

// Taranan pinler. Flash/PSRAM (26–37), USB (19, 20) ve seri port (43, 44) dışarıda.
const Pin PINLER[] = {
  {4, "encoder A"}, {5, "encoder B"}, {6, "encoder PUSH"},
  {7, "ekran BLK"}, {8, "ekran RES"}, {9, "ekran DC"}, {10, "ekran CS"},
  {11, "ekran SDA"}, {12, "ekran SCL"}, {13, "(SD MISO, boş olmalı)"}, {14, "(SD CS, boş olmalı)"},
  {15, "Geri butonu"}, {16, "Alıntı butonu"}, {17, "Menü butonu"}, {18, "K0 (boş olabilir)"},
  {1, "(boş olmalı)"}, {2, "(boş olmalı)"}, {21, "(boş olmalı)"},
  {38, "(boş olmalı)"}, {39, "(boş olmalı)"}, {40, "(boş olmalı)"}, {41, "(boş olmalı)"}, {42, "(boş olmalı)"},
  {47, "(boş olmalı)"},
};
const int N = sizeof(PINLER) / sizeof(PINLER[0]);

enum Durum { BOSTA, GND_E, V33_E };
Durum durum[N];

const char* ad(int i) { static char b[48]; snprintf(b, sizeof b, "pin %d (%s)", PINLER[i].no, PINLER[i].ad); return b; }

void hepsiPullup() { for (int i = 0; i < N; i++) pinMode(PINLER[i].no, INPUT_PULLUP); }

void tara() {
  Serial.println("\n================ KABLO TARAMASI ================");
  // 1) Her pini önce yukarı, sonra aşağı çek: ikisinde de aynı okunuyorsa bir yere sabit bağlı
  for (int i = 0; i < N; i++) {
    int p = PINLER[i].no;
    pinMode(p, INPUT_PULLUP);  delay(3); int yukari = digitalRead(p);
    pinMode(p, INPUT_PULLDOWN); delay(3); int asagi = digitalRead(p);
    pinMode(p, INPUT_PULLUP);
    durum[i] = (yukari == LOW) ? GND_E : (asagi == HIGH) ? V33_E : BOSTA;
  }
  Serial.println("\n-- GND'ye bağlı pinler (sinyal pinleri GND'ye bağlı OLMAMALI):");
  bool var = false;
  for (int i = 0; i < N; i++) if (durum[i] == GND_E) { Serial.printf("   %s\n", ad(i)); var = true; }
  if (!var) Serial.println("   yok (iyi)");

  Serial.println("\n-- 3V3'e bağlı pinler (hiçbiri bağlı OLMAMALI):");
  var = false;
  for (int i = 0; i < N; i++) if (durum[i] == V33_E) { Serial.printf("   %s\n", ad(i)); var = true; }
  if (!var) Serial.println("   yok (iyi)");

  // 2) Kısa devre: boştaki bir pini LOW sür, diğer boştaki pinlerden LOW okunan var mı
  Serial.println("\n-- Birbirine kısa devre olan pinler (hiçbiri OLMAMALI):");
  var = false;
  hepsiPullup();
  for (int i = 0; i < N; i++) {
    // taramada 3V3 ya da GND görünen pinleri de izle (modülün kendi dirençleri yukarı çekiyor olabilir)
    pinMode(PINLER[i].no, OUTPUT);
    digitalWrite(PINLER[i].no, LOW);
    delay(2);
    for (int j = i + 1; j < N; j++) {
      if (durum[j] != BOSTA) continue;
      if (digitalRead(PINLER[j].no) == LOW) {
        Serial.printf("   %s  <->  %s\n", ad(i), ad(j));
        var = true;
      }
    }
    pinMode(PINLER[i].no, INPUT_PULLUP);
  }
  if (!var) Serial.println("   yok (iyi)");

  Serial.println("\nNot: Ekran pinleri boşta görünür, bu normal; ekranın bağlantısını bu tarama ölçemez.");
  Serial.println("================================================");
  Serial.println("Şimdi butonlara bas, encoder'ı çevir: değişen pinler aşağıda yazacak.");
  Serial.println("Taramayı tekrarlamak için Monitor'de t yazıp Enter'a bas.\n");
}

int onceki[N];

void setup() {
  Serial.begin(115200);
  uint32_t t0 = millis();
  while (!Serial && millis() - t0 < 5000) delay(10);
  delay(500);
  tara();
  hepsiPullup();
  delay(5);
  for (int i = 0; i < N; i++) onceki[i] = digitalRead(PINLER[i].no);
}

void loop() {
  static uint32_t basili = 0;
  for (int i = 0; i < N; i++) {
    // taramada 3V3 ya da GND görünen pinleri de izle (modülün kendi dirençleri yukarı çekiyor olabilir)
    int v = digitalRead(PINLER[i].no);
    if (v != onceki[i]) {
      onceki[i] = v;
      Serial.printf("%8lu ms  %s  →  %s\n", millis(), ad(i), v == LOW ? "BASILDI (GND'ye değdi)" : "bırakıldı");
    }
  }
  (void)basili;
  // Monitor'de t + Enter → yeniden tara; ilk dakika boyunca 15 sn'de bir kendiliğinden tara
  static int otomatik = 0;
  static uint32_t sonTarama = 0;
  bool yeniden = false;
  while (Serial.available()) { char c = Serial.read(); if (c == 't' || c == 'T') yeniden = true; }
  if (otomatik < 4 && millis() - sonTarama > 15000) { otomatik++; yeniden = true; }
  if (yeniden) {
    sonTarama = millis();
    tara();
    hepsiPullup();
    delay(5);
    for (int i = 0; i < N; i++) onceki[i] = digitalRead(PINLER[i].no);
  }

  static uint32_t son = 0;
  if (millis() - son > 10000) { son = millis(); Serial.println("(bekliyorum: butonlara bas ya da encoder'ı çevir)"); }
  delay(5);
}
