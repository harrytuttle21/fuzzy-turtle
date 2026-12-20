@echo off
REM Construit dist\Fuzzy Commander\Fuzzy Commander.exe
cd /d "%~dp0"
where py >nul 2>nul && (set PY=py -3) || (set PY=python)
if not exist .venv ( %PY% -m venv .venv )
call .venv\Scripts\activate.bat
python -m pip install -q -r requirements.txt pyinstaller pillow
python tools\make_icons.py
pyinstaller --noconfirm FuzzyCommander.spec
echo.
echo OK : dist\Fuzzy Commander\Fuzzy Commander.exe
pause
