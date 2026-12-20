#!/bin/bash
# Construit « Fuzzy Commander.app » (+ une image disque .dmg) dans le dossier dist/.
# Usage : bash build_macos.sh
set -e
cd "$(dirname "$0")"

source tools/find_python.sh
if [ ! -d .venv ]; then
  PY=$(find_python) || { echo "Python 3.9+ requis : https://www.python.org/downloads/macos/"; exit 1; }
  "$PY" -m venv .venv
fi
source .venv/bin/activate
python -m pip install -q -r requirements.txt pyinstaller pillow
python tools/make_icons.py
rm -rf build "dist/Fuzzy Commander.app"
pyinstaller --noconfirm FuzzyCommander.spec
APP="dist/Fuzzy Commander.app"
# signature ad hoc (évite l'avertissement « endommagée » sur le même Mac)
codesign --force --deep --sign - "$APP" 2>/dev/null || true
xattr -cr "$APP" 2>/dev/null || true
VER=$(python -c "import fuzzycommander as f; print(f.VERSION)")
hdiutil create -volname "Fuzzy Commander" -srcfolder "$APP" -ov -format UDZO "dist/FuzzyCommander-$VER-macOS.dmg" >/dev/null && \
  echo "Image disque : dist/FuzzyCommander-$VER-macOS.dmg"
echo "Application : $APP"
echo "Pour l'installer : glissez-la dans /Applications."
