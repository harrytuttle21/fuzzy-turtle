#!/usr/bin/env python3
"""RC3c : lance l'appli emballee et son moteur, sur la machine de GitHub (sans carte son ni Maschine) :
ils doivent demarrer, et l'appli enregistrer une image de sa fenetre.   try_mac_app.py APP IMAGE"""
import subprocess
import sys
from pathlib import Path

app, image = Path(sys.argv[1]), Path(sys.argv[2])


def start(args, seconds):
    """(code de fin ou None s'il tournait encore, texte affiche)"""
    p = subprocess.Popen([str(a) for a in args], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    try:
        out, _ = p.communicate(timeout=seconds)
        return p.returncode, out
    except subprocess.TimeoutExpired:
        p.kill()
        return None, p.communicate()[0]


bad = False
code, text = start([app / 'Contents/MacOS/Fuzzy DAW Pulses', '--no-maschine', '--no-engine', '--screenshot', image], 60)
print('--- app, exit code', code, '\n' + text)
if not image.is_file():
    print('ERROR: the app did not save the picture of its window')
    bad = True
# Le moteur : sans carte son il s'arrete avec le code 1 apres l'avoir dit ; un code negatif = arret brutal
code, text = start([app / 'Contents/Helpers/fuzzy_pad_sound', '--osc'], 8)
print('--- audio engine, exit code', code, '\n' + text)
if (code is not None and code not in (0, 1)) or 'dyld' in text:
    print('ERROR: the audio engine does not start')
    bad = True
print('FAILED' if bad else 'OK: the app and its engine start')
sys.exit(bad)
