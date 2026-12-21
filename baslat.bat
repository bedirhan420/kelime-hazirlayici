@echo off
chcp 65001 >nul
cd /d "%~dp0"
title Kelime Kitap Hazirlayici

where python >nul 2>nul
if errorlevel 1 (
  echo Python bulunamadi. python.org adresinden kur, kurarken "Add Python to PATH" kutusunu isaretle.
  pause
  exit /b 1
)

if not exist .venv (
  echo Ilk calistirma: sanal ortam kuruluyor...
  python -m venv .venv
)
call .venv\Scripts\activate.bat
python -m pip install --quiet --upgrade pip
python -m pip install --quiet -r requirements.txt

where pdftotext >nul 2>nul
if errorlevel 1 (
  echo.
  echo UYARI: Poppler (pdftotext) bulunamadi. PDF kitaplar acilmaz, EPUB ve TXT calisir.
  echo Kurulum icin README.md dosyasina bak.
  echo.
)

python app.py
pause
