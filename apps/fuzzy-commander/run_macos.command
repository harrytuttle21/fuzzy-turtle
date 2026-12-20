#!/bin/bash
# Lance Fuzzy Commander depuis les sources (macOS). Double-clic ou : bash run_macos.command
set -e
cd "$(dirname "$0")"

source tools/find_python.sh

PY=$(find_python) || {
  echo "Python 3.9+ est requis. Installez-le depuis https://www.python.org/downloads/macos/ puis relancez."
  open "https://www.python.org/downloads/macos/" 2>/dev/null || true
  exit 1
}
echo "Python : $PY ($("$PY" --version))"

if [ ! -d .venv ]; then
  echo "Création de l'environnement (.venv)…"
  "$PY" -m venv .venv
fi
source .venv/bin/activate
if [ ! -f .venv/.deps_ok ] || [ requirements.txt -nt .venv/.deps_ok ]; then
  echo "Installation des dépendances (première fois : quelques minutes)…"
  python -m pip install --upgrade pip -q
  python -m pip install -r requirements.txt -q
  touch .venv/.deps_ok
fi
exec python run_fuzzycommander.py "$@"
