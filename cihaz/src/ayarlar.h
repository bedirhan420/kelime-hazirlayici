#pragma once
#include <Arduino.h>

// ── Pinler (ekran pinleri platformio.ini içinde) ─────────────────────────────
constexpr int PIN_ARKA_ISIK = 7;    // ekran BL
constexpr int PIN_SD_CS     = 14;   // SD modülü CS (SCK 12, MOSI 11, MISO 13 ekranla ortak)
constexpr int PIN_ENC_A     = 4;    // encoder CLK
constexpr int PIN_ENC_B     = 5;    // encoder DT
constexpr int PIN_ENC_SW    = 6;    // encoder düğmesi
constexpr int PIN_GERI      = 15;
constexpr int PIN_ALINTI    = 16;
constexpr int PIN_MENU      = 17;
constexpr int PIN_K0        = 18;   // ekran modülündeki K0 tuşu: Menü ile aynı işi yapar

// ── Ekran düzeni (yatay, 320 × 240) ──────────────────────────────────────────
constexpr int EKRAN_G = 320;
constexpr int EKRAN_Y = 240;
constexpr int UST_Y   = 26;                 // üst çubuk yüksekliği
constexpr int ALT_Y   = 28;                 // alt çubuk yüksekliği
constexpr int KELIME_Y0 = 62;               // kelime alanının üstü
constexpr int KELIME_H  = 76;               // kelime alanı yüksekliği
constexpr int BAGLAM_Y0 = KELIME_Y0 + KELIME_H + 4;
constexpr int BAGLAM_H  = EKRAN_Y - ALT_Y - BAGLAM_Y0 - 6;
constexpr int ODAK_X  = 118;                // kırmızı harfin ortası hep burada durur
constexpr int KENAR   = 8;

// ── Renkler (RGB565) ─────────────────────────────────────────────────────────
constexpr uint16_t R_ZEMIN  = 0x0000;
constexpr uint16_t R_KOK    = 0xFFFF;       // kelimenin kökü
constexpr uint16_t R_EK     = 0x9CF3;       // ekler (soluk)
constexpr uint16_t R_ODAK   = 0xF8C3;       // odak harfi (kırmızı)
constexpr uint16_t R_ODAK_SOLUK = 0x6000;   // odak çizgileri
constexpr uint16_t R_YAZI   = 0xCE79;       // çubuk yazıları
constexpr uint16_t R_SOLUK  = 0x6B4D;
constexpr uint16_t R_CUBUK  = 0x18E3;       // ilerleme çubuğu zemini
constexpr uint16_t R_VURGU  = 0xF8C3;
constexpr uint16_t R_SECIM  = 0x2124;       // menüde seçili satır zemini

// ── Okuma ────────────────────────────────────────────────────────────────────
constexpr int HIZ_EN_AZ  = 100;
constexpr int HIZ_EN_COK = 1000;
constexpr int HIZ_ADIM   = 10;
constexpr uint32_t KAYIT_ARALIGI_MS = 60000;   // okurken ilerleme kaydı sıklığı
constexpr uint32_t UZUN_BASIS_MS = 650;

#define KITAP_KLASORU "/kitaplar"
#define ALINTI_DOSYASI "/alintilar.txt"
#define ILERLEME_DOSYASI "ilerleme.txt"
