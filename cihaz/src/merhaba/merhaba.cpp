// Merhaba Dünya · ilk deneme (SD kart gerekmez)
//
// Ekrana yazı yazar, encoder'ı ve butonları dener:
//   encoder çevir  → sayı artar/azalır
//   encoder bas    → yazının rengi değişir
//   Geri/Alıntı/Menü butonları ve ekran modülündeki K0 tuşu → ekranda basılı görünür
//
// Yüklemek için VS Code'un alt çubuğunda ortam olarak "merhaba"yı seç, sonra → (Upload).

#include <Arduino.h>
#include <TFT_eSPI.h>
#include <esp_system.h>
#include "../fontlar.h"   // Türkçe karakterli fontlar (ğ, ş, ı, İ)

// Pinler (ekran pinleri platformio.ini içinde)
const int ARKA_ISIK = 7;
const int ENC_A = 4, ENC_B = 5, ENC_SW = 6;
const int GERI = 15, ALINTI = 16, MENU = 17, K0 = 18;

// Kartın üstündeki renkli LED (klonlarda çoğunlukla 48, bazı kartlarda 38). Durumu gösterir:
//   mavi = ekran başlatılıyor · yeşil yanıp sönme = program çalışıyor
void isik(uint8_t r, uint8_t g, uint8_t b) {
  neopixelWrite(48, r, g, b);
  neopixelWrite(38, r, g, b);
}

TFT_eSPI tft;
TFT_eSprite alt(&tft);   // ekranın değişen alt kısmı, titremesin diye önce burada çizilir

volatile int sayac = 0;  // encoder sayacı (kesme içinde değişir)
volatile uint8_t onceki = 0;

// Encoder'ın iki ucu her değiştiğinde çağrılır; yönü durum tablosundan bulur
void IRAM_ATTR encoderKesme() {
  static const int8_t tablo[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};
  uint8_t simdi = (digitalRead(ENC_A) << 1) | digitalRead(ENC_B);
  sayac += tablo[(onceki << 2) | simdi];
  onceki = simdi;
}

const uint16_t renkler[] = {TFT_WHITE, TFT_RED, TFT_GREEN, TFT_CYAN, TFT_YELLOW, TFT_MAGENTA};
int renkNo = 0;

void baslikCiz() {
  tft.fillRect(0, 0, 320, 110, TFT_BLACK);
  tft.setTextColor(renkler[renkNo], TFT_BLACK);
  tft.setTextDatum(MC_DATUM);
  tft.drawString("Merhaba Dünya!", 160, 55);
}

void dugmeKutusu(int x, const char* ad, bool basili) {
  uint16_t zemin = basili ? TFT_RED : 0x2124;
  alt.fillRoundRect(x, 70, 74, 34, 8, zemin);
  alt.setTextColor(TFT_WHITE, zemin);
  alt.drawString(ad, x + 37, 87);
}

void setup() {
  Serial.begin(115200);
  isik(0, 0, 40);                                 // mavi: açılıyor
  uint32_t t0 = millis();
  while (!Serial && millis() - t0 < 4000) delay(10);   // Serial Monitor'ün bağlanmasını bekle
  Serial.println();
  Serial.println("=== Merhaba programı başladı ===");
  Serial.printf("Yeniden başlama sebebi: %d (1 = güç, 3 = RST/yazılım, 4-7 = çökme)\n", (int)esp_reset_reason());
  Serial.printf("PSRAM: %s, %u KB\n", psramFound() ? "var" : "YOK", ESP.getPsramSize() / 1024);

  pinMode(ENC_A, INPUT_PULLUP);
  pinMode(ENC_B, INPUT_PULLUP);
  pinMode(ENC_SW, INPUT_PULLUP);
  pinMode(GERI, INPUT_PULLUP);
  pinMode(ALINTI, INPUT_PULLUP);
  pinMode(MENU, INPUT_PULLUP);
  pinMode(K0, INPUT_PULLUP);
  onceki = (digitalRead(ENC_A) << 1) | digitalRead(ENC_B);
  attachInterrupt(digitalPinToInterrupt(ENC_A), encoderKesme, CHANGE);
  attachInterrupt(digitalPinToInterrupt(ENC_B), encoderKesme, CHANGE);

  Serial.println("Ekran başlatılıyor (tft.init)...");
  tft.init();
  Serial.println("Ekran başlatıldı.");
  tft.setRotation(1);                  // yatay: 320 × 240
  tft.fillScreen(TFT_BLACK);
  pinMode(ARKA_ISIK, OUTPUT);
  digitalWrite(ARKA_ISIK, HIGH);       // arka ışığı aç

  tft.loadFont(FONT_KELIME);           // büyük font
  baslikCiz();

  alt.createSprite(320, 130);
  alt.loadFont(FONT_ORTA);
  alt.setTextDatum(MC_DATUM);

  Serial.println("Merhaba! Ekran açıldı.");
}

void loop() {
  static bool encOnceki = false;
  bool enc = digitalRead(ENC_SW) == LOW;          // butonlar basılıyken LOW okunur
  bool geri = digitalRead(GERI) == LOW;
  bool alinti = digitalRead(ALINTI) == LOW;
  bool menu = digitalRead(MENU) == LOW;
  bool k0 = digitalRead(K0) == LOW;

  if (enc && !encOnceki) {                        // encoder'a yeni basıldı
    renkNo = (renkNo + 1) % 6;
    baslikCiz();
  }
  encOnceki = enc;

  noInterrupts();
  int s = sayac;
  interrupts();
  int tik = s / 4;                                // EC11'de bir tık = 4 adım

  alt.fillSprite(TFT_BLACK);
  alt.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
  alt.drawString(String("Encoder: ") + tik, 160, 22);
  dugmeKutusu(4, "Geri", geri);
  dugmeKutusu(82, "Alıntı", alinti);
  dugmeKutusu(160, "Menü", menu);
  dugmeKutusu(238, "K0", k0);
  alt.pushSprite(0, 110);

  static uint32_t son = 0;
  static bool yak = false;
  if (millis() - son > 1000) {                    // saniyede bir durum satırı ve yeşil yanıp sönme
    son = millis();
    yak = !yak;
    isik(0, yak ? 30 : 0, 0);
    Serial.printf("çalışıyor · encoder %d · Geri %d Alıntı %d Menü %d K0 %d · encoder düğmesi %d\n",
                  tik, geri, alinti, menu, k0, enc);
  }
  delay(20);
}
