#!/usr/bin/env sh
# macOS / Linux başlatıcı
cd "$(dirname "$0")"
command -v python3 >/dev/null || { echo "Python 3 bulunamadı."; exit 1; }
[ -d .venv ] || { echo "İlk çalıştırma: sanal ortam kuruluyor..."; python3 -m venv .venv; }
. .venv/bin/activate
pip install --quiet --upgrade pip
pip install --quiet -r requirements.txt
command -v pdftotext >/dev/null || echo "UYARI: Poppler (pdftotext) yok. macOS: brew install poppler · Linux: sudo apt install poppler-utils"
python app.py
