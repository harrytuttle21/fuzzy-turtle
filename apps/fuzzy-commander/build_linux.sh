#!/bin/bash
# Construit dist/Fuzzy Commander/ (exécutable autonome) + une archive .tar.gz
set -e
cd "$(dirname "$0")"
[ -d .venv ] || python3 -m venv .venv
source .venv/bin/activate
python -m pip install -q -r requirements.txt pyinstaller pillow
python tools/make_icons.py
pyinstaller --noconfirm FuzzyCommander.spec
VER=$(python -c "import fuzzycommander as f; print(f.VERSION)")
tar -C dist -czf "dist/FuzzyCommander-$VER-linux.tar.gz" "Fuzzy Commander"
echo "OK : dist/Fuzzy Commander/Fuzzy Commander"
