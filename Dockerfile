# Kelime Kitap Hazırlayıcı · Poppler ve zeyrek dahil, her yerde aynı çalışır
FROM python:3.12-slim

RUN apt-get update \
 && apt-get install -y --no-install-recommends poppler-utils \
 && rm -rf /var/lib/apt/lists/*

WORKDIR /app
COPY requirements.txt .
RUN pip install --no-cache-dir -r requirements.txt \
 && python -c "import zeyrek; zeyrek.MorphAnalyzer()"

COPY . .
ENV PORT=8000 AZAMI_MB=200
EXPOSE 8000
# Tek işçi: kitaplar bellekte tutulduğu için yükleme ve indirme aynı süreçte olmalı
CMD ["sh", "-c", "gunicorn -w 1 --threads 4 -b 0.0.0.0:${PORT} --timeout 300 app:app"]
