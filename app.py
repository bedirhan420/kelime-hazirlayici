"""
Kelime Kitap Hazırlayıcı · web sitesi

Çalıştırma (geliştirme):   python app.py           → http://127.0.0.1:5000
Sunucuda:                  gunicorn -w 2 -b 0.0.0.0:8000 --timeout 300 app:app

API
    GET  /api/durum                       Poppler, zeyrek ve pypdf kurulu mu
    POST /api/hazirla                     form-data: dosya + seçenekler → kitap özeti ve iş kimliği
    GET  /api/is/<id>/bolum/<n>           önizleme için bölümün kelime kayıtları
    POST /api/is/<id>/paket               JSON: düzenlenmiş başlık/atla bilgisi → SD kart paketi (.zip)
"""
import io
import os
import sys
import tempfile
import threading
import time
import uuid

from flask import Flask, jsonify, render_template, request, send_file

import hazirlayici as H

# Mac uygulamasında (PyInstaller) şablonlar paketin içinden okunur
KOK = getattr(sys, "_MEIPASS", os.path.dirname(os.path.abspath(__file__)))
app = Flask(__name__, root_path=KOK, template_folder="templates", static_folder="static")
app.config["MAX_CONTENT_LENGTH"] = int(os.environ.get("AZAMI_MB", "200")) * 1024 * 1024

IS_OMRU = 60 * 60            # hazırlanan kitap 1 saat bellekte tutulur
ISLER = {}                   # iş_id → {"sonuc": ..., "zaman": ...}
KILIT = threading.Lock()     # zeyrek ve pdftotext çağrıları aynı anda tek kitap
UZANTILAR = {".pdf", ".epub", ".txt"}


def eski_isleri_temizle():
    simdi = time.time()
    for k in [k for k, v in ISLER.items() if simdi - v["zaman"] > IS_OMRU]:
        ISLER.pop(k, None)


def hata(mesaj, kod=400):
    return jsonify({"hata": mesaj}), kod


def is_al(is_id):
    i = ISLER.get(is_id)
    if i:
        i["zaman"] = time.time()
    return i


@app.get("/")
def anasayfa():
    return render_template("index.html", surum=H.SURUM)


@app.get("/api/durum")
def durum():
    import importlib.util
    pypdf_var = importlib.util.find_spec("pypdf") is not None
    return jsonify({"surum": H.SURUM, "poppler": H.poppler_var(), "kok_motoru": H.kok_motoru(), "pypdf": pypdf_var})


@app.post("/api/hazirla")
def hazirla():
    eski_isleri_temizle()
    dosya = request.files.get("dosya")
    if not dosya or not dosya.filename:
        return hata("Dosya gelmedi.")
    uzanti = os.path.splitext(dosya.filename)[1].lower()
    if uzanti not in UZANTILAR:
        return hata("PDF, EPUB ya da TXT dosyası ver. MOBI/AZW için önce Calibre ile EPUB'a çevir.")
    f = request.form
    try:
        bas, son = H.Ayar.sayfa_araligi(f.get("sayfa"))
        ayar = H.Ayar(baslik=(f.get("baslik") or "").strip() or None, dil=f.get("dil", "oto"),
                      bas=bas, son=son, dipnot=f.get("dipnot") == "1", ekler=f.get("ekler") == "1",
                      yer_imi_yok=f.get("yerimi_yok") == "1")
        if ayar.dil not in ("oto", "tr", "en"):
            ayar.dil = "oto"
        with tempfile.TemporaryDirectory() as gecici:
            yol = os.path.join(gecici, "kitap" + uzanti)
            dosya.save(yol)
            t0 = time.time()
            with KILIT:
                sonuc = H.cozumle(yol, ayar, kaynak_adi=dosya.filename)
            sure = time.time() - t0
    except H.HazirlayiciHatasi as e:
        return hata(str(e))
    except Exception as e:  # beklenmeyen: kullanıcıya kısa, günlüğe tam
        app.logger.exception("hazırlama hatası")
        return hata(f"Kitap işlenemedi: {type(e).__name__}. Dosya bozuk ya da alışılmadık biçimde olabilir.", 500)

    is_id = uuid.uuid4().hex
    ISLER[is_id] = {"sonuc": sonuc, "zaman": time.time()}
    return jsonify({
        "id": is_id, "sure": round(sure, 1), "ad": sonuc["ad"], "kaynak": sonuc["kaynak"], "tur": sonuc["tur"],
        "dil": sonuc["dil"], "kok_motoru": sonuc["kok_motoru"], "notlar": sonuc["notlar"],
        "atilan": sonuc["atilan"], "supheli": sonuc["supheli"],
        "bolumler": [{k: b[k] for k in ("baslik", "kisim", "kelime", "atla")} for b in sonuc["bolumler"]],
    })


@app.get("/api/is/<is_id>/bolum/<int:n>")
def bolum(is_id, n):
    i = is_al(is_id)
    if not i:
        return hata("Bu kitabın süresi doldu. Dosyayı yeniden yükle.", 404)
    bl = i["sonuc"]["bolumler"]
    if not 0 <= n < len(bl):
        return hata("Böyle bir bölüm yok.", 404)
    return jsonify({"kayit": bl[n]["kayit"]})


def paket_olustur(is_id, duz):
    """Düzenlenmiş başlık/atla bilgisiyle SD kart paketini kurar. (veri, dosya_adı) ya da None döner."""
    i = is_al(is_id)
    if not i:
        return None
    sonuc = dict(i["sonuc"])
    duz = duz or {}
    if (duz.get("ad") or "").strip():
        sonuc["ad"] = duz["ad"].strip()[:120]
    degisiklik = duz.get("bolumler") or []
    bolumler = []
    for n, b in enumerate(sonuc["bolumler"]):
        b = dict(b)
        if n < len(degisiklik):
            d = degisiklik[n] or {}
            if (d.get("baslik") or "").strip():
                b["baslik"] = d["baslik"].strip()[:200]
            if "atla" in d:
                b["atla"] = bool(d["atla"])
        bolumler.append(b)
    sonuc["bolumler"] = bolumler
    return H.zip_yap(sonuc)


@app.post("/api/is/<is_id>/paket")
def paket(is_id):
    p = paket_olustur(is_id, request.get_json(silent=True))
    if not p:
        return hata("Bu kitabın süresi doldu. Dosyayı yeniden yükle.", 404)
    veri, ad = p
    return send_file(io.BytesIO(veri), mimetype="application/zip", as_attachment=True, download_name=ad)


@app.errorhandler(413)
def cok_buyuk(_):
    return hata(f"Dosya çok büyük (en fazla {app.config['MAX_CONTENT_LENGTH'] // 1024 // 1024} MB).", 413)


if __name__ == "__main__":
    import webbrowser
    port = int(os.environ.get("PORT", "5000"))
    if not os.environ.get("TARAYICI_ACMA"):
        threading.Timer(1.2, lambda: webbrowser.open(f"http://127.0.0.1:{port}")).start()
    print(f"Kelime Kitap Hazırlayıcı çalışıyor: http://127.0.0.1:{port}  (kapatmak için Ctrl+C)")
    app.run(host="127.0.0.1", port=port, debug=False, threaded=True)
