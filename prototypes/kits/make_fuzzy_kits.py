#!/usr/bin/env python3
"""Drums 2c : les 6 kits de Fuzzy DAW Pulses, entierement calcules (aucun sample exterieur). Licence : GPLv3.

  python3 make_fuzzy_kits.py [dossier]      (par defaut : ce dossier)

16 sons par kit, dans l'ordre des roles fixes de l'onglet Drums. Toujours les memes fichiers (tirages fixes).
"""
import json
import sys
import wave
from pathlib import Path

import numpy as np

SR = 44100
ROLES = ['Kick', 'Snare', 'Closed HH', 'Open HH', 'Clap', 'Rim', 'Low Tom', 'Mid Tom', 'High Tom', 'Crash',
         'Ride', 'Cowbell', 'Tambourine', 'Conga Hi', 'Conga Lo', 'Perc']
# niveau (crete) de chaque role : les kits sont equilibres entre eux
PEAK = [.95, .88, .42, .42, .70, .60, .82, .80, .78, .55, .42, .48, .42, .62, .66, .55]
GAIN = {'Fuzzy Punch': .80, 'Fuzzy Electro': .84}     # les kits satures sonnent plus fort : un peu baisses
rng = np.random.default_rng(1)


def t(sec): return np.arange(round(SR * sec)) / SR
def noise(sec): return rng.standard_normal(round(SR * sec))
def dec(sec, tau, attack=.0005):
    x = t(sec)
    return np.exp(-x / tau) * np.minimum(1, x / attack)


def band(x, lo=0, hi=22000, slope=2):
    """Filtre passe-bande doux (dans le spectre)."""
    n = len(x)
    f = np.fft.rfftfreq(n, 1 / SR)
    g = np.ones_like(f)
    if lo:
        g *= 1 / np.sqrt(1 + (lo / np.maximum(f, 1e-3)) ** (2 * slope))
    if hi < 22000:
        g *= 1 / np.sqrt(1 + (f / hi) ** (2 * slope))
    return np.fft.irfft(np.fft.rfft(x) * g, n)


def sweep(f0, f1, fall, sec, phase=0.):
    f = f1 + (f0 - f1) * np.exp(-t(sec) / fall)
    return np.sin(2 * np.pi * np.cumsum(f) / SR + phase)


def modes(sec, parts):
    """Somme de sinus : (frequence, niveau, duree)."""
    x = t(sec)
    return sum(a * np.sin(2 * np.pi * f * x + i) * np.exp(-x / d) for i, (f, a, d) in enumerate(parts))


def squares(sec, freqs):
    x = t(sec)
    return sum(np.sign(np.sin(2 * np.pi * f * x + i)) for i, f in enumerate(freqs)) / len(freqs)


def mix(*parts):
    out = np.zeros(max(len(p) for p in parts))
    for p in parts:
        out[:len(p)] += p
    return out


def late(x, sec): return np.concatenate([np.zeros(int(SR * sec)), x])
def drive(x, k): return np.tanh(x * k) / np.tanh(k)
def unit(x): return x / max(1e-9, np.abs(x).max())


def room(x, sec=.22, wet=.18, hi=7000):
    """Petite piece : la reponse est un bruit qui s'eteint."""
    ir = band(noise(sec), 250, hi) * np.exp(-t(sec) / (sec / 5))
    ir[:int(SR * .004)] = 0
    ir /= np.sqrt((ir ** 2).sum())
    n = len(x) + len(ir)
    w = np.fft.irfft(np.fft.rfft(x, n) * np.fft.rfft(ir, n), n)
    return mix(x, w * wet)


def crush(x, bits, hold):
    x = np.repeat(unit(x)[::hold], hold)[:len(x)]
    q = 2 ** (bits - 1)
    return np.round(x * q) / q


def clap(tail, lo=900, hi=3200, gaps=(0, .010, .021, .033)):
    parts = [late(noise(.02) * dec(.02, .005), g) * .8 for g in gaps[:-1]]
    return band(mix(*parts, late(noise(tail * 5) * dec(tail * 5, tail), gaps[-1])), lo, hi, 3)


def cymbal(sec, tau, freqs, lo, hi=16000, hiss=.6, attack=.0005):
    x = squares(sec, freqs) * (1 - hiss) + noise(sec) * .35 * hiss
    return band(x, lo, hi, 4) * dec(sec, tau, attack)


HAT = (263, 400, 421, 474, 587, 845)                 # frequences choisies pour ces kits
BIG = (211, 283, 367, 443, 561, 719, 911)


EDGES = (100, 250, 500, 1000, 2000, 3000, 4500, 6500, 9000, 12000, 16000)


def plate(sec, levels, taus, count=420, wash=.25, attack=.0006, spread=.55):
    """Une vraie cymbale : des centaines de resonances serrees, plus nombreuses vers l'aigu, chacune avec sa duree ;
    levels : dB par bande (EDGES), taus : duree a 300, 1000, 3000, 6000, 10000 Hz. wash : part de bruit."""
    x = t(sec)
    out = np.zeros(len(x))
    share = np.array([1, 2, 4, 9, 11, 15, 18, 20, 14, 6]) / 100
    for lo, hi, db, part in zip(EDGES, EDGES[1:], levels, share):
        n = max(2, round(count * part))
        f = lo * (hi / lo) ** ((np.arange(n) + rng.uniform(.1, .9, n)) / n)
        a = np.exp(rng.normal(0, spread, n))
        d = np.exp(np.interp(np.log(f), np.log([300, 1000, 3000, 6000, 10000]), np.log(taus))) * rng.uniform(.75, 1.3, n)
        ph = rng.uniform(0, 2 * np.pi, n)
        tone = sum(ai * np.sin(2 * np.pi * fi * x + pi) * np.exp(-x / di) for fi, ai, di, pi in zip(f, a, d, ph))
        hiss = band(noise(sec), lo, hi, 4) * np.exp(-x / (d.mean() * .8))
        head = min(len(x), 2048)
        tone = tone / np.sqrt(np.mean(tone[:head] ** 2)) * (1 - wash) + hiss / np.sqrt(np.mean(hiss[:head] ** 2)) * wash
        out += tone * 10 ** (db / 20)
    return out * np.minimum(1, x / attack)


def jingles(n, spread, tau, lo=6000):
    out = [late(band(noise(tau * 6), lo, 15000, 3) * dec(tau * 6, tau), s) * a
           for s, a in zip(np.linspace(0, spread, n), np.linspace(.6, 1, n))]
    bell = modes(tau * 6, [(f, .12, tau) for f in (6240, 7410, 8870, 10350)])
    return mix(*out, late(bell, spread))


def drum(f0, f1, fall, tau, sec, click=.15, over=0.):
    """Peau : un son qui descend, un clic, un 2e mode."""
    x = sweep(f0, f1, fall, sec) * dec(sec, tau)
    if over:
        x = mix(x, sweep(f0 * 1.59, f1 * 1.59, fall, sec) * dec(sec, tau * .45) * over)
    return mix(x, band(noise(.02), 1500, 8000) * dec(.02, .003) * click)


# ------------------------------------------------------------------------------ les kits

def boom():
    return [
        drive(mix(sweep(190, 43, .028, 1.9) * dec(1.9, .52), band(noise(.02), 1000, 6000) * dec(.02, .002) * .2), 1.7),
        mix(sweep(260, 178, .02, .35) * dec(.35, .075), band(noise(.45), 1400, 11000) * dec(.45, .105) * .32),
        cymbal(.16, .024, HAT, 7600), cymbal(.9, .22, HAT, 7000),
        clap(.085), modes(.09, [(1720, 1, .010), (2480, .6, .007), (480, .5, .012)]),
        drum(150, 78, .05, .34, 1.4, .05), drum(205, 112, .05, .28, 1.2, .05), drum(280, 158, .05, .23, 1., .05),
        cymbal(2.4, .62, BIG, 4200, hiss=.75), cymbal(1.6, .42, BIG, 5600, hiss=.3),
        band(squares(.5, (547, 812)), 500, 4500) * dec(.5, .11), jingles(3, .022, .045),
        drum(440, 392, .012, .10, .5, .12), drum(300, 262, .014, .14, .6, .12),
        mix(sweep(920, 610, .03, .3) * dec(.3, .05), sweep(1840, 1220, .03, .3) * dec(.3, .02) * .3)]


def punch():
    return [
        drive(mix(sweep(330, 52, .018, .6) * dec(.6, .15), band(noise(.02), 2000, 9000) * dec(.02, .0025) * .55), 2.6),
        drive(mix(sweep(330, 205, .012, .3) * dec(.3, .045) * .9, band(noise(.35), 1000, 12000) * dec(.35, .062) * .42), 1.8),
        cymbal(.12, .017, HAT, 8200, hiss=.8), cymbal(.6, .13, HAT, 7600, hiss=.8),
        drive(clap(.06, 1100, 4200), 2), drive(modes(.07, [(830, 1, .009), (1950, .8, .006)]), 2),
        drive(drum(230, 88, .028, .15, .6, .35), 1.8), drive(drum(310, 126, .028, .13, .55, .35), 1.8),
        drive(drum(410, 178, .028, .11, .5, .35), 1.8),
        cymbal(1.8, .42, BIG, 5000, hiss=.85), cymbal(.9, .22, BIG, 6500, hiss=.45),
        drive(band(squares(.35, (587, 880)), 700, 6000) * dec(.35, .065), 1.6), jingles(2, .012, .032, 7000),
        drum(520, 430, .008, .06, .3, .3), drum(360, 290, .010, .08, .35, .3),
        drive(sweep(1500, 420, .012, .18) * dec(.18, .035), 2)]


def box():
    def low(x): return np.repeat(x[::2], 2)[:len(x)]  # l'electronique d'epoque : 22 kHz
    return [
        low(mix(sweep(125, 61, .016, .45) * dec(.45, .10), modes(.02, [(2100, .22, .003)]))),
        low(mix(modes(.25, [(238, .8, .045), (381, .35, .03)]), band(noise(.28), 2200, 9000) * dec(.28, .055) * .33)),
        cymbal(.10, .020, HAT[:4], 6500, 10500, .15), cymbal(.5, .11, HAT[:4], 6000, 10500, .15),
        low(clap(.05, 1000, 2600)), modes(.05, [(1130, 1, .008), (2260, .3, .004)]),
        low(sweep(118, 98, .05, .5) * dec(.5, .13)), low(sweep(164, 138, .05, .45) * dec(.45, .11)),
        low(sweep(224, 192, .05, .4) * dec(.4, .095)),
        cymbal(1.1, .28, HAT, 5200, 10500, .35), cymbal(.7, .16, HAT, 6200, 10500, .1),
        band(squares(.3, (562, 845)), 600, 3500) * dec(.3, .06), jingles(1, 0, .035, 6500),
        sweep(410, 398, .02, .3) * dec(.3, .06), sweep(272, 262, .02, .35) * dec(.35, .08),
        modes(.12, [(2540, 1, .022)])]


def ride():
    """Ping brillant qui s'eteint vite, corps de ~4 s. Tirage a part : les autres sons des kits ne changent pas."""
    global rng
    noise(1.8), noise(.01), noise(.2)
    keep, rng = rng, np.random.default_rng(1851)
    x = mix(plate(4.2, (-44, -10, -11, -10, -8, -4, -1, 6, 8, -18), (1.35, 1.1, .70, .44, .29), 900, .38, spread=.25),
            plate(.4, (-50, -30, -18, -16, -12, -5, -3, 6, 12, 3), (.05, .045, .035, .028, .022), 260, .6, spread=.25))
    rng = keep
    return x


def acoustic():
    wires = band(noise(.5), 1300, 9500) * dec(.5, .085)
    return [
        room(mix(sweep(112, 56, .022, .5) * dec(.5, .105, .001), modes(.2, [(148, .22, .04)]),
                 band(noise(.03), 1800, 5500) * dec(.03, .004) * .42), .2, .10, 3000),
        room(mix(modes(.35, [(187, .75, .062), (291, .4, .045), (434, .22, .03)]), wires * .40,
                 band(noise(.02), 2500, 9000) * dec(.02, .002) * .35), .3, .24),
        room(cymbal(.14, .022, (317, 463, 641, 797, 1013, 1289), 6200, 15000, .72, .001), .12, .06),
        room(cymbal(1., .24, (317, 463, 641, 797, 1013, 1289), 5200, 15000, .72, .001), .15, .08),
        room(clap(.03, 900, 5200, (0, .006, .013, .017)), .35, .5),
        room(modes(.12, [(1640, .8, .012), (2710, .5, .008), (412, .6, .02)]), .25, .20),
        room(mix(drum(112, 84, .06, .23, 1., .22, .28)), .3, .16, 4000), room(drum(152, 116, .06, .20, .9, .22, .28), .3, .16, 4000),
        room(drum(206, 160, .06, .17, .8, .22, .28), .3, .16, 4000),
        room(mix(cymbal(3., .72, (223, 311, 457, 613, 829, 1097, 1423), 2600, 15000, .82, .002),
                 cymbal(.4, .06, BIG, 5000, hiss=.9) * .6), .3, .15),
        # la ride : resonances serrees ; le ping (plus brillant) s'eteint en 30 ms, le corps dure ~4 s
        ride(),
        room(modes(.5, [(587, 1, .09), (869, .7, .07), (1741, .35, .04), (2693, .2, .025)]), .25, .10),
        room(jingles(4, .030, .05), .2, .10),
        room(drum(338, 312, .012, .095, .45, .5, .35), .25, .14), room(drum(224, 206, .014, .14, .6, .4, .3), .25, .14),
        room(modes(.2, [(1180, 1, .028), (1710, .35, .015)]), .25, .14)]


def lofi():
    def dust(x, hi=5200, bits=8, hold=3):
        x = band(crush(drive(unit(x), 1.6), bits, hold), 60, hi, 3)
        return mix(x, band(noise(len(x) / SR), 400, 4500) * np.minimum(1, np.abs(x) * 6) * .012)
    a = acoustic()
    return [
        dust(mix(sweep(128, 50, .03, .55) * dec(.55, .16, .002), band(noise(.03), 600, 2500) * dec(.03, .008) * .25), 2600),
        dust(mix(modes(.3, [(172, .9, .06), (263, .4, .05)]), band(noise(.35), 900, 6000) * dec(.35, .07) * .35), 4800),
        dust(a[2], 6800, 7), dust(a[3][:int(SR * .55)] * dec(.55, .13), 6500, 7),
        dust(room(clap(.06, 700, 2800), .3, .35), 4200), dust(a[5], 4500),
        dust(sweep(125, 74, .05, .7) * dec(.7, .2), 2200), dust(sweep(168, 104, .05, .6) * dec(.6, .17), 2400),
        dust(sweep(226, 142, .05, .55) * dec(.55, .15), 2600),
        dust(cymbal(1.7, .42, BIG, 2200, 9000, .85), 5800, 7), dust(cymbal(1., .26, BIG, 3000, 9000, .35), 5600, 7),
        dust(modes(.35, [(521, 1, .07), (778, .7, .05), (1550, .3, .03)]), 3800), dust(jingles(3, .03, .05, 4000), 7000, 7),
        dust(a[13], 3600), dust(a[14], 3000),
        dust(mix(late(noise(.05) * dec(.05, .006), .0) * .7, late(noise(.08) * dec(.08, .016), .018)), 5000, 6)]


def hall(x, sec, wet, hi=8000, gate=None):
    """Grande piece ; gate : la queue est coupee net (son des annees 80)."""
    y = room(np.concatenate([x, np.zeros(int(SR * sec))]), sec, wet, hi)
    if gate:
        k = int(SR * gate)
        y = y[:k + int(SR * .03)]
        y[k:] *= np.linspace(1, 0, len(y) - k) ** 2
    return y


def shine(sec, tau, lo, hi=16000, wash=.65, hold=0.):
    """Metal electronique epais : resonances serrees et bruit, a la place de quelques oscillateurs."""
    x = plate(sec, (-60, -60, -45, -30, -18, -9, -3, 2, 3, 0), (tau * 3,) * 5, 300, wash)
    e = np.minimum(1, np.exp(-(t(sec) - hold) / (tau * .8)))
    return band(drive(unit(x * e), 2.2), lo, hi, 4)


def electro():
    """Electro des annees 80 : boite analogique epaisse dans une grande piece coupee net."""
    kick = drive(mix(sweep(260, 50, .019, .8) * np.minimum(1, np.exp(-(t(.8) - .04) / .19)),
                     band(noise(.02), 1200, 7000) * dec(.02, .003) * .3), 2.1)
    snare = mix(modes(.35, [(182, 1, .075), (331, .55, .05)]), band(noise(.45), 900, 10000) * dec(.45, .11) * .30)
    def tom(f):
        return hall(drive(mix(sweep(f * 1.9, f, .06, 1.) * dec(1., .24), band(noise(.3), 300, 3500) * dec(.3, .05) * .10), 1.5), .4, .30, 5500, .42)
    return [
        kick, hall(drive(snare, 1.6), .5, .55, 9000, .26), shine(.13, .026, 6800, 13000), shine(.6, .19, 6000, 13000),
        hall(drive(clap(.07, 850, 4800, (0, .012, .022, .032)), 1.5), .5, .55, 8000, .30),
        hall(drive(modes(.1, [(1680, 1, .013), (455, .7, .02)]), 2), .3, .35, 8000, .16),
        tom(68), tom(94), tom(130),
        shine(2.2, .60, 2800, 13000, .85), shine(1.5, .40, 3800, 13000, .30),
        hall(drive(band(squares(.5, (540, 810)), 450, 5200) * dec(.5, .10), 1.8), .3, .18),
        mix(shine(.25, .045, 7500), late(shine(.2, .03, 7500), .03) * .6),
        hall(drive(drum(410, 330, .016, .11, .6, .25, .2), 1.5), .3, .25, 6000, .28), hall(drive(drum(280, 224, .018, .15, .7, .25, .2), 1.5), .3, .25, 6000, .32),
        hall(drive(sweep(1250, 760, .05, .3) * dec(.3, .055), 1.6), .4, .45, 8000, .24)]


SEED = {'Fuzzy Electro': 'Fuzzy Electro 2'}           # le nom de la version choisie le 22/12 (memes tirages)
KITS = {'Fuzzy Boom': boom, 'Fuzzy Punch': punch, 'Fuzzy Box': box, 'Fuzzy Acoustic': acoustic, 'Fuzzy Lo-Fi': lofi,
        'Fuzzy Electro': electro}


def finish(x, peak):
    """Pas de continu, silence de fin coupe, fondu, niveau."""
    x = band(unit(x), 28, 22000, 2)
    loud = np.nonzero(np.abs(x) > np.abs(x).max() * .0012)[0]
    x = x[:min(len(x), loud[-1] + int(SR * .01))]
    n = len(x) // 5
    x[-n:] *= np.cos(np.linspace(0, np.pi / 2, n)) ** 2
    x[:16] *= np.linspace(0, 1, 16)
    return unit(x) * peak


def build(name):
    global rng
    rng = np.random.default_rng(sum(SEED.get(name, name).encode()) * 7919)
    return [finish(x, p * GAIN.get(name, 1)) for x, p in zip(KITS[name](), PEAK)]


def write(path, x):
    with wave.open(str(path), 'wb') as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes((np.clip(x, -1, 1) * 32767).astype('<i2').tobytes())


# le son de chaque pad (numero de fichier) : 5 Rim, 6 Clap, 12 Tambourine, 13 Cowbell, 14 Perc, 15-16 Congas
ORDER = [1, 2, 3, 4, 6, 5, 7, 8, 9, 10, 11, 13, 12, 16, 14, 15]


def main():
    base = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parent
    for name in KITS:
        folder = base / name
        folder.mkdir(parents=True, exist_ok=True)
        for i, (role, x) in enumerate(zip(ROLES, build(name)), 1):
            write(folder / f'{i:02d} {role}.wav', x)
        # reglages : seulement la coupure, Closed HH (3) coupe Open HH (4), comme sur une vraie batterie
        # pads : l'ordre de la MC-101 (Kick en pad 1) ; les fichiers gardent leur nom, les anciens projets y pointent
        pads = [f'{i:02d} {ROLES[i - 1]}.wav' for i in ORDER]
        (folder / 'kit.json').write_text(json.dumps({'format': 'fuzzy-kit', 'version': 1, 'pads': pads, 'sounds': {'3': {'cuts': [4]}}}, indent=2) + '\n')
        print(f'{name}: 16 sons')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
