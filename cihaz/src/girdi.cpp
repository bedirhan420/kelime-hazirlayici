#include "girdi.h"
#include "ayarlar.h"

#ifndef ENCODER_TERS
#define ENCODER_TERS 0
#endif
#ifndef ENCODER_ADIM
#define ENCODER_ADIM 4
#endif

Dugme dEnc(PIN_ENC_SW), dGeri(PIN_GERI), dAlinti(PIN_ALINTI), dMenu(PIN_MENU), dK0(PIN_K0);

void girdiBaslat() {
  dEnc.baslat(); dGeri.baslat(); dAlinti.baslat(); dMenu.baslat(); dK0.baslat();
  encoder::baslat();
}

// ── Butonlar: pin ile GND arası, iç pull-up; basılıyken LOW ────────────────
void Dugme::baslat() {
  pinMode(pin_, INPUT_PULLUP);
  ham_ = kararli_ = digitalRead(pin_) == LOW;
  degisim_ = millis();
}

Olay Dugme::oku() {
  uint32_t simdi = millis();
  bool b = digitalRead(pin_) == LOW;
  if (b != ham_) { ham_ = b; degisim_ = simdi; }
  if (simdi - degisim_ < 25 || ham_ == kararli_) {
    if (kararli_ && !uzunBildirildi_ && simdi - basildi_ >= UZUN_BASIS_MS) {
      uzunBildirildi_ = true;
      return Olay::UZUN;               // uzun basış, bırakmayı beklemeden bildirilir
    }
    return Olay::YOK;
  }
  kararli_ = ham_;
  if (kararli_) { basildi_ = simdi; uzunBildirildi_ = false; return Olay::YOK; }
  return uzunBildirildi_ ? Olay::YOK : Olay::KISA;   // bırakıldı
}

// ── Encoder: dörtlü durum tablosu, geçersiz geçişler (titreşim) yok sayılır ─
namespace encoder {
static volatile int32_t sayac = 0;
static volatile uint8_t onceki = 0;
static int32_t okunan = 0;
static const int8_t TABLO[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};

static void IRAM_ATTR kesme() {
  uint8_t s = (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B);
  sayac += TABLO[(onceki << 2) | s];
  onceki = s;
}

void baslat() {
  pinMode(PIN_ENC_A, INPUT_PULLUP);
  pinMode(PIN_ENC_B, INPUT_PULLUP);
  onceki = (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_A), kesme, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_B), kesme, CHANGE);
}

int32_t toplam() {
  noInterrupts(); int32_t s = sayac; interrupts();
  if (ENCODER_TERS) s = -s;
  return s >= 0 ? s / ENCODER_ADIM : -((-s + ENCODER_ADIM - 1) / ENCODER_ADIM);   // aşağı yuvarla
}

int32_t adimAl() {
  int32_t t = toplam();
  int32_t d = t - okunan;
  okunan = t;
  return d;
}
}  // namespace encoder
