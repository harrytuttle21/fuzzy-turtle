#!/usr/bin/env python3
"""Les icones de toutes les applis Fuzzy : la tortue de DAW Pulses, un signe et une couleur par appli (choix 2c, 29/12/2026).

    python3 assets/icons/make_icons.py DOSSIER

Ecrit pour chaque appli NOM.svg / NOM.png (1024 points, avec le texte) et NOM_small (sans texte : 64 points et moins).
Il faut Google Chrome et la police Inter. Le logo valide de DAW Pulses (apps/daw-pulses/resources) n'est pas refait ici.
Licence : GPLv3 pour ce programme ; le logo Fuzzy Turtle reste hors GPL.
"""
import math, os, subprocess, sys
OR = '#FF6600'
APPS = {  # id : (haut, bas, couleur)
 'hub': ('FUZZY', 'HUB', OR), 'daw': ('FUZZY JOHN', 'DAW PULSES', OR), 'converter': ('FUZZY', 'CONVERTER', '#FFC400'), 'commander': ('FUZZY', 'COMMANDER', '#22B573'),
 'deck': ('FUZZY', 'DECK CONNECT', '#2E8BFF'), 'audio': ('FUZZY', 'AUDIO EDITOR', '#A56BFF'), 'vjing': ('FUZZY', 'VJING', '#FF3D9A'), 'video': ('FUZZY', 'VIDEO EDITOR', '#19C3CF') }
def path(d, extra=''): return f'<path d="{d}" {extra}/>'
def wave():
    pts = []
    for i in range(0, 41):
        x = 352 + i * 3.8; pts.append(f'{x:.1f} {512 - 84 * math.sin(i / 40 * 2 * math.pi):.1f}')
    return 'M' + 'L'.join(pts) + 'V430H588V594H672V512'
SIGNS = {
 'daw': ['M312 516H428L458 448L497 612L543 378L583 562L607 516H712'],
 'converter': [wave()],
 'commander': ['M372 412H498V612H372Z', 'M526 412H652V612H526Z', 'M402 462H468', 'M402 512H468', 'M556 462H622', 'M556 512H622', 'M556 562H622'],
 'deck': ['M392 418L492 512L392 606', 'M532 606H640'],
 'audio': ['M364 476V548', 'M438 424V600', 'M512 372V652', 'M586 440V584', 'M660 480V544'],
 'vjing': ['M446 396L640 512L446 628Z'],
 'video': ['M372 412H652V612H372Z', 'M436 412V612', 'M588 412V612', 'M372 512H436', 'M588 512H652'],
 'hub': ['M512 512L512 392', 'M512 512L616 572', 'M512 512L408 572'] }
def svg(app, small=False, size=1024):
    top, low, body = APPS[app]
    line = '#EC1F27' if app == 'daw' else '#FFFFFF'          # DAW Pulses garde sa pulsation rouge
    s = f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1024 1024" width="{size}" height="{size}"><circle cx="512" cy="512" r="504" fill="#0D0D0F"/>'
    gap = 4.2
    for q in range(4):
        a, b = math.radians(q * 90 + gap), math.radians(q * 90 + 90 - gap); p = lambda t: f'{512 + 456 * math.cos(t):.1f} {512 + 456 * math.sin(t):.1f}'
        s += f'<path d="M{p(a)}A456 456 0 0 1 {p(b)}" fill="none" stroke="{body}" stroke-width="{18 if small else 12}" stroke-linecap="round"/>'
        t = math.radians(q * 90); s += f'<rect x="{512 + 456 * math.cos(t) - 14:.1f}" y="{512 + 456 * math.sin(t) - 14:.1f}" width="28" height="28" rx="5" fill="{body}"/>'
    if not small:
        s += '<defs><path id="t" d="M168 512A344 344 0 0 1 856 512" transform="rotate(0 512 512)"/><path id="l" d="M96 512A416 416 0 0 0 928 512"/></defs>'
        st = 'font-family="Inter, Helvetica, Arial, sans-serif" font-weight="800" text-anchor="middle"'
        n = len(low); fs = 92 if n <= 9 else 84
        s += f'<text {st} fill="{body}" font-size="92" letter-spacing="10"><textPath href="#t" startOffset="50%">{top}</textPath></text>'
        s += f'<text {st} fill="{body}" font-size="{fs}" letter-spacing="10"><textPath href="#l" startOffset="50%">{low}</textPath></text>'
    k = 1.42 if small else 0.98
    s += f'<g transform="translate(512 512) scale({k}) translate(-512 -508)">'
    s += f'<g fill="{body}"><circle cx="512" cy="275" r="53"/><rect x="287" y="329" width="92" height="92" rx="40"/><rect x="645" y="329" width="92" height="92" rx="40"/><rect x="302" y="600" width="92" height="92" rx="40"/><rect x="630" y="600" width="92" height="92" rx="40"/><path d="M498 712H526L512 764Z"/></g>'
    s += f'<circle cx="512" cy="510" r="204" fill="{body}" stroke="#0D0D0F" stroke-width="15"/>'
    w = 26 if app in ('daw', 'converter') else 24 if app in ('commander', 'video') else 34
    if app in ('commander', 'video'): w = 18
    ds = ''.join(path(d) for d in SIGNS[app]); g = 'fill="none" stroke-linecap="round" stroke-linejoin="round"'
    s += f'<g {g} stroke="#0D0D0F" stroke-width="{w + 15}">{ds}</g>'
    if app == 'hub': s += ''.join(f'<circle cx="{x}" cy="{y}" r="{r + 8}" fill="#0D0D0F"/>' for x, y, r in ((512, 512, 40), (512, 392, 26), (616, 572, 26), (408, 572, 26)))
    s += f'<g {g} stroke="{line}" stroke-width="{w}">{ds}</g>'
    if app == 'hub': s += ''.join(f'<circle cx="{x}" cy="{y}" r="{r}" fill="{line}"/>' for x, y, r in ((512, 512, 40), (512, 392, 26), (616, 572, 26), (408, 572, 26)))
    return s + '</g></svg>'
if __name__ == '__main__':
    out = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else 'icons')
    os.makedirs(out, exist_ok=True)
    chrome = os.environ.get('CHROME', 'google-chrome')
    for app in APPS:
        for small in (False, True):
            file = f'{out}/{app}{"_small" if small else ""}'
            open(file + '.svg', 'w').write(svg(app, small))
            open(file + '.html', 'w').write('<body style="margin:0">' + svg(app, small))
            subprocess.run([chrome, '--headless', '--no-sandbox', '--disable-gpu', '--hide-scrollbars', '--default-background-color=00000000',
                            '--window-size=1024,1024', f'--screenshot={file}.png', f'file://{file}.html'], stderr=subprocess.DEVNULL, check=True)
            os.remove(file + '.html')
