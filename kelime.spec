# PyInstaller ayarı · Mac uygulaması (Kelime Hazirlayici.app)
# Derleme: pyinstaller --noconfirm kelime.spec   (Poppler'ı .github/workflows/mac.yml sonradan ekler)
import sys
from PyInstaller.utils.hooks import collect_all

datas = [("templates", "templates"), ("static", "static")]
binaries, hiddenimports = [], ["hazirlayici", "hazirlayici.cekirdek", "app"]
for paket in ("zeyrek", "zeyrek_rs", "pypdf"):
    d, b, h = collect_all(paket)
    datas += d; binaries += b; hiddenimports += h

a = Analysis(["masaustu.py"], pathex=["."], binaries=binaries, datas=datas,
             hiddenimports=hiddenimports, excludes=["tkinter", "matplotlib", "numpy.tests"])
pyz = PYZ(a.pure)
exe = EXE(pyz, a.scripts, [], exclude_binaries=True, name="Kelime Hazirlayici",
          console=False, argv_emulation=False, target_arch=None)
coll = COLLECT(exe, a.binaries, a.datas, name="Kelime Hazirlayici")

if sys.platform == "darwin":
    app = BUNDLE(
        coll, name="Kelime Hazirlayici.app", icon=None,
        bundle_identifier="com.bedirhan420.kelime-hazirlayici",
        info_plist={
            "CFBundleDisplayName": "Kelime Hazırlayıcı",
            "CFBundleName": "Kelime Hazırlayıcı",
            "CFBundleShortVersionString": "3.1",
            "LSMinimumSystemVersion": "11.0",
            "NSHighResolutionCapable": True,
        },
    )
