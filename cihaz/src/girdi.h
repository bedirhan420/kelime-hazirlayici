#pragma once
#include <Arduino.h>

// Encoder (kesme ile) ve butonlar (titreşim süzgeçli, kısa/uzun basış)

enum class Olay : uint8_t { YOK, KISA, UZUN };

class Dugme {
public:
  explicit Dugme(int pin) : pin_(pin) {}
  void baslat();
  Olay oku();                 // her döngüde çağrılır; olay bir kez döner
  bool basili() const { return kararli_; }

private:
  int pin_;
  bool ham_ = false, kararli_ = false, uzunBildirildi_ = false;
  uint32_t degisim_ = 0, basildi_ = 0;
};

namespace encoder {
void baslat();
int32_t adimAl();             // son çağrıdan beri dönülen tık sayısı (+ saat yönü)
int32_t toplam();             // tanı ekranı için
}

extern Dugme dEnc, dGeri, dAlinti, dMenu, dK0;
void girdiBaslat();
