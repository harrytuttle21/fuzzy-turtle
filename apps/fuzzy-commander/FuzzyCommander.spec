# -*- mode: python ; coding: utf-8 -*-
# Spécification PyInstaller : produit « Fuzzy Commander.app » (macOS), « Fuzzy Commander.exe » (Windows)
# ou un exécutable Linux. Lancer via build_macos.sh / build_windows.bat / build_linux.sh.
import os
import sys

sys.path.insert(0, os.path.abspath(SPECPATH))
from fuzzycommander import APP_NAME, VERSION, PUBLISHER, BUILD

block_cipher = None
assets = os.path.join("fuzzycommander", "assets")
icon_mac = os.path.join(assets, "icon.icns")
icon_win = os.path.join(assets, "icon.ico")
icon = icon_mac if sys.platform == "darwin" and os.path.exists(icon_mac) else (
    icon_win if os.path.exists(icon_win) else None)

# modules Qt inutiles exclus pour alléger le paquet
EXCLUDES = [
    "PySide6.QtWebEngineCore", "PySide6.QtWebEngineWidgets", "PySide6.QtWebEngineQuick", "PySide6.QtWebChannel",
    "PySide6.Qt3DCore", "PySide6.Qt3DRender", "PySide6.Qt3DExtras", "PySide6.Qt3DInput", "PySide6.Qt3DLogic",
    "PySide6.Qt3DAnimation", "PySide6.QtQuick3D", "PySide6.QtCharts", "PySide6.QtDataVisualization",
    "PySide6.QtGraphs", "PySide6.QtBluetooth", "PySide6.QtNfc", "PySide6.QtPositioning", "PySide6.QtLocation",
    "PySide6.QtSensors", "PySide6.QtSerialPort", "PySide6.QtSerialBus", "PySide6.QtRemoteObjects",
    "PySide6.QtScxml", "PySide6.QtSql", "PySide6.QtTest", "PySide6.QtDesigner", "PySide6.QtHelp",
    "PySide6.QtQuick", "PySide6.QtQml", "PySide6.QtQuickWidgets", "PySide6.QtQuickControls2",
    "PySide6.QtSpatialAudio", "PySide6.QtTextToSpeech", "PySide6.QtHttpServer", "PySide6.QtWebSockets",
    "tkinter", "unittest", "pydoc",
]

HIDDEN = ["PySide6.QtPdf", "PySide6.QtPdfWidgets", "PySide6.QtMultimedia", "PySide6.QtMultimediaWidgets", "py7zr"]
try:
    import keyring  # noqa: F401
    HIDDEN += ["keyring.backends.macOS", "keyring.backends.Windows", "keyring.backends.SecretService"]
except ImportError:
    pass

a = Analysis(
    ["run_fuzzycommander.py"],
    pathex=["."],
    binaries=[],
    datas=[(assets, os.path.join("fuzzycommander", "assets"))],
    hiddenimports=HIDDEN,
    hookspath=[],
    runtime_hooks=[],
    excludes=EXCLUDES,
    noarchive=False,
)
pyz = PYZ(a.pure, a.zipped_data, cipher=block_cipher)

exe = EXE(
    pyz, a.scripts, [],
    exclude_binaries=True,
    name=APP_NAME,
    debug=False,
    strip=False,
    upx=False,
    console=False,
    icon=icon,
)
coll = COLLECT(exe, a.binaries, a.zipfiles, a.datas, strip=False, upx=False, name=APP_NAME)

if sys.platform == "darwin":
    app = BUNDLE(
        coll,
        name=f"{APP_NAME}.app",
        icon=icon,
        bundle_identifier="software.fuzzyturtle.fuzzycommander",
        version=VERSION,
        info_plist={
            "CFBundleName": APP_NAME,
            "CFBundleDisplayName": APP_NAME,
            "CFBundleShortVersionString": VERSION,
            "CFBundleVersion": BUILD,
            "NSHumanReadableCopyright": f"© 2026 {PUBLISHER}",
            "NSHighResolutionCapable": True,
            "NSRequiresAquaSystemAppearance": False,   # thème sombre macOS
            "LSMinimumSystemVersion": "12.0",
            "LSApplicationCategoryType": "public.app-category.utilities",
        },
    )
