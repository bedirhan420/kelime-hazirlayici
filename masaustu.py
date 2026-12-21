"""
Kelime Kitap Hazırlayıcı · Mac masaüstü uygulaması

Aynı arayüz, tarayıcı yerine kendi penceresinde açılır. Kitaplar bu bilgisayarda işlenir,
internete hiçbir şey gönderilmez.

Geliştirirken:   pip install -r requirements-masaustu.txt && python masaustu.py
Derlemek için:   .github/workflows/mac.yml (GitHub kendi Mac sunucusunda .dmg üretir)
"""
import os
import socket
import sys
import threading

# Pencere kendi içinde çalıştığı için yükleme sınırını yükselt (taranmış büyük PDF'ler)
os.environ.setdefault("AZAMI_MB", "1000")

import webview
from werkzeug.serving import make_server

import app as web

BASLIK = "Kelime Kitap Hazırlayıcı"


def bos_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


class Kopru:
    """Sayfadaki JavaScript'in çağırabildiği işlevler (window.pywebview.api)."""

    def __init__(self):
        self.pencere = None

    def kaydet(self, is_id, duzen):
        try:
            p = web.paket_olustur(is_id, duzen)
            if not p:
                return {"hata": "Bu kitabın süresi doldu. Dosyayı yeniden yükle."}
            veri, ad = p
            secim = self.pencere.create_file_dialog(
                webview.SAVE_DIALOG,
                directory=os.path.expanduser("~/Downloads"),
                save_filename=ad,
            )
            if not secim:
                return {"yol": None}
            yol = secim[0] if isinstance(secim, (list, tuple)) else secim
            if not yol.lower().endswith(".zip"):
                yol += ".zip"
            with open(yol, "wb") as f:
                f.write(veri)
            return {"yol": yol}
        except Exception as e:  # pencerede gösterilir
            return {"hata": f"{type(e).__name__}: {e}"}


def main():
    port = bos_port()
    sunucu = make_server("127.0.0.1", port, web.app, threaded=True)
    threading.Thread(target=sunucu.serve_forever, daemon=True).start()

    kopru = Kopru()
    kopru.pencere = webview.create_window(
        BASLIK, f"http://127.0.0.1:{port}/", js_api=kopru,
        width=1240, height=860, min_size=(900, 640), background_color="#111214",
    )
    webview.start()
    sunucu.shutdown()


if __name__ == "__main__":
    if "--deneme" in sys.argv:  # pencere açmadan paketin içini sına (CI)
        import subprocess
        import hazirlayici as H
        yol = H.pdftotext_yolu()
        surum = subprocess.run([yol, "-v"], capture_output=True, text=True).stderr.splitlines()[:1] if yol else None
        kok = H.kok_motoru()
        with web.app.test_client() as c:
            sayfa = c.get("/").status_code
        print({"surum": H.SURUM, "pdftotext": yol, "poppler": surum, "kok_motoru": kok, "sayfa": sayfa})
        sys.exit(0 if surum and kok == "zeyrek" and sayfa == 200 else 1)
    main()
