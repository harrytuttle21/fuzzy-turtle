"""Génère les icônes de l'application à partir de assets/icon_source.png (icône fournie par
Fuzzy Turtle Software) ou, à défaut, de l'icône de remplacement dessinée par le programme.

Produit : fuzzycommander/assets/icon.png (1024 px), icon.ico (Windows), icon.icns (macOS, via iconutil)
"""
import os
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, ROOT)
os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
from PySide6.QtCore import Qt
from PySide6.QtGui import QImage, QPixmap
from PySide6.QtWidgets import QApplication

app = QApplication([])
assets = os.path.join(ROOT, "fuzzycommander", "assets")
src = os.path.join(assets, "icon_source.png")
if os.path.exists(src):
    pm = QPixmap(src).scaled(1024, 1024, Qt.KeepAspectRatio, Qt.SmoothTransformation)
    print("Icône fournie utilisée :", src)
else:
    from fuzzycommander.ui.icons import draw_app_icon
    pm = draw_app_icon(1024)
    print("Icône de remplacement générée (placez votre icône dans fuzzycommander/assets/icon_source.png)")
png = os.path.join(assets, "icon.png")
pm.save(png)

# .ico multi-résolution (Pillow)
try:
    from PIL import Image
    Image.open(png).save(os.path.join(assets, "icon.ico"), sizes=[(s, s) for s in (16, 24, 32, 48, 64, 128, 256)])
    print("icon.ico OK")
except Exception as e:
    print("icon.ico ignoré (Pillow absent) :", e)

# .icns (macOS uniquement, via iconutil)
if sys.platform == "darwin" and shutil.which("iconutil"):
    iconset = os.path.join(assets, "icon.iconset")
    os.makedirs(iconset, exist_ok=True)
    for s in (16, 32, 128, 256, 512):
        for scale in (1, 2):
            n = s * scale
            name = f"icon_{s}x{s}{'@2x' if scale == 2 else ''}.png"
            pm.scaled(n, n, Qt.KeepAspectRatio, Qt.SmoothTransformation).save(os.path.join(iconset, name))
    subprocess.run(["iconutil", "-c", "icns", iconset, "-o", os.path.join(assets, "icon.icns")], check=True)
    shutil.rmtree(iconset)
    print("icon.icns OK")
