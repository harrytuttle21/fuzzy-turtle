#!/bin/bash
# Lance Fuzzy Commander depuis les sources (Linux).
set -e
cd "$(dirname "$0")"
PY=$(command -v python3) || { echo "Python 3.9+ requis (paquet python3 + python3-venv)"; exit 1; }
[ -d .venv ] || "$PY" -m venv .venv
source .venv/bin/activate
if [ ! -f .venv/.deps_ok ] || [ requirements.txt -nt .venv/.deps_ok ]; then
  python -m pip install --upgrade pip -q && python -m pip install -r requirements.txt -q && touch .venv/.deps_ok
fi
exec python run_fuzzycommander.py "$@"
