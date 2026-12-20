@echo off
REM Lance Fuzzy Commander depuis les sources (Windows)
cd /d "%~dp0"
where py >nul 2>nul && (set PY=py -3) || (set PY=python)
if not exist .venv ( %PY% -m venv .venv )
call .venv\Scripts\activate.bat
if not exist .venv\deps_ok (
  python -m pip install --upgrade pip -q
  python -m pip install -r requirements.txt -q
  echo ok> .venv\deps_ok
)
start "" pythonw run_fuzzycommander.py %*
