#!/usr/bin/env python3
"""Fuzzy Turtle - prototype 3 : pads + encodeurs + ecrans ensemble (mini DAW Pulses).

Modes, comme sur Maschine :
  PAD MODE      chaque pad joue un son du groupe (mode par defaut). Chaque groupe retient son mode
                (PAD MODE / KEYBOARD / CHORDS) et ses accords, enregistres dans le projet
                ecran gauche : les 16 sons et 4 reglages ; ecran droit : la piste du son choisi
  Bouton 3      (au-dessus de l'ecran gauche, tous les modes sauf MIXER) : vue TRACKER 16 pistes
                sur les deux ecrans ; un 2e appui revient a la vue precedente
  TEMPO         taper plusieurs fois en rythme = tap tempo ; TEMPO tenu + molette 4D = +/- 1 BPM
  Molette 4D    tourner : ligne du curseur ; pousser haut/bas : ligne ; gauche/droite : piste
  Encodeur 8    longueur du pattern (1 a 256 lignes), dans tous les modes
  CHORDS        encodeur 5 gamme (liste), 6 mode HARM / SET / USER, 7 choix du mode
                (HARM : 1-3 ... 1-3-5-7-9, Oct +1/+2/-1/-2 ; SET : Maj 1-8, Min 1-8 ;
                USER : User 1-4), 8 position (renversement) ; Shift + pads 13-16 : root / octave.
                USER : frapper un pad le choisit ; bouton 8 = EDIT (les pads = 16 demi-tons a
                allumer / eteindre) ; bouton 8 a nouveau = sauvegarde.
                En REC, l'accord entier s'ecrit dans une case du tracker.
  MIXER         8 voies : sons du groupe (Pad Mode) ou groupes ; encodeurs 1-8 = volumes ;
                molette 4D = volume master ; 4D gauche / droite = page 1 / 2.
  VOLUME        tenu + molette 4D = volume master
  Bouton 7      (Keyboard / Chords) LINK : chaque groupe a sa tonalite (root, octave, gamme) ;
                bouton 7 puis boutons de groupe = lier des groupes (ils partagent la tonalite) ;
                Shift + 7 = tous les groupes / aucun ; bouton 7 = termine
  DUPLICATE     tenu + pad + pad = copier le son (sample, synthe, reglages) ; tenu + pad, groupe, pad =
                vers un autre groupe ; tenu + groupe + groupe = copier le groupe (sons, patterns, volume).
  GROUPES       16 groupes : A-H et A2-H2 ; Shift + groupe = ce groupe dans l'autre banque (A <-> A2),
                les 8 boutons suivent la banque ; MIXER page 2 = A2-H2 ; MIDI IN canaux 9-16 = A2-H2.
  PATTERN       pads = 16 patterns du groupe (64 : 4 banques, < > ou encodeur 2) ; vide eteint,
                plein doux, choisi vif, suivant clignote ; en lecture, le changement se fait a la
                fin du pattern ; DUPLICATE + pad = copier le pattern choisi ici ; ERASE + pad =
                effacer ; Shift + pad (serigraphie) sur le pattern choisi : 1-4 annuler / refaire,
                9 Clear, 11 Copy, 12 Paste, 13-16 transposer (pistes 5-16) ; Shift + DUPLICATE =
                DOUBLE (longueur x 2, contenu recopie, partout) ; re-taper le pattern choisi = aucun pattern (le groupe se tait ; enregistre
                ainsi dans une scene) ; bouton 8 = NAME (nom court : encodeur 1 position, 2 lettre, 3 noms
                tout prets) ; encodeur 1 = banque, encodeur 8 = longueur (comme en vue TRACKER ;
                affichee en bas a droite de l'ecran droit).
  TRACKER       a l'arret, Shift + pad (serigraphie MK3) sur la piste choisie : 9 Clear, 11 Copy,
                12 Paste, 13 / 14 demi-ton - / +, 15 / 16 octave - / + : 1er appui = la note du
                curseur, 2e appui rapide = toute la piste (12 colle ce qui a ete copie) ; (5 / 6
                Quantize : notes deja sur la grille) ; Shift + pad 1 / 3 annuler, 2 / 4 refaire. En Keyboard / Chords, le tracker
                de l'ecran gauche s'edite comme en vue complete (encodeurs 1-4, molette, 4D).
  SCENE         pads = 16 scenes (64 : 4 banques, < > ou encodeur 1) ; une scene = un pattern par
                groupe. Pad vide = y ranger les patterns en cours ; pad = lancer (en lecture :
                chaque groupe change a la fin de son pattern) ; SELECT + pad = remplacer ;
                Shift + pad 9 / 11 / 12 = effacer / copier / coller la scene choisie ;
                Shift + pad 16 = verrouiller / deverrouiller la scene choisie (V6y6) ;
                DUPLICATE + pad = copier la scene en cours ; ERASE + pad = effacer.
                SELECT + groupe = ce groupe est LIBRE dans la scene en cours (il garde son
                pattern quand on la lance, pour jouer en live) ; 2e fois = fixe.
  FILE          projets (dossier projects/NOM.fuzzy/project.json) : encodeur 1 / molette = choisir,
                5 SAVE, 6 LOAD, 7 NEW, 8 NAME, Shift + 6 COPY, Shift + 7 DELETE ; 2e appui pour
                confirmer : SAVE sur un autre projet du meme nom (overwrite), LOAD / NEW non
                enregistre, DELETE. Shift + FILE = enregistrer tout de suite. En quittant, le projet est
                enregistre (l'ancienne version reste en project.bak.json) ; au demarrage, le
                dernier projet est rouvert. FILE montre d'abord les lieux (disques compris). Dossiers : clic 4D = LOAD (projet ou dossier), 4D a droite = entrer, 4D a
                gauche ou < = remonter, Shift + < = les lieux (projets du pilote, projets de DAW Pulses,
                disques externes, dossier personnel, projets recents de DAW Pulses). SAVE enregistre
                la ou le projet a ete ouvert ; NEW dans le dossier du pilote
  ARRANGER      le morceau : liste de scenes jouees dans l'ordre. SELECT + pad = ajouter la scene apres
                l'entree choisie (< > banque) ; la liste est a droite : encodeur 5 = longueur en
                mesures (sinon : plus long pattern x repetitions), 6 / molette = entree, 7 = scene,
                8 = repetitions,
                par pas de 1 ; bouton 3 (HALF) = par pas de 0,5 ; ERASE = enlever, DUPLICATE = doubler l'entree ; bouton 5 SONG (la
                lecture suit le morceau), 6 GO (jouer depuis l'entree choisie), 7 LOOP. Chaque
                entree dure son plus long pattern x repetitions ; tous les groupes changent
                ensemble. Enregistre dans le projet.
  SELECT        SELECT + pad = choisir le son sans le jouer (Pad mode, Keyboard, Chords, STEP) ;
                les pads montrent les 16 sons, le choisi en blanc (et sa case a l'ecran).
  NOMS          bouton NAME (pattern, scene, projet) ou GROUP (mode PATTERN, bouton 7) ;
                encodeurs 5 position, 6 lettre, 7 noms tout prets (INTRO... DRUMS, BASS, VOX...).
  EVENTS        piano roll de la piste choisie : notes en barres (duree), velocite = luminosite.
                Encodeurs 1 ligne, 2 zoom (16 / 32 / 64), 3 hauteur de la vue, 4 piste ;
                5 deplacer la note, 6 hauteur, 7 velocite, 8 duree ; FIXED VEL + molette =
                velocite ; ERASE = effacer la note. Zoom 16 / 32 / 48 / 64 / 128 / 256 lignes.
                En REC pendant la lecture, la duree d'une note = le temps d'appui sur le pad.
  PLUG-IN       enveloppe des sons du groupe : ONE-SHOT (le son va au bout) ou ADSR (le son tient
                la duree de la note puis relache). Pad = choisir le son, SELECT + pads = plusieurs ;
                encodeur 1 = mode, 2 = relachement. Defaut : sons 1-4 ONE-SHOT, 5-16 ADSR.
  SETTINGS      4 onglets, boutons 1-4 : AUDIO / MIDI / COLOR / STATUS (MIDI ouvre directement
                l'onglet MIDI). SETTINGS a nouveau = fermer : bouton 5 YES / bouton 6 NO.
                COLOR : encodeur 1 cible GROUP / PADS ; GROUP : pad n = couleur n ;
                PADS : choisir des pads puis encodeur 2 = leur couleur, Shift + pad = couleur du
                groupe.
                STATUS : etat (controleur, ecrans, agent NI, carte son, moteur, calibration,
                autres logiciels) ; bouton 5 = verifier ; Shift + 8 = quitter et rendre a NI.
                AUDIO : 1 sortie, 2 carte son Maschine ON/OFF, 3 frequence, 4 tampon, 5 entree
                (pour le sampling, plus tard) ; applique apres 1 s ; les pads jouent pour tester.
                MIDI : 1 port IN, 2 mode IN (OMNI / CH>GROUP), 3 port OUT, 4 canal OUT du groupe
                (Internal = moteur interne), 5 horloge OFF/SEND/RECEIVE, 6 Start/Stop, 7 Thru : bouton 5 YES (sauvegarde dans
                fuzzy_settings.json) / bouton 6 NO (retour aux couleurs d'avant)
  FOLLOW        l'affichage suit (ou non) la lecture
  NOTE REPEAT   un appui : marche (menu sur l'ecran gauche ; page ARP si le son choisi a son
                Arp allume), un 2e appui : arret ;
  LOCK          garde le Note Repeat en marche et ferme le menu : on navigue librement
                (Tracker, ecran gauche...) ; NOTE REPEAT rouvre le menu pour modifier ;
                LOCK a nouveau (menu ferme) = arret
                encodeur 1 vitesse (1/2 a 1/32, triolets T) ; boutons 3 HOLD, 4 ARP >
  Shift + NOTE REPEAT  page ARP du son choisi (l'Arp est une propriete du son, comme dans
                DAW Pulses ; cle « arp » du projet) : bouton 1 ARP ON / OFF, 2 < REPEAT, 3 HOLD,
                4 STEPS > ; encodeurs 1 vitesse, 2 sens (Up, Down, Up&Down, Down&Up,
                Random), 3 octaves (-3 a +3), 7 nombre de pas, 8 swing. Un son dont l'Arp est
                allume arpege ses notes tenues (pads, Keyboard / Chords, MIDI IN, clavier de
                l'ordinateur), avec ses 16 pas, meme sans Repeat ; il passe avant le Repeat.
                Groupe envoye au MIDI OUT : l'arpege part vers le synthe externe. Jamais les
                notes du pattern. HOLD : les notes continuent apres le relachement, jusqu'au
                prochain accord ; V6s1f : HOLD vaut aussi pour le Repeat (un pad relache continue
                de se repeter). Shift + MUTE arrete tout (HOLD reste allume).
                Page STEPS (V6s1c) : un pad = un pas (appui = allume / eteint ; tenu + encodeurs
                1-5 = force, duree, transpo, ratchet, chance) ; bouton 1 PICK tenu + pad = choisir
                le pas sans l'inverser (V6s1e) ; 2 < ARP, 3 HOLD, 4 RANDOM (regles de l'appli).
                SELECT + pad = choisir le son. Pages ARP et STEPS : Shift + pad 1 / 2 = annuler / refaire.
                Repere ARP sur les cases des sons (ecran gauche, Pad mode). Page ARP / STEPS
                ouverte, en Pad mode : frapper un pad ne change pas le son choisi (SELECT + pad).
                Shift + CHORDS : affichage clavier (nom de l'accord + notes allumees).
  KEYBOARD      les 16 pads jouent la gamme avec le son choisi ; ecran droit : clavier
                gammes de Maschine en 8 banques : Main, Major, Minor, Modes, Jazz, World,
                5-Tone, Modern (15 gammes chacune)

Commandes :
  Rec           enregistrement : un pad ecrit sa note sur SA piste ; plusieurs pads frappes
                ensemble remplissent la meme ligne ; le curseur avance quand on relache tout.
                Pendant la lecture, la note s'ecrit a la ligne en train de jouer.
  Shift + pad   effacer la case de la piste a la ligne du curseur
  STEP          (Pad Mode, Keyboard, Tracker) pas a pas : les 16 pads = 16 pas de la piste choisie (pad 13 = pas 1) ;
                avec REC, frapper un pad ajoute / enleve la note (sans REC : on ecoute) ; page = celle du curseur (16 lignes),
                ou celle qui joue pendant Play (les pages defilent) ; boutons < > : changer de page ;
                Shift + pad = choisir la piste. Pads : note = vif, vide = eteint, lecture = blanc.
  Lecture       l'affichage suit la ligne qui joue
  Play / Stop   lecture des patterns (un par groupe, tous les groupes ensemble)
  MUTE + groupe couper / reactiver un groupe ; SOLO + groupe(s) : n'ecouter que ceux-la
  Shift + MUTE  panique : tous les sons se coupent
  Shift + pad 3 / 4   Step Undo / Step Redo (100 etapes)
  Groupes A-H   changer de groupe
  Encodeurs     Pad Mode : 1-4 reglages du son, 5 ligne, 6 note, 7 volume, 8 longueur
                Tracker  : 1 ligne, 2 piste, 3 note, 4 volume, 8 longueur
                Keyboard : 5 gamme (liste par categories Main, Major, Minor... ; la gamme en
                           surbrillance s'applique apres 1,5 s sans mouvement ou au clic 4D),
                           6 root, 8 octave ;
                           Shift + pad 13 / 14 : root -/+ ; Shift + pad 15 / 16 : octave -/+

Son : le moteur C++ (prototypes/pad-sound) est demarre automatiquement, sur la sortie choisie
      dans SETTINGS > AUDIO (la Maschine elle-meme est possible : sa carte son reste
      disponible ; --output "nom" pour l'imposer, --no-sound pour s'en passer).
      Lancement en une commande : prototypes/start.sh
      Ancienne methode, moteur a la main dans un autre terminal :
         prototypes/pad-sound/build/fuzzy_pad_sound_artefacts/Release/fuzzy_pad_sound --osc
      mk3_live.py lui envoie chaque note par OSC (port 57390). Sans moteur : interface muette.

Usage :  python3 mk3_live.py              (sans sudo depuis le 20/11/2026)
         python3 mk3_live.py --preview     (sans Maschine : enregistre des PNG)
Acces a la Maschine (mode partage) : pads / boutons / lumieres a travers le pilote HID du
systeme (hidapi), ecrans seuls par libusb (interface 5). Rien n'est detache. Sur macOS, l'agent
NI (NIHostIntegrationAgent) tient les ecrans : il est mis en pause au demarrage et relance en
quittant (la Maschine revient au logiciel NI sans debrancher).
Necessite mk3_probe.py et mk3_screens.py dans le meme dossier ; pip install hidapi pillow.
"""
from __future__ import annotations
import argparse, errno, atexit, json, math, os, queue, random, re, signal, socket, shutil, struct, subprocess, sys, threading, time
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw

from mk3_probe import Decoder, CURVES, pad_led_frame, VID, PID_MK3, PID_PLUS
from maschine_chord_sets import MACHINE_CHORD_SET_SOURCES   # 16 Chord Sets (pilote r22yb3m, MIT)
from mk3_screens import Screens, Preview, MK3Error, W, H, font, header

ROWS, VISIBLE = 256, 11         # ROWS = longueur maximale d'un pattern (16 mesures, comme le XM)
PAT_SLOTS, PAT_BANKS = 64, 4    # 64 patterns par groupe : 4 banques de 16 (mode PATTERN)
NAME_LEN = 16                   # RC4b2f : noms des patterns et des scenes, comme DAW Pulses (avant : 8)
SHORT_NAME_LEN = 8              # groupes et projets : 8, comme DAW Pulses
NAME_CHARS = ' ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-#/'   # accords : F#m, C/E
PROJECT_CHARS = ' ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-'     # nom de dossier
NAME_PRESETS = ('', 'INTRO', 'VERSE', 'CHORUS', 'BRIDGE', 'BUILD', 'DROP', 'BREAK', 'FILL',
                'OUTRO', 'MAIN', 'VAR', 'DRUMS', 'PERC', 'BASS', 'GUIT', 'VOX', 'SYNTH', 'KEYS',
                'PIANO', 'PAD', 'LEAD', 'STRINGS', 'BRASS', 'FX', 'SAMPLE', 'LOOP')
NOTES = ['C-', 'C#', 'D-', 'D#', 'E-', 'F-', 'F#', 'G-', 'G#', 'A-', 'A#', 'B-']
DRUMS = ['Kick', 'Snare', 'Closed HH', 'Open HH']        # sons 1-4 du moteur JUCE ; 5-16 = notes
OSC_PORT = 57390                                      # fuzzy_pad_sound --osc


def default_note(pad: int) -> int:
    """Hauteur par defaut d'un son, comme dans le moteur C++ (C mineur pentatonique des C3)."""
    if pad <= 4:
        return 60
    scale = (0, 3, 5, 7, 10)
    deg = pad - 5
    return 48 + scale[deg % 5] + 12 * (deg // 5)


class Sound:
    """Envoie les notes au moteur audio fuzzy_pad_sound par OSC (UDP local).
    Si le moteur n'est pas lance, les messages sont simplement perdus : pas d'erreur."""

    def __init__(self, port: int = OSC_PORT):
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.addr = ('127.0.0.1', port)
        self.lost = 0
        try:   # macOS : tampon d'envoi UDP de 9 Ko par defaut, trop petit pour les rafales
            self.sock.setsockopt(socket.SOL_SOCKET, socket.SO_SNDBUF, 1 << 20)
        except OSError:
            pass

    def _sendto(self, data: bytes) -> None:
        """Envoi fiable en local : si macOS refuse un instant (tampon plein, ENOBUFS), on
        reessaie au lieu de perdre le message (une fin de note perdue = note bloquee)."""
        for _ in range(40):
            try:
                self.sock.sendto(data, self.addr)
                return
            except OSError as e:
                if e.errno not in (errno.ENOBUFS, errno.EAGAIN, errno.EWOULDBLOCK):
                    return                     # moteur absent... : rien a faire
                time.sleep(0.0002)
        self.lost += 1
        print(f'[moteur] message perdu ({self.lost} en tout) : envois trop nombreux')

    @staticmethod
    def _pad4(b: bytes) -> bytes:
        return b + b'\0' * (4 - len(b) % 4)

    def hit(self, sound: int, velocity: int, note: int, tag: int = -1, mode: int = 0,
            release_ms: int = 150, gate_ms: int = 0, synth: int = 0, pan: int = 64, poly: int = 4) -> None:
        """Joue un son. tag = groupe (0-15) ; mode 0 ONE-SHOT, 1 ADSR (la note tient gate_ms,
        ou jusqu'a /off si 0, puis relache en release_ms) ; poly = polyphonie du son (1-16)."""
        msg = (self._pad4(b'/fuzzy/proto/hit') + self._pad4(b',iiiiiiiiii')
               + struct.pack('>iiiiiiiiii', sound, velocity, note, tag, mode, release_ms, gate_ms, synth, pan, poly))
        self._sendto(msg)


    def send(self, address: str, *args) -> None:
        """Message OSC quelconque vers le moteur (entiers, decimaux, textes)."""
        tags, body = ',', b''
        for a in args:
            if isinstance(a, (bool, int)):
                tags, body = tags + 'i', body + struct.pack('>i', int(a))
            elif isinstance(a, float):
                tags, body = tags + 'f', body + struct.pack('>f', a)
            else:
                tags, body = tags + 's', body + self._pad4(str(a).encode())
        self._sendto(self._pad4(address.encode()) + self._pad4(tags.encode()) + body)

    def panic(self) -> None:
        """Coupe tous les sons du moteur (Shift + MUTE)."""
        self._sendto(self._pad4(b'/fuzzy/proto/panic') + self._pad4(b','))


SOUND = Sound()
PARAMS = ['Volume', 'Pan', 'Pitch', 'Cutoff']
GROUPS = tuple('ABCDEFGH') + tuple(f'{g}2' for g in 'ABCDEFGH')   # 16 groupes : A-H et A2-H2


def bank_groups(st) -> tuple:
    """Les 8 groupes de la banque du groupe choisi (A-H ou A2-H2) : ceux des 8 boutons."""
    return GROUPS[8:] if st.group.endswith('2') else GROUPS[:8]
SET_TABS = ('AUDIO', 'MIDI', 'COLORS', 'STATUS')     # boutons 1-4 dans SETTINGS (20/11)
# Bouton 3 de SETTINGS : COLORS, 2e appui = KEYS (clavier de l'ordinateur)
DEFAULT_PC = {'keys': False, 'layout': 'AZERTY', 'space': True, 'length': 300}
PC_LENGTHS = (100, 150, 200, 300, 500, 800, 1200)       # duree d'une note jouee au clavier (ms)
# Touches = notes (decalage en demi-tons depuis le C de l'octave), comme le « clavier
# musical » des logiciels : rangee du milieu = touches blanches, rangee du haut = noires.
PC_LAYOUTS = {
    'AZERTY': {'notes': dict(zip('qzsedftgyhujkolpm', range(17))), 'oct': 'wx', 'vel': 'cv',
               'white': 'QSDFGHJKLM', 'black': 'ZE TYU OP'},
    'QWERTY': {'notes': dict(zip('awsedftgyhujkolp;', range(17))), 'oct': 'zx', 'vel': 'cv',
               'white': 'ASDFGHJKL;', 'black': 'WE TYU OP'}}
DEFAULT_AUDIO = {'output': '', 'maschine_audio': True, 'rate': 0, 'buffer': 96, 'input': '',
                 'fx_tails': True}   # V6u : effet coupe : sa queue sonne (Ring out) ou coupe net (Cut)
DEFAULT_MIDI = {'in': '', 'in_mode': 'OMNI', 'out': '', 'clock': 0, 'transport': True, 'thru': False,
                'notes': 'KEYS'}     # notes recues : KEYS = son choisi, PADS = pads (C1 / note 36 = pad 1)
CLOCK_MODES = ('OFF', 'SEND', 'RECEIVE')
BUFFERS = (32, 64, 96, 128, 192, 256, 512)
ENGINE_REPLY_PORT = 57391                             # le moteur renvoie son etat ici
# Enveloppe d'un son (comme Maschine) ; AUDIO et AUDIO-SP (V5f) : le fichier est lu en entier,
# sans la limite de 30 s. AUDIO va au bout, AUDIO-SP s'arrete au deuxieme appui.
ENV_MODES = ('ONE-SHOT', 'ADSR', 'AUDIO', 'AUDIO-SP')
AUDIO_MODES = ('AUDIO', 'AUDIO-SP')
AUDIO_MAX_SECONDS = 600                               # 10 minutes par son en mode Audio
RELEASES = (5, 10, 20, 50, 80, 120, 150, 200, 300, 500, 800, 1200, 2000, 3000)   # ms


# Kits de batterie : un dossier = un kit (fichiers audio ranges par nom -> pads 1 a 16)
KIT_DIRS = (Path(__file__).resolve().parent.parent / 'kits',        # prototypes/kits (kit de test)
            Path.home() / 'Music' / 'Fuzzy Kits')                    # tes kits
AUDIO_EXT = {'.wav', '.aif', '.aiff', '.flac', '.ogg', '.mp3', '.m4a'}


def kit_files(folder: Path) -> list:
    """Les 16 premiers fichiers audio du dossier, par ordre de nom (01 Kick, 02 Snare...)."""
    try:
        files = [f for f in folder.iterdir() if f.is_file() and f.suffix.lower() in AUDIO_EXT
                 and not f.name.startswith('.')]
    except OSError:
        return []
    return sorted(files, key=lambda f: f.name.lower())[:16]


def list_kits() -> list:
    """[(nom, dossier)] : les dossiers de KIT_DIRS qui contiennent des fichiers audio."""
    kits = []
    for base in KIT_DIRS:
        if base.is_dir():
            for d in sorted(base.iterdir(), key=lambda p: p.name.lower()):
                if d.is_dir() and kit_files(d):
                    kits.append((d.name, d))
    return kits


SYNTHS = ('Kick', 'Snare', 'Closed HH', 'Open HH', 'Tone')   # synthes du moteur (1-5)
# Effets en insert (V5b, choisis dans DAW Pulses) : 4 par groupe et 4 sur le master.
# Chaine du moteur : 0-15 = groupes, 16 = master. MIXER > bouton 2 FX : voir / bypass.
# V5g : chaque son a aussi sa chaine, nommee « A-05 » ici et dans le projet.
FX_CHAINS = GROUPS + ('MASTER',) + tuple(f'{g}-{s:02d}' for g in GROUPS for s in range(1, 17))
FX_SLOTS = 4
_fx_names: dict = {}


def sound_chain(group: str, snd: int) -> str:
    return f'{group}-{snd:02d}'


def fx_chain_index(chain: str) -> int:
    """Numero de la chaine pour le moteur : 0-15 groupes, 16 master, 17+ les sons."""
    if chain == 'MASTER':
        return 16
    if '-' in chain:
        g, _, snd = chain.partition('-')
        return 17 + GROUPS.index(g) * 16 + int(snd) - 1
    return GROUPS.index(chain)


def fx_chain_label(st, chain: str) -> str:
    """Titre d'une chaine dans la vue FX : « Group A » ou « 05 Vocal »."""
    if '-' in chain:
        g, _, snd = chain.partition('-')
        return f'{int(snd):02d} {st.sound_name(int(snd), g)}'    # V6v5 : coupe au dessin
    if chain == 'MASTER':                            # V6v1 : page MASTER de la vue FX
        return 'MASTER'
    return group_title(st, chain)                    # V6v5 : « A POLAWIND »


def fx_chain_group(chain: str) -> str:
    return chain.partition('-')[0] if '-' in chain else chain


def fx_name(path: str) -> str:
    """Nom du plugin d'un fichier .fzplugin (attribut name), garde en memoire."""
    if path not in _fx_names:
        name = ''
        try:
            import xml.etree.ElementTree as ET
            name = ET.parse(path).getroot().get('name', '')
        except (OSError, Exception):
            pass
        _fx_names[path] = name or ('? ' + Path(path).stem)
    return _fx_names[path]


def read_fx(lst) -> list:
    """Effets d'une chaine lus dans le projet : [{'file', 'bypass'} ou None] x 4."""
    out = [None] * FX_SLOTS
    for k, e in enumerate((lst or [])[:FX_SLOTS]):
        if isinstance(e, dict) and e.get('file'):
            out[k] = {'file': str(e['file']), 'bypass': bool(e.get('bypass', False))}
            if isinstance(e.get('param_links'), dict):   # V6z1 : liens PARAMS de DAW Pulses, gardes tels quels
                out[k]['param_links'] = e['param_links']
    return out


def fx_list(st, chain: str) -> list:
    """Effets d'une chaine pour le projet (meme forme que DAW Pulses : {} = case vide)."""
    return [{'file': e['file'], 'bypass': e['bypass'],
             **({'param_links': e['param_links']} if e.get('param_links') else {})} if e else {}
            for e in st.fx[chain]]


def default_synth(sound: int) -> int:
    """Synthe par defaut d'un son : 1-4 batterie, 5-16 Tone."""
    return sound if sound <= 4 else 5


def sample_label(path: str) -> str:
    """Nom court d'un sample : '01 Kick.wav' -> 'Kick'."""
    stem = Path(path).stem.lstrip('0123456789 -_.') or Path(path).stem
    return stem[:11]


def default_env(sound: int) -> dict:
    """Batterie (sons 1-4) en ONE-SHOT ; notes (5-16) en ADSR : la note tient sa duree."""
    return {'mode': 'ONE-SHOT' if sound <= 4 else 'ADSR', 'release': 150}
# Gammes rangees en banques, comme sur Maschine (formules de degres du manuel MK3).
_BANKS = {
    'Main': [('Chromatic', '1 b2 2 b3 3 4 b5 5 b6 6 b7 7'), ('Major', '1 2 3 4 5 6 7'),
             ('Minor', '1 2 b3 4 5 b6 b7'), ('Harm Min', '1 2 b3 4 5 b6 7'),
             ('Maj Pent', '1 2 3 5 6'), ('Min Pent', '1 b3 4 5 b7'), ('Blues', '1 b3 4 #4 5 b7'),
             ('Japanese', '1 2 b3 5 b6'), ('Freygish', '1 b2 3 4 5 b6 b7'),
             ('Gypsy', '1 2 b3 #4 5 b6 7'), ('Arabic', '1 b2 3 4 5 b6 7'),
             ('Altered', '1 b2 #2 3 #4 b6 b7'), ('Whole Tone', '1 2 3 #4 #5 b7'),
             ('H-W Dim', '1 b2 #2 3 #4 5 6 b7'), ('W-H Dim', '1 2 b3 4 #4 #5 6 7')],
    'Major': [('Natural', '1 2 3 4 5 6 7'), ('Lydian', '1 2 3 #4 5 6 7'),
              ('Mixolydian', '1 2 3 4 5 6 b7'), ('Major Minor', '1 2 3 4 5 b6 b7'),
              ('Harmonic Major', '1 2 3 4 5 b6 7'), ('Dbl Har Major', '1 b2 3 4 5 b6 7'),
              ('Neapolitan Maj', '1 b2 3 4 5 6 7'), ('Major Locrian', '1 2 3 4 b5 b6 b7'),
              ('Blues Major', '1 2 b3 3 5 6'), ('Bebop Major', '1 2 3 4 5 #5 6 7'),
              ('Hexa 1', '1 2 3 5 6 7'), ('Hexa 2', '1 2 3 4 5 6'), ('Penta 1', '1 2 3 5 6'),
              ('Penta 2', '1 3 4 5 7'), ('Penta 3', '1 3 5 6 7')],
    'Minor': [('Natural', '1 2 b3 4 5 b6 b7'), ('Dorian', '1 2 b3 4 5 6 b7'),
              ('Phrygian', '1 b2 b3 4 5 b6 b7'), ('Minor Major', '1 2 b3 4 5 6 7'),
              ('Harmonic Minor', '1 2 b3 4 5 b6 7'), ('Dbl Har Minor', '1 2 b3 #4 5 b6 7'),
              ('Neapolitan Min', '1 b2 b3 4 5 b6 7'), ('Minor Locrian', '1 2 b3 4 b5 b6 b7'),
              ('Blues Min', '1 b3 4 #4 5 b7'), ('Bebop Minor', '1 2 b3 4 5 b6 b7 7'),
              ('Hexa 1', '1 2 b3 5 b6 b7'), ('Hexa 2', '1 2 b3 4 5 b6'), ('Penta 1', '1 2 b3 5 b6'),
              ('Penta 2', '1 b3 4 5 b7'), ('Penta 3', '1 b3 5 b6 b7')],
    'Modes': [('Ionian', '1 2 3 4 5 6 7'), ('Dorian', '1 2 b3 4 5 6 b7'),
              ('Phrygian', '1 b2 b3 4 5 b6 b7'), ('Lydian', '1 2 3 #4 5 6 7'),
              ('Mixolydian', '1 2 3 4 5 6 b7'), ('Aeolian', '1 2 b3 4 5 b6 b7'),
              ('Locrian', '1 b2 b3 4 b5 b6 b7'), ('Ionian b2', '1 b2 3 4 5 6 7'),
              ('Dorian b5', '1 2 b3 4 b5 6 b7'), ('Harm Phryg', '1 b2 b3 4 5 b6 7'),
              ('Phryg Major', '1 b2 b3 4 5 6 7'), ('Lydian b3', '1 2 b3 #4 5 6 7'),
              ('Major Locrian', '1 2 3 4 b5 b6 b7'), ('Minor Locrian', '1 2 b3 4 b5 b6 b7'),
              ('Super Locrian', '1 b2 b3 b4 b5 b6 b7')],
    'Jazz': [('Lydian b7', '1 2 3 #4 5 6 b7'), ('Altered', '1 b2 #2 3 #4 b6 b7'),
             ('Diminished', '1 b2 #2 3 #4 5 6 b7'), ('Mixo b13', '1 2 3 4 5 b6 b7'),
             ('Mixo b9 b13', '1 b2 3 4 5 b6 b7'), ('Lydian b7 b2', '1 b2 3 #4 5 6 b7'),
             ('Bebop', '1 2 3 4 5 6 b7 7'), ('Whole Tone', '1 2 3 #4 #5 b7'),
             ('Blues Maj', '1 2 b3 3 5 6'), ('Blues Min', '1 b3 4 #4 5 b7'),
             ('Blues Combined', '1 2 b3 3 4 #4 5 6 b7'), ('Lydian #5', '1 2 3 #4 #5 6 7'),
             ('Jazz Minor', '1 2 b3 4 5 6 7'), ('Half Dim', '1 2 b3 4 b5 b6 b7'),
             ('Augmented', '1 b3 3 5 #5 7')],
    'World': [('Hungarian Min', '1 2 b3 #4 5 b6 7'), ('Hungarian Maj', '1 #2 3 #4 5 6 b7'),
              ('Neapolitan', '1 b2 b3 4 5 b6 7'), ('Spanish', '1 b2 b3 3 4 5 b6 b7'),
              ('Greek', '1 2 b3 b4 5 b6 b7'), ('Jewish 1', '1 b2 3 4 5 b6 b7'),
              ('Jewish 2', '1 2 b3 #4 5 6 b7'), ('Indian 1', '1 b2 b3 #4 5 b6 7'),
              ('Indian 2', '1 2 b3 #4 5 6 7'), ('Indian 3', '1 b2 2 4 5 b6 6'),
              ('Indian 4', '1 #2 3 4 5 #6 7'), ('Mid East 1', '1 b2 3 4 5 b6 7'),
              ('Mid East 2', '1 b2 3 4 b5 b6 7'), ('Mid East 3', '1 b2 b3 4 b5 6 b7'),
              ('Mid East 4', '1 b2 3 4 b5 6 b7')],
    '5-Tone': [('Penta I', '1 2 3 5 6'), ('Penta II', '1 2 4 5 b7'), ('Penta III', '1 b3 4 b6 b7'),
               ('Penta IV', '1 2 4 5 6'), ('Penta V', '1 b3 4 5 b7'), ('Hirajoshi', '1 2 b3 5 b6'),
               ('Insen', '1 b2 4 5 b7'), ('Kokin Joshi', '1 2 4 5 b6'), ('Akebono', '1 2 b3 5 6'),
               ('Ryukuan', '1 3 4 5 7'), ('Abhogi', '1 2 b3 4 6'), ('Bhupkali', '1 2 3 5 b6'),
               ('Hindolam', '1 b3 4 b6 b7'), ('Bhupalam', '1 b2 b3 5 b6'),
               ('Amritavarshini', '1 3 #4 5 7')],
    'Modern': [('Octatonic', '1 2 b3 4 #4 #5 6 7'), ('Acoustic', '1 2 3 #4 5 6 b7'),
               ('Augmented', '1 b3 3 5 #5 7'), ('Tritone', '1 b2 3 b5 5 b7'),
               ('Leading Wh Tone', '1 2 3 #4 #5 #6 7'), ('Enigmatic', '1 b2 3 #4 #5 #6 7'),
               ('Scriabin', '1 2 3 #4 6 b7'), ('Tcherepnin', '1 #1 #2 3 4 5 #5 6 7'),
               ('Messiaen I', '1 2 3 #4 #5 #6'), ('Messiaen II', '1 b2 #2 3 #4 5 6 b7'),
               ('Messiaen III', '1 2 b3 3 #4 5 b6 b7 7'), ('Messiaen IV', '1 b2 2 4 #4 5 b6 7'),
               ('Messiaen V', '1 b2 4 #4 5 7'), ('Messiaen VI', '1 2 3 4 #4 #5 #6 7'),
               ('Messiaen VII', '1 b2 2 b3 4 #4 5 b6 6 7')],
}
# Chord Sets : 8 majeurs + 8 mineurs, 12 accords chacun (pads 1 a 12)
CHORD_SETS = ([(f'Maj {i + 1}', s) for i, s in enumerate(MACHINE_CHORD_SET_SOURCES['MAJ'])]
              + [(f'Min {i + 1}', s) for i, s in enumerate(MACHINE_CHORD_SET_SOURCES['MIN'])])
# Mode CHORDS > Harmonizer : intervalles empiles en degres de la gamme (0 = note jouee)
HARM_TYPES = [('1-3', (0, 2)), ('1-5', (0, 4)), ('1-3-5', (0, 2, 4)), ('1-4-5', (0, 3, 4)),
              ('1-3-5-7', (0, 2, 4, 6)), ('1-4-5-7', (0, 3, 4, 6)), ('1-3-5-7-9', (0, 2, 4, 6, 8)),
              ('Oct +1', 12), ('Oct +2', 24), ('Oct -1', -12), ('Oct -2', -24)]
CHORD_MODES = ('HARM', 'SET', 'USER')
USER_BANKS = 10                                        # User 1-10, 12 accords chacun
USER_FILE = Path(__file__).with_name('user_chords.json')
SCALE_DELAY = 1.5                                      # liste des gammes : choix applique apres
                                                       # 1,5 s sans mouvement
_DEGREE = {'1': 0, '#1': 1, 'b2': 1, '2': 2, '#2': 3, 'b3': 3, '3': 4, 'b4': 4, '4': 5,
           '#4': 6, 'b5': 6, '5': 7, '#5': 8, 'b6': 8, '6': 9, '#6': 10, 'b7': 10, '7': 11}
BANKS = [(bank, [(name, tuple(_DEGREE[d] for d in formula.split())) for name, formula in scales])
         for bank, scales in _BANKS.items()]
# Liste unique pour l'encodeur 5 : toutes les gammes, banque apres banque
SCALE_ITEMS = [(b, t) for b, (_, scales) in enumerate(BANKS) for t in range(len(scales))]
CHORDS = [((0, 4, 7, 11), 'maj7'), ((0, 3, 7, 10), 'm7'), ((0, 4, 7, 10), '7'),
          ((0, 3, 6, 10), 'm7b5'), ((0, 4, 7), ''), ((0, 3, 7), 'm'), ((0, 3, 6), 'dim'),
          ((0, 4, 8), 'aug'), ((0, 2, 7), 'sus2'), ((0, 5, 7), 'sus4'), ((0, 7), '5')]
KEY_NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B']


def invert(notes, position: int) -> tuple:
    """Position (renversement) : +1 = la note la plus grave monte d'une octave, -1 = la plus
    aigue descend d'une octave ; pour varier les voicings."""
    notes = sorted(notes)
    for _ in range(abs(position)):
        if not notes:
            break
        if position > 0:
            notes.append(notes.pop(0) + 12)
        else:
            notes.insert(0, notes.pop() - 12)
        notes.sort()
    return tuple(n for n in notes if 0 <= n <= 127)


def load_user_chords() -> list:
    """Accords USER sauvegardes (user_chords.json, a cote du script)."""
    try:
        data = json.loads(USER_FILE.read_text())
        banks = [[tuple(c) for c in bank][:12] for bank in data['banks']][:USER_BANKS]
        while len(banks) < USER_BANKS:
            banks.append([()] * 12)
        return [bank + [()] * (12 - len(bank)) for bank in banks]
    except (OSError, ValueError, KeyError, TypeError):
        return [[()] * 12 for _ in range(USER_BANKS)]


def load_settings(st) -> None:
    try:
        data = json.loads(SETTINGS_FILE.read_text())
        old = data.get('hues_v', 1) < 2                # anciens reglages : A2 = A (on garde le nouvel ordre)
        st.group_hue.update({g: int(h) for g, h in data.get('group_hue', {}).items()
                             if g in GROUPS and not (old and g.endswith('2'))})
        for g, k in data.get('keys', {}).items():
            if g in GROUPS:
                st.keys[g].update({n: int(v) for n, v in k.items() if n in st.keys[g]})
        st.linked = set(data.get('linked', [])) & set(GROUPS)
        for key, h in data.get('pad_hue', {}).items():
            g, p = key.split(':')
            st.pad_hue[(g, int(p))] = int(h)
        st.audio.update({k: v for k, v in data.get('audio', {}).items() if k in DEFAULT_AUDIO})
        st.project_name = data.get('project', st.project_name)
        st.project_dir = Path(data['project_dir']) if data.get('project_dir') else None   # RC4b2e
        st.last_file = data.get('project_file') or None
        midi = data.get('midi', {})
        st.midi.update({k: v for k, v in midi.items() if k in DEFAULT_MIDI})
        st.midi['out_ch'].update({g: int(c) for g, c in midi.get('out_ch', {}).items() if g in GROUPS})
        st.pc.update({k: v for k, v in data.get('pc', {}).items() if k in DEFAULT_PC})
        st.metro_vol = int(data.get('metro_vol', st.metro_vol))
        st.arp_hold = bool(data.get('arp_hold', st.arp_hold))   # V6s1b : HOLD de l'Arp
        br = data.get('browser', {})                            # V6v : navigateur
        st.br_last_dir = str(br.get('dir', st.br_last_dir))
        st.br_pins = [str(f) for f in br.get('pins', []) if isinstance(f, str) and f]   # V6v3
        st.prehear = bool(br.get('prehear', st.prehear))
        st.prehear_vol = max(0, min(100, int(br.get('prehear_vol', st.prehear_vol)) // 10 * 10))
    except (OSError, ValueError, KeyError, TypeError, AttributeError):
        pass


def write_text(path: Path, text: str) -> None:
    """Ecrit un fichier. S'il appartient a root (cree un jour avec sudo) et refuse l'ecriture,
    on le remplace : le dossier est a toi, donc l'ancien fichier peut etre supprime."""
    try:
        path.write_text(text)
    except PermissionError:
        path.unlink()
        path.write_text(text)


def save_settings(st) -> None:
    try:
        write_text(SETTINGS_FILE, json.dumps({
            'group_hue': st.group_hue, 'hues_v': 2,
            'pad_hue': {f'{g}:{p}': h for (g, p), h in st.pad_hue.items() if h is not None},
            'keys': st.keys, 'linked': sorted(st.linked),
            'audio': st.audio, 'midi': st.midi, 'project': st.project_name, 'pc': st.pc,
            'project_dir': str(st.project_dir) if st.project_dir else '',   # RC4b2e
            'project_file': st.project_file or '',
            'metro_vol': st.metro_vol, 'arp_hold': st.arp_hold,
            'browser': {'dir': st.br_last_dir, 'prehear': st.prehear, 'prehear_vol': st.prehear_vol,
                        'pins': st.br_pins}},
            indent=1))
    except OSError as e:
        print('Sauvegarde des reglages impossible :', e)


def save_user_chords(st) -> None:
    try:
        write_text(USER_FILE, json.dumps({'banks': [[list(c) for c in b] for b in st.user_chords]},
                                         indent=1))
    except OSError as e:
        print('Sauvegarde des accords USER impossible :', e)


def note_name(n: int) -> str:
    return f'{NOTES[n % 12]}{n // 12 - 1}'


def cell_notes(note) -> tuple:
    """Une case du tracker contient une note, ou un accord (plusieurs notes)."""
    return note if isinstance(note, tuple) else (note,)


def cell_label(note) -> str:
    if not isinstance(note, tuple):
        return note_name(note)
    return (chord_name(note) or note_name(min(note)) + '+')[:4].ljust(3)


def chord_choice(st) -> tuple:
    """Reglages d'accords en cours : (mode, harmonie, Chord Set, banque User, position)."""
    return st.chord_mode, st.harm_type, st.chord_set, st.user_bank, st.position


# Numeros de DAW Pulses (menu Chords) : 0 arret, 1 Harmonizer, 2 Chord Set, 3 accords perso, 4 User
PADS_CHORDS = {'HARM': 1, 'SET': 2, 'USER': 4}


def group_pads_now(st) -> dict:
    """RC4b2e : mode des pads et accords du groupe choisi, au format de DAW Pulses ({} = Pad Mode,
    jamais regle). Ce que le pilote ne connait pas (accords perso de l'appli) est garde."""
    e = dict(st.group_pads.get(st.group, {}))
    was = e.get('mode', 'PAD')
    e['mode'] = {'keyboard': 'KEYBOARD', 'chords': 'CHORDS'}.get(st.right_view, 'PAD')
    chords = e['mode'] == 'CHORDS'
    if chord_choice(st) != st.pads_chord or (chords and not e.get('chords')):
        e['last'] = PADS_CHORDS[st.chord_mode]
        e.update(harmony=st.harm_type, set=st.chord_set, user=st.user_bank, position=st.position)
        e['chords'] = e['last'] if chords else e.get('chords', 0)
    if was == 'CHORDS' and not chords:
        e['chords'] = 0
    return {} if e == {'mode': 'PAD'} else e


def store_group_pads(st) -> None:
    e = group_pads_now(st)
    if e:
        st.group_pads[st.group] = e
    else:
        st.group_pads.pop(st.group, None)
    st.pads_chord = chord_choice(st)


def apply_group_pads(st) -> None:
    """RC4b2e : le groupe choisi retrouve son Pad Mode / Keyboard / Chords et ses accords. Les vues
    (tracker, STEP...) ne changent pas ; les notes tenues finissent normalement."""
    e = st.group_pads.get(st.group, {})
    if e.get('last'):
        st.chord_mode = {2: 'SET', 4: 'USER'}.get(e['last'], 'HARM')
        st.harm_type = max(0, min(len(HARM_TYPES) - 1, int(e.get('harmony', 0))))
        st.chord_set = max(0, min(len(CHORD_SETS) - 1, int(e.get('set', 0))))
        st.user_bank = max(0, min(USER_BANKS - 1, int(e.get('user', 0))))
        st.position = max(-3, min(3, int(e.get('position', 0))))
    st.pads_chord = chord_choice(st)
    view = {'KEYBOARD': 'keyboard', 'CHORDS': 'chords'}.get(e.get('mode'), 'tracker')
    if view != st.right_view:
        st.right_view = view
        st.held_notes.clear()
    if st.user_edit and not (view == 'chords' and st.chord_mode == 'USER'):
        st.user_edit = False                         # EDIT des accords User : range et enregistre
        save_user_chords(st)


def read_group_pads(value) -> dict:
    """Cle « app_pads » d'un groupe du projet, verifiee."""
    if not isinstance(value, dict) or value.get('mode') not in ('PAD', 'KEYBOARD', 'CHORDS'):
        return {}
    return {k: v for k, v in value.items() if k == 'mode' or (isinstance(v, int) and not isinstance(v, bool))}


class Knob:
    """Les encodeurs envoient de petites valeurs (3 a 100) : on les cumule en pas."""

    def __init__(self, per_step: int):
        self.per_step, self.acc = per_step, 0

    def steps(self, delta: int) -> int:
        self.acc += delta
        n = int(self.acc / self.per_step)
        self.acc -= n * self.per_step
        return n


class State:
    def __init__(self):
        self.group = 'A'
        self.sound = 1
        self.params = {(g, s): [100, 64, 64, 90] for g in GROUPS for s in range(1, 17)}
        # Pattern : 32 lignes x 16 pistes (une par son du groupe) ; case = (note, volume)
        # Un pattern par groupe : 256 lignes x 16 pistes ; case = (note ou accord, volume)
        self.grids = {g: [[None] * 16 for _ in range(ROWS)] for g in GROUPS}
        demo = self.grids['A']
        for r in (0, 8, 10):
            demo[r][0] = (60, 0x7F)                            # Kick
        for r in (4, 12):
            demo[r][1] = (60, 0x70)                            # Snare
        for r in (2, 6, 14):
            demo[r][2] = (60, 0x50)                            # Closed HH
        # Patterns (bouton PATTERN) : 64 par groupe ; st.grids[g] = le pattern choisi du groupe
        self.patterns = {g: [None] * PAT_SLOTS for g in GROUPS}
        for g in GROUPS:
            self.patterns[g][0] = {'grid': self.grids[g], 'length': 32, 'name': ''}
        self.pat_index = {g: 0 for g in GROUPS}                # pattern choisi par groupe
        self.pat_queue: dict[str, int] = {}                    # changement a la fin du pattern
        self.pat_off: set[str] = set()                         # groupes sans pattern (silence)
        self.env = {(g, s): default_env(s) for g in GROUPS for s in range(1, 17)}
        self.rec_open: dict = {}               # pad tenu en REC : (ligne, piste, compteur, grille)
        self.plugin_mode = False               # PLUG-IN : enveloppe des sons (plusieurs a la fois)
        self.plugin_sel: set[int] = set()      # sons choisis avec SELECT + pad
        self.plugin_knobs = {0: Knob(40), 1: Knob(25), 2: Knob(40), 4: Knob(40), 5: Knob(10), 6: Knob(40)}
        self.plugin_vol_knob = Knob(8)         # V6v6 : encodeur 5 = Volume quand aucune liste n'est ouverte
        self.samples: dict = {}                # (groupe, son) -> fichier audio (sinon : synthese)
        self.kit_names = {g: '' for g in GROUPS}   # kit charge sur chaque groupe
        self.sent_samples: dict = {}           # ce que le moteur a deja recu
        self.loops: dict = {}                  # (groupe, son) -> boucle {'on', 'start', 'end', 'sp'} (reglee dans DAW Pulses)
        self.sp_latched: dict = {}             # Loop SP en marche : (groupe, son, note) -> note (un appui = marche / arret)
        self.sound_links: dict = {}            # (groupe, son) -> [(groupe, son)] joues aussi (DAW Pulses : Link with)
        self.sound_cuts: dict = {}             # (groupe, son) -> [(groupe, son)] coupes (DAW Pulses : Cuts)
        self.link_held: dict = {}              # pad -> [(groupe, son, note)] sons lies tenus
        self.reverse: set = set()              # (groupe, son) joues a l'envers (regle dans DAW Pulses)
        self.sound_names: dict = {}            # V6r : (groupe, son) -> nom donne dans DAW Pulses (16 lettres)
        self.sound_arps: dict = {}             # V6s1a : (groupe, son) -> Arp du son (cle « arp » de DAW Pulses), garde tel quel
        self.project_raw: dict = {}            # 08/12 : projet tel que lu (pour garder ce que le pilote ne gere pas)
        self.poly: dict = {}                   # (groupe, son) -> polyphonie 1-16 (reglee dans DAW Pulses ; 4 sinon)
        self.sent_reverse: dict = {}
        self.sent_loops: dict = {}             # boucles deja envoyees au moteur
        self.fx = {c: [None] * FX_SLOTS for c in FX_CHAINS}   # effets en insert (V5b, DAW Pulses)
        self.fx_off = {c: False for c in FX_CHAINS}   # V5d : toute la chaine court-circuitee
        self.sent_fx: dict = {}                # (chaine, effet) -> (fichier, bypass) deja envoye
        self.sent_fx_off: dict = {}            # V5d : chaines deja envoyees
        self.sent_muted: dict = {}             # V5i : sons coupes deja envoyes au moteur
        self.sent_sound_volume: dict = {}      # 08/12 : volume des sons deja envoye au moteur
        self.next_volume_sync = 0.0
        self.browse = None                     # PLUG-IN : liste ouverte ('kit' / 'synth' / 'plugin' / None)
        self.kit_sel = 0
        self.inst_sel = 0                      # V6v8 : plugin instrument choisi dans la liste
        self.inst_items: list = []             # V6v8 : plugins instruments de la liste (5 PLUGIN)
        self.synth_sel = 0
        self.synth: dict = {}                  # (groupe, son) -> synthe choisi (1-5, sinon : celui du pad)
        # V6v : navigateur de samples (BROWSER)
        self.br_open = False
        self.br_dir: Path | None = None        # dossier ouvert (None = liste des racines)
        self.br_sel = 0
        self.br_items: list = []               # [(nom, chemin, dossier ?)]
        self.br_error = ''                     # dossier illisible
        self.br_target = ('A', 1)              # son vise (groupe, son)
        self.br_trial: dict = {}               # (groupe, son) -> son d'avant l'essai ('' = aucun)
        self.br_due = None                     # (fichier, heure) : essai a poser
        self.br_play_at = None                 # heure de la note de pre-ecoute
        self.br_last_dir = ''                  # dernier dossier (reglages du pilote)
        self.br_pins: list = []                # V6v3 : dossiers favoris (8 PIN), reglages du pilote
        self.br_kinds: list = []               # V6v3 : sorte de chaque racine affichee
        self.br_presets = None                 # V6v8 : instruments d'un SoundFont {'file', 'items', 'sel'}
        self.prehear = True                    # bouton 5 PREHEAR (reglages du pilote)
        self.prehear_vol = 10                  # encodeur 6 : 0-100 % (0 = muet) ; V6v2 : 10 % au depart
        self.br_sounding = None                # V6v2 : son (groupe, son) dont la pre-ecoute peut encore jouer
        self.br_knobs = {4: Knob(40), 5: Knob(40)}
        # V6v1 : effets depuis le pilote (MIXER > FX)
        self.fxl = None                        # liste des effets ouverte : {'items', 'sel', 'target'}
        self.fxl_knob = Knob(40)               # encodeur 5 dans la liste
        self.fx_remove_ask = None              # (voie, case, fin) : REMOVE a confirmer
        self.fx_dirty: set = set()             # fichiers des effets ouverts par EDIT (a enregistrer)
        # V6v1b : encodeurs moins sensibles dans la vue FX ; bouton 7 GROUPS du mixeur
        self.fx_knobs = [Knob(40) for _ in range(8)]   # un cran = une case
        self.splash_until = 0.0                # V6v5 : logo sur l'ecran droit jusqu'a cette heure
        self.note_sent: dict = {}              # V6v6 : (groupe, son, note) -> note jouee (Pitch), pour la fin
        self.sound_undo: list = []             # V6v7 : Undo des sons (BROWSER, PLUG-IN), 20 etapes
        self.sound_redo: list = []
        self.sound_clip = None                 # V6v7 : son copie (Shift + pad 11) : (groupe, son, etat)
        self.group_sound: dict = {}            # V6y4 : dernier son choisi de chaque groupe (session)
        self.fx_undo: list = []                # V6x : Undo des effets (MIXER > FX), 20 etapes
        self.fx_redo: list = []
        self.fx_clip = None                    # V6x : effet copie (Shift + pad 11) : {'file', 'name', 'bypass'}
        self.pad_erase_ask = None              # V6v7 : ERASE + pad a confirmer : ((groupe, son), fin)
        self.mix_groups = None                 # None : comme le mode (Pad -> sons, Keyboard -> groupes) ;
                                               # apres un appui sur 7 GROUPS : la derniere vue choisie
        self.events_mode = False               # EVENTS : piano roll de la piste choisie
        self.pr_zoom = 32
        self.pr_low = 48
        self.pr_knobs = {0: Knob(20), 1: Knob(40), 2: Knob(25), 3: Knob(40),
                         4: Knob(30), 5: Knob(25), 6: Knob(10), 7: Knob(25)}
        self.pat_start = {g: 0 for g in GROUPS}                # debut du pattern (compteur)
        self.pattern_mode = False
        self.pat_bank = 0
        self.pat_knobs = {0: Knob(40), 7: Knob(12)}           # 1 banque, 8 longueur
        self.len_flash = 0.0                                   # affichage LENGTH (encodeur 8)
        # Scenes (bouton SCENE) : un pattern par groupe ; 64 scenes (4 banques de 16)
        self.scenes: list = [None] * PAT_SLOTS
        self.scene_current: int | None = None
        self.scene_mode = False
        self.scene_bank = 0
        self.scene_knobs = {0: Knob(40)}
        self.scene_names = [''] * PAT_SLOTS
        self.scene_locked: set[int] = set()       # scenes verrouillees (cadenas) : se lancent, ne changent plus
        self.scene_fx: list = [None] * PAT_SLOTS  # V6t : effets de la scene : {voie (A.., MASTER): coupee ?}
        self.scene_fx_pending: int | None = None  # V6t : scene lancee en lecture, en attente de ses patterns
        self.scene_fx_page = False               # V6t2 : page SCENE FX (bouton 6 en mode SCENE)
        self.sfx_row = 0                         # V6t2 : voie choisie dans la page (groupe avec effets, MASTER)
        self.sfx_col = 0                         # V6t2 : case choisie : 0 = bouton FX, 1-4 = effet
        self.scene_grid = False                  # SCENE GRID (bouton 7 en mode SCENE), comme DAW Pulses
        self.grid_level = 'scene'                # V6y7 : cadre du 4D sur les scenes ('scene') ou les patterns
        self.grid_cur = 0                        # V6y7 : scene sous le cadre (pas encore choisie)
        self.grid_slot: dict = {}                # V6y7 : pattern sous le cadre, par groupe
        self.grid_knobs = {i: Knob(40) for i in range(8)}   # V6y7 : encodeurs sous les colonnes
        self.grid_scene = 0                      # la derniere scene choisie dans la grille
        self.name_edit = None                    # nom en cours d'edition : ('pattern', g, i) / ('scene', i)
        self.name_pos = 0
        self.name_knobs = {4: Knob(40), 5: Knob(25), 6: Knob(40), 7: Knob(40)}   # sous l'ecran droit
        self.group_names = {g: '' for g in GROUPS}       # noms courts des groupes
        self.trk_left = False                    # Keyboard / Chords : tracker sur l'ecran gauche
        self.trk_page = 0                        # 0 = pistes 1-8, 1 = pistes 9-16
        self.clipboard = None                    # Shift + pad 11 / 12 : ('note', case) ou ('track', cases)
        self.last_fn = None                      # 2e Shift + pad rapide : toute la piste
        self.drag = None                         # molette 4D : appui long + rotation (deplacer / copier)
        self.last_click = None                   # molette 4D : (heure, ligne, piste) du dernier clic court
        self.clip_pattern = None                 # Shift + pad 11 / 12 en mode PATTERN
        self.dup_src = None                      # DUPLICATE tenu : ('sound', groupe, pad) ou ('group', groupe)
        self.erase_ask = None                    # V6d1 : ERASE + groupe : (groupe, limite) en attente du 2e appui
        self.clip_scene = None                   # Shift + pad 11 / 12 en mode SCENE
        self.file_mode = False                   # FILE : projets (enregistrer, ouvrir...)
        # ARRANGER : liste de scenes jouees dans l'ordre (mode SONG)
        self.arrangement: list = []              # [{'scene': index, 'repeats': n}, ...]
        self.arranger_mode = False
        self.arr_on = False                      # SONG : la lecture suit l'arrangement
        self.arr_loop = True                     # a la fin : recommencer (sinon : stop)
        self.arr_sel = 0                         # entree choisie dans la liste
        self.arr_pos = 0                         # entree qui joue
        self.arr_rows = 0                        # lignes deja jouees dans cette entree
        self.arr_len = 0                         # lignes de cette entree (repetitions comprises)
        # RC4b2e : encodeurs 5-8, sous l'ecran de droite (comme l'appli) : 5 longueur, 6 bloc, 7 scene,
        # 8 repetitions ; avant : 1-4. Longueur et repetitions moins sensibles
        self.arr_knobs = {4: Knob(70), 5: Knob(40), 6: Knob(40), 7: Knob(70)}
        self.arr_half = False                    # bouton 3 HALF : repetitions / longueur par 0,5
        self.file_sel = 0
        self.file_dir = None                     # RC4b2e : dossier montre par FILE (None = liste des lieux)
        self.file_items: list = []               # RC4b2e : [(sorte, texte, chemin)] : 'project' / 'dir' / 'place'
        self.file_error = ''
        self.last_file = None                    # RC4b2e : fichier du dernier projet (demarrage)
        self.project_dir = None                  # RC4b2e : dossier du projet ouvert (None = PROJECTS_DIR)
        self.file_ask = None                     # question YES / NO en cours (action, projet)
        self.file_moved = False                  # la liste a ete parcourue : SAVE vise ce projet
        self.project_name = 'SONG01'
        self.saved_text = ''                     # projet tel qu'enregistre (pour 'not saved')
        self.project_file = None                 # dossier du projet ouvert / enregistre
        self.toast = ('', 0.0)                   # court message a l'ecran (texte, fin)
        self.muted: set[str] = set()                           # MUTE + groupe
        self.solo: set[str] = set()                            # SOLO + groupe(s)
        self.sound_muted: set = set()                          # MUTE + pad : (groupe, son)
        self.sound_solo: set = set()                           # SOLO + pad(s) : (groupe, son)
        self.undo_stack: list = []                             # Shift + pad 3 / 4
        self.redo_stack: list = []
        self.last_undo_push = 0.0
        self.pending_scale: tuple[int, int] | None = None      # gamme choisie, pas encore appliquee
        self.chord_keyboard = False                            # Shift + CHORDS : clavier
        self.last_chord_pad = 0
        self.scale_deadline = 0.0                              # liste deroulante des gammes
        self.chord_mode = 'SET'                                # HARM / SET / USER (bouton 7)
        self.harm_type = 2                                     # 1-3-5
        self.position = 0                                      # renversement (encodeur 8)
        self.user_bank = 0
        self.user_chords = load_user_chords()                  # [banque][pad 0-11] = intervalles
        self.user_edit = False                                 # Shift + bouton 7 en USER
        self.user_slot = 1
        # RC4b2e : Pad Mode / Keyboard / Chords et accords de chaque groupe (cle « app_pads » du projet,
        # la meme que DAW Pulses) ; un groupe absent = Pad Mode
        self.group_pads: dict = {}
        # Mixeur (bouton MIXER) : volumes 0-127, 100 = niveau normal
        self.mixer = False
        self.mixer_page = 0
        self.master = 100
        self.swing = 0                                 # SWING : decalage d'une double-croche sur deux (0-100 %)
        self.group_vol = {g: 100 for g in GROUPS}
        self.group_pan = {g: 64 for g in GROUPS}       # stereo des groupes (0 G, 64 centre, 127 D)
        self.mix_pan = False                           # MIXER : bouton 4 = vue PAN
        self.mix_fx = False                            # MIXER : bouton 2 = vue FX (effets en insert)
        self.fx_sel = ('A', 0)                         # vue FX : effet choisi (bouton 1 = BYPASS)
        self.sound_vol = {(g, s): 100 for g in GROUPS for s in range(1, 17)}
        self.mix_knobs = [Knob(4) for _ in range(8)]
        # Settings (Shift + MIDI) : couleurs des groupes et des pads
        # 2e banque : couleurs de la 1re dans l'ordre inverse (A2 = couleur de H ... H2 = A)
        self.group_hue = dict(zip(GROUPS, GROUP_HUES + GROUP_HUES[::-1]))
        self.pad_hue: dict[tuple[str, int], int | None] = {}
        self.settings = False
        self.set_target = 'GROUP'                    # GROUP ou PADS (encodeur 1)
        self.set_selected: set[int] = set()          # pads choisis (cible PADS)
        self.set_knobs = {0: Knob(40), 1: Knob(30)}
        # Follow : l'affichage suit la lecture (bouton FOLLOW)
        self.follow = True
        # Note Repeat (global, NOTE REPEAT) ; V6s1b : l'Arp est par son (Shift + NOTE REPEAT = page ARP)
        self.nr_on = False                           # Note Repeat en marche
        self.nr_menu = False                         # menu visible sur l'ecran gauche
        self.nr_page = 0                             # V6s1b : 0 REPEAT, 1 ARP (son choisi) ; V6s1c : 2 STEPS
        self.nr_lock = False                         # LOCK : la fonction reste active, menu ferme
        self.nr_rate = 5                             # 1/16 (V6s3 : 0 = 1/2)
        # encodeurs du menu : 1 vitesse ; page ARP : 2 sens, 3 octaves, 7 nombre de pas, 8 swing ;
        # page STEPS (V6s1c) : 1-5 le pas choisi
        self.nr_knobs = {0: Knob(30), 1: Knob(40), 2: Knob(40), 3: Knob(40), 4: Knob(30), 6: Knob(30), 7: Knob(20)}
        self.arp_hold = False                        # V6s1b : HOLD (global, enregistre dans fuzzy_settings.json)
        self.arp_runs: dict = {}                     # V6s1b : (groupe, son) -> arpege en cours (voir arp_press)
        self.pc_arp_off: dict = {}                   # V6s1b : clavier de l'ordinateur : note -> heure du relachement
        self.pad_arp: dict = {}                      # V6s1b : pad -> sa derniere frappe est allee a l'Arp (pas de REC direct)
        self.rep_hold: dict = {}                     # V6s1f : HOLD + Repeat : pads relaches qui se repetent encore
        self.nr_step = 0                             # V6s1c : page STEPS : pas choisi (0-15), regle par les encodeurs 1-5
        self.nr_step_held: int | None = None         # V6s1c : pad tenu sur la page STEPS
        self.nr_step_turned = False                  # V6s1c : pad tenu + encodeur : on regle, on n'inverse pas
        self.arp_undo: list = []                     # V6s1c : (groupe, son, cle « arp » d'avant) ; 20 etapes
        self.arp_redo: list = []
        self.arp_undo_time = 0.0                     # encodeurs rapproches : une seule etape (0,7 s, comme l'appli)
        self.set_confirm = False                     # Settings : sauvegarder ? oui / non
        self.set_backup = None
        # SETTINGS : onglets COLOR / MASCHINE / AUDIO / MIDI (boutons 1-4 au-dessus des ecrans)
        self.set_tab = 'AUDIO'
        self.pc = dict(DEFAULT_PC)                     # SETTINGS > KEYS : clavier de l'ordinateur
        self.pc_knobs = {i: Knob(40) for i in range(4)}
        self.pc_oct = 0                                # octave du clavier (touches W / X ou Z / X)
        self.pc_vel = 100                              # velocite du clavier (touches C / V)
        self.device_info = ('Maschine MK3', '?')     # modele, firmware
        self.ni_paused = False
        self.exclusive = False
        self.status: list = []                       # onglet MASCHINE : (libelle, valeur, ok)
        self.status_time = 0.0
        self.quit_request = False                    # Shift + bouton 8 (MASCHINE) : rendre a NI
        self.audio = dict(DEFAULT_AUDIO)             # reglages AUDIO (enregistres)
        self.midi = {**DEFAULT_MIDI, 'out_ch': {g: 0 for g in GROUPS}}
        self.midi_pad_notes = {}                       # MIDI IN en mode PADS : notes de chaque pad tenu
        self.audio_state: dict = {}                  # etat renvoye par le moteur
        self.midi_state: dict = {}
        self.audio_pending = self.midi_pending = 0.0 # reglage a envoyer au moteur (heure du changement)
        self.engine_synced = False                   # reglages enregistres envoyes au demarrage
        self.audio_knobs = {i: Knob(40) for i in (0, 1, 2, 3, 4, 7)}   # V6u : 8 = FX tails
        self.midi_knobs = {i: Knob(40) for i in range(8)}
        self.midi_in_flash = self.midi_out_flash = 0.0
        self.card_types: dict[str, str] = {}         # carte son -> USB / Built-in / ... (macOS)
        self.audio_fallback = ''                     # sortie de secours si la carte choisie manque
        self.audio_notice = ''                       # message sur l'ecran AUDIO
        self.audio_action = 0.0                      # dernier changement automatique de sortie
        self.keep_output = False                     # --output impose
        self.known_cards: tuple = ()
        self.held_play: dict = {}                    # pad -> (frappe, velo, notes, groupe)
        self.nr_next = 0.0
        self.nr_last_tick = None                     # V6o : derniere note de la grille (en lecture)
        self.tracker16 = False                         # vue 16 pistes (bouton 6)
        self.length = 32                               # longueur du pattern (lignes), encodeur 8
        self.taps: list[float] = []                    # tap tempo
        self.step_mode = False                         # bouton STEP : pads = 16 pas de la piste
        self.step_manual: int | None = None            # page choisie avec < > (sinon : suit)
        self.advance_on_release = False
        self.cursor, self.bpm = 0, 120
        self.playing = self.recording = False
        self.playhead, self.next_row_time = 0, 0.0
        self.pending: list = []                        # notes decalees a jouer (heure, groupe, piste, case)
        self.midi_held: set = set()                    # notes MIDI IN tenues (groupe, note)
        self.metro = False                             # TAP : metronome (lecture et enregistrement)
        self.metro_vol = 90                            # TAP tenu + molette 4D : volume du metronome
        self.tap_turned = False
        # lot 6 (09/12) : decalage des notes des pads PAR GROUPE (Pad mode), garde dans le projet
        # (cle de groupe 'pad_shift', comme DAW Pulses) ; st.pad_shift = celui du groupe choisi
        self.pad_shifts = {g: 0 for g in GROUPS}
        self.countin = None                            # REC tenu + PLAY : (debut, temps deja battus)
        self.pan_knobs = [Knob(10) for _ in range(8)]  # MIXER > PAN : plus doux, cran au centre
        self.pan_hold = [0] * 8
        self.down: set[int] = set()
        self.right_view = 'tracker'                  # ou 'keyboard' (bouton Keyboard)
        # Tonalite PAR GROUPE (root, octave, gamme) ; des groupes peuvent etre lies (LINK)
        self.keys = {g: {'root': 0, 'octave': 3, 'bank_idx': 0, 'type_idx': 2} for g in GROUPS}
        self.linked: set[str] = set()                         # groupes qui partagent la tonalite
        self.link_edit = False                                # bouton 7 : choisir les groupes
        load_settings(self)                                   # couleurs, tonalites, liens
        self.held_notes: dict[int, list[tuple[int, int]]] = {}   # pad -> [(note, velocite)]
        self.chord_set = 0                                    # mode CHORDS : Chord Set choisi
        self.pads_chord = chord_choice(self)                  # RC4b2e : accords quand le groupe s'est ouvert
        self.note_flash: dict[int, tuple[float, int]] = {}   # note -> (fin, velocite)
        self.held: set[str] = set()
        self.flash: dict[int, float] = {}            # pad -> fin de l'allumage
        self.knobs = [Knob(8), Knob(8), Knob(8), Knob(8), Knob(12), Knob(14), Knob(6), Knob(20)]
        # Vue Clavier : octave, root et gamme demandent un vrai tour d'encodeur par cran
        # Keyboard : 5 root, 6 banque, 7 type de gamme (un vrai tour d'encodeur par cran)
        # Keyboard : 5 gamme (liste), 6 root, 8 octave
        self.kb_knobs = {4: Knob(30), 5: Knob(40), 7: Knob(45)}
        # Chords : 5 gamme (liste), 6 mode HARM / SET / USER, 7 choix du mode, 8 position
        self.ch_knobs = {4: Knob(30), 5: Knob(50), 6: Knob(40), 7: Knob(40)}
        # Vue 16 pistes : ligne, piste, note, volume
        self.trk_knobs = {0: Knob(12), 1: Knob(25), 2: Knob(14), 3: Knob(6)}

    # --- tonalite du groupe choisi (propagee aux groupes lies) ---
    def _key_get(name):
        return property(lambda self: self.keys[self.group][name],
                        lambda self, v: self._key_set(name, v))

    root = _key_get('root')
    octave = _key_get('octave')
    bank_idx = _key_get('bank_idx')
    type_idx = _key_get('type_idx')

    def _key_set(self, name, value):
        targets = self.linked if self.group in self.linked else {self.group}
        for g in targets:
            self.keys[g][name] = value

    def link_toggle(self, g: str) -> None:
        """LINK : ajouter / retirer un groupe ; il prend la tonalite du groupe choisi."""
        self.linked.add(self.group)
        if g == self.group:
            return
        if g in self.linked:
            self.linked.discard(g)
        else:
            self.linked.add(g)
            self.keys[g] = dict(self.keys[self.group])
        if self.linked == {self.group}:
            self.linked.clear()

    @property
    def grid(self):
        """Le pattern du groupe choisi."""
        return self.grids[self.group]

    @property
    def length(self) -> int:
        """Longueur (lignes) du pattern choisi du groupe choisi."""
        return self.patterns[self.group][self.pat_index[self.group]]['length']

    @length.setter
    def length(self, value: int) -> None:
        self.patterns[self.group][self.pat_index[self.group]]['length'] = value

    def sound_audible(self, g: str, s: int) -> bool:
        """Un son joue s'il n'est pas coupe et, si un Solo existe dans son groupe, s'il en fait partie."""
        if (g, s) in self.sound_muted:
            return False
        return (g, s) in self.sound_solo or not any(k[0] == g for k in self.sound_solo)

    def sound_tag(self, s: int, g: str | None = None) -> str:
        """'M' son coupe, 'S' son en solo, '' sinon."""
        key = (g or self.group, s)
        return 'M' if key in self.sound_muted else 'S' if key in self.sound_solo else ''

    def audible(self, g: str) -> bool:
        """Un groupe joue s'il n'est pas coupe et, si un Solo existe, s'il en fait partie."""
        return g not in self.muted and (not self.solo or g in self.solo)

    @property
    def nr_active(self) -> bool:
        """Note Repeat en marche (menu ouvert ou non)."""
        return self.nr_on

    def melodic(self) -> bool:
        """Keyboard ou Chords : les pads jouent des notes avec le son choisi."""
        return self.right_view in ('keyboard', 'chords')

    def chord_notes(self, pad: int) -> tuple[int, ...]:
        """Mode CHORDS : notes de l'accord du pad, selon le mode HARM / SET / USER."""
        base = 12 * (self.octave + 1) + self.root
        if self.chord_mode == 'HARM':                  # 16 pads : degres de la gamme harmonises
            scale = self.scale()[1]
            deg = pad - 1
            note = lambda k: base + scale[k % len(scale)] + 12 * (k // len(scale))
            steps = HARM_TYPES[self.harm_type][1]
            if isinstance(steps, int):                 # Oct +1 / +2 / -1 / -2 : note doublee
                notes = (note(deg), note(deg) + steps)
            else:
                notes = tuple(note(deg + k) for k in steps)
        elif pad > 12:
            return ()
        elif self.chord_mode == 'SET':
            notes = CHORD_SETS[self.chord_set][1][pad - 1].midi_notes(base)
        else:
            notes = tuple(base + i for i in self.user_chords[self.user_bank][pad - 1])
        return invert(notes, self.position)

    def chord_label(self, pad: int) -> str:
        if self.chord_mode == 'SET':
            return CHORD_SETS[self.chord_set][1][pad - 1].display(self.root) if pad <= 12 else ''
        notes = self.chord_notes(pad)
        if not notes:
            return '' if self.chord_mode == 'HARM' else '-'
        return chord_name(notes) or note_name(min(notes))

    def chord_set_label(self) -> str:
        if self.chord_mode == 'HARM':
            return HARM_TYPES[self.harm_type][0]
        if self.chord_mode == 'SET':
            return CHORD_SETS[self.chord_set][0]
        return f'User {self.user_bank + 1}'

    def scale(self):
        """(nom, intervalles) de la gamme choisie."""
        return BANKS[self.bank_idx][1][self.type_idx]

    def pad_note(self, pad: int) -> int:
        """Mode clavier : les 16 pads jouent les degres de la gamme, du grave a l'aigu."""
        scale = self.scale()[1]
        deg = pad - 1
        return min(127, 12 * (self.octave + 1) + self.root + scale[deg % len(scale)]
                   + 12 * (deg // len(scale)))

    def active_notes(self) -> dict[int, int]:
        """Notes a allumer sur le clavier : tenues aux pads + jouees par le pattern."""
        now = time.monotonic()
        notes = {n: v for n, (end, v) in self.note_flash.items() if end > now}
        for held in self.held_notes.values():
            for n, v in held:
                notes[n] = max(v, notes.get(n, 0))
        return notes

    def melodic_sound(self) -> int:
        """Son joue au clavier : le son choisi, toujours (lot 7, 09/12 : avant, un son 1-4 de
        synthese de batterie passait au son 5)."""
        return self.sound

    @property
    def pad_shift(self) -> int:
        return self.pad_shifts.get(self.group, 0)

    @pad_shift.setter
    def pad_shift(self, value: int) -> None:
        self.pad_shifts[self.group] = max(-48, min(48, int(value)))

    def follows_pad_shift(self, g: str, s: int) -> bool:
        """lot 6 : plugin, instrument ou synthe melodique suivent le decalage des pads ;
        sample simple et batterie de synthese (1-4) gardent leur hauteur (comme DAW Pulses)."""
        path = self.samples.get((g, s))
        if path:
            p = str(path).split('#')[0].lower()
            return p.endswith(('.fzplugin', '.sfz', '.dspreset', '.sf2', '.sf3'))
        return not 1 <= self.eff_synth(g, s) <= 4

    def eff_synth(self, g: str, s: int) -> int:
        """Synthe d'un son : choisi, sinon celui du pad (banque A-H) ; 0 = aucun instrument
        (banque A2-H2 vide au depart, ou 'None' choisi dans SYNTH)."""
        syn = self.synth.get((g, s))
        if syn is not None:
            return syn
        return 0 if g.endswith('2') else default_synth(s)

    def instrument(self, g: str, s: int) -> bool:
        """Le son a un instrument (sample, kit ou synthe) ? Sinon : muet, pad eteint."""
        return (g, s) in self.samples or self.eff_synth(g, s) != 0

    def group_filled(self, g: str) -> bool:
        return any(self.instrument(g, s) for s in range(1, 17))

    def sound_name(self, s: int, group: str | None = None) -> str:
        g = group or self.group
        if self.sound_names.get((g, s)):              # V6r : nom donne au son (DAW Pulses)
            return self.sound_names[(g, s)]
        path = self.samples.get((g, s))
        if path and str(path).split('#')[0].lower().endswith('.fzplugin'):   # V6v5 : nom du plugin
            return plugin_label(str(path))
        if path and is_instrument_file(path):        # V6v8 : instrument (preset, note d'un kit)
            return instrument_label(str(path))
        if path:                                     # sample d'un kit
            return sample_label(path)
        synth = self.eff_synth(g, s)
        if synth == 0:
            return 'Empty'
        return SYNTHS[synth - 1] if synth <= 4 else f'Note {note_name(default_note(s))}'


# --- Pads / boutons / LED par hidapi (mode partage, sans sudo) ----------------------
class HidDev:
    """Pads / boutons / LED a travers le pilote HID du systeme : rien n'est detache,
    la carte son de la Maschine reste disponible, pas besoin de sudo."""

    def __init__(self):
        try:
            import hid
        except ImportError:
            raise MK3Error('Module hidapi absent : python3 -m pip install hidapi')
        found = [d for d in hid.enumerate(VID, 0) if d['product_id'] in (PID_MK3, PID_PLUS)]
        cands = [d for d in found if d.get('interface_number') == HID_INTERFACE] or found
        if not cands:
            raise MK3Error('Maschine introuvable (branchee et allumee ?)')
        info = cands[0]
        self.product = 'Maschine+' if info['product_id'] == PID_PLUS else 'Maschine MK3'
        rel = info.get('release_number', 0) or 0
        self.firmware = f'{rel >> 8:x}.{rel & 0xFF:02x}' if rel else '?'
        self.dev = hid.device()
        try:
            self.dev.open_path(info['path'])
        except OSError as e:
            raise MK3Error(f'Pads indisponibles ({e}) : un autre programme a-t-il pris la Maschine ?')

    def read(self, timeout_ms: int = 50) -> bytes:
        data = self.dev.read(64, timeout_ms)
        return bytes(data) if data else b''

    def write(self, report: bytes) -> None:
        self.dev.write(report)

    def close(self) -> None:
        self.dev.close()


# --- Agent Native Instruments (macOS) : il tient les ecrans ---------------------------
NI_AGENT_APP = '/Library/Application Support/Native Instruments/Hardware/NIHostIntegrationAgent.app'


def ni_agent_running() -> bool:
    if sys.platform != 'darwin':
        return False
    return subprocess.run(['pgrep', '-x', 'NIHostIntegrationAgent'],
                          capture_output=True).returncode == 0


def ni_agent_pause() -> bool:
    """Arrete l'agent NI (il repart avec ni_agent_resume, ou au prochain demarrage du Mac)."""
    if not ni_agent_running():
        return False
    subprocess.run(['killall', 'NIHostIntegrationAgent'], capture_output=True)
    for _ in range(20):
        if not ni_agent_running():
            break
        time.sleep(0.1)
    time.sleep(0.3)                                    # le temps que l'interface se libere
    return True


def ni_agent_resume() -> None:
    subprocess.run(['open', '-g', NI_AGENT_APP], capture_output=True)
    print('Agent Native Instruments relance : la Maschine revient au logiciel NI.')


# --- Ancien acces exclusif par libusb (--exclusive, sudo) ---------------------------------
# Sur macOS, liberer l'ecran (--detach) prend toute la Maschine au pilote NI :
# hidapi ne peut plus l'ouvrir. On lit donc aussi les pads par libusb, sur la
# meme connexion que les ecrans (interface 4).
import ctypes as C

HID_INTERFACE = 4


class _Endpoint(C.Structure):
    _fields_ = [('bLength', C.c_uint8), ('bDescriptorType', C.c_uint8),
                ('bEndpointAddress', C.c_uint8), ('bmAttributes', C.c_uint8),
                ('wMaxPacketSize', C.c_uint16), ('bInterval', C.c_uint8),
                ('bRefresh', C.c_uint8), ('bSynchAddress', C.c_uint8),
                ('extra', C.POINTER(C.c_uint8)), ('extra_length', C.c_int)]


class _AltSetting(C.Structure):
    _fields_ = [('bLength', C.c_uint8), ('bDescriptorType', C.c_uint8),
                ('bInterfaceNumber', C.c_uint8), ('bAlternateSetting', C.c_uint8),
                ('bNumEndpoints', C.c_uint8), ('bInterfaceClass', C.c_uint8),
                ('bInterfaceSubClass', C.c_uint8), ('bInterfaceProtocol', C.c_uint8),
                ('iInterface', C.c_uint8), ('endpoint', C.POINTER(_Endpoint)),
                ('extra', C.POINTER(C.c_uint8)), ('extra_length', C.c_int)]


class _Interface(C.Structure):
    _fields_ = [('altsetting', C.POINTER(_AltSetting)), ('num_altsetting', C.c_int)]


class _Config(C.Structure):
    _fields_ = [('bLength', C.c_uint8), ('bDescriptorType', C.c_uint8),
                ('wTotalLength', C.c_uint16), ('bNumInterfaces', C.c_uint8),
                ('bConfigurationValue', C.c_uint8), ('iConfiguration', C.c_uint8),
                ('bmAttributes', C.c_uint8), ('MaxPower', C.c_uint8),
                ('interface', C.POINTER(_Interface)),
                ('extra', C.POINTER(C.c_uint8)), ('extra_length', C.c_int)]


class UsbHid:
    """Lecture des rapports 0x01/0x02 et ecriture des LED, via libusb."""

    def __init__(self, screens):
        lib, h = screens.lib, screens.handle
        self.lib, self.h = lib, h
        lib.libusb_get_device.argtypes = [C.c_void_p]
        lib.libusb_get_device.restype = C.c_void_p
        lib.libusb_get_active_config_descriptor.argtypes = [C.c_void_p, C.POINTER(C.POINTER(_Config))]
        lib.libusb_get_active_config_descriptor.restype = C.c_int
        lib.libusb_free_config_descriptor.argtypes = [C.POINTER(_Config)]
        lib.libusb_free_config_descriptor.restype = None
        lib.libusb_interrupt_transfer.argtypes = [C.c_void_p, C.c_ubyte, C.POINTER(C.c_ubyte),
                                                  C.c_int, C.POINTER(C.c_int), C.c_uint]
        lib.libusb_interrupt_transfer.restype = C.c_int
        lib.libusb_control_transfer.argtypes = [C.c_void_p, C.c_uint8, C.c_uint8, C.c_uint16,
                                                C.c_uint16, C.POINTER(C.c_ubyte), C.c_uint16, C.c_uint]
        lib.libusb_control_transfer.restype = C.c_int
        # Trouver les points d'entree / sortie de l'interface 4
        self.ep_in = self.ep_out = None
        cfg = C.POINTER(_Config)()
        if lib.libusb_get_active_config_descriptor(lib.libusb_get_device(h), C.byref(cfg)) == 0:
            for i in range(cfg.contents.bNumInterfaces):
                alt = cfg.contents.interface[i].altsetting[0]
                if alt.bInterfaceNumber != HID_INTERFACE:
                    continue
                for e in range(alt.bNumEndpoints):
                    addr = alt.endpoint[e].bEndpointAddress
                    if addr & 0x80:
                        self.ep_in = self.ep_in or addr
                    else:
                        self.ep_out = self.ep_out or addr
            lib.libusb_free_config_descriptor(cfg)
        print(f'[diag] interface 4 : entree {self.ep_in and hex(self.ep_in)}, '
              f'sortie {self.ep_out and hex(self.ep_out)}')
        if not self.ep_in:
            raise MK3Error("Point d'entree des pads introuvable sur l'interface 4")
        rc = lib.libusb_claim_interface(h, HID_INTERFACE)
        if rc != 0:
            lib.libusb_detach_kernel_driver(h, HID_INTERFACE)
            rc = lib.libusb_claim_interface(h, HID_INTERFACE)
        print(f'[diag] reservation de l\'interface 4 : code {rc} (0 = OK)')
        if rc != 0:
            raise MK3Error(f'Interface 4 (pads) indisponible (code {rc})')
        self.buf = (C.c_ubyte * 64)()

    def read(self, timeout_ms: int = 50) -> bytes:
        n = C.c_int(0)
        rc = self.lib.libusb_interrupt_transfer(self.h, self.ep_in, self.buf, 64, C.byref(n), timeout_ms)
        return bytes(self.buf[:n.value]) if rc == 0 else b''     # -7 = rien a lire (delai)

    def write(self, report: bytes) -> None:
        data = (C.c_ubyte * len(report)).from_buffer_copy(report)
        if self.ep_out:
            n = C.c_int(0)
            self.lib.libusb_interrupt_transfer(self.h, self.ep_out, data, len(report), C.byref(n), 100)
        else:   # HID SET_REPORT (sortie) par le canal de controle
            self.lib.libusb_control_transfer(self.h, 0x21, 0x09, 0x0200 | report[0],
                                             HID_INTERFACE, data, len(report), 100)

    def close(self) -> None:
        self.lib.libusb_release_interface(self.h, HID_INTERFACE)


# --- Dessin des ecrans ---------------------------------------------------------
def group_rgb(st: State):
    """Couleur du theme sur les ecrans : celle du groupe choisi (personnalisable)."""
    return hue_rgb(st.group_hue[st.group])


def hue_rgb(h: int):
    i = GROUP_HUES.index(h) if h in GROUP_HUES else -1
    return GROUP_RGB[i] if i >= 0 else HUE_RGB[h]


def hue_pair(h: int):
    """(douce, vive) d'une teinte de la palette NI."""
    return 5 + 4 * h, 6 + 4 * h


def pad_pair(st: State, pad: int):
    """Couleur d'un pad : sa couleur personnalisee, sinon celle de son groupe."""
    h = st.pad_hue.get((st.group, pad))
    return hue_pair(st.group_hue[st.group] if h is None else h)


def shade(color, k: float):
    return tuple(round(c * k) for c in color)


def mixer_switch_label(st: State) -> str:
    """V6y5 : legende du bouton 7 du mixeur = la vue ou il mene : SOUNDS dans le mixeur des groupes,
    GROUPS dans celui des sons (avant : toujours GROUPS, allume dans le mixeur des groupes)."""
    return 'SOUNDS' if mixer_groups(st) else 'GROUPS'


def mixer_groups(st: State) -> bool:
    """V6v1b : le mixeur montre les groupes ? Comme le mode (Keyboard / Chords) tant que le bouton
    7 GROUPS n'a pas servi ; ensuite la derniere vue choisie (gardee a la fermeture du mixeur)."""
    return st.melodic() if st.mix_groups is None else st.mix_groups


def mixer_channels(st: State):
    """Les 8 voies affichees : sons du groupe en Pad Mode, groupes sinon (pages 1 / 2) ;
    V6v1b : bouton 7 GROUPS."""
    if not mixer_groups(st):
        sounds = range(1 + 8 * st.mixer_page, 9 + 8 * st.mixer_page)
        return [(f'{s:02d} {st.sound_name(s)}', ('sound', st.group, s)) for s in sounds]   # V6v5 : coupe au dessin
    groups = GROUPS[8 * st.mixer_page: 8 * st.mixer_page + 8]   # page 1 : A-H, page 2 : A2-H2
    return [(group_title(st, g), ('group', g)) for g in groups]   # V6v5 : « A POLAWIND », comme l'appli


def mix_get(st: State, key) -> int:
    if st.mix_pan:                                   # vue PAN : stereo (Pan du son = PLUG-IN / Pad mode)
        return st.params[key[1:]][1] if key[0] == 'sound' else st.group_pan[key[1]]
    return st.sound_vol[key[1:]] if key[0] == 'sound' else st.group_vol[key[1]]


def mix_set(st: State, key, v: int) -> None:
    v = max(0, min(127, v))
    if st.mix_pan:
        if key[0] == 'sound':
            st.params[key[1:]][1] = v
        else:
            st.group_pan[key[1]] = v
    elif key[0] == 'sound':
        st.sound_vol[key[1:]] = v
        st.params[key[1:]][0] = v                    # V6v6 : une seule valeur (Volume du son)
    else:
        st.group_vol[key[1]] = v


def draw_mixer(st: State, half: int) -> Image.Image:
    """Mixeur sur les 2 ecrans : 4 voies par ecran, chacune sous son encodeur."""
    acc = group_rgb(st)
    img = Image.new('RGB', (W, H), (10, 10, 14))
    d = ImageDraw.Draw(img)
    what = st.group if not mixer_groups(st) else 'GRP'    # V6v1b : titre court (avant la legende FX)
    # bandeau : couleur du groupe pour ses sons (Pad mode) ; neutre pour les groupes (chaque voie
    # a sa couleur, les pads montrent le groupe)
    neutral = acc if not mixer_groups(st) else (58, 58, 66)
    if half == 0:                                    # boutons 3 TRACKER, 4 PAN
        header(d, '' if st.mix_fx else f"{'PAN' if st.mix_pan else 'MIXER'} {what}", '', neutral)
        keys = None if not mixer_groups(st) else (34, 34, 40)
        if st.mix_fx:                                # vue FX : 1 BYPASS, Shift = chaines entieres
            shifted = 'shift' in st.held
            softkey(d, st, 0, 'GRP OFF' if shifted else 'BYPASS', shifted and st.fx_off[st.fx_sel[0]], keys)
        if st.mix_fx and 'shift' in st.held:
            softkey(d, st, 1, 'MST OFF', st.fx_off['MASTER'], keys)
        else:
            softkey(d, st, 1, 'FX', st.mix_fx, keys)
        softkey(d, st, 2, 'TRACKER', False, keys)
        softkey(d, st, 3, 'PAN', st.mix_pan, keys)
    elif st.mix_fx:                                  # V6v1 : 5 ADD FX / REPLACE, 6 EDIT, 8 REMOVE
        if st.fxl is not None:
            return draw_fx_list(st)
        keys = None if not mixer_groups(st) else (34, 34, 40)
        header(d, '', '', neutral)
        e = st.fx[st.fx_sel[0]][st.fx_sel[1]]
        softkey(d, st, 0, 'REPLACE' if e else 'ADD FX', False, keys)
        if e:
            softkey(d, st, 1, 'EDIT', False, keys)
            softkey(d, st, 3, 'SURE?' if fx_remove_pending(st) else 'REMOVE', fx_remove_pending(st), keys)
        softkey(d, st, 2, mixer_switch_label(st), False, keys)   # V6v1b ; V6y5 : la vue ou l'on va
    else:
        header(d, f'MASTER {st.master}', f'page {st.mixer_page + 1}/2 < >', neutral)
        keys = None if not mixer_groups(st) else (34, 34, 40)
        softkey(d, st, 2, mixer_switch_label(st), False, keys)   # V6v1b : 7 = sons / groupes ; V6y5
    if st.mix_fx:
        return draw_mixer_fx(st, half, img, d)
    chans = mixer_channels(st)[half * 4: half * 4 + 4]
    for k, (name, key) in enumerate(chans):
        x = k * 120
        v = mix_get(st, key)
        # voie de groupe : la couleur de CE groupe (comme son bouton) ; le bandeau garde
        # la couleur du groupe choisi
        col = hue_rgb(st.group_hue[key[1]]) if key[0] == 'group' else acc
        if key[0] == 'sound':                         # son coupe / hors solo dans son groupe
            off = not st.sound_audible(key[1], key[2])
            tag = st.sound_tag(key[2], key[1])
        else:
            off = key[1] in GROUPS and not st.audible(key[1])
            tag = 'M' if off else ''
        name, nf = fit_label(d, name, 110)           # V6v5 : tient dans la largeur de la voie
        d.text((x + 60 - d.textlength(name, font=nf) / 2, 34), name, font=nf,
               fill=(120, 120, 120) if off else 'white')        # centre au-dessus de l'encodeur
        rounded(d, (x + 40, 58, x + 80, 230), outline=(70, 70, 80), r=6)
        if st.mix_pan:                               # PAN : gauche en haut, droite en bas
            mid, pos = 144, 60 + round(166 * v / 127)
            d.rectangle((x + 43, min(mid, pos), x + 77, max(mid, pos)), fill=(90, 90, 90) if off else col)
            d.line((x + 36, mid, x + 84, mid), fill=(220, 220, 220), width=1)   # centre
            d.text((x + 28, 60), 'L', font=font(12), fill=(170, 170, 170))
            d.text((x + 28, 214), 'R', font=font(12), fill=(170, 170, 170))
            val = 'C' if v == 64 else f'L{64 - v}' if v < 64 else f'R{v - 64}'
            d.text((x + 60 - d.textlength(val, font=font(14)) / 2, 238), val, font=font(14), fill='white')
            if tag:
                d.text((x + 86, 60), tag, font=font(14), fill=(200, 60, 60) if tag == 'M' else (240, 200, 40))
            continue
        hgt = round(168 * v / 127)
        if hgt:
            d.rectangle((x + 43, 228 - hgt, x + 77, 227), fill=(90, 90, 90) if off else col)
        d.line((x + 36, 228 - round(168 * 100 / 127), x + 84, 228 - round(168 * 100 / 127)),
               fill=(220, 220, 220), width=1)            # repere du niveau normal (100)
        val = str(v)                                 # centre sous la voie
        d.text((x + 60 - d.textlength(val, font=font(14)) / 2, 238), val, font=font(14), fill='white')
        if tag:
            d.text((x + 86, 60), tag, font=font(14), fill=(200, 60, 60) if tag == 'M' else (240, 200, 40))
    return img


def fx_channels(st: State) -> list:
    """Vue FX : les 8 sons de la page en Pad mode (V5g), sinon les 8 groupes de la page ;
    V6v1 : 3e page = le MASTER."""
    if st.mixer_page >= 2:
        return ['MASTER']
    if not mixer_groups(st):                         # V6v1b : bouton 7 GROUPS
        return [sound_chain(st.group, s) for s in range(1 + 8 * st.mixer_page, 9 + 8 * st.mixer_page)]
    return list(GROUPS[8 * st.mixer_page: 8 * st.mixer_page + 8])


def draw_mixer_fx(st: State, half: int, img, d) -> Image.Image:
    """MIXER > FX : les 4 effets de chaque groupe (gris = bypass) ; l'encodeur choisit l'effet."""
    if half == 1:                                    # effets du master (en bas de l'ecran droit)
        names = [fx_name(e['file']) + (' (off)' if e['bypass'] else '') for e in st.fx['MASTER'] if e]
        off = st.fx_off['MASTER']
        line = (f'page {st.mixer_page + 1}/{FX_PAGES} < >   '               # V6v1 : 3 pages
                + ('MASTER FX BYPASS: ' if off else 'MASTER FX: ') + (', '.join(names) if names else '-'))
        d.text((8, 248), short(line, 66), font=font(12), fill=(210, 90, 80) if off else (170, 170, 170))
    for k, g in enumerate(fx_channels(st)[half * 4: half * 4 + 4]):
        x = k * 120
        col = (200, 200, 210) if g == 'MASTER' else hue_rgb(st.group_hue[fx_chain_group(g)])   # V6v1
        # chaine coupee (bouton FX de la voie, V5d) : nom de la voie en rouge
        chain_off = st.fx_off[g] and any(st.fx[g])
        title, tf = fit_label(d, fx_chain_label(st, g) + (' OFF' if chain_off else ''), 110)   # V6v5
        d.text((x + 60 - d.textlength(title, font=tf) / 2, 34), title, font=tf,
               fill=(210, 90, 80) if chain_off else 'white')
        for slot in range(FX_SLOTS):
            e = st.fx[g][slot]
            y = 58 + slot * 46
            chosen = st.fx_sel == (g, slot)
            rounded(d, (x + 6, y, x + 114, y + 40), fill=(24, 24, 32) if e else (14, 14, 18),
                    outline='white' if chosen else (shade(col, 0.6) if e else (50, 50, 58)), r=5)
            if not e:
                d.text((x + 60 - d.textlength('-', font=font(13)) / 2, y + 12), '-', font=font(13), fill=(90, 90, 98))
                continue
            name = fx_name(e['file'])
            f = font(13)
            while name and d.textlength(name, font=f) > 98:
                name = name[:-2] + '.'
            dim = e['bypass'] or chain_off               # chaine coupee : tout s'eteint
            d.text((x + 12, y + 4), name, font=f, fill=(110, 110, 118) if dim else 'white')
            d.text((x + 12, y + 22), 'BYPASS' if e['bypass'] else 'ON', font=font(11),
                   fill=(150, 150, 158) if dim else col)
    if half == 0 and 'shift' in st.held:             # V6x : Shift tenu : les fonctions des pads
        help_line = 'SHIFT + PAD:  1 UNDO   2 REDO   11 COPY   12 PASTE   ENC: MOVE'
        d.text((8, 248), help_line, font=font(12), fill=(235, 190, 110))
    if half == 1:                                    # V6v1 : messages courts (EFFECT ..., REMOVE, BYPASS)
        toast_box(st, d, group_rgb(st))
    return img


def fx_toggle_bypass(st: State) -> None:
    """MIXER > FX > bouton 1 : bypass de l'effet choisi (enregistre dans le projet)."""
    g, slot = st.fx_sel
    e = st.fx[g][slot]
    if not e:
        st.toast = ('No effect here: 5 ADD FX', time.monotonic() + 2)      # V6v1
        return
    e['bypass'] = not e['bypass']
    sync_samples(st)
    st.toast = (f"{fx_name(e['file'])}: {'BYPASS' if e['bypass'] else 'ON'}", time.monotonic() + 2)


def fx_toggle_chain(st: State, chain: str) -> None:
    """MIXER > FX > Shift + bouton 1 (groupe choisi) ou 2 (master) : toute la chaine coupee."""
    if not any(st.fx[chain]):
        st.toast = (f'{chain}: no effect', time.monotonic() + 2)
        return
    st.fx_off[chain] = not st.fx_off[chain]
    sync_samples(st)
    st.toast = (f"{chain} FX: {'BYPASS' if st.fx_off[chain] else 'ON'}", time.monotonic() + 2)


def fx_move(st: State, chain: str, frm: int, to: int) -> None:
    """V5d : l'effet change de place dans sa chaine (le moteur garde le plugin et ses reglages)."""
    if frm == to or not 0 <= to < FX_SLOTS or not st.fx[chain][frm]:
        return False
    chainlist = st.fx[chain]
    chainlist.insert(to, chainlist.pop(frm))
    SOUND.send('/fuzzy/proto/fx/move', fx_chain_index(chain), frm, to)
    for k in range(FX_SLOTS):                        # ce que le moteur a : meme ordre, sans recharger
        e = chainlist[k]
        st.sent_fx[(chain, k)] = (e['file'], e['bypass']) if e else ('', False)
    st.fx_sel = (chain, to)
    return True


# --- V6x : MIXER > FX, Shift + pad : 1 / 3 UNDO, 2 / 4 REDO, 11 COPY, 12 PASTE (effets) ------------
# Une pile a part (20 etapes) : ADD / REPLACE, REMOVE, PASTE et deplacement (Shift + encodeur) ;
# BYPASS et chaine coupee n'y vont pas (gestes de jeu). UNDO remet le bon effet dans la case, avec
# ses derniers reglages enregistres (pas les boutons tournes depuis dans la fenetre du plugin).
FX_UNDO_MAX = 20
FX_COPY_TIMEOUT = 3.0                             # s d'attente du moteur pour COPY (comme DAW Pulses)
FX_SHIFT_NAMES = {1: 'UNDO', 2: 'REDO', 3: 'UNDO', 4: 'REDO', 11: 'COPY', 12: 'PASTE'}


def fx_chain_state(st: State, chain: str) -> dict:
    return {'fx': json.loads(json.dumps(st.fx[chain])), 'off': st.fx_off[chain]}


def fx_undo_push(st: State, chain: str, label: str, move: tuple = None) -> None:
    """Avant un changement de la voie `chain` ; move=(de, vers) : un deplacement (refait a l'envers,
    sans recharger le plugin)."""
    step = {'label': label, 'chain': chain, 'sel': st.fx_sel}
    if move:
        step['move'] = move
    else:
        step['state'] = fx_chain_state(st, chain)
    st.fx_undo.append(step)
    del st.fx_undo[:-FX_UNDO_MAX]
    st.fx_redo.clear()


def fx_undo(st: State, redo: bool = False) -> None:
    src, dst = (st.fx_redo, st.fx_undo) if redo else (st.fx_undo, st.fx_redo)
    now = time.monotonic()
    st.fx_remove_ask = None
    if not src:
        st.toast = ('Nothing to redo' if redo else 'Nothing to undo', now + 1.5)
        return
    step = src.pop()
    chain = step['chain']
    if 'move' in step:
        frm, to = step['move']
        if redo:
            fx_move(st, chain, frm, to)
        else:
            fx_move(st, chain, to, frm)
        dst.append(step)
    else:
        dst.append({'label': step['label'], 'chain': chain, 'sel': step['sel'],
                    'state': fx_chain_state(st, chain)})
        st.fx[chain] = json.loads(json.dumps(step['state']['fx']))
        st.fx_off[chain] = step['state']['off']
        st.fx_sel = step['sel']
        sync_samples(st)
    st.toast = (f"{'REDO' if redo else 'UNDO'}: {step['label']} ({chain})"[:40], now + 1.5)


def fx_copy(st: State) -> None:
    """COPY : les reglages du moment (le moteur les ecrit dans un fichier a part, 3 s au plus) ;
    moteur muet ou effet pas encore charge : le fichier tel quel."""
    import uuid
    chain, slot = st.fx_sel
    e = st.fx[chain][slot]
    now = time.monotonic()
    if not e:
        st.toast = ('No effect to copy here', now + 2)
        return
    try:
        PLUGIN_SOUNDS_DIR.mkdir(parents=True, exist_ok=True)
    except OSError:
        pass
    target = str(PLUGIN_SOUNDS_DIR / f'clipboard-{uuid.uuid4()}.fzplugin')
    ok = False
    if st.sent_fx.get((chain, slot), ('', False))[0] == e['file']:
        FX_SAVED.pop(target, None)
        SOUND.send('/fuzzy/proto/fx/save', fx_chain_index(chain), slot, target)
        for _ in range(max(1, int(FX_COPY_TIMEOUT / 0.05))):
            if target in FX_SAVED:
                break
            FX_SAVED_EVENT.wait(0.05)
            FX_SAVED_EVENT.clear()
        ok = FX_SAVED.pop(target, False) and Path(target).is_file()
    if not ok:
        try:
            shutil.copyfile(e['file'], target)
            ok = True
        except OSError:
            ok = False
    if not ok:
        st.toast = ('The effect could not be copied', now + 3)
        return
    st.fx_clip = {'file': target, 'name': fx_name(e['file']), 'bypass': e['bypass']}
    st.toast = (f"COPY: {st.fx_clip['name']}"[:40], now + 1.5)


def fx_paste(st: State) -> None:
    """PASTE : un nouvel effet (copie du fichier) dans la case choisie, avec le bypass copie ;
    case pleine : remplace (UNDO le remet)."""
    import uuid
    now = time.monotonic()
    clip = st.fx_clip
    if not clip or not Path(clip['file']).is_file():
        st.toast = ('Nothing copied: Shift + pad 11 first', now + 2)
        return
    chain, slot = st.fx_sel
    target = PLUGIN_SOUNDS_DIR / f'{uuid.uuid4()}.fzplugin'
    try:
        PLUGIN_SOUNDS_DIR.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(clip['file'], target)
    except OSError:
        st.toast = ('The effect could not be pasted', now + 3)
        return
    fx_undo_push(st, chain, 'paste FX')
    st.fx[chain][slot] = {'file': str(target), 'bypass': clip['bypass']}
    st.fx_remove_ask = None
    sync_samples(st)
    st.toast = (f"{clip['name']} pasted on {chain} ({slot + 1})"[:40], now + 2)


def fx_shift_pad(st: State, pad: int) -> None:
    """Shift + pad dans MIXER > FX (les autres pads : rien ; liste des effets ouverte : rien)."""
    if st.fxl is not None:
        return
    if pad in (1, 2, 3, 4):
        fx_undo(st, redo=pad in (2, 4))
    elif pad == 11:
        fx_copy(st)
    elif pad == 12:
        fx_paste(st)


# --- SETTINGS : 4 onglets (boutons 1-4) ---------------------------------------------
def tab_bar(d: ImageDraw.ImageDraw, st: State) -> None:
    """Onglets COLOR / MASCHINE / AUDIO / MIDI sous les boutons 1-4."""
    for k, tab in enumerate(SET_TABS):
        if tab == 'COLORS' and st.set_tab == 'KEYS':
            tab = 'KEYS'                               # bouton 3 : COLORS, 2e appui KEYS
        if tab == 'STATUS' and st.set_tab == 'ABOUT':
            tab = 'ABOUT'                              # V6v5 : bouton 4 : STATUS, 2e appui ABOUT
        softkey(d, st, k, tab, st.set_tab == tab)


def param_box(d: ImageDraw.ImageDraw, slot: int, name: str, value: str, acc, y: int = 150,
              dim: bool = False) -> None:
    """Case d'un reglage, sous l'encodeur `slot` (0-3) de cet ecran."""
    x = slot * 120
    rounded(d, (x + 6, y, x + 114, y + 86), fill=(24, 24, 32), outline=shade(acc, 0.6))
    d.text((x + 14, y + 8), name, font=font(13), fill=(160, 160, 160))
    f = font(16)
    while value and d.textlength(value, font=f) > 96:   # couper pour rester dans la case
        value = value[:-2] + '.'
    d.text((x + 14, y + 40), value, font=f, fill=(90, 90, 90) if dim else 'white')


def dot(d: ImageDraw.ImageDraw, x: int, y: int, state) -> None:
    """Temoin : vert = OK, rouge = probleme, orange = a surveiller / information."""
    color = {True: (40, 200, 90), False: (220, 50, 50)}.get(state, (240, 160, 30))
    d.ellipse((x, y, x + 12, y + 12), fill=color)


def short(name: str, n: int = 34) -> str:
    return name if len(name) <= n else name[:n - 1] + '.'


def audio_outputs(st: State) -> list:
    outs = st.audio_state.get('outputs', [])
    if not st.audio['maschine_audio']:
        outs = [o for o in outs if 'maschine' not in o.lower()]
    return outs


def draw_settings(st: State, half: int) -> Image.Image:
    acc = group_rgb(st)
    img = Image.new('RGB', (W, H), (10, 10, 14))
    d = ImageDraw.Draw(img)
    tab = st.set_tab
    if half == 0:
        tab_bar(d, st)
    if tab == 'COLORS':
        draw_set_color(st, d, half, acc)
    elif tab == 'KEYS':
        draw_set_keys(st, d, half, acc)
    elif tab == 'STATUS':
        draw_set_maschine(st, d, half, acc)
    elif tab == 'ABOUT':                               # V6v5
        draw_about(st, img, d, half, acc)
    elif tab == 'AUDIO':
        draw_set_audio(st, d, half, acc)
    else:
        draw_set_midi(st, d, half, acc)
    if half == 1 and st.set_confirm:                   # fermer : sauvegarder ?
        d.rectangle((0, 0, W, 26), fill=(10, 10, 14))
        softkey(d, st, 0, 'YES', False)
        softkey(d, st, 1, 'NO', False)
        rounded(d, (70, 90, 410, 180), fill=(14, 14, 20), outline=acc, width=2)
        d.text((100, 105), 'Save the settings?', font=font(20), fill='white')
        d.text((100, 140), 'Button 5 = YES    Button 6 = NO', font=font(13), fill=(180, 180, 180))
    return img


def draw_set_keys(st: State, d, half: int, acc) -> None:
    """SETTINGS > KEYS : clavier de l'ordinateur (jouer, barre d'espace)."""
    pc, lay = st.pc, PC_LAYOUTS[st.pc['layout']]
    if half == 0:
        d.text((10, 36), 'COMPUTER KEYBOARD', font=font(14), fill=acc)
        lines = ['Keys of the computer play the chosen sound',
                 '(the terminal window must be in front).',
                 'Same switch: button 6 in KEYBOARD.',
                 'Button 3 again: COLORS.']
        for k, line in enumerate(lines):
            d.text((10, 60 + k * 20), line, font=font(13), fill=(190, 190, 190))
        param_box(d, 0, 'Play keys', 'ON' if pc['keys'] else 'OFF', acc, y=150)
        param_box(d, 1, 'Layout', pc['layout'], acc, y=150)
        param_box(d, 2, 'Space bar', 'PLAY/STOP' if pc['space'] else 'OFF', acc, y=150)
        param_box(d, 3, 'Note length', f"{pc['length']} ms", acc, y=150)
        return
    header(d, 'KEY MAP', pc['layout'], acc)
    white, black = lay['white'], lay['black']
    names = ['C', 'D', 'E', 'F', 'G', 'A', 'B', 'C', 'D', 'E']
    for k, key in enumerate(white):                    # touches blanches
        x = 10 + k * 46
        rounded(d, (x, 96, x + 42, 160), fill=(225, 225, 225), outline=(90, 90, 90))
        d.text((x + 21 - d.textlength(key, font=font(16)) / 2, 108), key, font=font(16), fill='black')
        d.text((x + 21 - d.textlength(names[k], font=font(12)) / 2, 138), names[k], font=font(12),
               fill=(90, 90, 90))
    for k, key in enumerate(black):                    # touches noires, entre les blanches
        if key == ' ':
            continue
        x = 10 + k * 46 + 25
        rounded(d, (x, 40, x + 38, 90), fill=(30, 30, 36), outline=acc)
        d.text((x + 19 - d.textlength(key, font=font(16)) / 2, 54), key, font=font(16), fill='white')
    o, v = lay['oct'].upper(), lay['vel'].upper()
    d.text((10, 176), f'{o[0]} / {o[1]} : octave - / +      {v[0]} / {v[1]} : velocity - / +',
           font=font(13), fill=(190, 190, 190))
    d.text((10, 198), 'Space bar : PLAY / STOP' if pc['space'] else 'Space bar : off',
           font=font(13), fill=(190, 190, 190))
    d.text((10, 222), f'Octave {st.octave + st.pc_oct}   Velocity {st.pc_vel}   Sound {st.sound:02d}',
           font=font(13), fill=acc)


def draw_set_color(st: State, d, half: int, acc) -> None:
    if half == 0:
        d.text((10, 36), f'COLORS  Group {st.group}', font=font(14), fill=acc)
        d.text((W - 170, 36), 'Button 3 again: KEYS', font=font(12), fill=(140, 140, 140))
        d.text((10, 58), f'Target : {st.set_target}', font=font(20), fill='white')
        if st.set_target == 'GROUP':
            lines = ['Pads = the 16 colors.', 'Tap a pad: color of group ' + st.group + '.',
                     'Group buttons: choose the group.']
        else:
            lines = ['Tap pads to select them (several OK).', 'Encoder 2: color of the selection.',
                     'Shift + pad: back to the group color.']
            sel = ', '.join(str(p) for p in sorted(st.set_selected)) or '-'
            d.text((10, 170), f'Selected : {sel}', font=font(14), fill=acc)
        for k, line in enumerate(lines):
            d.text((10, 94 + k * 22), line, font=font(14), fill=(190, 190, 190))
        for k, t in enumerate(['Target', 'Color', 'SETTINGS = close', '']):
            d.text((k * 120 + 60 - d.textlength(t, font=font(12)) / 2, 254), t, font=font(12), fill=(160, 160, 160))
        return
    header(d, 'PADS', 'saved on close', acc)
    for pad in range(1, 17):
        col, row = (pad - 1) % 4, 3 - (pad - 1) // 4
        x, y = 8 + col * 117, 32 + row * 58
        if st.set_target == 'GROUP':
            color, label = hue_rgb(pad - 1), f'color {pad}'
            chosen = st.group_hue[st.group] == pad - 1
        else:
            h = st.pad_hue.get((st.group, pad))
            color = hue_rgb(st.group_hue[st.group] if h is None else h)
            label, chosen = f'pad {pad}', pad in st.set_selected
        rounded(d, (x, y, x + 108, y + 50), fill=color, outline='white' if chosen else None,
                width=3 if chosen else 1)
        tw = d.textlength(label, font=font(14))
        d.text((x + 54 - tw / 2, y + 16), label, font=font(14), fill='black')


def draw_set_maschine(st: State, d, half: int, acc) -> None:
    if half == 0:
        d.text((10, 32), 'MASCHINE STATUS', font=font(14), fill=acc)
        if not st.status:
            d.text((10, 70), 'Checking...', font=font(16), fill=(180, 180, 180))
        for k, (label, value, ok) in enumerate(st.status[:9]):
            y = 54 + k * 22
            dot(d, 10, y + 3, ok)
            d.text((30, y), label, font=font(13), fill=(170, 170, 170))
            d.text((200, y), short(value, 34), font=font(13), fill='white')
        return
    header(d, 'STATUS', time.strftime('%H:%M:%S', time.localtime(st.status_time))
           if st.status_time else '', acc)
    softkey(d, st, 0, 'REFRESH', False)
    softkey(d, st, 3, 'TO NI', 'shift' in st.held)
    lines = ['Button 5 : check again.',
             'Shift + button 8 : give the Maschine',
             'back to NI (no unplugging needed).']
    for k, line in enumerate(lines):
        d.text((12, 36 + k * 20), line, font=font(13), fill=(190, 190, 190))
    # Ordinateur : processeur, memoire, charge audio
    c, a = getattr(st, 'computer', {}), st.audio_state
    d.text((12, 104), 'COMPUTER', font=font(14), fill=acc)
    rows = []
    if 'cpu' in c:
        rows.append(('CPU', f"{c['cpu']:.0f} %", c['cpu'] < 70 or (None if c['cpu'] < 90 else False)))
    if 'mem_used' in c:
        free = c['mem_total'] - c['mem_used']
        rows.append(('Memory', f"{c['mem_used']:.1f} / {c['mem_total']:.0f} GB",
                     True if free > 2 else (None if free > 0.5 else False)))
    if a.get('cpu') is not None:
        rows.append(('Audio engine', f"{a['cpu']:.0f} % (sound calculation)",
                     a['cpu'] < 50 or (None if a['cpu'] < 80 else False)))
    if 'rss_mb' in c:
        rows.append(('This program', f"{c['rss_mb']:.0f} MB", True))
    if not rows:
        rows.append(('CPU / memory', 'not available', None))
    for k, (label, value, ok) in enumerate(rows):
        y = 128 + k * 22
        dot(d, 12, y + 3, ok)
        d.text((32, y), label, font=font(13), fill=(170, 170, 170))
        d.text((150, y), value, font=font(13), fill='white')
    d.text((12, 250), 'Green = OK   Orange = info   Red = problem', font=font(11), fill=(140, 140, 140))


def draw_set_audio(st: State, d, half: int, acc) -> None:
    a, s = st.audio, st.audio_state
    if half == 0:
        d.text((10, 32), 'AUDIO', font=font(14), fill=acc)
        if not s:
            d.text((10, 60), 'Audio engine not running', font=font(16), fill=(220, 80, 80))
            d.text((10, 86), '(started without sound, or not compiled)', font=font(13), fill=(160, 160, 160))
        else:
            d.text((10, 58), short('Output : ' + (s.get('device') or '-'), 44), font=font(15), fill='white')
            xr = s.get('xruns', -1)
            d.text((10, 82), f"{s.get('rate', 0):.0f} Hz   buffer {s.get('buffer', 0)}   "
                             f"latency {s.get('latency', 0):.1f} ms" + (f'   drops {xr}' if xr >= 0 else ''),
                   font=font(13), fill=(190, 190, 190))
            pending = st.audio_pending and time.monotonic() - st.audio_pending < 2
            if pending:
                d.text((10, 106), 'Applying...', font=font(12), fill=acc)
            elif st.audio_notice:
                d.text((10, 106), short(st.audio_notice, 52), font=font(12), fill=(240, 160, 30))
            else:
                d.text((10, 106), 'Turn an encoder: applied after 1 s', font=font(12), fill=(140, 140, 140))
        out = (st.audio_fallback or a['output'] or s.get('device', '')) if s else (a['output'] or 'default')
        param_box(d, 0, 'Output', out or 'default', acc)
        param_box(d, 1, 'Maschine', 'ON' if a['maschine_audio'] else 'OFF', acc)
        param_box(d, 2, 'Rate', f"{a['rate'] / 1000:g} kHz" if a['rate'] else 'auto', acc)
        param_box(d, 3, 'Buffer', f"{a['buffer']}", acc)
        return
    header(d, 'SOUND CARDS', 'internal Maschine: ' + ('ON' if a['maschine_audio'] else 'OFF'), acc)
    cards = sound_cards(st)
    if not cards:
        d.text((12, 40), 'No list yet (audio engine not running?)', font=font(13), fill=(160, 160, 160))
    current = s.get('device', '')
    missing = a['output'] if a['output'] and cards and a['output'] not in cards else ''
    if missing:
        cards = cards + [missing]                      # carte choisie mais debranchee
    for k, name in enumerate(cards[:5] if not missing else cards[:4] + [missing]):
        y = 34 + k * 22
        used = name == current
        kind = 'absent' if name == missing else st.card_types.get(name, '')
        if used:
            d.rectangle((6, y - 1, W - 6, y + 19), fill=shade(acc, 0.45))
        d.text((12, y), ('> ' if used else '  ') + short(name, 30), font=font(14),
               fill='white' if used else (200, 200, 200))
        if kind:
            d.text((372, y), kind, font=font(13), fill='white' if used else (150, 150, 150))
        if name == missing:
            d.text((372, y), 'absent', font=font(13), fill=(240, 160, 30))
    if len(cards) > 5:
        d.text((12, 34 + 5 * 22), f'+ {len(cards) - 5} more', font=font(12), fill=(140, 140, 140))
    param_box(d, 0, 'Input', a['input'] or 'None', acc, y=160)
    param_box(d, 3, 'FX tails', 'Ring out' if a.get('fx_tails', True) else 'Cut', acc, y=160)   # V6u
    d.text((132, 172), 'Input: saved now, used later', font=font(12), fill=(150, 150, 150))
    d.text((132, 190), 'for sampling.', font=font(12), fill=(150, 150, 150))
    d.text((132, 214), 'Plug a card: listed in 2 s.', font=font(12), fill=(150, 150, 150))
    d.text((132, 232), 'Tap pads to test the sound.', font=font(12), fill=(150, 150, 150))


def draw_set_midi(st: State, d, half: int, acc) -> None:
    m, s = st.midi, st.midi_state
    now = time.monotonic()
    if half == 0:
        d.text((10, 32), 'MIDI', font=font(14), fill=acc)
        if not s:
            d.text((10, 60), 'Audio engine not running (it handles MIDI)', font=font(14), fill=(220, 80, 80))
        rows = [('IN', s.get('cur_in') or 'none', now - st.midi_in_flash < 0.6),
                ('OUT', s.get('cur_out') or 'none', now - st.midi_out_flash < 0.6)]
        for k, (name, port, active) in enumerate(rows if s else []):
            y = 58 + k * 26
            d.ellipse((10, y + 3, 22, y + 15), fill=(40, 220, 90) if active else (50, 50, 60))
            d.text((30, y), f'{name:4s}{short(port, 40)}', font=font(15), fill='white')
        d.text((10, 116), 'IN mode OMNI: notes play the selected group.' if m['in_mode'] == 'OMNI'
               else 'IN mode CH>GROUP: ch 1-8 = A-H, 9-16 = A2-H2.', font=font(12), fill=(160, 160, 160))
        ch = m['out_ch'][st.group]
        param_box(d, 0, 'IN port', m['in'] or 'None', acc)
        param_box(d, 1, 'IN mode', m['in_mode'], acc)
        param_box(d, 2, 'OUT port', m['out'] or 'None', acc)
        param_box(d, 3, f'OUT grp {st.group}', 'Internal' if not ch else f'Ch {ch}', acc)
        return
    clock = CLOCK_MODES[m['clock']]
    info = (f"receiving {s.get('bpm', 0):.1f} BPM" if clock == 'RECEIVE' and s.get('bpm')
            else f'sending {st.bpm} BPM' if clock == 'SEND' else 'clock off')
    header(d, 'MIDI SYNC', info, acc)
    d.text((12, 34), 'Groups sent to MIDI OUT (encoder 4, group buttons):', font=font(12), fill=(160, 160, 160))
    for k, g in enumerate(GROUPS):                     # 16 groupes : 4 lignes de 4
        x, y = 12 + (k % 4) * 116, 52 + (k // 4) * 25
        ch = m['out_ch'][g]
        rounded(d, (x, y, x + 108, y + 22), fill=acc if g == st.group else (24, 24, 32),
                outline=shade(acc, 0.6), r=6)
        d.text((x + 8, y + 4), f"{g:3s}{'int' if not ch else 'ch ' + str(ch)}", font=font(12),
               fill='black' if g == st.group else 'white')
    param_box(d, 0, 'Clock', clock, acc)
    param_box(d, 1, 'Start/Stop', 'ON' if m['transport'] else 'OFF', acc)
    param_box(d, 2, 'Thru', 'ON' if m['thru'] else 'OFF', acc)
    param_box(d, 3, 'Notes IN', 'PADS (36=1)' if m['notes'] == 'PADS' else 'KEYS', acc)


CARD_TYPES = {'usb': 'USB', 'builtin': 'Built-in', 'bluetooth': 'Bluetooth', 'virtual': 'Virtual',
              'hdmi': 'HDMI', 'displayport': 'DisplayPort', 'thunderbolt': 'Thunderbolt',
              'aggregate': 'Aggregate', 'airplay': 'AirPlay', 'pci': 'PCI'}


def scan_card_types(st: State) -> None:
    """Type de chaque carte son (USB, integree...) : macOS seulement (system_profiler)."""
    if sys.platform != 'darwin':
        return
    try:
        out = subprocess.run(['system_profiler', 'SPAudioDataType', '-json'], capture_output=True,
                             text=True, timeout=10).stdout
        types = {}
        for group in json.loads(out).get('SPAudioDataType', []):
            for dev in group.get('_items', []):
                t = str(dev.get('coreaudio_device_transport', ''))
                key = t.replace('coreaudio_device_type_', '')
                types[dev.get('_name', '')] = CARD_TYPES.get(key, key.capitalize() or '?')
        st.card_types = types
    except (OSError, subprocess.SubprocessError, ValueError):
        pass


def sound_cards(st: State) -> list:
    """Toutes les cartes son vues par le moteur (sorties et entrees), sans doublon."""
    s = st.audio_state
    return list(dict.fromkeys(s.get('outputs', []) + s.get('inputs', [])))


def fallback_output(st: State, outs: list) -> str:
    """Carte choisie absente : la Maschine (si ON), sinon le Mac, sinon la premiere."""
    if st.audio['maschine_audio']:
        for o in outs:
            if 'maschine' in o.lower():
                return o
    for o in outs:
        if st.card_types.get(o) == 'Built-in':
            return o
    for o in outs:
        if 'maschine' not in o.lower():
            return o
    return outs[0] if outs else ''


def ensure_output(st: State) -> None:
    """A chaque etat du moteur : carte choisie absente -> secours ; revenue -> on la reprend."""
    s, a = st.audio_state, st.audio
    outs, current = s.get('outputs', []), s.get('device', '')
    now = time.monotonic()
    if not outs or st.audio_pending or now - st.audio_action < 3:
        return
    wanted = a['output']
    blocked = not a['maschine_audio'] and 'maschine' in current.lower()
    if wanted and wanted in outs:
        if current != wanted:                          # la carte est (re)venue
            if st.audio_fallback:
                st.audio_notice = f'{wanted} back'
                print(f'Carte son : {wanted} de retour.')
            st.audio_fallback = ''
            st.audio_action = now
            send_audio(st)
        return
    if (wanted and wanted not in outs) or blocked or not current:
        fb = fallback_output(st, outs)
        if not fb:
            return
        notice = f'{wanted} absent -> {fb}' if wanted and wanted not in outs else f'Output -> {fb}'
        if (st.audio_fallback, st.audio_notice) != (fb, notice):
            st.audio_fallback, st.audio_notice = fb, notice
            print(f'Carte son : {notice}')
        if fb != current:
            st.audio_action = now
            send_audio(st, override=fb)


def maschine_status(st: State) -> None:
    """Onglet MASCHINE : etat de la Maschine et de son environnement (dans une tache a part :
    ioreg prend un instant)."""
    product, firmware = st.device_info
    outs = st.audio_state.get('outputs', [])
    items = [('Controller', f'{product}  firmware {firmware}', True),
             ('Pads, buttons, lights', 'OK (exclusive, sudo)' if st.exclusive else 'OK (shared)', True),
             ('Screens', 'OK', True)]
    if sys.platform == 'darwin':
        running = ni_agent_running()
        items.append(('NI agent', 'paused by Fuzzy' if st.ni_paused and not running
                      else 'running' if running else 'not running', True if not running else None))
    cards = sound_cards(st)
    if st.card_types:
        usb = [c for c in cards if st.card_types.get(c) == 'USB']
        items.append(('USB sound cards', ', '.join(usb) or 'none', True if usb else None))
    elif cards:
        items.append(('Sound cards', ', '.join(cards), True))
    card = any('maschine' in o.lower() for o in outs)
    items.append(('Maschine sound card', 'present' if card else ('absent' if outs else 'unknown'),
                  True if card else (False if outs else None)))
    s = st.audio_state
    items.append(('Audio engine', short(f"{s.get('device', '')}  {s.get('rate', 0):.0f} Hz", 30)
                  if s else 'not running', bool(s)))
    cal = Path.home() / '.config' / 'fuzzy-turtle' / ('maschine-plus.conf' if 'Maschine+' in product
                                                       else 'maschine-mk3.conf')
    items.append(('Calibration file', 'found' if cal.exists() else 'default values',
                  True if cal.exists() else None))
    if sys.platform == 'darwin':
        others = set()
        try:
            out = subprocess.run(['ioreg', '-w0', '-r', '-n', product], capture_output=True,
                                 text=True, timeout=3).stdout
            for line in out.splitlines():
                if 'UserClient' in line and '+-o ' in line:
                    name = line.split('+-o ', 1)[1].split('  <class', 1)[0].strip()
                    if name not in ('MIDIServer', 'NIHostIntegratio', 'Python', 'python3',
                                    'Python3', 'fuzzy_pad_sound', 'Fuzzy Pad Sound',
                                    'IOHIDLibUserClient', 'IOAudioEngineUserClient'):
                        others.add(name)
        except (OSError, subprocess.SubprocessError):
            pass
        items.append(('Other apps on it', ', '.join(sorted(others)) or 'none', None if others else True))
    st.computer = computer_stats()
    st.status, st.status_time = items, time.time()


def computer_stats() -> dict:
    """CPU et memoire de l'ordinateur (macOS : ps, vm_stat, sysctl ; Linux : /proc)."""
    out = {}
    try:
        import resource
        rss = resource.getrusage(resource.RUSAGE_SELF).ru_maxrss
        out['rss_mb'] = rss / (1024 * 1024) if sys.platform == 'darwin' else rss / 1024
    except (ImportError, OSError):
        pass
    try:
        if sys.platform == 'darwin':
            ps = subprocess.run(['ps', '-A', '-o', '%cpu='], capture_output=True, text=True, timeout=2).stdout
            out['cpu'] = sum(float(v) for v in ps.split() if v.replace('.', '', 1).isdigit()) / (os.cpu_count() or 1)
            total = int(subprocess.run(['sysctl', '-n', 'hw.memsize'], capture_output=True, text=True,
                                       timeout=2).stdout.strip())
            vm = subprocess.run(['vm_stat'], capture_output=True, text=True, timeout=2).stdout
            page = int(vm.split('page size of ')[1].split()[0]) if 'page size of ' in vm else 4096
            pages = {l.split(':')[0].strip(): int(l.split(':')[1].strip().rstrip('.'))
                     for l in vm.splitlines()[1:] if ':' in l and l.split(':')[1].strip().rstrip('.').isdigit()}
            used = sum(pages.get(k, 0) for k in ('Pages active', 'Pages wired down',
                                                  'Pages occupied by compressor')) * page
            out['mem_used'], out['mem_total'] = used / 2**30, total / 2**30
        else:
            load = os.getloadavg()[0]
            out['cpu'] = 100 * load / (os.cpu_count() or 1)
            info = {l.split(':')[0]: int(l.split()[1]) for l in Path('/proc/meminfo').read_text().splitlines()}
            out['mem_total'] = info['MemTotal'] / 2**20
            out['mem_used'] = (info['MemTotal'] - info.get('MemAvailable', 0)) / 2**20
    except (OSError, ValueError, IndexError, KeyError, subprocess.SubprocessError):
        pass
    return out


def refresh_status(st: State) -> None:
    threading.Thread(target=maschine_status, args=(st,), daemon=True).start()


def open_settings(st: State) -> None:
    import copy
    st.settings, st.set_confirm = True, False
    st.set_backup = (dict(st.group_hue), dict(st.pad_hue), copy.deepcopy(st.audio), copy.deepcopy(st.midi),
                     dict(st.pc))
    st.set_selected.clear()
    if st.set_tab == 'STATUS':
        refresh_status(st)


def settings_button(st: State, name: str) -> bool:
    """Boutons dans SETTINGS (hors YES / NO). Renvoie True si le bouton est utilise ici."""
    if name == 'screen_3' and st.set_tab in ('COLORS', 'KEYS'):
        st.set_tab = 'KEYS' if st.set_tab == 'COLORS' else 'COLORS'   # 2e appui : l'autre page
        return True
    if name == 'screen_4' and st.set_tab in ('STATUS', 'ABOUT'):     # V6v5 : 2e appui : ABOUT
        st.set_tab = 'ABOUT' if st.set_tab == 'STATUS' else 'STATUS'
        if st.set_tab == 'STATUS':
            refresh_status(st)
        return True
    if name in ('screen_1', 'screen_2', 'screen_3', 'screen_4'):
        st.set_tab = SET_TABS[int(name[-1]) - 1]
        if st.set_tab == 'STATUS':
            refresh_status(st)
        return True
    if st.set_tab == 'STATUS' and name == 'screen_5':
        refresh_status(st)
        return True
    if st.set_tab == 'STATUS' and name == 'screen_8':
        if 'shift' in st.held:
            st.quit_request = True                 # quitter et rendre la Maschine a NI
        return True
    return name.startswith('screen_')              # les autres boutons d'ecran : rien ici


def cycle(options: list, current, n: int):
    if not options:
        return current
    i = options.index(current) if current in options else -1
    return options[(i + n) % len(options)] if i >= 0 or n else options[0]


def settings_knob(st: State, i: int, delta: int) -> None:
    """Encodeurs des onglets AUDIO (1-5), MIDI (1-8) et KEYS (1-4)."""
    if st.set_tab == 'KEYS' and i in st.pc_knobs:
        n = st.pc_knobs[i].steps(delta)
        if not n:
            return
        pc = st.pc
        if i == 0:
            pc['keys'] = not pc['keys']
            if pc['keys']:
                print_pc_keys(st)
        elif i == 1:
            pc['layout'] = 'QWERTY' if pc['layout'] == 'AZERTY' else 'AZERTY'
        elif i == 2:
            pc['space'] = not pc['space']
        else:
            k = PC_LENGTHS.index(pc['length']) if pc['length'] in PC_LENGTHS else 3
            pc['length'] = PC_LENGTHS[max(0, min(len(PC_LENGTHS) - 1, k + n))]
        return
    if st.set_tab == 'AUDIO' and i in st.audio_knobs:
        n = st.audio_knobs[i].steps(delta)
        if not n:
            return
        a, s = st.audio, st.audio_state
        if i == 0:
            outs = audio_outputs(st)
            a['output'] = cycle(outs, s.get('device', '') if st.audio_fallback else
                                (a['output'] or s.get('device', '')), n)
            st.audio_fallback, st.audio_notice = '', ''
        elif i == 1:
            a['maschine_audio'] = not a['maschine_audio']
            if not a['maschine_audio'] and 'maschine' in (a['output'] or s.get('device', '')).lower():
                a['output'] = next(iter(audio_outputs(st)), '')
        elif i == 2:
            rates = [r for r in s.get('rates', []) if r in (44100, 48000, 88200, 96000)] or [44100, 48000]
            a['rate'] = cycle(rates, a['rate'] or int(s.get('rate', 0)), n)
        elif i == 3:
            avail = s.get('buffers', [])
            sizes = [b for b in BUFFERS if not avail or b in avail] or list(BUFFERS)
            a['buffer'] = cycle(sizes, a['buffer'], n)
        elif i == 4:
            a['input'] = cycle([''] + s.get('inputs', []), a['input'], n)
            return                                     # entree : enregistree, pas encore utilisee
        elif i == 7:                                   # V6u : FX tails, envoye tout de suite
            a['fx_tails'] = not a['fx_tails']
            send_fx_tails(st)
            return
        st.audio_pending = time.monotonic()
    elif st.set_tab == 'MIDI' and i in st.midi_knobs:
        n = st.midi_knobs[i].steps(delta)
        if not n:
            return
        m, s = st.midi, st.midi_state
        if i == 0:
            m['in'] = cycle([''] + s.get('ins', []), m['in'], n)
        elif i == 1:
            m['in_mode'] = 'CH>GROUP' if m['in_mode'] == 'OMNI' else 'OMNI'
        elif i == 2:
            m['out'] = cycle([''] + s.get('outs', []), m['out'], n)
        elif i == 3:
            m['out_ch'][st.group] = (m['out_ch'][st.group] + n) % 17      # 0 = interne, 1-16
        elif i == 4:
            m['clock'] = (m['clock'] + n) % len(CLOCK_MODES)
        elif i == 5:
            m['transport'] = not m['transport']
        elif i == 6:
            m['thru'] = not m['thru']
        elif i == 7:
            m['notes'] = 'PADS' if m['notes'] == 'KEYS' else 'KEYS'   # rien a envoyer au moteur
            return
        st.midi_pending = time.monotonic()


def send_fx_tails(st: State) -> None:
    """V6u : FX tails au moteur : 1 = Ring out (la queue d'un effet coupe sonne), 0 = Cut."""
    SOUND.send('/fuzzy/proto/fx/tails', int(bool(st.audio.get('fx_tails', True))))


def send_audio(st: State, override: str = '') -> None:
    """Envoie les reglages audio (seulement les valeurs que la carte connait)."""
    a, s = st.audio, st.audio_state
    output = override or (a['output'] if a['output'] in s.get('outputs', []) else '')
    rate = a['rate'] if a['rate'] in s.get('rates', []) else 0
    SOUND.send('/fuzzy/proto/audio/set', output, a['input'], int(rate), int(a['buffer']))


def send_midi(st: State) -> None:
    m = st.midi
    SOUND.send('/fuzzy/proto/midi/set', m['in'], m['out'], int(m['clock']), int(m['transport']),
               int(m['thru']))


def sync_mutes(st: State) -> None:
    """V5i : Mute et Solo n'etaient regardes qu'au depart du son, donc un fichier long ne pouvait
    plus etre coupe une fois parti. Le moteur les applique maintenant pendant la lecture : le
    fichier continue d'avancer, on ne l'entend plus."""
    for g in GROUPS:
        for snd in range(1, 17):
            off = not (st.sound_audible(g, snd) and st.audible(g))
            if st.sent_muted.get((g, snd)) != off:
                SOUND.send('/fuzzy/proto/sound/mute', GROUPS.index(g), snd, int(off))
                st.sent_muted[(g, snd)] = off


def sync_samples(st: State) -> None:
    """Envoie au moteur les samples qui ont change (fichier, ou '' = retour a la synthese)."""
    for key in set(st.samples) | set(st.sent_samples):
        path = st.samples.get(key, '')
        g, snd = key
        # V5f : en mode Audio le fichier est lu en entier. La duree permise fait partie de ce
        # qu'on a envoye : changer de mode recharge le son.
        audio = st.env[(g, snd)]['mode'] in AUDIO_MODES
        want = (path, audio)
        if st.sent_samples.get(key) != want:
            SOUND.send('/fuzzy/proto/sample', GROUPS.index(g), snd, path, default_note(snd),
                       AUDIO_MAX_SECONDS if audio else 30)
            SOUND.send('/fuzzy/proto/sample/audio', GROUPS.index(g), snd, int(audio))
            if path:
                st.sent_samples[key] = want
            else:
                st.sent_samples.pop(key, None)
    # A l'envers (Reverse, regle dans DAW Pulses)
    for key in set(st.reverse) | set(st.sent_reverse):
        on = key in st.reverse
        if st.sent_reverse.get(key) != on:
            SOUND.send('/fuzzy/proto/sample/reverse', GROUPS.index(key[0]), key[1], int(on))
            st.sent_reverse[key] = on
    # Boucles (apres les samples : le moteur garde l'ordre des messages)
    for key in set(st.loops) | set(st.sent_loops):
        lp = st.loops.get(key, {'on': False, 'start': 0.0, 'end': 1.0})
        val = (bool(lp['on']), float(lp['start']), float(lp['end']))
        if st.sent_loops.get(key) != val:
            g, snd = key
            SOUND.send('/fuzzy/proto/sample/loop', GROUPS.index(g), snd, int(val[0]), val[1], val[2])
            st.sent_loops[key] = val
    sync_mutes(st)                                     # V5i : Mute / Solo pendant la lecture
    # Effets en insert (V5b) : fichier .fzplugin ('' = retirer), puis bypass
    for c in FX_CHAINS:
        if st.sent_fx_off.get(c, False) != st.fx_off[c]:   # V5d : bouton FX de la voie
            SOUND.send('/fuzzy/proto/fx/chain', fx_chain_index(c), int(st.fx_off[c]))
            st.sent_fx_off[c] = st.fx_off[c]
        for k in range(FX_SLOTS):
            e = st.fx[c][k]
            val = (e['file'], e['bypass']) if e else ('', False)
            sent = st.sent_fx.get((c, k), ('', False))
            if val[0] != sent[0]:
                SOUND.send('/fuzzy/proto/fx/set', fx_chain_index(c), k, val[0])
            if val[0] != sent[0] or val[1] != sent[1]:
                SOUND.send('/fuzzy/proto/fx/bypass', fx_chain_index(c), k, int(val[1]))
            st.sent_fx[(c, k)] = val


def load_kit(st: State, folder: Path) -> None:
    """Charge un kit sur les 16 pads du groupe : fichiers par ordre de nom, en ONE-SHOT."""
    files = kit_files(folder)
    for snd in range(1, 17):
        if snd <= len(files):
            st.samples[(st.group, snd)] = str(files[snd - 1])
            st.env[(st.group, snd)]['mode'] = 'ONE-SHOT'     # une batterie joue jusqu'au bout
        else:
            st.samples.pop((st.group, snd), None)
    st.kit_names[st.group] = folder.name
    sync_samples(st)
    st.toast = (f'Kit {folder.name}: {len(files)} sounds on group {st.group}', time.monotonic() + 2)


def print_pc_keys(st: State) -> None:
    """Affiche le clavier musical dans le terminal (ecran de l'ordinateur)."""
    lay = PC_LAYOUTS[st.pc['layout']]
    o, v = lay['oct'].upper(), lay['vel'].upper()
    print('\nClavier de l\'ordinateur ACTIF (' + st.pc['layout'] + ') - la fenetre du terminal doit etre devant')
    top = [' '] * 40
    for k, key in enumerate(lay['black']):            # touches noires entre les blanches
        top[3 + 4 * k] = key
    print(''.join(top).rstrip())
    print(' ' + '   '.join(lay['white']))
    print(' C   D   E   F   G   A   B   C   D   E')
    print(f' {o[0]} / {o[1]} : octave - / +    {v[0]} / {v[1]} : velocite - / +    espace : PLAY / STOP\n')


def pc_key(st: State, ch: str) -> None:
    """Une touche du clavier de l'ordinateur (lue dans le terminal)."""
    if ch == ' ' and st.pc['space']:                  # barre d'espace : PLAY / STOP
        st.playing = not st.playing
        st.step_manual = None
        st.next_row_time = time.monotonic()
        return
    if not st.pc['keys']:
        return
    lay, c = PC_LAYOUTS[st.pc['layout']], ch.lower()
    now = time.monotonic()
    if c in lay['oct']:                               # octave - / +
        st.pc_oct = max(-st.octave, min(8 - st.octave, st.pc_oct + (1 if c == lay['oct'][1] else -1)))
        st.toast = (f'Keys: octave {st.octave + st.pc_oct}', now + 0.8)
    elif c in lay['vel']:                             # velocite - / +
        st.pc_vel = max(1, min(127, st.pc_vel + (16 if c == lay['vel'][1] else -16)))
        st.toast = (f'Keys: velocity {st.pc_vel}', now + 2)
    elif c in lay['notes']:
        note = max(0, min(127, 12 * (st.octave + st.pc_oct + 1) + lay['notes'][c]))
        snd = st.sound
        arped = arp_on(st, st.group, snd)
        if arped:                                     # V6s1b : son avec Arp : la touche va a son arpege ;
            arp_press(st, ('pc', note), st.group, snd, [(note, st.pc_vel)])   # le Terminal ne dit pas
            st.pc_arp_off[note] = now + st.pc['length'] / 1000   # quand elle est relachee : tenue le temps
        else:                                         # de sa duree de note (SETTINGS > KEYS)
            v = out_vel(st, st.group, snd, st.pc_vel)
            if v and st.audible(st.group):
                play_note(st, st.group, snd, v, note, st.pc['length'] / 1000)
        st.note_flash[note] = (now + 0.15, st.pc_vel)
        if snd <= 16:
            st.flash[snd] = now + 0.1
        if st.recording and not arped:
            record(st, snd, note, st.pc_vel)


def pc_keys_listener(events: queue.Queue, running: threading.Event) -> None:
    """Lit le clavier de l'ordinateur dans le terminal (touche par touche, sans Entree)."""
    if not sys.stdin.isatty():
        return
    import termios, tty, select
    fd = sys.stdin.fileno()
    try:
        old = termios.tcgetattr(fd)
    except termios.error:
        return
    atexit.register(lambda: termios.tcsetattr(fd, termios.TCSADRAIN, old))   # meme en cas d'erreur
    try:
        tty.setcbreak(fd)                             # Ctrl+C fonctionne toujours
        while running.is_set():
            ready, _, _ = select.select([fd], [], [], 0.2)
            if ready:
                ch = os.read(fd, 1).decode(errors='ignore')
                if ch:
                    events.put(('pc_key', ch))
    finally:
        termios.tcsetattr(fd, termios.TCSADRAIN, old)


def engine_sync(st: State, keep_output: bool) -> None:
    """Premier etat du moteur recu : lui envoyer les reglages enregistres."""
    a = st.audio
    st.keep_output = keep_output
    if keep_output:                                    # --output impose : on garde sa sortie
        a['output'] = st.audio_state.get('device', '')
    if a['output'] in st.audio_state.get('outputs', []) or a['rate'] or a['buffer'] != 96:
        send_audio(st)
        st.audio_action = time.monotonic()
    send_midi(st)
    send_fx_tails(st)                                  # V6u
    st.sent_samples = {}                               # moteur (re)demarre : tout renvoyer
    st.sent_loops = {}
    st.sent_reverse = {}
    st.sent_fx = {}
    st.sent_fx_off = {}
    st.sent_muted = {}
    st.sent_sound_volume = {}                          # 08/12
    sync_samples(st)
    sync_sound_volumes(st, force=True)
    st.engine_synced = True
    threading.Thread(target=scan_card_types, args=(st,), daemon=True).start()


def play_note(st: State, group: str, snd: int, vel: int, note: int, gate: float = 0.0,
              chain: bool = True) -> list:
    """Joue une note : moteur interne, ou MIDI OUT si le groupe est envoye dehors (gate en s ;
    0 = note-off envoye au relachement). Puis les coupures et sons lies (DAW Pulses) : renvoie les
    sons lies tenus [(groupe, son, note)] (fin de note au relachement)."""
    if not st.sound_audible(group, snd) or not st.audible(group):   # MUTE / SOLO (son ou groupe)
        return []
    held = []
    if chain:
        for g2, s2 in st.sound_cuts.get((group, snd), []):   # ce son coupe ses « Cuts »
            SOUND.send('/fuzzy/proto/cut', s2, GROUPS.index(g2))
            for k in [k for k in st.sp_latched if k[:2] == (g2, s2)]:
                st.sp_latched.pop(k, None)
    _play_one(st, group, snd, vel, note, gate)
    if chain:
        shift = note - default_note(snd)
        for g2, s2 in st.sound_links.get((group, snd), []):  # sons lies : joues aussi
            if (g2, s2) == (group, snd) or not st.sound_audible(g2, s2) or not st.audible(g2):
                continue
            n2 = max(0, min(127, default_note(s2) + shift))
            if gate == 0 and is_loop_sp(st, g2, s2):     # son lie en Loop SP : marche / arret
                k = (g2, s2, n2)
                if k in st.sp_latched:
                    release_notes(st, g2, [(s2, st.sp_latched.pop(k))])
                else:
                    st.sp_latched[k] = n2
                    _play_one(st, g2, s2, vel, n2, -0.001)
                continue
            _play_one(st, g2, s2, vel, n2, gate)
            if gate == 0 and st.env[(g2, s2)]['mode'] != 'ONE-SHOT':
                held.append((g2, s2, n2))
    return held


def pitched(st: State, group: str, snd: int, note: int) -> int:
    """V6v6 : la note decalee par le Pitch du son (64 = 0, +-24 demi-tons), comme State::pitched
    de DAW Pulses."""
    semis = max(-24, min(24, st.params[(group, snd)][2] - 64))
    return max(0, min(127, note + semis))


def _play_one(st: State, group: str, snd: int, vel: int, note: int, gate: float) -> None:
    """Une note sur un son (moteur ou MIDI OUT), sans sons lies."""
    key, note = (group, snd, note), pitched(st, group, snd, note)   # V6v6 : Pitch du son
    if gate == 0:
        st.note_sent[key] = note                     # la fin de note visera la note jouee
    ch = st.midi['out_ch'].get(group, 0) if st.midi['out'] else 0
    if ch:
        SOUND.send('/fuzzy/proto/midi/note', ch, note, vel, int(gate * 1000))
        st.midi_out_flash = time.monotonic()
    elif st.instrument(group, snd):                  # sans instrument : rien a jouer
        env = st.env[(group, snd)]
        # AUDIO joue comme ONE-SHOT (il va au bout), AUDIO-SP comme ADSR verrouille (gate -1)
        held_mode = 1 if env['mode'] in ('ADSR', 'AUDIO-SP') else 0
        SOUND.hit(snd, vel, note, GROUPS.index(group), held_mode,
                  int(env['release']), int(gate * 1000), st.synth.get((group, snd), 0),
                  max(0, min(127, st.params[(group, snd)][1] + st.group_pan[group] - 64)),   # Pan son + groupe
                  st.poly.get((group, snd), 4))                                             # polyphonie (DAW Pulses)


def is_loop_sp(st: State, group: str, snd: int) -> bool:
    """Son en Loop SP ou Audio SP : un appui lance, un 2e arrete."""
    if st.env[(group, snd)]['mode'] == 'AUDIO-SP':   # V5f
        return True
    lp = st.loops.get((group, snd))
    return bool(lp and lp.get('on') and lp.get('sp')) and st.env[(group, snd)]['mode'] != 'ONE-SHOT'


LOOP_SP_HUE = 7                                  # V6y9 : vert de la palette NI (pad Loop SP qui tourne)


def loop_kind(st: State, g: str, snd: int) -> str:
    """V6y9 : 'LOOP' (boucle simple, bleu), 'SP' (Loop SP, vert) ou '' : comme les pads de l'appli."""
    lp = st.loops.get((g, snd))
    if any(k[0] == g and k[1] == snd for k in st.sp_latched):
        return 'SP'                                  # une boucle tourne (Audio SP compris)
    if not (lp and lp.get('on')) or st.env[(g, snd)]['mode'] == 'ONE-SHOT':
        return ''
    return 'SP' if lp.get('sp') else 'LOOP'


def stop_sp_loops(st: State) -> None:
    """Toutes les boucles Loop SP s'arretent."""
    for (g, snd, _n), note in list(st.sp_latched.items()):
        release_notes(st, g, [(snd, note)])
        for g2, s2 in st.sound_links.get((g, snd), []):
            SOUND.send('/fuzzy/proto/cut', s2, GROUPS.index(g2))
    st.sp_latched.clear()


def release_notes(st: State, group: str, notes: list) -> None:
    """Pad relache : fin des notes (MIDI OUT, et sons internes). La fin de note est envoyee
    meme en ONE-SHOT : sans effet sur un son ONE-SHOT, elle evite qu'une note reste tenue si
    le mode a change entre la frappe et le relachement."""
    ch = st.midi['out_ch'].get(group, 0) if st.midi['out'] else 0
    for snd, n in notes:
        n = st.note_sent.pop((group, snd, n), pitched(st, group, snd, n))   # V6v6 : note jouee (Pitch)
        if ch:
            SOUND.send('/fuzzy/proto/midi/off', ch, n)
        else:
            SOUND.send('/fuzzy/proto/off', snd, n, GROUPS.index(group))


def osc_parse(data: bytes):
    """Message OSC minimal : adresse + arguments i / f / s."""
    def string(i):
        j = data.index(b'\0', i)
        return data[i:j].decode('utf-8', 'replace'), (j + 4) & ~3
    addr, i = string(0)
    tags, i = string(i)
    args = []
    for t in tags[1:]:
        if t == 'i':
            args.append(struct.unpack('>i', data[i:i + 4])[0]); i += 4
        elif t == 'f':
            args.append(struct.unpack('>f', data[i:i + 4])[0]); i += 4
        elif t == 's':
            v, i = string(i); args.append(v)
        else:
            break
    return addr, args


def midi_in_note(st: State, events: queue.Queue, ch: int, note: int, vel: int) -> None:
    """Note recue en MIDI IN (sortie du fil du moteur pour les tests) : mode PADS (note 36 =
    pad 1) ou NOTES (le son choisi). V6s1b : un son avec Arp allume : a son arpege."""
    st.midi_in_flash = time.monotonic()
    m = st.midi
    if m['in_mode'] == 'OMNI':
        group = st.group
    elif 1 <= ch <= 16:
        group = GROUPS[ch - 1]
    else:
        return
    if m['notes'] == 'PADS':                    # comme les pads de DAW Pulses : note 36 = pad 1
        pad = note - 35
        if 1 <= pad <= 16:
            (st.midi_held.add if vel > 0 else st.midi_held.discard)((group, -pad))
            if vel > 0:
                notes = sound_for(st, pad)
                arp_snd = arp_target(st, st.group, notes)   # V6s1b : son avec Arp : a son arpege
                st.pad_arp[pad] = arp_snd is not None
                if arp_snd:
                    arp_press(st, ('midipad', pad), st.group, arp_snd, [(n, vel) for _, n in notes])
                    notes = []
                st.midi_pad_notes[pad] = (st.group, notes)
                for snd, n in notes:
                    v = out_vel(st, st.group, snd, vel)
                    if v and st.audible(st.group):
                        play_note(st, st.group, snd, v, n)
                events.put(('pad_on', pad, vel))
            else:
                g0, notes = st.midi_pad_notes.pop(pad, (st.group, []))
                release_notes(st, g0, notes)
                arp_release(st, ('midipad', pad))
                events.put(('pad_off', pad, 0))
        return
    (st.midi_held.add if vel > 0 else st.midi_held.discard)((group, note))
    snd = st.melodic_sound()
    arped = False
    if vel > 0 and arp_on(st, group, snd):     # V6s1b : son avec Arp : la note va a son arpege
        arp_press(st, ('midi', group, note), group, snd, [(note, vel)])
        arped = True
    elif vel > 0:                              # jouer tout de suite (comme un pad)
        v = out_vel(st, group, snd, vel)
        if v and st.audible(group):
            play_note(st, group, snd, v, note)
    elif not arp_release(st, ('midi', group, note)):
        release_notes(st, group, [(snd, note)])
    events.put(('midi_note', group, note, vel, arped))


def engine_listener(st: State, events: queue.Queue, running: threading.Event) -> None:
    """Ecoute le moteur (port 57391) : etat audio / MIDI, notes MIDI IN, horloge recue."""
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        sock.bind(('127.0.0.1', ENGINE_REPLY_PORT))
    except OSError:
        print(f'Port {ENGINE_REPLY_PORT} occupe : pas de retour du moteur (AUDIO / MIDI).')
        return
    sock.settimeout(0.2)
    while running.is_set():
        try:
            data = sock.recv(65536)
            addr, args = osc_parse(data)
        except (socket.timeout, ValueError, struct.error):
            continue
        except OSError:
            break
        if addr == '/fuzzy/proto/audio/state' and len(args) >= 9:
            first = not st.audio_state
            st.audio_state = {
                'device': args[0], 'rate': args[1], 'buffer': args[2], 'latency': args[3],
                'xruns': args[4], 'outputs': [o for o in args[5].split('\n') if o],
                'rates': [int(r) for r in args[6].split(',') if r],
                'buffers': [int(b) for b in args[7].split(',') if b],
                'inputs': [x for x in args[8].split('\n') if x],
                'cpu': args[9] if len(args) > 9 else None}
            events.put(('engine', 'first' if first else 'state'))
        elif addr == '/fuzzy/proto/midi/state' and len(args) >= 7:
            old = st.midi_state
            now = time.monotonic()
            if old and args[4] != old.get('in_count'):
                st.midi_in_flash = now
            if old and args[5] != old.get('out_count'):
                st.midi_out_flash = now
            st.midi_state = {'ins': [x for x in args[0].split('\n') if x],
                             'outs': [x for x in args[1].split('\n') if x],
                             'cur_in': args[2], 'cur_out': args[3], 'in_count': args[4],
                             'out_count': args[5], 'bpm': args[6]}
            if st.settings and st.set_tab == 'MIDI':
                events.put(('redraw',))
        elif addr == '/fuzzy/proto/sound/ended' and len(args) >= 2:   # V5f : Audio SP au bout
            g = GROUPS[args[0]] if 0 <= args[0] < len(GROUPS) else None
            if g is not None:
                for k in [k for k in st.sp_latched if k[:2] == (g, args[1])]:
                    st.sp_latched.pop(k, None)
                events.put(('redraw',))
        elif addr in ('/fuzzy/proto/fx/saved', '/fuzzy/proto/plugin/saved') and len(args) >= 4:
            # V6v1 / V6v8 : reglages d'un effet ou d'un plugin instrument ecrits
            FX_SAVED[args[2]] = bool(args[3])
            FX_SAVED_EVENT.set()
        elif addr == '/fuzzy/proto/sample/error' and args:
            st.toast = (f'Unreadable sample: {Path(args[0]).name}', time.monotonic() + 3)
            events.put(('redraw',))
        elif addr == '/fuzzy/proto/midi/in' and len(args) >= 3:
            midi_in_note(st, events, *args[:3])
        elif addr == '/fuzzy/proto/clock/in' and args:
            if st.midi['clock'] == 2:
                events.put(('clock_bpm', args[0]))
        elif addr == '/fuzzy/proto/transport/in' and args:
            if st.midi['clock'] == 2 and st.midi['transport']:
                events.put(('transport', bool(args[0])))
    sock.close()



def draw_nr_panel(st: State) -> Image.Image:
    """Menu NOTE REPEAT sur l'ecran gauche ; V6s1b : page ARP du son choisi (comme l'appli)."""
    if st.nr_page == 2:
        return draw_steps_page(st)
    if st.nr_page >= 1:
        return draw_arp_page(st)
    acc = group_rgb(st)
    img = Image.new('RGB', (W, H), (10, 10, 14))
    d = ImageDraw.Draw(img)
    header(d, '', '', acc)
    softkey(d, st, 2, 'HOLD', st.arp_hold)
    softkey(d, st, 3, 'ARP >', False)
    d.text((10, 30), ('NOTE REPEAT' if st.nr_on else 'NOTE REPEAT (off)') + ('   LOCK' if st.nr_lock else ''),
           font=font(16), fill='white')
    rate = NR_RATES[st.nr_rate][0]
    d.text((240 - d.textlength(rate, font=font(44)) / 2, 54), rate, font=font(44), fill='white')
    # petite frise : une barre par note sur un temps
    per_beat = NR_RATES[st.nr_rate][1]
    for k in range(int(round(per_beat * 2))):
        x = 40 + k * 400 / (per_beat * 2)
        d.rectangle((x, 124, x + max(3, 360 / (per_beat * 2) - 6), 136),
                    fill=acc if k % max(1, int(round(per_beat))) == 0 else shade(acc, 0.5))
    param_box(d, 0, '1 Rate', rate, acc, y=146)
    hint = ('LOCK on: NOTE REPEAT = hide menu, it keeps running' if st.nr_lock else
            'NOTE REPEAT again = stop    LOCK = keep running')
    d.text((10, 238), hint, font=font(11), fill=(150, 150, 150))
    d.text((10, 254), 'Arp sounds are not repeated    ARP > = Arp of the chosen sound',
           font=font(11), fill=(150, 150, 150))
    return img


def draw_steps_page(st: State) -> Image.Image:
    """V6s1c : page STEPS : une colonne par pas (barre = force ; gris = eteint ; sombre = hors du
    nombre de pas ; « x2 » = ratchet), le pas choisi encadre, celui qui joue souligne ; dessous :
    le detail du pas choisi (comme MainWindow::paintArpSteps)."""
    acc = group_rgb(st)
    img = Image.new('RGB', (W, H), (10, 10, 14))
    d = ImageDraw.Draw(img)
    cfg = arp_cfg(st, st.group, st.sound)
    header(d, '', '', acc)
    softkey(d, st, 0, 'PICK', 'screen_1' in st.held)   # V6s1e : tenu + pad = choisir le pas
    softkey(d, st, 1, '< ARP', False)
    softkey(d, st, 2, 'HOLD', st.arp_hold)
    softkey(d, st, 3, 'RANDOM', False)
    title = f'STEPS  SND {st.sound:02d} {st.sound_name(st.sound).upper()}'
    tail = ('  (ARP OFF)' if not cfg['on'] else '') + ('   LOCK' if st.nr_lock else '')
    f = font(16)
    while d.textlength(title + tail, font=f) > 460:
        title = title[:-2] + '.'
    d.text((10, 30), title + tail, font=f, fill='white')
    playing = arp_shown_step(st, st.group, st.sound)
    top, h = 58, 78
    for k in range(16):
        on, vel, _, _, ratchet, _ = cfg['steps'][k]
        x = k * 30 + 2
        inside = k < cfg['count']
        d.rectangle((x, top, x + 25, top + h - 1), fill=(22, 22, 26))
        bh = max(3, h * vel // 200)
        d.rectangle((x + 3, top + h - bh, x + 22, top + h - 1),
                    fill=(35, 35, 40) if not inside else acc if on else (70, 70, 80))
        if ratchet > 1:                              # V6s1e : ratchet ecrit « x2 » dans le bas de la barre (ou
            txt = f'x{ratchet}'                      # au-dessus si elle est courte) ; avant : des traits noirs
            tw = d.textlength(txt, font=font(10))    # qui la faisaient paraitre cassee
            if bh >= 14:
                d.text((x + 13 - tw / 2, top + h - 13), txt, font=font(10), fill='black')
            else:
                d.text((x + 13 - tw / 2, top + h - bh - 13), txt, font=font(10), fill=(220, 220, 230))
        if k == st.nr_step:                          # pas choisi : cadre blanc
            d.rectangle((x - 1, top - 3, x + 26, top + h + 1), outline='white', width=2)
        if k == playing:
            d.rectangle((x, top + h + 5, x + 25, top + h + 8), fill='white')
        num = str(k + 1)
        d.text((x + 13 - d.textlength(num, font=font(11)) / 2, top + h + 10), num, font=font(11),
               fill=(170, 170, 180) if inside else (60, 60, 66))
    step = cfg['steps'][_clamp(st.nr_step, 0, 15)]
    d.text((10, 170), f"STEP {st.nr_step + 1}  " + ('ON' if step[0] else 'OFF  (tap the pad: on)'),
           font=font(14), fill='white')
    for k, name in enumerate(ARP_LANES):
        x = 10 + k * 94
        d.text((x, 192), f'{k + 1} {name}', font=font(11), fill=(150, 150, 160))
        d.text((x, 207), arp_value_text(step, k), font=font(15), fill='white')
    d.text((10, 236), f"Knob 7 Steps {cfg['count']}   Knob 8 Swing {cfg['swing']}%   Shift+pad 1/2 = undo/redo",
           font=font(11), fill=(150, 150, 160))
    d.text((10, 254), 'pad=on/off  PICK+pad=choose  hold pad+knob=set  SELECT+pad=sound',
           font=font(11), fill=(120, 120, 130))
    return img                                       # pas de court message ici : il cacherait les pas


def draw_arp_page(st: State) -> Image.Image:
    """V6s1b : page ARP (Shift + NOTE REPEAT) : l'Arp du son choisi. Boutons 1 ARP ON / OFF,
    2 < REPEAT, 3 HOLD, 4 STEPS > ; encodeurs 1 vitesse, 2 sens, 3 octaves, 7 pas, 8 swing."""
    acc = group_rgb(st)
    img = Image.new('RGB', (W, H), (10, 10, 14))
    d = ImageDraw.Draw(img)
    cfg = arp_cfg(st, st.group, st.sound)
    header(d, '', '', acc)
    softkey(d, st, 0, 'ARP ON' if cfg['on'] else 'ARP OFF', cfg['on'])
    softkey(d, st, 1, '< REPEAT', False)
    softkey(d, st, 2, 'HOLD', st.arp_hold)
    softkey(d, st, 3, 'STEPS >', False)
    title = f'ARP  SND {st.sound:02d} {st.sound_name(st.sound).upper()}'
    f = font(16)
    while d.textlength(title + ('   LOCK' if st.nr_lock else ''), font=f) > 460:
        title = title[:-2] + '.'
    d.text((10, 30), title + ('   LOCK' if st.nr_lock else ''), font=f, fill='white')
    dim = not cfg['on']
    vals = [('1 Rate', NR_RATES[cfg['rate']][0]), ('2 Direction', ARP_DIRS[cfg['dir']]),
            ('3 Octaves', f"{cfg['octaves']:+d}" if cfg['octaves'] else '0')]
    for k, (name, val) in enumerate(vals):
        param_box(d, k, name, val, acc, y=56, dim=dim)
    param_box(d, 0, '7 Steps', str(cfg['count']), acc, y=148, dim=dim)
    param_box(d, 1, '8 Swing', f"{cfg['swing']}%", acc, y=148, dim=dim)
    d.text((10, 240), 'Play this sound: its notes are arpeggiated' if cfg['on'] else 'Button 1 = Arp on for this sound',
           font=font(11), fill=(150, 150, 150))
    d.text((10, 256), 'Pattern notes are never arpeggiated    Shift+pad 1/2 = undo/redo', font=font(11),
           fill=(120, 120, 130))
    toast_box(st, d, acc)
    return img


def draw_left(st: State) -> Image.Image:
    if st.nr_menu and not st.settings:
        return draw_nr_panel(st)
    if st.settings:
        return draw_settings(st, 0)
    if st.br_open:                                   # V6v
        return draw_browser(st, 0)
    if st.mixer:
        return draw_mixer(st, 0)
    if st.file_mode:
        return draw_file(st, 0)
    if st.plugin_mode:
        return draw_plugin(st, 0)
    if st.arranger_mode:
        return draw_arranger(st, 0)
    if st.scene_grid and (st.pattern_mode or st.scene_mode) and st.name_edit is None:
        return draw_scene_grid(st, 0)
    if st.pattern_mode:
        return draw_patterns(st, 0)
    if st.scene_mode:
        return draw_scenes(st, 0)
    if st.events_mode:
        return draw_events(st, 0)
    if st.tracker16:
        return draw_tracks(st, 0)
    if kb_tracker(st):                               # Keyboard / Chords : tracker a gauche
        return draw_tracks(st, st.trk_page * 8, left=True)
    acc = group_rgb(st)
    img = Image.new('RGB', (W, H), 'black')
    d = ImageDraw.Draw(img)
    info = (f'SOLO {"".join(sorted(st.solo))}  ' if st.solo else '') + \
           (f'MUTE {"".join(sorted(st.muted))}  ' if st.muted else '')
    # V6f1 : KEYBOARD / CHORDS (sans tracker a gauche) : chaque case montre la note ou l'accord du pad
    melodic = st.melodic()
    chords = st.right_view == 'chords'
    if melodic:
        title = (f'CHORDS  {st.chord_set_label()}' if chords
                 else f'KEYBOARD  {NOTES[st.root % 12]} {st.scale()[0]}')
        left_header(d, st, title[:34], f'Sound {st.sound:02d}')
    else:
        left_header(d, st, group_title(st, st.group), f'{st.bpm} BPM')      # V6v5 : sans FUZZY TURTLE
    f = font(13)
    shifted = shift_labels(st) if 'shift' in st.held else {}   # V6s1g
    for i in range(16):
        pad = 13 + i % 4 - 4 * (i // 4)            # pad 13 en haut a gauche, comme sur la Maschine
        x, y = 8 + (i % 4) * 117, 34 + (i // 4) * 34
        lit = pad in st.down or st.flash.get(pad, 0) > time.monotonic()
        chosen = pad == st.sound and 'select' in st.held   # SELECT tenu : le son choisi en blanc
        d.rectangle((x, y, x + 110, y + 28), fill='white' if chosen else shade(acc, 0.36) if lit else None,
                    outline=acc if pad == st.sound else (70, 70, 70), width=2)
        silent = not st.sound_audible(st.group, pad) or not st.instrument(st.group, pad)
        tag = ' M' if (st.group, pad) in st.sound_muted else ' S' if (st.group, pad) in st.sound_solo else ''
        # Numero du pad petit en haut a gauche ; nom du sample centre, sur toute la case
        d.text((x + 3, y + 1), f'{pad:02d}', font=font(9), fill=(60, 60, 60) if chosen else (120, 120, 130))
        sname = shifted.get(pad)                     # V6s1g : Shift tenu : sa fonction, a la place du repere ARP
        if sname:
            d.text((x + 107 - d.textlength(sname, font=font(9)), y + 1), sname, font=font(9),
                   fill=(60, 50, 20) if chosen or (melodic and lit) else (235, 190, 110))
        elif not melodic:
            right = x + 107
            if arp_cfg_on(st, st.group, pad):        # V6s1c : repere ARP, en haut a droite
                right -= d.textlength('ARP', font=font(9))
                d.text((right, y + 1), 'ARP', font=font(9), fill=(20, 20, 20) if chosen else (140, 200, 255))
                right -= 5
            lk = loop_kind(st, st.group, pad)        # V6y9 : LOOP bleu, SP vert (vif s'il tourne)
            if lk:
                running = any(k[0] == st.group and k[1] == pad for k in st.sp_latched)
                d.text((right - d.textlength(lk, font=font(9)), y + 1), lk, font=font(9),
                       fill=(20, 20, 20) if chosen else (100, 150, 255) if lk == 'LOOP'
                       else (120, 240, 150) if running else (60, 135, 80))
        if melodic:                                  # V6f1 : note (Keyboard) ou accord (Chords) du pad
            label = st.chord_label(pad) if chords else note_name(st.pad_note(pad))
            tonic = not chords and (st.pad_note(pad) - st.root) % 12 == 0
            empty = label in ('', '-') or not st.instrument(st.group, st.sound)
            label = label or '-'
            fm = font(16)
            d.rectangle((x, y, x + 110, y + 28), fill='black', outline=(70, 70, 70), width=2)   # sans le cadre du son
            while label and d.textlength(label, font=fm) > 100:
                label = label[:-1]
            if lit:                                  # tenu : la case s'allume en plein
                d.rectangle((x, y, x + 110, y + 28), fill=acc, outline=acc, width=2)
            elif tonic:
                d.rectangle((x, y, x + 110, y + 28), outline=acc, width=2)
            d.text((x + 3, y + 1), f'{pad:02d}', font=font(9),   # numero du pad, petit, en haut a gauche
                   fill=(60, 60, 60) if lit else (120, 120, 130))
            if sname:                                # V6s1g : la fonction Shift (le cadre noir l'avait effacee)
                d.text((x + 107 - d.textlength(sname, font=font(9)), y + 1), sname, font=font(9),
                       fill=(60, 50, 20) if lit else (235, 190, 110))
            box = d.textbbox((0, 0), label, font=fm)  # centre dans la case, en largeur et en hauteur
            d.text((x + 55 - (box[0] + box[2]) / 2, y + 14 - (box[1] + box[3]) / 2), label, font=fm,
                   fill='black' if lit else (80, 80, 90) if empty else acc if tonic else 'white')
            continue
        label = st.sound_name(pad)
        while label and d.textlength(label + tag, font=f) > 88:
            label = label[:-1]
        label += tag
        d.text((x + 58 - d.textlength(label, font=f) / 2, y + 8), label, font=f,
               fill='black' if chosen else (110, 110, 110) if silent else 'white')
    vals = st.params[(st.group, st.sound)]
    for i, name in enumerate(PARAMS):
        x = i * 120
        d.text((x + 10, 176), name, font=f, fill=(180, 180, 180))
        d.text((x + 82, 176), f'{vals[i]:3d}', font=f, fill='white')
        d.rectangle((x + 10, 198, x + 110, 208), outline=(90, 90, 90))
        d.rectangle((x + 10, 198, x + 10 + round(100 * vals[i] / 127), 208), fill=acc)
    d.text((10, 222), f'Sound : {st.sound:02d} {st.sound_name(st.sound)}', font=font(15), fill=acc)
    state = ('REC ' if st.recording else '') + ('PLAY' if st.playing else 'STOP')
    d.text((10, 248), f'{state}   {info}hold Shift = pad functions', font=font(12), fill=(140, 140, 140))
    toast_box(st, d, acc)                            # courts messages (octave, Shift + pad...)
    tempo_overlay(st, d)
    return img


def length_overlay(st: State, d: ImageDraw.ImageDraw) -> None:
    """Encodeur 8 tourne : grand affichage de la longueur du pattern."""
    if time.monotonic() > st.len_flash:
        return
    acc = group_rgb(st)
    d.rectangle((90, 70, 390, 200), fill=(15, 15, 20), outline=acc, width=3)
    d.text((110, 80), f'LENGTH  Pattern {st.pat_index[st.group] + 1:02d}', font=font(16), fill=acc)
    txt = f'{st.length} lines'
    d.text((240 - d.textlength(txt, font=font(36)) / 2, 112), txt, font=font(36), fill='white')
    d.text((110, 172), f'= {st.length / 16:g} bar' + ('s' if st.length > 16 else '') + ('  (Shift + encoder 8)' if st.events_mode else '  (encoder 8)'),
           font=font(13), fill=(170, 170, 170))


def length_label(st: State, d: ImageDraw.ImageDraw) -> None:
    """En bas a droite de l'ecran droit, sous l'encodeur 8 : longueur du pattern."""
    txt = f'Length {st.length}'
    d.rectangle((362, 254, W, H), fill=(12, 12, 16))
    d.text((W - 10 - d.textlength(txt, font=font(13)), 255), txt, font=font(13), fill=group_rgb(st))


def cell_shift_label(d, st: State, pad: int, x: int, y: int, dark: bool) -> None:
    """V6u1 : modes PATTERN / SCENE, Shift tenu : la fonction du pad en petit, en haut a droite de sa case."""
    name = shift_labels(st).get(pad) if 'shift' in st.held else None
    if name:
        d.text((x + 106 - d.textlength(name, font=font(9)), y + 2), name, font=font(9),
               fill=(60, 50, 20) if dark else (235, 190, 110))


def draw_patterns(st: State, half: int) -> Image.Image:
    """Mode PATTERN : a gauche les 16 patterns de la banque, a droite l'apercu du pattern."""
    acc = group_rgb(st)
    img = Image.new('RGB', (W, H), (10, 10, 14))
    d = ImageDraw.Draw(img)
    g = st.group
    cur, queued = st.pat_index[g], st.pat_queue.get(g)
    if half == 0:
        header(d, f'PATTERNS  Group {g} {st.group_names[g]}', f'Bank {st.pat_bank + 1}/{PAT_BANKS}', acc)
        for i in range(16):
            pad = 13 + i % 4 - 4 * (i // 4)            # pad 13 en haut a gauche
            idx = st.pat_bank * 16 + pad - 1
            pat = st.patterns[g][idx]
            x, y = 8 + (i % 4) * 117, 32 + (i // 4) * 52
            off = g in st.pat_off
            if idx == cur and not off:
                rounded(d, (x, y, x + 110, y + 46), fill=acc)
            elif pat:
                rounded(d, (x, y, x + 110, y + 46), fill=shade(acc, 0.3),
                        outline=acc if idx == cur else None)
            else:
                rounded(d, (x, y, x + 110, y + 46), outline=(50, 50, 60))
            if idx == queued:
                rounded(d, (x - 2, y - 2, x + 112, y + 48), outline='white', width=2)
            ink = 'black' if idx == cur and not off else ('white' if pat else (90, 90, 90))

            def centered(txt, ty, f):                  # texte centre dans la case
                d.text((x + 55 - d.textlength(txt, font=f) / 2, ty), txt, font=f, fill=ink)
            centered(f'P{idx + 1:02d}', y + 5, font(15))
            cell_shift_label(d, st, pad, x, y, idx == cur and not off)
            if pat and pat.get('name'):
                lines = name_lines(pat['name'])              # RC4b2f : 2 lignes s'il est long
                for k, line in enumerate(lines):
                    centered(line, y + (26 if len(lines) == 1 else 19 + 13 * k), font(12))
            elif pat:
                notes = sum(1 for r in range(pat['length']) for c in pat['grid'][r] if c)
                centered(f"{pat['length']} lin  {notes} n", y + 26, font(11))
            else:
                centered('empty', y + 26, font(11))
        labels = [f'Bank {st.pat_bank + 1}', '', '', '']
        for k, t in enumerate(labels):
            d.text((k * 120 + 60 - d.textlength(t, font=font(12)) / 2, 252), t, font=font(12), fill=(170, 170, 170))
        return img
    pat = st.patterns[g][cur]
    state = ('next: none' if queued == OFF else f'next: P{queued + 1:02d}' if queued is not None
             else 'NO PATTERN' if g in st.pat_off else 'playing' if st.playing else 'stopped')
    long_name = len(pat.get('name', '')) > 8         # RC4b2f : nom long : « P01 NOM » (avant les boutons 7 et 8)
    header(d, f"{'P' if long_name else 'Pattern '}{cur + 1:02d} {pat.get('name', '')}  {g}", state, acc)
    softkey(d, st, 2, 'GROUP', st.name_edit is not None and st.name_edit[0] == 'group')
    softkey(d, st, 3, 'NAME', st.name_edit is not None and st.name_edit[0] == 'pattern')
    length = pat['length']
    cw = max(3, min(28, 456 // max(1, length)))      # largeur d'une ligne dans l'apercu
    playing = play_row(st)
    for t in range(16):
        y = 34 + t * 8
        for r in range(length):
            x = 14 + r * cw
            cell = pat['grid'][r][t]
            if r == playing:
                d.rectangle((x, y, x + cw - 2, y + 6), fill=(0, 90, 60) if not cell else 'white')
            elif cell:
                d.rectangle((x, y, x + cw - 2, y + 6), fill=acc if t == st.sound - 1 else shade(acc, 0.7))
            elif r % 4 == 0:
                d.rectangle((x, y + 2, x + 1, y + 4), fill=(60, 60, 70))
    lines = ['Pad: choose (while playing: at the end of', 'the pattern).  Chosen pad again: no pattern.',
             'DUPLICATE + pad: copy here.  ERASE + pad: erase.', '< > : bank.  NAME / GROUP: names.']
    if g in st.pat_off or queued == OFF:             # le bandeau est cache par NAME
        d.text((12, 146), f'Group {g}: no pattern (silent)' if g in st.pat_off
               else f'Group {g}: no pattern at the end', font=font(13), fill=(240, 160, 30))
    for k, line in enumerate(lines):
        d.text((12, 166 + k * 18), line, font=font(13), fill=(180, 180, 180))
    d.text((12, 240), 'PATTERN again: back.', font=font(13), fill=acc)
    length_label(st, d)
    toast_box(st, d, acc)
    name_overlay(st, d)
    return img


def draw_scenes(st: State, half: int) -> Image.Image:
    """Mode SCENE : a gauche les 16 scenes de la banque, a droite le detail de la scene."""
    acc = group_rgb(st)
    img = Image.new('RGB', (W, H), (10, 10, 14))
    d = ImageDraw.Draw(img)
    cur, waiting = st.scene_current, bool(st.pat_queue)
    if half == 0:
        header(d, 'SCENES', f'Bank {st.scene_bank + 1}/{PAT_BANKS}', acc)
        for i in range(16):
            pad = 13 + i % 4 - 4 * (i // 4)            # pad 13 en haut a gauche
            idx = st.scene_bank * 16 + pad - 1
            sc = st.scenes[idx]
            x, y = 8 + (i % 4) * 117, 32 + (i // 4) * 52
            if idx == cur:
                rounded(d, (x, y, x + 110, y + 46), fill=acc)
                if waiting:
                    rounded(d, (x - 2, y - 2, x + 112, y + 48), outline='white', width=2)
            elif sc:
                rounded(d, (x, y, x + 110, y + 46), fill=shade(acc, 0.3))
            else:
                rounded(d, (x, y, x + 110, y + 46), outline=(50, 50, 60))
            ink = 'black' if idx == cur else ('white' if sc else (90, 90, 90))

            def centered(txt, ty, f):
                d.text((x + 55 - d.textlength(txt, font=f) / 2, ty), txt, font=f, fill=ink)
            centered(f'S{idx + 1:02d}' + (' LOCK' if sc and idx in st.scene_locked else '')
                     + (' FX' if sc and st.scene_fx[idx] else ''), y + 5, font(15))   # V6t : effets regles
            cell_shift_label(d, st, pad, x, y, idx == cur)
            if sc and st.scene_names[idx]:
                lines = name_lines(st.scene_names[idx])      # RC4b2f : 2 lignes s'il est long
                for k, line in enumerate(lines):
                    centered(line, y + (26 if len(lines) == 1 else 19 + 13 * k), font(12))
            elif sc:                                   # groupes dont le pattern n'est pas le 1er
                used = [f"{g}{':' if len(g) > 1 else ''}{p + 1}" for g, p in sc.items()
                        if p is not None and p != OFF and (p or (
                    st.patterns[g][p] and any(
                        c for r in st.patterns[g][p]['grid'][:st.patterns[g][p]['length']] for c in r)))]
                used += [f'{g}~' for g, p in sc.items() if p is None]      # ~ = libre
                used += [f'{g}-' for g, p in sc.items() if p == OFF]       # - = aucun pattern
                centered(' '.join(used[:4]) + (' ..' if len(used) > 4 else '') or '-', y + 26, font(11))
            else:
                centered('empty', y + 26, font(11))
        d.text((10, 252), f'Bank {st.scene_bank + 1}', font=font(12), fill=(170, 170, 170))
        return img
    header(d, fit_text(d, f'S{cur + 1:02d} {st.scene_names[cur]}', font(16), 116) if cur is not None
           else 'No scene', '', acc)   # court : FX dessous
    softkey(d, st, 1, 'FX', st.scene_fx_page)         # V6t2 : 6 : page SCENE FX
    softkey(d, st, 2, 'GRID', st.scene_grid)          # 7 : SCENE GRID (facon DAW Pulses)
    softkey(d, st, 3, 'NAME', st.name_edit is not None)
    combo = st.scenes[cur] if cur is not None and st.scenes[cur] else current_combo(st)
    for k, g in enumerate(GROUPS):                     # 16 groupes : 4 lignes de 4
        x, y = 12 + (k % 4) * 116, 32 + (k // 4) * 27
        p = combo.get(g, 0)
        color = hue_rgb(st.group_hue[g])
        if p is None:                                  # groupe libre : garde son pattern
            rounded(d, (x, y, x + 108, y + 24), outline=color, r=6)
            txt, ink = f'{g:3s}FREE', color
        elif p == OFF:                                 # aucun pattern dans cette scene
            rounded(d, (x, y, x + 108, y + 24), fill=(24, 24, 32), outline=(70, 70, 80), r=6)
            txt, ink = f'{g:3s}--', 'white'
        else:
            live = st.pat_index[g] == p and g not in st.pat_queue and g not in st.pat_off
            rounded(d, (x, y, x + 108, y + 24), fill=color if live else (24, 24, 32),
                    outline=color, width=2, r=6)
            txt, ink = f'{g:3s}P{p + 1:02d}', 'black' if live else 'white'
        d.text((x + 54 - d.textlength(txt, font=font(14)) / 2, y + 4), txt, font=font(14), fill=ink)
    d.text((12, 146), 'Choose patterns in PATTERN, save them on an empty pad.', font=font(12), fill=acc)
    # V6y : l'etat sur sa ligne (avant : cache sous la legende NAME)
    state, ink = (('SWITCHING...', (240, 160, 40)) if waiting else ('> PLAYING', (60, 220, 120)) if st.playing
                  else ('STOPPED', (150, 150, 160)))
    d.text((12, 164), state, font=font(14), fill=ink)
    lines = ['Pad: launch.  SELECT + pad: replace.  DUPLICATE + pad: copy.',
             'ERASE + pad: erase.  < > : bank.  SCENE again: back.',
             'SELECT + group: FREE (keeps its pattern) / fixed.',
             'NAME: scene name.  FX: effects of the scene.']
    for k, line in enumerate(lines):
        d.text((12, 188 + k * 20), line, font=font(12), fill=(180, 180, 180))
    toast_box(st, d, acc)
    name_overlay(st, d)
    return img


def toast_box(st: State, d: ImageDraw.ImageDraw, acc) -> None:
    """Court message (Shift + pad, DOUBLE...)."""
    if time.monotonic() < st.toast[1]:
        d.rectangle((30, 110, 450, 150), fill=(15, 15, 20), outline=acc, width=2)
        d.text((240 - d.textlength(st.toast[0], font=font(15)) / 2, 120), st.toast[0],
               font=font(15), fill='white')


def tempo_overlay(st: State, d: ImageDraw.ImageDraw) -> None:
    """TEMPO (ou VOLUME, ou TAP) tenu : grand affichage du tempo (ou d'un volume)."""
    if 'tap' in st.held:
        acc = group_rgb(st)
        d.rectangle((90, 70, 390, 200), fill=(15, 15, 20), outline=acc, width=3)
        d.text((110, 80), 'METRONOME VOLUME', font=font(16), fill=acc)
        txt = f'{st.metro_vol}'
        d.text((240 - d.textlength(txt, font=font(40)) / 2, 108), txt, font=font(40), fill='white')
        d.text((110, 172), 'hold TAP + 4D.  TAP alone: on / off', font=font(12), fill=(170, 170, 170))
        return
    if 'volume' in st.held:
        acc = group_rgb(st)
        d.rectangle((90, 70, 390, 200), fill=(15, 15, 20), outline=acc, width=3)
        d.text((110, 80), 'MASTER VOLUME', font=font(16), fill=acc)
        txt = f'{st.master}'
        d.text((240 - d.textlength(txt, font=font(40)) / 2, 108), txt, font=font(40), fill='white')
        d.text((110, 172), 'hold VOLUME + turn 4D', font=font(13), fill=(170, 170, 170))
        return
    if 'tempo' not in st.held:
        return
    acc = group_rgb(st)
    d.rectangle((90, 70, 390, 200), fill=(15, 15, 20), outline=acc, width=3)
    d.text((110, 80), 'TEMPO', font=font(16), fill=acc)
    txt = f'{st.bpm} BPM'
    d.text((240 - d.textlength(txt, font=font(40)) / 2, 108), txt, font=font(40), fill='white')
    d.text((110, 172), 'tap TEMPO  or  hold + turn 4D', font=font(13), fill=(170, 170, 170))


def step_label(st: State) -> str:
    return f'STEP {step_page(st) + 1}/{(st.length + 15) // 16}  ' if st.step_mode else ''


def play_row(st: State) -> int:
    """Ligne en train de jouer (-1 a l'arret)."""
    return (st.playhead - 1 - st.pat_start[st.group]) % st.length if st.playing else -1


def step_page(st: State) -> int:
    """Page STEP affichee : suit la lecture en Play, sinon la page du curseur."""
    if st.step_manual is not None:
        return min(st.step_manual, (st.length - 1) // 16)
    return (play_row(st) if st.playing and st.follow else st.cursor) // 16


def view_top(st: State, visible: int) -> int:
    """Premiere ligne affichee : suit la ligne qui joue pendant la lecture, sinon le curseur."""
    center = play_row(st) if st.playing and st.follow else st.cursor
    return max(0, min(center - visible // 2, st.length - visible))


def softkey(d: ImageDraw.ImageDraw, st: State, slot: int, text: str, active: bool,
            color=None) -> None:
    """Etiquette d'un bouton au-dessus de l'ecran (slot 0-3 de cet ecran), centree :
    sombre = disponible, blanche = fonction active."""
    x0 = 4 + slot * 120
    tx = x0 + 54 - d.textlength(text, font=font(16)) / 2
    if active:
        d.rectangle((x0, 3, x0 + 108, 23), fill='white')
        d.text((tx, 4), text, font=font(16), fill='black')
    else:
        d.rectangle((x0, 3, x0 + 108, 23), fill=color or shade(group_rgb(st), 0.35), outline=(20, 20, 20))
        d.text((tx, 4), text, font=font(16), fill=(235, 235, 235))


def softkey_header(d: ImageDraw.ImageDraw, st: State, right: str) -> None:
    """Bandeau de l'ecran droit : nom du mode (PAD MODE, KEYBOARD, CHORDS) et infos."""
    acc = group_rgb(st)
    header(d, {'keyboard': 'KEYBOARD', 'chords': 'CHORDS'}.get(st.right_view, 'PAD MODE'), right, acc)


def left_header(d: ImageDraw.ImageDraw, st: State, title: str, right: str) -> None:
    """Bandeau de l'ecran gauche avec l'etiquette TRACKER sous le bouton 3 ; V6v1b : le titre
    s'arrete avant la legende (KEYBOARD et CHORDS : le nom du mode est deja sur l'ecran droit)."""
    for mode in ('KEYBOARD  ', 'CHORDS  '):
        if title.startswith(mode):
            title = title[len(mode):]
    f = font(16)
    if d.textlength(title, font=f) > 232:            # legende TRACKER a partir de x = 244
        while title and d.textlength(title + '.', font=f) > 232:
            title = title[:-1]
        title = title.rstrip() + '.'
    header(d, title, right, group_rgb(st))
    softkey(d, st, 2, 'TRACKER', st.tracker16)


def draw_tracker(st: State) -> Image.Image:
    """Vue compacte (Pad Mode) : la piste du son choisi, ligne par ligne."""
    acc = group_rgb(st)
    img = Image.new('RGB', (W, H), (12, 12, 16))
    d = ImageDraw.Draw(img)
    softkey_header(d, st, step_label(st) + ('REC ' if st.recording else '')
                   + (f'Pads {shift_label(st.pad_shift)}  ' if st.pad_shift else '') + f'Trk {st.sound:02d} {st.group}')
    f = font(14)
    t = st.sound - 1
    if 'select' in st.held:                          # SELECT tenu : le son choisi en blanc
        d.rectangle((0, 29, W, 48), fill='white')
        d.text((8, 31), f'Lin  Note Vol   {st.sound:02d} {st.sound_name(st.sound)}', font=f, fill='black')
    else:
        d.text((8, 31), f'Lin  Note Vol   {st.sound_name(st.sound)}', font=f, fill=acc)
    top = view_top(st, VISIBLE)
    for k in range(min(VISIBLE, st.length)):
        r = top + k
        y = 50 + k * 18
        if r == st.cursor:
            d.rectangle((0, y - 1, W, y + 16), fill=shade(acc, 0.44) if st.recording else shade(acc, 0.28))
        elif r == play_row(st):
            d.rectangle((0, y - 1, W, y + 16), fill=(0, 60, 40))
        elif r % 4 == 0:
            d.rectangle((0, y - 1, W, y + 16), fill=(30, 30, 38))
        cell = st.grid[r][t]
        txt = f'{r:02X}   {cell_label(cell[0])}  {cell[1]:02X}' if cell else f'{r:02X}   ---  --'
        d.text((8, y), txt, font=f, fill='white' if cell else (110, 110, 110))
        if cell and cell_off(cell):                  # timing fin : < en avance, > en retard
            d.text((8 + d.textlength(txt, font=f) + 6, y), '<' if cell_off(cell) < 0 else '>',
                   font=f, fill=(150, 150, 150))
        others = sum(1 for i, c in enumerate(st.grid[r]) if c and i != t)
        if others:
            d.text((200, y), f'+{others} other track' + ('s' if others > 1 else ''),
                   font=font(12), fill=(130, 130, 130))
    labels = ['Line', 'Note', 'Volume', 'Length']
    cell = st.grid[st.cursor][t]
    values = [f'{st.cursor:02X}', cell_label(cell[0]) if cell else '---',
              f'{cell[1]:02X}' if cell else '--', f'{st.length}']
    for i in range(4):
        d.text((i * 120 + 60 - d.textlength(f'{labels[i]} {values[i]}', font=font(12)) / 2, 250), f'{labels[i]} {values[i]}', font=font(12), fill=(180, 180, 180))
    length_overlay(st, d)
    return img


TRK_ROWS, TRK_X0, TRK_W = 15, 24, 57
SHORT = ['Kick', 'Snare', 'CHH', 'OHH']


def kb_tracker(st: State) -> bool:
    """Keyboard / Chords avec TRACKER : tracker sur l'ecran gauche seulement."""
    return st.trk_left and st.right_view in ('keyboard', 'chords') and not st.tracker16 \
        and not st.mixer and not st.settings and not st.pattern_mode and not st.scene_mode


def pattern_title(st: State) -> str:
    pat = st.patterns[st.group][st.pat_index[st.group]]
    name = pat.get('name', '') if pat else ''
    return f'P{st.pat_index[st.group] + 1:02d} {name}  {st.group}' if name else \
        f'Pattern {st.pat_index[st.group] + 1:02d}  {st.group}'


def draw_tracks(st: State, first: int, left: bool | None = None) -> Image.Image:
    """Vue Tracker 16 pistes : pistes first+1 a first+8 (gauche 1-8, droite 9-16).
    left=True : dessin pour l'ecran gauche quelle que soit la page (Keyboard / Chords)."""
    left = first == 0 if left is None else left
    acc = group_rgb(st)
    img = Image.new('RGB', (W, H), (12, 12, 16))
    d = ImageDraw.Draw(img)
    rec = step_label(st) + ('REC  ' if st.recording else '')
    if left:
        pages = '  < >' if first == 8 or st.trk_left and not st.tracker16 else ''
        right = f'{rec}{first + 1}-{first + 8} < >' if pages else f'{rec}L{st.length}  {first + 1}-{first + 8}'
        left_header(d, st, pattern_title(st), right)
    else:
        softkey_header(d, st, f'{rec}9-16')
    f = font(11)
    for t in range(8):
        x = TRK_X0 + t * TRK_W
        tr = first + t
        name = SHORT[tr] if tr < 4 else note_name(default_note(tr + 1))
        sel = tr == st.sound - 1
        inv = sel and 'select' in st.held                          # SELECT tenu : en blanc
        silent = not st.sound_audible(st.group, tr + 1)            # coupee / hors solo : grisee
        fill = 'white' if inv else acc if sel else (45, 45, 50) if silent else shade(acc, 0.35)
        d.rectangle((x, 29, x + TRK_W - 3, 41), fill=fill)
        tag = st.sound_tag(tr + 1)
        d.text((x + 3, 29), f'{tr + 1:02d}' + ('' if tag else f' {name}'), font=f,
               fill='black' if sel else (120, 120, 120) if silent else 'white')
        if tag:                                      # piste coupee / en solo : M ou S a la place du nom
            d.text((x + 24, 29), 'MUTE' if tag == 'M' else 'SOLO', font=f, fill='black' if sel else
                   (230, 70, 70) if tag == 'M' else (240, 200, 40))
    # En lecture : la ligne d'infos du bas laisse la place a une 16e ligne du pattern
    rows = TRK_ROWS + 1 if st.playing else TRK_ROWS
    top = view_top(st, rows)
    playing_row = play_row(st)
    for k in range(min(rows, st.length)):
        r = top + k
        y = 45 + k * 14
        if r == st.cursor:
            d.rectangle((0, y - 1, W, y + 12), fill=(45, 45, 55))
        elif r == playing_row:
            d.rectangle((0, y - 1, W, y + 12), fill=(0, 55, 38))
        elif r % 4 == 0:
            d.rectangle((0, y - 1, W, y + 12), fill=(26, 26, 32))
        d.text((2, y), f'{r:02X}', font=f, fill=acc if r % 4 == 0 else (120, 120, 120))
        for t in range(8):
            tr = first + t
            x = TRK_X0 + t * TRK_W
            if r == st.cursor and tr == st.sound - 1:
                d.rectangle((x - 1, y - 1, x + TRK_W - 4, y + 12),
                            fill=shade(acc, 0.6 if st.recording else 0.45))
            cell = st.grid[r][tr]
            silent = not st.sound_audible(st.group, tr + 1)
            d.text((x + 3, y), f'{cell_label(cell[0])} {cell[1]:02X}' if cell else '--- --',
                   font=f, fill=((95, 95, 95) if silent else 'white') if cell else (80, 80, 80))
            if cell and cell_off(cell):              # timing fin : petit trait a gauche / a droite
                mx = x + 1 if cell_off(cell) < 0 else x + TRK_W - 5
                d.rectangle((mx, y + 3, mx + 1, y + 11), fill=(170, 170, 170))
    if not left and not st.playing:
        length_label(st, d)
    if left and not st.playing:
        cell = st.grid[st.cursor][st.sound - 1]
        info = (f'Line {st.cursor:02X}   Track {st.sound:02d}   '
                f'Note {cell_label(cell[0]) if cell else "---"}   Vol {cell[1]:02X}' if cell else
                f'Line {st.cursor:02X}   Track {st.sound:02d}   Note ---   Vol --')
        d.text((6, 256), info, font=font(11), fill=(170, 170, 170))
    if left:
        tempo_overlay(st, d)
        length_overlay(st, d)
        toast_box(st, d, acc)                        # message court (Shift + pad)
    return img


def chord_name(notes) -> str:
    pcs = sorted({n % 12 for n in notes})
    if len(pcs) == 1:
        return note_name(min(notes))
    for root in pcs:
        shape = tuple(sorted((p - root) % 12 for p in pcs))
        for tpl, suffix in CHORDS:
            if shape == tpl:
                return KEY_NAMES[root] + suffix
    return ''


WHITE = (0, 2, 4, 5, 7, 9, 11)


def draw_keyboard(st: State) -> Image.Image:
    acc = group_rgb(st)
    img = Image.new('RGB', (W, H), (12, 12, 16))
    d = ImageDraw.Draw(img)
    chords = st.right_view == 'chords'
    scale_name, scale = st.scale()
    # V6y : plus de texte a droite du bandeau (il passait sous LINK ; la gamme est deja ecrite en bas
    # de cet ecran et sur l'ecran gauche) ; bouton 8 EDIT si le son porte un plugin instrument
    softkey_header(d, st, '')
    if chords:
        d.text((130, 5), f'{st.chord_mode} {st.chord_set_label()}'[:13], font=font(14), fill='black')
        if st.chord_mode != 'HARM':
            scale = ()                             # points de gamme seulement en Harmonizer
    else:
        softkey(d, st, 1, 'PC KEYS', st.pc['keys'])     # bouton 6 : clavier de l'ordinateur
        d.text((10, 30), link_label(st), font=font(11), fill=(150, 150, 150))
    if step_label(st):
        sl = step_label(st).strip()
        d.text((W - 10 - d.textlength(sl, font=font(11)), 30), sl, font=font(11), fill=(150, 150, 150))
    if kb_plugin_key(st):
        softkey(d, st, 3, 'EDIT', False)
    low = 12 * (st.octave + 1)                     # 3 octaves a partir du C de l'octave
    high = low + 36
    notes = st.active_notes()
    # Nom de l'accord ou de la note, et fleches si une note sort de la plage
    if chords and st.last_chord_pad in st.down:    # nom exact de l'accord du Chord Set
        name = st.chord_label(st.last_chord_pad)
    else:
        name = chord_name(notes) if notes else ''
    d.text((W // 2 - d.textlength(name, font=font(26)) // 2, 34), name, font=font(26), fill=acc)
    if any(n < low for n in notes):
        d.text((8, 38), '<', font=font(24), fill=acc)
    if any(n >= high for n in notes):
        d.text((W - 22, 38), '>', font=font(24), fill=acc)

    def lit(v):                                    # orange plus ou moins vif selon la velocite
        k = 0.35 + 0.65 * v / 127
        return shade(acc, k)

    kw, top, bottom = W / 21, 76, 236
    in_scale = {(st.root + i) % 12 for i in scale}
    blacks = []
    for o in range(3):
        for wi, pc in enumerate(WHITE):
            n = low + 12 * o + pc
            x0 = round((o * 7 + wi) * kw)
            x1 = round((o * 7 + wi + 1) * kw) - 1
            d.rectangle((x0, top, x1, bottom), fill=lit(notes[n]) if n in notes else (225, 225, 225),
                        outline=(40, 40, 40))
            if pc in in_scale:
                r = 5 if pc == st.root else 3
                cx, cy = (x0 + x1) // 2, bottom - 14
                d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=(60, 60, 60))
            if pc == 0:
                d.text((x0 + 3, bottom + 4), f'C{12 * o // 12 + st.octave}', font=font(11),
                       fill=(150, 150, 150))
            if pc in (0, 2, 5, 7, 9):                  # touche noire a droite de C, D, F, G, A
                blacks.append((n + 1, round((o * 7 + wi + 1) * kw)))
    for n, xc in blacks:
        x0, x1 = xc - 8, xc + 8
        d.rectangle((x0, top, x1, top + 96), fill=lit(notes[n]) if n in notes else (20, 20, 20))
        if n % 12 in in_scale:
            r = 4 if n % 12 == st.root else 2
            d.ellipse((xc - r, top + 82 - r, xc + r, top + 82 + r), fill=(200, 200, 200))
    if chords:
        labels = [f'{st.scale()[0]}'[:14], f'Mode {st.chord_mode}', st.chord_set_label(),
                  f'Pos {st.position:+d}']
    else:
        labels = [scale_name[:14], f'Root {KEY_NAMES[st.root]}', BANKS[st.bank_idx][0],
                  f'Octave {st.octave}']
    for i, t in enumerate(labels):
        d.text((i * 120 + 60 - d.textlength(t, font=font(12)) / 2, 254), t, font=font(12), fill=(180, 180, 180))
    scale_dropdown(st, d)
    return img




def draw_right(st: State) -> Image.Image:
    if splash_on(st) and not st.settings:            # V6v5 : logo au demarrage (3 s, ou 1er geste)
        return draw_splash(st)
    img = _draw_right(st)
    if st.countin is not None:                         # decompte : 4 3 2 1
        d = ImageDraw.Draw(img)
        acc = group_rgb(st)
        n = str(max(1, 5 - st.countin[1]))
        d.rectangle((140, 50, 340, 230), fill=(15, 15, 20), outline=acc, width=3)
        d.text((240 - d.textlength(n, font=font(110)) / 2, 62), n, font=font(110), fill='white')
        d.text((240 - d.textlength('REC', font=font(14)) / 2, 206), 'REC', font=font(14), fill=(230, 60, 60))
        return img
    if st.nr_active and not st.settings:             # Note Repeat en marche : bandeau en bas a droite
        d = ImageDraw.Draw(img)
        title = f'REPEAT {NR_RATES[st.nr_rate][0]}' + (' L' if st.nr_lock else '')
        d.rectangle((W - 130, 230, W - 2, 252), fill=group_rgb(st))
        d.text((W - 122, 233), title, font=font(14), fill='black')
    return img


def _draw_right(st: State) -> Image.Image:
    if st.settings:
        return draw_settings(st, 1)
    if st.br_open:                                   # V6v
        return draw_browser(st, 1)
    if st.mixer:
        return draw_mixer(st, 1)
    if st.file_mode:
        return draw_file(st, 1)
    if st.plugin_mode:
        return draw_plugin(st, 1)
    if st.arranger_mode:
        return draw_arranger(st, 1)
    if st.scene_mode and st.scene_fx_page and st.name_edit is None:   # V6t2 : page SCENE FX
        return draw_scene_fx(st)
    if st.scene_grid and (st.pattern_mode or st.scene_mode) and st.name_edit is None:
        return draw_scene_grid(st, 1)
    if st.pattern_mode:
        return draw_patterns(st, 1)
    if st.scene_mode:
        return draw_scenes(st, 1)
    if st.events_mode:
        return draw_events(st, 1)
    if st.tracker16:
        return draw_tracks(st, 8)
    if st.right_view == 'chords':
        img = draw_keyboard(st) if st.chord_keyboard else draw_chords(st)
        return link_overlay(st, img)
    if st.right_view == 'keyboard':
        return link_overlay(st, draw_keyboard(st))
    return draw_keyboard(st) if st.right_view == 'keyboard' else draw_tracker(st)


def rounded(d, box, fill=None, outline=None, width=1, r=8):
    d.rounded_rectangle(box, radius=r, fill=fill, outline=outline, width=width)


def draw_chords(st: State) -> Image.Image:
    """Mode CHORDS : grille 4 x 4 disposee comme les pads (pad 1 en bas a gauche)."""
    acc = group_rgb(st)
    img = Image.new('RGB', (W, H), (10, 10, 14))
    d = ImageDraw.Draw(img)
    header(d, 'CHORDS', '', acc)
    d.text((130, 5), f'{st.chord_mode} {st.chord_set_label()}'[:13], font=font(14), fill='black')
    if st.chord_mode == 'USER':
        softkey(d, st, 3, 'EDIT', st.user_edit)
    elif kb_plugin_key(st):                           # V6y : EDIT du plugin du son
        softkey(d, st, 3, 'EDIT', False)
    if st.user_edit:
        return draw_user_edit(st, img, d)
    hints = {13: 'Shift Root-', 14: 'Shift Root+', 15: 'Shift Oct-', 16: 'Shift Oct+'}
    cw, ch, top = 117, 50, 30
    for pad in range(1, 17):
        col, row = (pad - 1) % 4, 3 - (pad - 1) // 4      # pad 1 en bas a gauche
        x, y = 4 + col * cw, top + row * ch
        box = (x, y, x + cw - 6, y + ch - 5)
        if st.chord_mode != 'HARM' and pad > 12:          # rangee du haut : fonctions Shift
            rounded(d, box, outline=(45, 45, 52))
            tw = d.textlength(hints[pad], font=font(12))
            d.text((x + (cw - 6) / 2 - tw / 2, y + 17), hints[pad], font=font(12), fill=(100, 100, 112))
            continue
        label = st.chord_label(pad)
        playing = pad in st.down
        if playing:
            rounded(d, box, fill=acc)
        else:
            rounded(d, box, fill=(26, 26, 34), outline=shade(acc, 0.55), width=1)
            d.rectangle((x + 1, y + 1, x + 4, y + ch - 7), fill=shade(acc, 0.8))   # liseret
        ink = 'black' if playing else 'white'
        d.text((x + 10, y + 3), f'{pad}', font=font(11), fill='black' if playing else (130, 130, 140))
        text = label[:9]
        tw = d.textlength(text, font=font(18))
        d.text((x + (cw - 6) / 2 - tw / 2, y + 18), text, font=font(18), fill=ink)
    labels = [f'{st.scale()[0]}'[:14], f'Mode {st.chord_mode}', st.chord_set_label(),
              f'Pos {st.position:+d}']
    for k, t in enumerate(labels):
        d.text((k * 120 + 60 - d.textlength(t, font=font(12)) / 2, 254), t, font=font(12), fill=(180, 180, 180))
    scale_dropdown(st, d)
    return img


def link_label(st: State) -> str:
    if not st.linked:
        return f'Key: group {st.group} only'
    if len(st.linked) == len(GROUPS):
        return 'Key: all groups'
    return 'Key: ' + ' '.join(sorted(st.linked))


def link_overlay(st: State, img: Image.Image) -> Image.Image:
    """Etiquette LINK sous le bouton 7 ; en mode LINK, panneau de choix des groupes."""
    d = ImageDraw.Draw(img)
    softkey(d, st, 2, 'LINK', st.link_edit)
    if not st.link_edit:
        return img
    acc = group_rgb(st)
    rounded(d, (40, 40, 440, 230), fill=(14, 14, 20), outline=acc, width=2)
    d.text((60, 50), 'LINK KEY (root, octave, scale)', font=font(15), fill=acc)
    for i, g in enumerate(bank_groups(st)):
        x, y = 60 + (i % 4) * 92, 82 + (i // 4) * 46
        on = g in st.linked or (g == st.group and st.linked)
        rounded(d, (x, y, x + 80, y + 36), fill=hue_rgb(st.group_hue[g]) if on else (30, 30, 38),
                outline=hue_rgb(st.group_hue[g]))
        d.text((x + 40 - d.textlength(g, font=font(16)) / 2, y + 9), g, font=font(16),
               fill='black' if on else 'white')
    d.text((60, 178), 'Group buttons: link / unlink', font=font(12), fill=(170, 170, 170))
    d.text((60, 196), 'Shift + 7: all / none     7: done', font=font(12), fill=(170, 170, 170))
    return img


def draw_user_edit(st: State, img, d) -> Image.Image:
    """USER > EDIT : les 16 pads = 16 demi-tons a partir du root ; on allume / eteint les notes."""
    acc = group_rgb(st)
    chord = st.user_chords[st.user_bank][st.user_slot - 1]
    d.text((10, 34), f'EDIT  User {st.user_bank + 1}', font=font(15), fill=acc)
    d.text((10, 54), f'Pad {st.user_slot}', font=font(15), fill=acc)
    name = chord_name([12 * (st.octave + 1) + st.root + i for i in chord]) if chord else '(empty)'
    d.text((10, 78), name, font=font(24), fill='white')
    for pad in range(1, 17):
        col, row = (pad - 1) % 4, 3 - (pad - 1) // 4
        x, y = 250 + col * 57, 32 + row * 54
        on = (pad - 1) in chord
        rounded(d, (x, y, x + 50, y + 44), fill=acc if on else (26, 26, 34), outline=shade(acc, 0.5))
        d.text((x + 6, y + 14), NOTES[(st.root + pad - 1) % 12], font=font(15),
               fill='black' if on else (200, 200, 200))
    for k, line in enumerate(('Pads = root + 0..15', 'Tap = add / remove', 'Button 8 = done')):
        d.text((10, 150 + k * 20), line, font=font(12), fill=(160, 160, 160))
    return img


def scale_dropdown(st: State, d: ImageDraw.ImageDraw) -> None:
    """Liste des gammes en arborescence : intitules de categories (non selectionnables) et
    gammes ; la gamme en surbrillance s'applique apres 1,5 s sans mouvement (ou clic 4D)."""
    if not st.pending_scale:
        return
    acc = group_rgb(st)
    rows = []                                          # ('cat', nom) ou ('scale', b, t)
    for b, (bank, scales) in enumerate(BANKS):
        rows.append(('cat', bank))
        rows += [('scale', b, t) for t in range(len(scales))]
    sel = rows.index(('scale',) + tuple(st.pending_scale))
    rounded(d, (60, 30, 420, 248), fill=(14, 14, 20), outline=acc, width=2)
    left = max(0, st.scale_deadline - time.monotonic())
    d.text((76, 36), 'SCALE', font=font(15), fill=acc)
    d.text((300, 38), f'apply in {left:.1f}s', font=font(11), fill=(150, 150, 150))
    first = max(0, min(sel - 4, len(rows) - 9))
    for k, row in enumerate(rows[first:first + 9]):
        y = 58 + k * 20
        if row[0] == 'cat':
            d.text((72, y), row[1].upper(), font=font(13), fill=acc)
            d.line((72 + d.textlength(row[1].upper(), font=font(13)) + 6, y + 9, 410, y + 9),
                   fill=shade(acc, 0.5))
            continue
        b, t = row[1], row[2]
        if (b, t) == tuple(st.pending_scale):
            d.rectangle((84, y - 1, 414, y + 17), fill=acc)
        current = (b, t) == (st.bank_idx, st.type_idx)
        d.text((92, y), ('* ' if current else '  ') + BANKS[b][1][t][0], font=font(14),
               fill='black' if (b, t) == tuple(st.pending_scale) else 'white')


# --- Logique -------------------------------------------------------------------
def step_of_pad(pad: int) -> int:
    """Mode STEP : pas 1-4 sur la rangee du haut (pads 13-16), comme sur Maschine."""
    return (3 - (pad - 1) // 4) * 4 + (pad - 1) % 4


def step_note(st: State) -> int:
    """Note posee en STEP : hauteur du son en Pad Mode, root de la gamme en Keyboard."""
    if st.right_view == 'chords':
        return st.chord_notes(1)
    return st.pad_note(1) if st.right_view == 'keyboard' else default_note(st.sound)


def step_row(st: State, pad: int) -> int:
    return step_page(st) * 16 + step_of_pad(pad)         # page de 16 pas (suit la lecture)


def sound_for(st: State, pad: int) -> list:
    """Les notes a jouer tout de suite pour un pad frappe : [(son, note), ...]."""
    if st.nr_menu and st.nr_page == 2 and not st.settings:
        return []                          # V6s1c : page STEPS : les pads sont les 16 pas
    if ('shift' in st.held or st.pattern_mode or st.scene_mode
            or (st.arranger_mode and 'select' in st.held)        # ARRANGER : SELECT + pad = scene
            or ({'mute', 'solo'} & st.held)                      # MUTE / SOLO + pad : rien ne joue
            or (sound_tools_on(st) and 'erase' in st.held)       # V6v7 : ERASE + pad : supprimer
            or (st.plugin_mode and 'select' in st.held)
            or st.settings and st.set_tab in ('COLORS', 'STATUS', 'ABOUT')):
        return []                          # AUDIO / MIDI : les pads jouent (tester la sortie)
    if 'select' in st.held and not (st.pattern_mode or st.scene_mode or st.file_mode
                                    or st.plugin_mode):
        return []                          # SELECT + pad : on choisit le son, rien ne joue
    if st.step_mode:                       # sans REC : on ecoute le son ; avec REC : seulement
        if not st.recording or st.grid[step_row(st, pad)][st.sound - 1] is None:   # en ajoutant
            return [(st.sound, n) for n in cell_notes(step_note(st))]
        return []
    if st.right_view == 'chords' and st.user_edit:
        return [(st.sound, 12 * (st.octave + 1) + st.root + pad - 1)]
    if st.right_view == 'chords':
        return [(st.sound, n) for n in st.chord_notes(pad)]
    if st.right_view == 'keyboard':
        return [(st.sound, st.pad_note(pad))]
    return [(pad, pad_mode_note(st, pad))]


SHIFT_NAMES = {1: 'UNDO', 2: 'REDO', 3: 'UNDO', 4: 'REDO', 5: 'QUANT', 6: 'Q 50%', 7: 'NUDGE <',
               8: 'NUDGE >', 9: 'CLEAR', 11: 'COPY', 12: 'PASTE', 13: '-1 ST', 14: '+1 ST', 15: '-1 OCT',
               16: '+1 OCT'}


def shift_labels(st: State) -> dict:
    """V6s1g : fonction Shift de chaque pad dans le mode en cours (petite etiquette en haut a droite
    des cases de l'ecran gauche, tant que Shift est tenu). Pad 10 : aucune."""
    if st.nr_menu and st.nr_page >= 1:
        return {p: SHIFT_NAMES[p] for p in (1, 2, 3, 4)}
    if st.settings:
        return {}
    if st.mixer and st.mix_fx:                        # V6x : fonctions des effets
        return {} if st.fxl is not None else dict(FX_SHIFT_NAMES)
    if st.pattern_mode:                               # V6u1 : pattern_function (7, 8, 10 : rien)
        return {p: SHIFT_NAMES[p] for p in (1, 2, 3, 4, 5, 6, 9, 11, 12, 13, 14, 15, 16)}
    if st.scene_mode:                                 # V6u1 : scene_function
        return {**{p: SHIFT_NAMES[p] for p in (9, 11, 12)}, 16: scene_lock_label(st)}   # V6y6
    if st.br_open or st.plugin_mode:                  # V6v7 : fonctions des sons
        return dict(SOUND_SHIFT_NAMES)
    if st.arranger_mode or st.file_mode:
        return {}
    if st.step_mode:
        return {p: SHIFT_NAMES[p] if p <= 4 else 'TRACK' for p in range(1, 17)}
    names = dict(SHIFT_NAMES)
    if st.melodic():
        names.update({13: 'ROOT -', 14: 'ROOT +', 15: 'OCT -', 16: 'OCT +'})
    elif st.playing and not st.events_mode:           # Pad mode en lecture : transposer les pads (lot 6)
        names.update({13: 'PADS -1', 14: 'PADS +1', 15: 'PADS -12', 16: 'PADS +12'})
    return names


def shift_label(n: int) -> str:
    """Transposition lisible : 12 -> 'Oct +1', 14 -> 'Oct +1 +2', -3 -> '-3'."""
    octs = int(n / 12)
    rest = n - 12 * octs
    return ' '.join(([f'Oct {octs:+d}'] if octs else []) + ([f'{rest:+d}'] if rest else [])) or '0'


def pad_mode_note(st: State, pad: int) -> int:
    """Note d'un pad en Pad mode, avec le decalage du groupe (lot 6 : < >, Shift + < >, ou
    Shift + 13-16 en lecture) ; un sample simple ou la batterie de synthese ne sont pas decales."""
    if not st.follows_pad_shift(st.group, pad):
        return default_note(pad)
    return max(0, min(127, default_note(pad) + st.pad_shift))


def snapshot(st: State, coalesce: bool = False) -> None:
    """Memorise le pattern avant une modification (pour Undo). coalesce : les reglages
    a l'encodeur tres rapproches ne comptent que pour une seule etape."""
    now = time.monotonic()
    if coalesce and now - st.last_undo_push < 0.8:
        st.last_undo_push = now
        return
    st.last_undo_push = now
    st.undo_stack.append((st.group, st.pat_index[st.group], [row[:] for row in st.grid], st.length))
    del st.undo_stack[:-100]                     # 100 etapes maximum
    st.redo_stack.clear()


def undo(st: State, redo: bool = False) -> None:
    src, dst = (st.redo_stack, st.undo_stack) if redo else (st.undo_stack, st.redo_stack)
    if not src:
        return
    group, idx, grid, length = src.pop()
    pattern = st.patterns[group][idx]
    if pattern is None:                              # pattern efface depuis : on le recree
        pattern = st.patterns[group][idx] = {'grid': grid, 'length': length, 'name': ''}
    dst.append((group, idx, [row[:] for row in pattern['grid']], pattern['length']))
    pattern['grid'], pattern['length'] = grid, length     # la longueur aussi (DOUBLE, Paste)
    if st.pat_index[group] == idx:
        st.grids[group] = grid


def quantize(grid, rows, tracks, amount: float) -> int:
    """Rapproche les notes de leur ligne : 1.0 = pile sur la ligne, 0.5 = a mi-chemin.
    Renvoie le nombre de notes deplacees."""
    moved = 0
    for r in rows:
        for t in tracks:
            cell = grid[r][t]
            if cell and cell_off(cell):
                off = 0 if amount >= 1 else int(cell_off(cell) * (1 - amount))
                grid[r][t] = with_off(cell, off)
                moved += 1
    return moved


def track_function(st: State, pad: int) -> None:
    """Vue TRACKER, a l'arret : Shift + pad = fonction ecrite sous le pad (MK3).
    1er appui : la note du curseur ; 2e appui rapide (moins d'1 s) : toute la piste."""
    t, rows = st.sound - 1, st.length
    name = f'Track {st.sound:02d}'
    now = time.monotonic()
    if pad in (5, 6):                                # Quantize 100 % / 50 % : vers la ligne
        last = st.last_fn
        whole = bool(last and last[0] == pad and now - last[1] < 1.0 and last[3] == t)
        rows_q = range(rows) if whole else [st.cursor]
        if not whole:
            snapshot(st)                             # Shift + pad 1 : annuler
        moved = quantize(st.grid, rows_q, [t], 1.0 if pad == 5 else 0.5)
        what = name if whole else f'Note line {st.cursor:02X}'
        st.toast = (f"{what} quantized {'100' if pad == 5 else '50'}%"
                    + ('' if moved else ' (already on the grid)'), now + 2)
        st.last_fn = None if whole else (pad, now, None, t, None)
        return
    if pad in (7, 8):                                # Nudge < / > : d'une ligne
        d = -1 if pad == 7 else 1
        last = st.last_fn
        if last and last[0] == pad and now - last[1] < 1.0 and last[3] == t:
            if last[4] is not None:                  # 2e appui : on defait le 1er deplacement
                back = st.cursor - d
                st.grid[back][t], st.grid[st.cursor][t] = st.grid[st.cursor][t], None
                st.cursor = back
            col = [st.grid[r][t] for r in range(rows)]   # puis toute la piste tourne
            for r in range(rows):
                st.grid[r][t] = col[(r - d) % rows]
            st.last_fn = None
            st.toast = (f"{name} nudged {'<' if d < 0 else '>'}", now + 2)
            return
        snapshot(st)                                 # Shift + pad 1 : annuler
        to = st.cursor + d
        moved = 0 <= to < rows and st.grid[st.cursor][t] and not st.grid[to][t]
        if moved:
            st.grid[to][t], st.grid[st.cursor][t] = st.grid[st.cursor][t], None
            st.cursor = to
        st.last_fn = (pad, now, st.cursor, t, True if moved else None)
        st.toast = ((f"Note nudged {'<' if d < 0 else '>'}" if moved else 'Nudge: no note here, or no room')
                    + '  - again: whole track', now + 2)
        return
    if pad == 12:                                    # Paste : colle ce qui a ete copie
        if not st.clipboard:
            st.toast = ('Nothing to paste (Shift + pad 11 = copy)', now + 2)
            return
        snapshot(st)
        if st.clipboard[0] == 'note':                # la note, a la ligne du curseur
            st.grid[st.cursor][t] = st.clipboard[1]
            st.toast = (f'Note pasted line {st.cursor:02X}', now + 2)
            st.cursor = min(rows - 1, st.cursor + 1) # pret pour coller a la ligne suivante
        else:                                        # toute la piste
            cells = st.clipboard[1]
            for r in range(min(rows, len(cells))):
                st.grid[r][t] = cells[r]
            st.toast = (f'Track pasted into {name}', now + 2)
        return
    last = st.last_fn                                # (pad, heure, ligne, piste, case d'avant)
    whole = last is not None and last[0] == pad and now - last[1] < 1.0 \
        and last[2] == st.cursor and last[3] == t
    if whole:                                        # 2e appui : on annule l'effet sur la note
        st.grid[st.cursor][t] = last[4]              # puis on l'applique a toute la piste
        st.last_fn = None
    else:
        st.last_fn = (pad, now, st.cursor, t, st.grid[st.cursor][t])
    rows_hit = range(rows) if whole else (st.cursor,)
    hint = '' if whole else '  - again: whole track'
    if pad == 11:                                    # Copy
        if whole:
            st.clipboard = ('track', [st.grid[r][t] for r in range(rows)])
            st.toast = (f'{name} copied ({rows} lines)', now + 2)
        else:
            cell = st.grid[st.cursor][t]
            st.clipboard = ('note', cell)
            st.toast = (f'Note copied ({cell_label(cell[0]).strip() if cell else "empty"}){hint}', now + 2)
        return
    if not whole:
        snapshot(st)                                 # Shift + pad 1 : annuler
    if pad == 9:                                     # Clear
        for r in rows_hit:
            st.grid[r][t] = None
        msg = f'{name} cleared' if whole else f'Note cleared{hint}'
    else:                                            # 13 / 14 demi-ton, 15 / 16 octave
        n = {13: -1, 14: 1, 15: -12, 16: 12}[pad]
        for r in rows_hit:
            cell = st.grid[r][t]
            if cell:
                notes = tuple(max(0, min(127, x + n)) for x in cell_notes(cell[0]))
                st.grid[r][t] = (notes if len(notes) > 1 else notes[0],) + tuple(cell[1:])
        amount = (f"Oct {'+' if n > 0 else '-'}1" if abs(n) == 12
                  else f"{'+' if n > 0 else ''}{n} semitone")
        msg = f'{name} {amount}' if whole else f'Note {amount}{hint}'
    st.toast = (msg, now + 2)


DRAG_HOLD = 0.4                                  # appui long sur la molette 4D (secondes)
DOUBLE_CLICK = 0.4                               # double appui rapide (secondes)


def edit4d_ok(st: State) -> bool:
    """Gestes d'edition a la molette 4D : TRACKER / EVENTS, a l'arret, hors menus."""
    return (not st.playing and not st.settings and not st.mixer and not st.file_mode
            and not st.arranger_mode and not st.pattern_mode and not st.scene_mode
            and not st.plugin_mode and (st.tracker16 or kb_tracker(st) or st.events_mode))


def drag_turn(st: State, delta: int) -> bool:
    """Molette tournee pendant l'appui. Retourne True si le geste glisser est en cours."""
    d = st.drag
    if not d:
        return False
    if not d['active']:
        if time.monotonic() - d['t0'] < DRAG_HOLD or not d['cell']:
            return False                             # appui court : la molette bouge le curseur
        d['active'] = True                           # appui long sur une note : on la prend
        d['copy'] = d['copy'] or 'shift' in st.held
        d['col'] = [st.grid[r][d['track']] for r in range(st.length)]
        snapshot(st)                                 # Shift + pad 1 : annuler
    t, col = d['track'], d['col']
    st.cursor = max(0, min(st.length - 1, st.cursor + delta))
    for r in range(st.length):                       # apercu : la colonne d'origine...
        st.grid[r][t] = col[r]
    if not d['copy']:
        st.grid[d['row']][t] = None                  # ...sans la note (deplacer)
    st.grid[st.cursor][t] = d['cell']                # ...et la note sous le curseur
    if st.events_mode:
        pr_follow_pitch(st)
    st.toast = (f"{'Copy' if d['copy'] else 'Move'} to line {st.cursor:02X}  - release to drop",
                time.monotonic() + 2)
    return True


def drag_release(st: State) -> None:
    """Molette relachee : deposer la note, ou compter un clic (double appui = couper / coller)."""
    d, st.drag = st.drag, None
    now = time.monotonic()
    if not d:
        return
    if d['active']:                                  # fin du glisser : la note reste ou elle est
        t = d['track']
        if st.cursor == d['row'] and not d['copy']:
            st.toast = ('Note not moved', now + 2)
        else:
            replaced = d['col'][st.cursor] is not None and st.cursor != d['row']
            st.toast = (f"Note {'copied' if d['copy'] else 'moved'} to line {st.cursor:02X}"
                        + ('  (replaced a note)' if replaced else ''), now + 2)
        st.last_click = None
        return
    if now - d['t0'] >= DRAG_HOLD:                   # appui long sans rotation : rien
        st.last_click = None
        return
    t, row = st.sound - 1, st.cursor
    last = st.last_click
    if not (last and now - last[0] < DOUBLE_CLICK and last[1] == row and last[2] == t):
        st.last_click = (now, row, t)                # 1er clic : on attend le 2e
        return
    st.last_click = None                             # double appui
    cell = st.grid[row][t]
    if cell:                                         # sur une note : couper
        snapshot(st)
        st.clipboard = ('note', cell)
        st.grid[row][t] = None
        st.toast = ('Note cut  - double press on an empty line: paste', now + 2)
    elif st.clipboard and st.clipboard[0] == 'note' and st.clipboard[1]:
        snapshot(st)                                 # sur une ligne vide : coller
        st.grid[row][t] = st.clipboard[1]
        st.toast = (f'Note pasted line {row:02X}', now + 2)
    else:
        st.toast = ('Nothing to paste (double press on a note = cut)', now + 2)


TIMING = 24                                      # decalage fin : 24 crans par ligne


def cell_len(cell) -> int:
    """Duree d'une note en lignes (case : (note, velocite[, duree[, decalage]]))."""
    return cell[2] if cell and len(cell) > 2 else 1


def cell_off(cell) -> int:
    """Decalage fin de la note par rapport a sa ligne, en 1/24 de ligne (-12 a +12)."""
    return cell[3] if cell and len(cell) > 3 else 0


def make_cell(note, vel: int, length: int = 1, off: int = 0):
    """Case la plus courte possible : (note, vel), + duree si > 1, + decalage s'il existe."""
    if off:
        return (note, vel, max(1, length), off)
    return (note, vel) if length <= 1 else (note, vel, length)


def with_len(cell, length: int):
    return make_cell(cell[0], cell[1], length, cell_off(cell))


def with_off(cell, off: int):
    return make_cell(cell[0], cell[1], cell_len(cell), max(-TIMING // 2, min(TIMING // 2, off)))


def record(st: State, track: int, note, vel: int, pad: int | None = None) -> None:
    """Ecrit une note sur une piste : a la ligne qui joue (lecture) ou a la ligne du curseur.
    En lecture, avec le pad : sa duree sera celle de l'appui (fixee au relachement)."""
    snapshot(st, coalesce=st.playing)
    if st.playing:
        row = play_row(st)
        dur = 60 / st.bpm / 4
        frac = (time.monotonic() - (st.next_row_time - dur)) / dur   # position dans la ligne (0-1)
        off = round(max(0.0, min(1.0, frac)) * TIMING)
        if off > TIMING // 2:                        # 2e moitie de la ligne : ligne suivante, en avance
            row, off = (row + 1) % st.length, off - TIMING
        st.grid[row][track - 1] = make_cell(note, vel, 1, off)
        if pad is not None:
            st.rec_open[pad] = (row, track - 1, st.playhead, st.grid)
    else:
        st.grid[st.cursor][track - 1] = (note, vel)
        st.advance_on_release = True                 # avancer quand tous les pads sont relaches


def handle(st: State, ev: tuple) -> None:
    if ev[0] in ('pad_on', 'button', 'knob', 'jog'):  # V6v5 : le 1er geste efface le logo
        st.splash_until = 0.0
    _handle(st, ev)
    browser_follow(st)                               # V6v : autre mode ouvert, autre son vise
    fx_follow(st)                                    # V6v1 : liste des effets, page MASTER, REMOVE


def _handle(st: State, ev: tuple) -> None:
    kind = ev[0]
    if kind == 'pad_on':
        pad, vel = ev[1], ev[2]
        st.down.add(pad)
        keyboard = st.melodic()                      # Keyboard ou Chords
        if st.settings:                              # SETTINGS > COLORS
            if st.set_confirm or st.set_tab != 'COLORS':
                return
            if st.set_target == 'GROUP':
                st.group_hue[st.group] = pad - 1     # pad n = teinte n
            elif 'shift' in st.held:
                st.pad_hue.pop((st.group, pad), None)   # retour a la couleur du groupe
            else:
                st.set_selected ^= {pad}
            return
        if sound_tools_on(st) and 'erase' in st.held:   # V6v7 : ERASE + pad (2 fois) : supprimer le son
            erase_pad(st, pad)
            return
        if sound_tools_on(st) and 'shift' in st.held:   # V6v7 : UNDO / REDO / COPY / PASTE des sons
            sound_shift_pad(st, pad)
            return
        if st.mixer and st.mix_fx and 'shift' in st.held:   # V6x : UNDO / REDO / COPY / PASTE des effets
            fx_shift_pad(st, pad)
            return
        if st.nr_menu and st.nr_page >= 1:           # V6s1c : pages ARP et STEPS
            if 'shift' in st.held:                   # V6s1g : Shift + pad 1 / 3 annuler, 2 / 4 refaire l'Arp ;
                if pad <= 4:                         # les autres Shift + pad ne font rien sur ces pages
                    arp_undo(st, redo=pad in (2, 4))
                return
            if st.nr_page == 2 and 'select' in st.held:   # V6s1e : SELECT + pad = choisir le son (partout)
                st.sound = pad
                st.toast = (f'SOUND {pad:02d} : {st.sound_name(pad)}', time.monotonic() + 1.5)
                return
            if st.nr_page == 2:                      # STEPS : un pad = un pas (pas de son, pas de REC) ;
                nr_step_pad(st, pad, True, pick='screen_1' in st.held)   # V6s1e : PICK tenu : choisir
                return
        if ({'mute', 'solo'} & st.held) and not (st.pattern_mode or st.scene_mode):
            key = (st.group, pad)                    # MUTE / SOLO + pad : le son du pad dans le groupe
            now = time.monotonic()
            shown = (st.plugin_mode or st.mixer or st.tracker16 or kb_tracker(st)
                     or (not st.melodic() and not st.step_mode))     # l'ecran montre deja l'etat
            if 'mute' in st.held:
                st.sound_muted ^= {key}
                sync_mutes(st)                       # V5i : coupe aussi ce qui joue deja
                msg = f"Sound {pad:02d} {st.sound_name(pad)} " + ('muted' if key in st.sound_muted else 'on')
            else:
                st.sound_solo ^= {key}
                sync_mutes(st)
                solo = sorted(k[1] for k in st.sound_solo if k[0] == st.group)
                msg = ('Solo: ' + ', '.join(f'{k:02d}' for k in solo)) if solo else 'Solo off'
            if not shown:
                st.toast = (msg, now + 2)
            return
        if ('duplicate' in st.held and 'shift' not in st.held
                and not (st.pattern_mode or st.scene_mode or st.arranger_mode or st.file_mode)):
            duplicate_pad(st, pad)                   # DUPLICATE + pad (source) + pad (cible) : copier le son
            return
        if st.file_mode:                             # FILE : les pads jouent, sans rien modifier
            if st.right_view == 'chords' and not st.step_mode:
                notes = st.chord_notes(pad)
                if notes:
                    st.held_notes[pad] = [(n, vel) for n in notes]
            elif st.right_view == 'keyboard' and not st.step_mode:
                st.held_notes[pad] = [(st.pad_note(pad), vel)]
            return
        if st.arranger_mode and 'select' in st.held:  # ARRANGER : SELECT + pad = ajouter la scene
            arranger_pad(st, pad)                    # (pad seul : le son joue, comme ailleurs)
            return
        if st.plugin_mode:                           # PLUG-IN : choisir le son / la selection
            if 'select' in st.held:
                if not st.plugin_sel:
                    st.plugin_sel.add(st.sound)
                st.plugin_sel ^= {pad}
            else:
                st.plugin_sel.clear()
            st.sound = pad
            return
        grid_plain = st.scene_grid and not ({'shift', 'erase', 'duplicate', 'select'} & st.held)
        if st.pattern_mode and grid_plain:           # SCENE GRID : le pattern entre / sort de la scene
            grid_pattern_pad(st, pad)
            return
        if st.scene_mode and grid_plain:             # SCENE GRID : choisir (et lancer) la scene
            grid_scene_pad(st, pad)
            return
        if st.pattern_mode:                          # PATTERN : pads = patterns
            pattern_pad(st, pad, vel)
            return
        if st.scene_mode:                            # SCENE : pads = scenes
            scene_pad(st, pad)
            return
        if st.right_view == 'chords' and st.user_edit:   # EDIT USER : pads = 16 demi-tons
            chord = set(st.user_chords[st.user_bank][st.user_slot - 1])
            chord ^= {pad - 1}
            st.user_chords[st.user_bank][st.user_slot - 1] = tuple(sorted(chord))
            return
        if 'select' in st.held and st.right_view in ('tracker', 'keyboard', 'chords') and not (
                st.pattern_mode or st.scene_mode or st.file_mode or st.arranger_mode or st.plugin_mode):
            st.sound = pad                           # SELECT + pad : choisir le son (sans jouer)
            st.trk_page = (pad - 1) // 8
            return
        if st.step_mode and 'select' in st.held:     # STEP : SELECT + pad = choisir le son du pad
            st.sound = pad
            return
        if 'shift' in st.held and pad in (1, 2, 3, 4):   # Shift + pad 1 / 3 : Undo ; 2 / 4 : Redo
            undo(st, redo=pad in (2, 4))
            return
        if st.step_mode:
            if 'shift' in st.held:                   # Shift + pad : choisir la piste
                st.sound = pad
                return
            if not st.recording:                     # sans REC : on ecoute, rien n'est modifie
                return
            r, t = step_row(st, pad), st.sound - 1   # pad = un pas : ajouter / enlever la note
            snapshot(st)
            st.grid[r][t] = None if st.grid[r][t] else (step_note(st), vel)
            return
        if ('shift' in st.held and st.playing and pad >= 13 and not keyboard and not st.step_mode
                and not st.events_mode):             # Pad mode en lecture : transposer les pads
            st.pad_shift = st.pad_shift + {13: -1, 14: 1, 15: -12, 16: 12}[pad]   # lot 6 : par groupe, -48..+48
            st.toast = (f'Pads {shift_label(st.pad_shift)}' if st.pad_shift else 'Pads: original pitch',
                        time.monotonic() + 0.8)
            return
        if 'shift' in st.held and pad == 10:         # V6s1g : Shift + pad 10 ne fait rien (comme l'appli ;
            return                                   # avant : effacait la note de la piste 10)
        # V6s1g : comme l'appli, en Pad mode, Keyboard / Chords (avec ou sans tracker), a l'arret ou en
        # lecture : 5 / 6 Quantize, 7 / 8 Nudge, 9 Clear, 11 Copy, 12 Paste ; 13-16 demi-ton / octave de la
        # note (en Keyboard / Chords : tonalite / octave, plus bas)
        if 'shift' in st.held and (pad in (5, 6, 7, 8, 9, 11, 12) or (pad >= 13 and not keyboard)):
            track_function(st, pad)                  # serigraphie MK3, sur la piste choisie
            return
        if keyboard and 'shift' in st.held and pad >= 13:   # comme serigraphie sur la MK3
            if pad == 13:
                st.root = (st.root - 1) % 12             # Shift + pad 13 : root - 1 demi-ton
            elif pad == 14:
                st.root = (st.root + 1) % 12             # Shift + pad 14 : root + 1 demi-ton
            elif pad == 15:
                st.octave = max(0, st.octave - 1)        # Shift + pad 15 : octave -
            else:
                st.octave = min(7, st.octave + 1)        # Shift + pad 16 : octave +
            if pad >= 15:
                st.toast = (f'Octave {st.octave}', time.monotonic() + 0.8)
            return
        if 'shift' in st.held:                       # effacer la case
            snapshot(st)
            st.grid[st.cursor][(st.sound if keyboard else pad) - 1] = None
            return
        if st.right_view == 'chords':                # pads 1-12 = accords du Chord Set
            if pad <= 12:
                st.user_slot = pad                   # pad a modifier en EDIT (mode USER)
            notes = st.chord_notes(pad)
            if notes:
                st.last_chord_pad = pad
                st.held_notes[pad] = [(n, vel) for n in notes]
                if st.recording and not st.pad_arp.get(pad):   # V6s1b : son arpege : l'arpege enregistre
                    record(st, st.sound, notes, vel, pad)
            return
        if keyboard:                                 # pads = notes de la gamme
            note = st.pad_note(pad)
            st.held_notes[pad] = [(note, vel)]
            if st.recording and not st.pad_arp.get(pad):
                record(st, st.sound, note, vel, pad)
            return
        if not (st.nr_menu and st.nr_page >= 1):     # pads = sons du groupe ; V6s1d : page ARP ouverte :
            st.sound = pad                           # le son choisi reste (SELECT + pad pour en changer)
        if st.recording and not st.pad_arp.get(pad):
            record(st, pad, pad_mode_note(st, pad), vel, pad)
    elif kind == 'pad_off':
        st.down.discard(ev[1])
        if st.nr_step_held == ev[1]:                 # V6s1c : page STEPS : pas allume / eteint
            nr_step_pad(st, ev[1], False)
        st.held_notes.pop(ev[1], None)
        opened = st.rec_open.pop(ev[1], None)        # REC en lecture : duree = temps d'appui
        if opened:
            row, t, start, grid = opened
            cell = grid[row][t]
            if cell:
                grid[row][t] = with_len(cell, max(1, min(st.length, st.playhead - start)))
        if not st.down and st.advance_on_release:
            st.cursor = min(st.length - 1, st.cursor + 1)
            st.advance_on_release = False
    elif kind == 'pc_key':                           # clavier de l'ordinateur
        pc_key(st, ev[1])
    elif kind == 'jog':                              # grosse molette 4D
        if st.br_open and not st.settings:           # V6v : navigateur : choisir
            browser_move(st, ev[1])
        elif st.fxl is not None and st.mixer and st.mix_fx and not st.settings:   # V6v1 : liste des effets
            fx_list_move(st, ev[1], 'shift' in st.held)
        elif grid_nav_on(st):                        # V6y7 : SCENE GRID : scene ou pattern sous le cadre
            grid_turn(st, ev[1])
        elif 'nav_click' in st.held and edit4d_ok(st) and drag_turn(st, ev[1]):
            pass                                     # appui long + rotation : la note suit
        elif st.file_mode and not st.settings:         # FILE : choisir le projet
            file_move(st, ev[1])
        elif st.plugin_mode and st.browse and not st.settings:   # PLUG-IN > KIT / SYNTH : choisir
            browse_move(st, ev[1])
        elif st.scene_mode and st.scene_fx_page and not st.settings:   # V6t2 : SCENE FX : — / ON / OFF
            sfx_turn(st, ev[1])
        elif st.arranger_mode and not st.settings:   # ARRANGER : choisir l'entree
            st.arr_sel = max(0, min(len(st.arrangement) - 1, st.arr_sel + ev[1]))
        elif st.mixer or 'volume' in st.held:          # MIXER, ou VOLUME tenu : volume master
            st.master = max(0, min(127, st.master + 2 * ev[1]))
        elif 'tap' in st.held:                       # TAP tenu + molette : volume du metronome
            st.metro_vol = max(0, min(127, st.metro_vol + 3 * ev[1]))
            st.tap_turned = True
        elif 'swing' in st.held:                     # SWING tenu + molette : swing (0-100 %, comme l'app)
            st.swing = max(0, min(100, st.swing + ev[1]))
            st.toast = (f'SWING {st.swing} %', time.monotonic() + 2)
        elif 'tempo' in st.held:                     # TEMPO tenu + molette : tempo au BPM pres
            st.bpm = max(40, min(240, st.bpm + ev[1]))
            st.taps.clear()
        elif st.events_mode and 'fixed_vel' in st.held:   # EVENTS : FIXED VEL + molette = velocite
            edit_cell(st, False, ev[1] * 2)
        elif not st.melodic() or st.tracker16 or kb_tracker(st) or st.events_mode:
            st.cursor = max(0, min(st.length - 1, st.cursor + ev[1]))
            if st.events_mode:
                pr_follow_pitch(st)
    elif kind == 'midi_note':                        # note recue en MIDI IN
        group, note, vel = ev[1], ev[2], ev[3]
        arped = len(ev) > 4 and ev[4]                # V6s1b : son arpege : c'est l'arpege qui enregistre
        if vel and group == st.group:
            st.note_flash[note] = (time.monotonic() + 0.15, vel)
            if st.recording and not arped:
                record(st, st.melodic_sound(), note, vel)
    elif kind == 'clock_bpm':                        # horloge MIDI recue : tempo
        st.bpm = max(40, min(240, round(ev[1])))
    elif kind == 'transport':                        # Start / Stop recus en MIDI
        if ev[1] and not st.playing:
            reset_playback(st)
            st.playing = True
            st.next_row_time = time.monotonic()
        elif not ev[1]:
            st.playing = False
            SOUND.send('/fuzzy/proto/stop_notes')    # 03/12 : les notes longues s'arretent
    elif kind == 'engine':                           # etat du moteur recu
        if st.settings and st.set_tab == 'STATUS' and ev[1] == 'first':
            refresh_status(st)
        cards = tuple(sound_cards(st))
        if cards != st.known_cards:                  # carte branchee / debranchee
            if st.known_cards:
                threading.Thread(target=scan_card_types, args=(st,), daemon=True).start()
            st.known_cards = cards
        if st.engine_synced and not st.keep_output:
            ensure_output(st)
    elif kind == 'unknown_button':
        print(f'[diag] bouton inconnu : bit {ev[1]} ({"appuye" if ev[2] else "relache"})')
    elif kind == 'button':
        name, pressed = ev[1], ev[2]
        if name == 'nav_touch':                      # RC4b2i : doigt pose sur la molette 4D : rien a faire
            return
        (st.held.add if pressed else st.held.discard)(name)
        if name == 'tap' and not pressed and not st.tap_turned:   # TAP relache : metronome
            st.metro = not st.metro
            st.toast = ('Metronome ON' if st.metro else 'Metronome OFF', time.monotonic() + 1.5)
        if name == 'nav_click' and not pressed:      # molette 4D relachee
            drag_release(st)
        if name == 'duplicate':                      # DUPLICATE appuye / relache : nouvelle copie
            st.dup_src = None
        if not pressed:
            return
        if st.settings and not st.set_confirm and settings_button(st, name):
            return
        if name == 'browser':                        # V6v : BROWSER ouvre / ferme le navigateur
            if not st.settings:                      # (ignore si SETTINGS est ouvert)
                (browser_close if st.br_open else browser_open)(st)
            return
        if st.br_open and not st.settings and browser_button(st, name):
            return
        if name in GRID_NAV and grid_nav_on(st):    # V6y7 : SCENE GRID au 4D (pousse, clic = ENTER)
            grid_nav_button(st, name)
            return
        if st.mixer and st.mix_fx and not st.settings:   # V6v1 : effets depuis le pilote
            if st.fxl is not None and fx_list_button(st, name):
                return
            if st.fxl is None and name in ('screen_5', 'screen_6', 'screen_8'):
                fx_button(st, name)
                return
        if st.nr_menu and not st.settings and name.startswith('screen_'):   # V6s1b : boutons du menu NOTE REPEAT
            nr_screen_button(st, name)
            return
        if name == 'midi_channel':                   # MIDI : ouvre SETTINGS > MIDI
            if st.settings and st.set_tab == 'MIDI' and not st.set_confirm:
                st.set_confirm = True                # 2e appui : fermer (sauvegarder ? YES / NO)
                return
            if not st.settings:
                open_settings(st)
            st.set_tab = 'MIDI'
            return
        if st.mixer and not st.settings and name == 'screen_7':   # V6v1b : 7 GROUPS (sons / groupes)
            st.mix_groups = not mixer_groups(st)
            st.fx_remove_ask = None
            return
        if st.mixer and not st.settings and name in ('screen_1', 'screen_2'):
            if st.mix_fx and 'shift' in st.held:     # V5d : Shift = toute la chaine
                fx_toggle_chain(st, 'MASTER' if name == 'screen_2' else st.fx_sel[0])
            elif name == 'screen_2':                 # 2 : FX (effets en insert, V5b)
                st.mix_fx = not st.mix_fx
                st.mix_pan = False
            elif st.mix_fx:                          # 1 : BYPASS de l'effet choisi
                fx_toggle_bypass(st)
            return
        if st.mixer and not st.settings and name in ('screen_3', 'screen_4'):
            if name == 'screen_4':                   # 4 : PAN (stereo) / volumes
                st.mix_pan = not st.mix_pan
                st.mix_fx = False
            else:                                    # 3 : retour au TRACKER
                st.mixer = st.mix_pan = st.mix_fx = st.events_mode = False
                if st.right_view in ('keyboard', 'chords'):
                    st.trk_left = True
                else:
                    st.tracker16 = True
            return
        # SETTINGS ouvert par-dessus un mode : ses boutons (onglets, YES / NO) passent en premier
        if st.arranger_mode and not st.settings and arranger_button(st, name):   # SONG / GO / LOOP...
            return
        if name == 'events' and not st.settings:    # EVENTS : piano roll
            st.events_mode = not st.events_mode or st.mixer
            st.mixer = st.nr_menu = False            # le menu Note Repeat se range, l'arpege continue                         # le mixeur laisse la place
            st.pattern_mode = st.scene_mode = st.file_mode = st.arranger_mode = st.plugin_mode = False
            if st.events_mode:
                pr_follow_pitch(st)
            return
        if st.events_mode and name == 'erase' and not st.settings:   # EVENTS : ERASE = effacer
            if st.grid[st.cursor][st.sound - 1]:
                snapshot(st)
                st.grid[st.cursor][st.sound - 1] = None
            return
        if name == 'plug_in' and not st.settings:   # PLUG-IN : enveloppe des sons du groupe
            st.plugin_mode = not st.plugin_mode or st.mixer
            st.mixer = st.nr_menu = False
            st.pattern_mode = st.scene_mode = st.file_mode = st.arranger_mode = False
            st.plugin_sel.clear()
            st.browse = None
            return
        if st.plugin_mode and not st.settings and name in ('screen_5', 'screen_6', 'screen_7', 'screen_8'):
            plugin_button(st, name)                  # 5 PLUGIN, 6 KIT / LOAD, 7 CANCEL / EDIT, 8 SYNTH
            return
        if name == 'arranger':                       # ARRANGER : l'ordre des scenes (SONG)
            st.arranger_mode = not st.arranger_mode or st.mixer
            st.mixer = st.nr_menu = False
            st.pattern_mode = st.scene_mode = st.file_mode = st.plugin_mode = False
            st.name_edit = None
            return
        if st.file_mode and not st.settings and name in ('screen_5', 'screen_6', 'screen_7', 'screen_8'):
            file_button(st, name)                    # FILE : SAVE / LOAD / NEW / NAME
            return
        if st.file_mode and not st.settings and name in ('nav_up', 'nav_down', 'nav_left', 'nav_right',
                                                         'nav_click', 'nav_prev'):
            file_nav(st, name)                       # RC4b2e : dossiers et disques
            return
        if name == 'file':
            if 'shift' in st.held:                   # Shift + FILE : enregistrer tout de suite
                quick_save(st)
            else:
                st.file_mode = not st.file_mode or st.mixer
                st.mixer = st.nr_menu = False
                st.pattern_mode = st.scene_mode = st.arranger_mode = st.plugin_mode = False
                st.name_edit = None
                if st.file_mode:
                    file_open(st)
            return
        if st.pattern_mode and not st.settings and name == 'screen_7':   # 7 : nom du GROUPE
            if st.name_edit and st.name_edit[0] == 'group':
                st.name_edit = None
            else:
                st.name_edit, st.name_pos = ('group', st.group), 0
            return
        if st.scene_mode and not st.settings and name in ('screen_5', 'screen_6'):   # V6t2 : 6 FX, 5 TAKE
            scene_fx_button(st, name)
            return
        if st.scene_mode and not st.settings and name == 'screen_7':   # 7 : SCENE GRID (marche / arret)
            st.scene_fx_page = False                 # V6t2 : la grille remplace la page FX
            st.scene_grid = not st.scene_grid
            if st.scene_grid:
                st.grid_scene = st.scene_current if st.scene_current is not None else st.scene_bank * 16
                st.grid_level, st.grid_cur = 'scene', st.grid_scene   # V6y7 : le cadre part de la scene
            st.toast = ('GRID on: 4D = scene, CLICK = choose' if st.scene_grid
                        else 'SCENE GRID off', time.monotonic() + 3)
            return
        if (st.pattern_mode or st.scene_mode) and not st.settings and name == 'screen_8':   # 8 : NAME
            st.scene_fx_page = False                 # V6t2 : le nom remplace la page FX
            if st.name_edit:
                st.name_edit = None
            elif st.pattern_mode:
                st.name_edit, st.name_pos = ('pattern', st.group, st.pat_index[st.group]), 0
            elif st.scene_current is not None and st.scenes[st.scene_current]:
                st.name_edit, st.name_pos = ('scene', st.scene_current), 0
            return
        if name in ('pad_mode', 'keyboard', 'chords'):  # quitter PATTERN / SCENE / FILE vers ce mode
            st.pattern_mode = st.scene_mode = st.file_mode = st.arranger_mode = st.plugin_mode = False
            st.name_edit = None
        if name.startswith('group_'):
            letter = name[-1].upper()
            g = letter + ('2' if st.group.endswith('2') else '')    # meme banque que le groupe choisi
            if st.scene_mode and 'select' in st.held:   # SCENE : SELECT + groupe = libre / fixe
                scene_free_toggle(st, g)
            elif 'erase' in st.held and not (st.pattern_mode or st.scene_mode or st.arranger_mode):
                if 'shift' in st.held:               # V6d1 : SHIFT + ERASE + groupe (2 fois) : vider le groupe
                    erase_group(st, g)
                else:                                # ERASE seul : trop pres de PLAY / REC, rien
                    st.toast = ('SHIFT + ERASE + group to delete it', time.monotonic() + 2)
            elif 'shift' in st.held and not ({'mute', 'solo'} & st.held) and not st.link_edit:
                set_group(st, letter if g.endswith('2') else letter + '2')   # Shift + groupe : autre banque
            elif 'duplicate' in st.held and not (st.pattern_mode or st.arranger_mode):
                duplicate_group(st, g)               # DUPLICATE + groupe + groupe : copier le groupe
            elif 'mute' in st.held:                    # MUTE + groupe : couper / reactiver
                st.muted ^= {g}
                sync_mutes(st)                       # V5i : coupe aussi ce qui joue deja
            elif 'solo' in st.held:                  # SOLO + groupe(s) : n'ecouter que ceux-la
                st.solo ^= {g}
                sync_mutes(st)
            elif st.link_edit:                       # LINK : lier / delier ce groupe
                st.link_toggle(g)
            else:
                set_group(st, g)                     # V6y4 : avec son dernier son choisi
                st.plugin_sel.clear()
        elif name == 'screen_7' and st.melodic() and not st.mixer and not st.nr_menu:
            if 'shift' in st.held:                   # Shift + 7 : lier tous les groupes / aucun
                if len(st.linked) == len(GROUPS):
                    st.linked.clear()
                else:
                    for g in GROUPS:
                        if g != st.group:
                            st.keys[g] = dict(st.keys[st.group])
                    st.linked = set(GROUPS)
            else:
                st.link_edit = not st.link_edit      # 7 : choisir les groupes lies
        elif name == 'settings':                     # SETTINGS : menus de configuration
            if not st.settings:
                open_settings(st)
            else:
                st.set_confirm = True                # fermer : sauvegarder ? YES / NO
        elif name in ('screen_5', 'screen_6') and st.set_confirm:
            if name == 'screen_5':                   # YES : sauvegarder
                save_settings(st)
            else:                                    # NO : revenir aux reglages d'avant
                hues, pads, audio, midi, pc = st.set_backup
                st.group_hue, st.pad_hue, st.pc = hues, pads, pc
                if audio != st.audio:
                    rest = lambda x: {k: v for k, v in x.items() if k != 'fx_tails'}
                    device = rest(audio) != rest(st.audio)     # V6u : FX tails seul : pas de redemarrage
                    st.audio = audio
                    if device:
                        send_audio(st)
                    send_fx_tails(st)
                if midi != st.midi:
                    st.midi = midi
                    send_midi(st)
            st.settings = st.set_confirm = False
            st.set_selected.clear()
        elif name == 'follow':                       # FOLLOW : l'affichage suit la lecture
            st.follow = not st.follow
        elif name == 'note_repeat' and 'shift' in st.held:   # V6s1b : Shift + NOTE REPEAT : page ARP
            if st.nr_menu:                           # du son choisi, sans allumer le REPEAT ; encore : fermer
                st.nr_menu = False
            else:
                st.nr_menu, st.nr_page = True, 1
        elif name == 'note_repeat':
            # V6s1d : le son choisi a son Arp allume : la page ARP s'ouvre directement (< REPEAT y mene)
            page = 1 if arp_cfg_on(st, st.group, st.sound) else 0
            if not st.nr_on:                         # 1er appui : marche + menu
                st.nr_on = st.nr_menu = True
                st.nr_page = page
            elif not st.nr_menu:                     # verrouille, menu ferme : rouvrir le menu
                st.nr_menu = True
                st.nr_page = page
            elif st.nr_lock:                         # menu ouvert + LOCK : fermer le menu,
                st.nr_menu = False                   # la fonction continue
            else:                                    # menu ouvert sans LOCK : arret
                st.nr_on = st.nr_menu = False
                st.nr_page = 0
                st.rep_hold.clear()                  # V6s1f : les pads gardes par HOLD s'arretent
        elif name == 'lock':                         # LOCK : garder Note Repeat / Arp actif
            st.nr_lock = not st.nr_lock
            if st.nr_lock and st.nr_on:
                st.nr_menu = False                   # on peut naviguer dans les autres ecrans
            elif not st.nr_lock and not st.nr_menu:
                st.nr_on = False                     # deverrouille sans menu : arret
                st.rep_hold.clear()                  # V6s1f
        elif name == 'mute' and 'shift' in st.held:  # Shift + MUTE : panique, tout se tait
            SOUND.panic()
            st.note_flash.clear()
            # V6s1a : comme DAW Pulses (V6s4), le Repeat et l'arpege s'arretent aussi : les pads
            # encore tenus sont oublies (fins de note envoyees, MIDI OUT compris). Le mode REPEAT
            # reste allume : la frappe suivante repart normalement.
            for pad, held in list(st.held_play.items()):
                st.held_play.pop(pad, None)
                release_notes(st, held[3], held[2])
            for pad, linked in list(st.link_held.items()):
                st.link_held.pop(pad, None)
                for g2, s2, n2 in linked:
                    release_notes(st, g2, [(s2, n2)])
            arp_release_all(st)                      # V6s1b : les arpeges aussi (notes gardees par HOLD comprises) ;
                                                     # HOLD reste allume, comme l'appli
            stop_sp_loops(st)                        # V6u1 : les boucles Loop SP aussi (comme l'appli)
        elif name == 'play' and 'rec' in st.held and not st.playing:   # REC tenu + PLAY : decompte
            st.recording = True
            st.countin = (time.monotonic(), 0)
        elif name == 'play' and st.countin is not None:   # PLAY pendant le decompte : annuler
            st.countin = None
        elif name == 'play' and not st.playing and nothing_to_play(st):   # lot 2b (comme DAW Pulses)
            st.toast = ('Select something to play (pattern, scene or song)', time.monotonic() + 2.5)
        elif name == 'play':
            st.playing = not st.playing
            st.step_manual = None                    # en lecture, les pages suivent a nouveau
            st.next_row_time = time.monotonic()
        elif name == 'tap' and 'rec' in st.held and not st.playing:   # V6g : REC tenu + TAP : decompte
            st.recording = True                      # (comme REC tenu + PLAY)
            st.countin = (time.monotonic(), 0)
            st.tap_turned = True                     # le relache de TAP ne touche pas au metronome
        elif name == 'tap':                          # TAP : marche / arret au relachement
            st.tap_turned = False                    # (TAP tenu + molette : volume)
        elif name == 'restart':                      # RESTART : retour au debut, et lecture
            reset_playback(st)
            st.playing = True
            st.step_manual = None
            st.next_row_time = time.monotonic()
        elif name == 'stop':
            now_s = time.monotonic()                 # STOP deux fois de suite (1,5 s) : boucles SP coupees
            double = now_s - getattr(st, 'last_stop', 0.0) < 1.5
            st.last_stop = 0.0 if double else now_s
            if double and st.sp_latched:
                stop_sp_loops(st)
                st.toast = ('LOOP SP stopped', now_s + 2)
            elif st.sp_latched:
                st.toast = ('STOP: Loop SP still playing (STOP again = stop them)', now_s + 3)
            st.playing = False
            st.countin = None
            SOUND.send('/fuzzy/proto/stop_notes')    # 03/12 : les notes longues du pattern s'arretent
            reset_playback(st)
        elif name == 'rec':
            st.recording = not st.recording
        elif name == 'keyboard':
            st.mixer = False
            st.sound = st.melodic_sound()            # batterie de synthese : un son melodique
            st.right_view, st.tracker16, st.step_mode = 'keyboard', False, False
            st.held_notes.clear()
        elif name == 'chords' and 'shift' in st.held:   # Shift + CHORDS : clavier des accords
            st.chord_keyboard = not st.chord_keyboard
        elif name == 'chords':
            st.mixer = False
            st.sound = st.melodic_sound()            # batterie de synthese : un son melodique
            st.right_view, st.step_mode = 'chords', False
            st.held_notes.clear()
        elif name == 'pad_mode' and st.link_edit:
            st.link_edit = False
            st.right_view, st.tracker16, st.step_mode = 'tracker', False, False
        elif name == 'pad_mode' and st.mixer:
            st.mixer = False
            st.right_view, st.tracker16, st.step_mode = 'tracker', False, False
        elif name == 'pad_mode':
            st.right_view, st.tracker16, st.step_mode = 'tracker', False, False
            st.held_notes.clear()
        elif name == 'nav_click' and st.pending_scale:   # clic 4D : appliquer tout de suite
            apply_pending_scale(st, force=True)
        elif name == 'nav_click' and edit4d_ok(st):  # TRACKER / EVENTS : debut d'un geste
            t = st.sound - 1
            st.drag = {'t0': time.monotonic(), 'row': st.cursor, 'track': t,
                       'cell': st.grid[st.cursor][t], 'copy': 'shift' in st.held, 'active': False}
        elif name == 'screen_6' and st.right_view == 'keyboard' and not st.mixer and not st.tracker16:
            st.pc['keys'] = not st.pc['keys']        # 6 : jouer avec le clavier de l'ordinateur
            if st.pc['keys']:
                print_pc_keys(st)
            st.toast = ('Computer keys ON (see the terminal)' if st.pc['keys'] else 'Computer keys OFF',
                        time.monotonic() + 2)
            save_settings(st)
        elif name == 'mixer':                        # MIXER : ouvrir / fermer le mixeur
            st.mixer = not st.mixer
            st.mixer_page = 0
            st.mix_pan = st.mix_fx = False
            if st.mixer:                             # les encodeurs vont au mixeur
                st.plugin_mode = st.arranger_mode = st.file_mode = False
                st.nr_menu = False
                st.browse = None
        elif name in ('nav_left', 'nav_right', 'nav_prev', 'nav_next') and st.mixer:   # page 1 / 2
            if st.mix_fx:                            # V6v1 : vue FX, 3 pages (la 3e = MASTER)
                step = 1 if name in ('nav_right', 'nav_next') else -1
                st.mixer_page = max(0, min(FX_PAGES - 1, st.mixer_page + step))
            else:
                st.mixer_page = 1 if name in ('nav_right', 'nav_next') else 0
        elif name == 'screen_8' and st.right_view == 'chords' and st.chord_mode == 'USER':
            st.user_edit = not st.user_edit          # bouton 8 : EDIT ; 2e appui = sauvegarde
            if not st.user_edit:
                save_user_chords(st)
        elif name == 'screen_8' and kb_plugin_key(st):   # V6y : 8 EDIT : fenetre du plugin du son
            plugin_edit(st, kb_plugin_key(st))
        elif name == 'duplicate' and 'shift' in st.held:   # Shift + DUPLICATE : DOUBLE
            double_pattern(st)
        elif name == 'pattern':                      # PATTERN : pads = patterns du groupe
            st.mixer = st.nr_menu = False            # le mixeur et le menu Note Repeat laissent la place
            st.pattern_mode, st.scene_mode, st.file_mode = not st.pattern_mode, False, False
            st.arranger_mode = st.plugin_mode = False
            st.name_edit = None
            st.pat_bank = st.pat_index[st.group] // 16
        elif name == 'scene':                        # SCENE : pads = scenes
            st.mixer = st.nr_menu = False            # le mixeur et le menu Note Repeat laissent la place
            st.scene_mode, st.pattern_mode, st.file_mode = not st.scene_mode, False, False
            st.arranger_mode = st.plugin_mode = False
            st.name_edit = None
            st.scene_fx_page = False                 # V6t2 : SCENE rouvre la liste des scenes
            if st.scene_current is not None:
                st.scene_bank = st.scene_current // 16
        elif name in ('nav_prev', 'nav_next') and st.scene_mode:     # < > : banque de scenes
            st.scene_bank = max(0, min(PAT_BANKS - 1, st.scene_bank + (1 if name == 'nav_next' else -1)))
        elif name in ('nav_up', 'nav_down', 'nav_left', 'nav_right') and st.scene_mode and st.scene_fx_page:
            sfx_move(st, name)                       # V6t2 : page SCENE FX : voie / case
        elif name in ('nav_prev', 'nav_next') and st.pattern_mode:   # < > : banque de patterns
            st.pat_bank = max(0, min(PAT_BANKS - 1, st.pat_bank + (1 if name == 'nav_next' else -1)))
        elif name in ('nav_prev', 'nav_next') and kb_tracker(st) and not st.step_mode:
            st.trk_page = 1 if name == 'nav_next' else 0    # < > : pistes 1-8 / 9-16
        elif name in ('nav_prev', 'nav_next') and not st.melodic() and not st.step_mode and not st.mixer \
                and not st.arranger_mode and not st.plugin_mode and not st.file_mode and not st.nr_menu \
                and not st.settings:                 # lot 6 : Pad mode : < > = demi-ton, Shift + < > = octave
            st.pad_shift = st.pad_shift + (1 if name == 'nav_next' else -1) * (12 if 'shift' in st.held else 1)
            st.toast = (f'Pads {shift_label(st.pad_shift)}' if st.pad_shift else 'Pads: original pitch',
                        time.monotonic() + 0.8)
        elif name in ('nav_prev', 'nav_next') and st.step_mode:   # < > : page STEP
            pages = (st.length + 15) // 16
            page = max(0, min(pages - 1, step_page(st) + (1 if name == 'nav_next' else -1)))
            st.step_manual = page
            if not st.playing:
                st.cursor = min(st.length - 1, page * 16 + st.cursor % 16)
        elif name == 'step':                         # STEP : depuis Pad Mode, Keyboard ou Tracker
            st.step_mode = not st.step_mode          # 2e appui : retour au mode d'avant
            st.step_manual = None
            st.held_notes.clear()
        elif name in ('nav_up', 'nav_down') and st.melodic() and not st.tracker16 and not kb_tracker(st):
            st.octave = max(0, min(7, st.octave + (1 if name == 'nav_up' else -1)))  # octave
            st.toast = (f'Octave {st.octave}', time.monotonic() + 0.8)
        elif name in ('nav_up', 'nav_down'):          # 4D pousse haut / bas : ligne
            st.cursor = max(0, min(st.length - 1, st.cursor + (1 if name == 'nav_down' else -1)))
        elif name in ('nav_left', 'nav_right'):       # 4D pousse gauche / droite : piste
            st.sound = max(1, min(16, st.sound + (1 if name == 'nav_right' else -1)))
            st.trk_page = (st.sound - 1) // 8
        elif name == 'screen_3' and not st.mixer and st.events_mode:   # EVENTS -> TRACKER
            st.events_mode = False
            if st.right_view in ('keyboard', 'chords'):
                st.trk_left = True
            else:
                st.tracker16 = True
        elif name == 'screen_3' and not st.mixer and st.right_view in ('keyboard', 'chords'):
            st.trk_left = not st.trk_left            # Keyboard / Chords : tracker a gauche seulement
        elif name == 'screen_3' and not st.mixer:    # TRACKER (bouton 3), dans tous les modes
            st.tracker16 = not st.tracker16          # 2e appui : retour a la vue precedente
        elif name == 'tempo':                        # tap tempo (TEMPO tenu + molette : jog)
            tap_tempo(st)
    elif kind == 'knob':
        i = ev[1] - 1
        if st.settings and st.set_tab in ('AUDIO', 'MIDI', 'KEYS'):
            settings_knob(st, i, ev[2])
            return
        if st.name_edit and not st.settings:         # editeur de nom
            name_knob(st, i, ev[2])
            return
        if st.br_open and not st.settings:           # V6v : 5 choisir, 6 volume de la pre-ecoute
            browser_knob(st, i, ev[2])
            return
        if grid_nav_on(st):                          # V6y7 : SCENE GRID : encodeur = colonne du dessus
            grid_knob(st, i, ev[2])
            return
        if (st.events_mode and not st.settings and not st.nr_menu and not st.mixer
                and not (st.pattern_mode or st.scene_mode or st.file_mode or st.arranger_mode
                         or st.plugin_mode)):        # EVENTS : piano roll
            events_knob(st, i, ev[2])
            return
        if st.plugin_mode and not st.settings and not st.nr_menu:     # PLUG-IN : 1 mode, 2 relachement
            plugin_knob(st, i, ev[2])
            return
        if st.arranger_mode and not st.settings and not st.nr_menu:   # 5 longueur, 6 bloc, 7 scene, 8 repet.
            arranger_knob(st, i, ev[2])
            return
        if st.file_mode and not st.settings:         # FILE : encodeur 1 = projet choisi
            if i == 0:
                file_move(st, st.scene_knobs[0].steps(ev[2]))
            return
        if st.scene_mode and not st.settings and not st.mixer and not st.nr_menu:     # 1 banque
            if i in st.scene_knobs:
                n = st.scene_knobs[i].steps(ev[2])
                if n:
                    st.scene_bank = (st.scene_bank + n) % PAT_BANKS
            return
        if st.pattern_mode and not st.settings and not st.mixer and not st.nr_menu:   # 1 banque, 8 longueur
            if i in st.pat_knobs:
                n = st.pat_knobs[i].steps(ev[2])
                if n and i == 7:
                    st.length = max(1, min(ROWS, st.length + n))
                    st.cursor = min(st.cursor, st.length - 1)
                elif n:
                    st.pat_bank = (st.pat_bank + n) % PAT_BANKS
            return
        if st.settings:
            if st.set_tab == 'ABOUT':                # V6v5 : rien a regler
                return
            if i in st.set_knobs:
                n = st.set_knobs[i].steps(ev[2])
                if n and i == 0:                     # 1 : cible GROUP / PADS
                    st.set_target = 'PADS' if st.set_target == 'GROUP' else 'GROUP'
                elif n and i == 1 and st.set_target == 'PADS':   # 2 : couleur des pads choisis
                    for p in st.set_selected:
                        h = st.pad_hue.get((st.group, p), st.group_hue[st.group])
                        st.pad_hue[(st.group, p)] = (h + n) % 16
            return
        if st.nr_menu and not st.settings:          # menu NOTE REPEAT / page ARP (ecran gauche)
            n = st.nr_knobs[i].steps(ev[2]) if i in st.nr_knobs else 0
            if n:
                nr_knob(st, i, n)
            return
        if st.mixer and st.mix_fx and st.fxl is not None and not st.settings:   # V6v1 : liste
            if i == 4:                               # encodeur 5 : choisir l'effet
                fx_list_move(st, st.fxl_knob.steps(ev[2]))
            return
        if st.mixer and st.mix_fx:                   # MIXER > FX : l'encodeur du groupe choisit son effet
            n = st.fx_knobs[i].steps(ev[2])          # V6v1b : un cran = une case (avant : tres sensible)
            chans = fx_channels(st)                  # V6v1 : page MASTER = une seule voie
            if n and i < len(chans):
                g = chans[i]
                if 'shift' in st.held:               # V5d : Shift + encodeur = changer sa place
                    if st.fx_sel[0] == g:
                        frm, to = st.fx_sel[1], st.fx_sel[1] + (1 if n > 0 else -1)
                        if 0 <= to < FX_SLOTS and st.fx[g][frm]:   # V6x : le deplacement s'annule
                            fx_undo_push(st, g, 'move FX', move=(frm, to))
                        fx_move(st, g, frm, to)
                    else:
                        st.fx_sel = (g, 0)
                    return
                cur = st.fx_sel[1] if st.fx_sel[0] == g else (0 if n > 0 else FX_SLOTS - 1) - n
                st.fx_sel = (g, max(0, min(FX_SLOTS - 1, cur + n)))
            return
        if st.mixer:                                 # MIXER : un encodeur par voie
            n = (st.pan_knobs if st.mix_pan else st.mix_knobs)[i].steps(ev[2])
            if n:
                key = mixer_channels(st)[i][1]
                old = mix_get(st, key)
                new = old + n
                if st.mix_pan and old == 64:         # PAN au centre : un cran a franchir
                    st.pan_hold[i] += n
                    if abs(st.pan_hold[i]) < 3:
                        return
                    new = 64 + (1 if st.pan_hold[i] > 0 else -1)
                elif st.mix_pan and (old - 64) * (new - 64) <= 0:
                    new = 64                         # PAN : on s'arrete au centre en le traversant
                    st.pan_knobs[i].acc = 0
                st.pan_hold[i] = 0
                mix_set(st, key, new)
            return
        if st.right_view == 'chords' and not st.tracker16 and i in st.ch_knobs:
            n = st.ch_knobs[i].steps(ev[2])
            if not n:
                return
            if i == 4:                               # 5 : gamme (liste deroulante)
                choose_scale(st, n)
            elif i == 5:                             # 6 : mode HARM / SET / USER
                st.chord_mode = CHORD_MODES[(CHORD_MODES.index(st.chord_mode) + n) % len(CHORD_MODES)]
                if st.chord_mode != 'USER' and st.user_edit:
                    st.user_edit = False
                    save_user_chords(st)
            elif i == 6:                             # 7 : type Harm / Set Maj-Min / banque User
                if st.chord_mode == 'HARM':
                    st.harm_type = (st.harm_type + n) % len(HARM_TYPES)
                elif st.chord_mode == 'SET':
                    st.chord_set = (st.chord_set + n) % len(CHORD_SETS)
                else:
                    st.user_bank = (st.user_bank + n) % USER_BANKS
            else:                                    # 8 : position (renversement)
                st.position = max(-3, min(3, st.position + n))
            return
        if (st.tracker16 or (kb_tracker(st) and i < 4)) and i in st.trk_knobs:
            knob = st.trk_knobs[i]
        elif st.melodic() and i in st.kb_knobs:
            knob = st.kb_knobs[i]
        else:
            knob = st.knobs[i]
        n = knob.steps(ev[2])
        if not n:
            return
        if i == 7 and st.melodic() and not st.tracker16:   # Keyboard / Chords : octave
            st.octave = max(0, min(7, st.octave + n))
            st.toast = (f'Octave {st.octave}', time.monotonic() + 0.8)
        elif i == 7:                                 # encodeur 8 : longueur du pattern
            st.length = max(1, min(ROWS, st.length + n))
            st.cursor = min(st.cursor, st.length - 1)
            st.len_flash = time.monotonic() + 1.2    # grand affichage LENGTH
        elif st.tracker16 or (kb_tracker(st) and i < 4):   # 1 ligne, 2 piste, 3 note, 4 volume
            if i == 0:
                st.cursor = max(0, min(st.length - 1, st.cursor + n))
            elif i == 1:
                st.sound = max(1, min(16, st.sound + n))
                st.trk_page = (st.sound - 1) // 8    # tracker a gauche : page de la piste
            elif i in (2, 3):
                edit_cell(st, i == 2, n)
        elif i < 4:
            vals = st.params[(st.group, st.sound)]
            vals[i] = max(0, min(127, vals[i] + n))
            if i == 0:                               # V6v6 : Volume = le volume du son (mixeur), comme l'appli
                st.sound_vol[(st.group, st.sound)] = vals[0]
        elif st.right_view == 'keyboard':
            if i == 4:                               # 5 : gamme (liste deroulante)
                choose_scale(st, n)
            elif i == 5:                             # 6 : root
                st.root = (st.root + n) % 12
        elif i == 4:
            st.cursor = max(0, min(st.length - 1, st.cursor + n))
        elif i in (5, 6):
            edit_cell(st, i == 5, n)


def choose_scale(st: State, step: int) -> None:
    """Encodeur 5 : parcourt la liste unique des gammes (categories Main, Major, Minor...)
    sans changer celle qui joue ; appliquee apres SCALE_DELAY s sans mouvement."""
    idx = SCALE_ITEMS.index(st.pending_scale or (st.bank_idx, st.type_idx))
    st.pending_scale = SCALE_ITEMS[(idx + step) % len(SCALE_ITEMS)]
    st.scale_deadline = time.monotonic() + SCALE_DELAY


def apply_pending_scale(st: State, force: bool = False) -> bool:
    if st.pending_scale and (force or time.monotonic() >= st.scale_deadline):
        st.bank_idx, st.type_idx = st.pending_scale
        st.pending_scale = None
        return True
    return False


def nothing_to_play(st: State) -> bool:
    """Lot 2b (comme DAW Pulses) : rien a jouer (Song vide en mode Song, sinon aucune note dans les
    patterns choisis) et pas d'enregistrement en cours : PLAY ne lance pas, un message le dit."""
    if st.recording:
        return False
    if st.arr_on:
        return not st.arrangement
    return not any(cell for g in GROUPS for row in st.grids[g] for cell in row)


def sound_out_volume(st: State, group: str, sound: int) -> int:
    """08/12 : volume d'un son pour le moteur, en pour mille (son x groupe x master ; 1000 = tel quel)."""
    return round(st.sound_vol[(group, sound)] / 100 * st.group_vol[group] / 100 * st.master / 100 * 1000)


def out_vel(st: State, group: str, sound: int, vel: int) -> int:
    """Velocite envoyee au moteur. 08/12 (comme DAW Pulses, option B) : la force de frappe jouee ;
    le volume du son, du groupe et master part au moteur a part (sync_sound_volumes) et agit sur le
    son produit. Volume 0 : pas de note."""
    return 0 if sound_out_volume(st, group, sound) <= 0 else max(1, min(127, vel))


def sync_sound_volumes(st: State, force: bool = False) -> None:
    """08/12 : volume de chaque son -> moteur ; seulement ce qui change (au plus toutes les 40 ms).
    Le moteur demarre a 1000 : apres un (re)demarrage, seuls les sons differents sont envoyes."""
    now = time.monotonic()
    if not force and now < st.next_volume_sync:
        return
    st.next_volume_sync = now + 0.04
    for g in GROUPS:
        for snd in range(1, 17):
            v = sound_out_volume(st, g, snd)
            if v != st.sent_sound_volume.get((g, snd), 1000):
                SOUND.send('/fuzzy/proto/sound/volume', GROUPS.index(g), snd, v)
                st.sent_sound_volume[(g, snd)] = v


def nr_interval(st: State) -> float:
    return 60 / st.bpm / NR_RATES[st.nr_rate][1]


# ---- V6s1b : l'Arp par son (comme DAW Pulses : NoteRepeat::pressArp / tickArp) -----------------
# Chaque son a son arpege (cle « arp » du son dans le projet, gardee dans st.sound_arps) : allume
# ou non, vitesse, sens, octaves, 16 pas (force, duree, transposition, ratchet, chance), nombre de
# pas et swing. Un son dont l'Arp est allume joue ses notes tenues une par une : pads, Keyboard /
# Chords, MIDI IN et clavier de l'ordinateur ; jamais les notes du pattern. Un « coureur » par son
# (plusieurs sons a la fois). L'Arp passe avant le Repeat. Les notes vont au moteur, ou au MIDI OUT
# si le groupe y est envoye (play_note), avec leur duree. HOLD (global) : les notes continuent apres
# le relachement, jusqu'au prochain accord de ce son. En lecture, sur la grille de la mesure ; a
# l'arret, depuis la premiere frappe.

ARP_LOCK = threading.RLock()                         # coureurs : lus / changes par plusieurs fils
ARP_STEP_DEFAULT = [1, 100, 1, 0, 1, 100]           # allume, force %, duree (0 courte, 1, 2 liee), transpo, ratchet, chance %
ARP_MIN_RATCHET_MS = 25                              # notes de ratchet au moins a 25 ms d'ecart


def _clamp(v: int, lo: int, hi: int) -> int:
    return max(lo, min(hi, v))


def _as_int(v, default: int) -> int:
    try:
        return int(v)
    except (TypeError, ValueError):
        return default


def arp_rate_index(value) -> int:
    """Vitesse de la cle « arp » : un nom (« 1/16 », V6s3), ou un ancien numero (+1)."""
    if isinstance(value, str):
        names = [r[0] for r in NR_RATES]
        return names.index(value) if value in names else 5
    if isinstance(value, (int, float)) and not isinstance(value, bool):
        return _clamp(int(value) + 1, 1, len(NR_RATES) - 1)
    return 5


def arp_cfg(st: State, g: str, snd: int) -> dict:
    """Reglages de l'Arp d'un son, lus comme DAW Pulses (arpFromJson) ; sans cle : par defaut."""
    raw = st.sound_arps.get((g, snd))
    raw = raw if isinstance(raw, dict) else {}
    src = raw.get('steps') if isinstance(raw.get('steps'), list) else []
    steps = []
    for k in range(16):
        a = src[k] if k < len(src) and isinstance(src[k], list) else []

        def get(i, d, a=a):
            return _as_int(a[i], d) if len(a) > i else d
        steps.append([1 if get(0, 1) != 0 else 0, _clamp(get(1, 100), 10, 200), _clamp(get(2, 1), 0, 2),
                      _clamp(get(3, 0), -24, 24), _clamp(get(4, 1), 1, 4), _clamp(get(5, 100), 0, 100)])
    return {'on': bool(raw.get('on', False)), 'rate': arp_rate_index(raw['rate']) if 'rate' in raw else 5,
            'dir': _clamp(_as_int(raw.get('dir', 0), 0), 0, len(ARP_DIRS) - 1),
            'octaves': _clamp(_as_int(raw.get('octaves', 0), 0), -3, 3),
            'count': _clamp(_as_int(raw.get('count', 16), 16), 1, 16),
            'swing': _clamp(_as_int(raw.get('swing', 0), 0), 0, 100), 'steps': steps}


def arp_to_json(cfg: dict) -> dict:
    """Cle « arp » ecrite comme DAW Pulses (arpToJson) : vitesse par son nom."""
    return {'on': bool(cfg['on']), 'rate': NR_RATES[cfg['rate']][0], 'dir': cfg['dir'], 'octaves': cfg['octaves'],
            'count': cfg['count'], 'swing': cfg['swing'], 'steps': [list(x) for x in cfg['steps']]}


ARP_DEFAULT_JSON = {'on': False, 'rate': '1/16', 'dir': 0, 'octaves': 0, 'count': 16, 'swing': 0,
                    'steps': [list(ARP_STEP_DEFAULT) for _ in range(16)]}


def arp_store(st: State, g: str, snd: int, cfg: dict) -> None:
    """Enregistre l'Arp d'un son ; revenu au reglage par defaut : la cle disparait (comme l'appli)."""
    js = arp_to_json(cfg)
    if js == ARP_DEFAULT_JSON:
        st.sound_arps.pop((g, snd), None)
    else:
        st.sound_arps[(g, snd)] = js
    if not cfg['on']:                                 # Arp eteint : son arpege s'arrete
        with ARP_LOCK:
            st.arp_runs.pop((g, snd), None)


def arp_cfg_on(st: State, g: str, snd: int) -> bool:
    """L'Arp du son est allume (repere ARP), Loop SP compris (comme l'appli)."""
    raw = st.sound_arps.get((g, snd))
    return isinstance(raw, dict) and bool(raw.get('on'))


def arp_on(st: State, g: str, snd: int) -> bool:
    """Ce son arpege ses notes : Arp allume, et pas en Loop SP / Audio SP (appui = marche / arret)."""
    raw = st.sound_arps.get((g, snd))
    return isinstance(raw, dict) and bool(raw.get('on')) and not is_loop_sp(st, g, snd)


def arp_target(st: State, g: str, notes: list) -> int | None:
    """Le son dont l'arpege recoit ces notes [(son, note)] (frappe de pad), sinon None."""
    if not notes or st.step_mode:
        return None
    snds = {snd for snd, _ in notes}
    if len(snds) != 1:
        return None
    snd = snds.pop()
    return snd if arp_on(st, g, snd) else None


def arp_press(st: State, key, g: str, snd: int, notes: list) -> None:
    """Notes [(note, force)] tenues par `key` (pad, note MIDI, touche...) : a l'arpege du son."""
    now = time.monotonic()
    with ARP_LOCK:
        for gs, r in list(st.arp_runs.items()):       # la meme touche, avant sur un autre son
            if gs != (g, snd) and r['held'].pop(key, None) is not None and not r['held']:
                del st.arp_runs[gs]
        r = st.arp_runs.get((g, snd))
        if r is None:
            r = st.arp_runs[(g, snd)] = {'held': {}, 'pending': [], 'anchor': None, 'anchor_playing': False,
                                         'last': None, 'arp_index': 0, 'step_index': 0, 'shown': -1}
        # HOLD : un nouvel accord, quand plus aucune touche de ce son n'est tenue, remplace les notes gardees
        if st.arp_hold and r['held'] and not any(h['down'] for h in r['held'].values()):
            r['held'].clear()
        first = not r['held']
        r['held'][key] = {'notes': list(notes), 'down': True}
        if first:                                     # 1re note : l'arpege repart du debut
            r['arp_index'] = r['step_index'] = 0
            r['pending'].clear()
            if not st.playing:                        # a l'arret : la grille part d'ici, tout de suite
                r['anchor'], r['anchor_playing'], r['last'] = now, False, -1


def arp_release(st: State, key) -> bool:
    """Touche relachee : ses notes quittent l'arpege (HOLD : elles restent). True : elle y etait."""
    was = False
    with ARP_LOCK:
        for gs, r in list(st.arp_runs.items()):
            h = r['held'].get(key)
            if h is not None:
                was = True
                if st.arp_hold:
                    h['down'] = False
                else:
                    del r['held'][key]
            if not r['held']:
                del st.arp_runs[gs]
    return was


def arp_release_all(st: State) -> None:
    """Shift + MUTE : tous les arpeges s'arretent (notes gardees par HOLD comprises) ;
    V6s1f : le Repeat des pads gardes par HOLD aussi."""
    with ARP_LOCK:
        st.arp_runs.clear()
        st.pc_arp_off.clear()
    st.rep_hold.clear()


def set_arp_hold(st: State, on: bool) -> None:
    """HOLD (global) : Arp et, V6s1f, Repeat ; eteint : les notes relachees s'arretent. Enregistre
    dans fuzzy_settings.json."""
    st.arp_hold = on
    if not on:
        st.rep_hold.clear()
        with ARP_LOCK:
            for gs, r in list(st.arp_runs.items()):
                r['held'] = {k: h for k, h in r['held'].items() if h['down']}
                if not r['held']:
                    del st.arp_runs[gs]
    save_settings(st)
    st.toast = ('ARP HOLD ON' if on else 'ARP HOLD OFF', time.monotonic() + 1.5)


def arp_shown_step(st: State, g: str, snd: int) -> int:
    """Dernier pas joue par l'arpege de ce son (-1 : aucun) ; pour le repere de la V6s1c."""
    with ARP_LOCK:
        r = st.arp_runs.get((g, snd))
        return r['shown'] if r else -1


def arp_play(st: State, g: str, snd: int, note: int, vel: int, gate_ms: int) -> None:
    """Une note de l'arpege : moteur ou MIDI OUT (play_note, avec sa duree) ; en REC, enregistree."""
    v = out_vel(st, g, snd, vel)
    if v:
        play_note(st, g, snd, v, note, gate_ms / 1000)
    if st.recording and st.playing and g == st.group:
        record(st, snd, note, vel)


def arp_sequence(cfg: dict, held: list) -> list:
    """Ordre de lecture [(note, force)] : notes tenues triees, octaves ajoutees, sens choisi
    (Random : tire au moment de jouer)."""
    base = sorted(set(held))
    oct_ = cfg['octaves']
    sign = 1 if oct_ >= 0 else -1                     # octaves ajoutees au-dessus ou au-dessous
    seq = [(n + sign * 12 * o, v) for o in range(abs(oct_) + 1) for n, v in base if 0 <= n + sign * 12 * o <= 127]
    seq.sort(key=lambda x: x[0])
    out, seen = [], set()
    for n, v in seq:                                  # une seule fois chaque note
        if n not in seen:
            seen.add(n)
            out.append((n, v))
    d = ARP_DIRS[cfg['dir']]
    if d == 'Down':
        out.reverse()
    elif d == 'Up&Down' and len(out) > 2:             # sans repeter les bouts
        out = out + out[-2:0:-1]
    elif d == 'Down&Up' and len(out) > 2:
        rev = out[::-1]
        out = rev + rev[-2:0:-1]
    return out


def arp_step(st: State, g: str, snd: int, r: dict, cfg: dict, step_ms: float, now: float) -> None:
    """Un pas de l'arpege (comme NoteRepeat::tickArp) : pas eteint = silence, chance, force,
    transposition, duree (courte / normale / liee), ratchet, swing (pas pairs en retard)."""
    seq = arp_sequence(cfg, [nv for h in r['held'].values() for nv in h['notes']])
    if not seq:
        return
    steps, count = cfg['steps'], cfg['count']
    index = r['step_index'] % count
    on, svel, length, transpose, ratchet, chance = steps[index]
    r['step_index'] += 1
    r['shown'] = index
    if not on:                                        # pas eteint : un silence (la note suivante attend)
        return
    if chance < 100 and random.randrange(100) >= chance:
        r['arp_index'] += 1
        return
    note, vel = random.choice(seq) if ARP_DIRS[cfg['dir']] == 'Random' else seq[r['arp_index'] % len(seq)]
    r['arp_index'] += 1
    note = _clamp(note + transpose, 0, 127)
    vel = _clamp(vel * svel // 100, 1, 127)
    # ratchet : jamais plus serre que 25 ms (sinon le son devient une bouillie)
    rr = _clamp(min(ratchet, max(1, int(step_ms / ARP_MIN_RATCHET_MS))), 1, 4)
    sub = step_ms / rr
    gate = sub * 0.3 if length == 0 else sub * 0.8
    if length == 2:                                   # liee : jusqu'au prochain pas allume (un peu plus)
        gap = 1
        if rr == 1:
            while gap < count and not steps[(index + gap) % count][0]:
                gap += 1
        gate = sub * gap * 1.02
    gate_ms = max(10, int(gate + 0.5))
    delay = step_ms * 0.5 * cfg['swing'] / 100 if index % 2 == 1 else 0.0
    if delay < 0.5:
        arp_play(st, g, snd, note, vel, gate_ms)
    else:
        r['pending'].append((now + delay / 1000, note, vel, gate_ms))
    for k in range(1, rr):                            # ratchet : les autres notes du pas, plus tard
        r['pending'].append((now + (delay + sub * k) / 1000, note, vel, gate_ms))


def arp_tick(st: State) -> None:
    """Fil de lecture, toutes les ~1 ms : chaque arpege joue ses notes a l'heure."""
    if not st.arp_runs and not st.pc_arp_off:
        return
    now = time.monotonic()
    for note, t in list(st.pc_arp_off.items()):       # clavier de l'ordinateur : fin de la duree de note
        if now >= t:
            st.pc_arp_off.pop(note, None)
            arp_release(st, ('pc', note))
    row_sec = 60 / st.bpm / 4
    with ARP_LOCK:
        for (g, snd), r in list(st.arp_runs.items()):
            cfg = arp_cfg(st, g, snd)
            if not cfg['on']:                         # Arp eteint entre-temps (projet ouvert...)
                del st.arp_runs[(g, snd)]
                continue
            step = 4 / NR_RATES[cfg['rate']][1]       # intervalle en lignes (1/16 = 1)
            for p in sorted(x for x in r['pending'] if x[0] <= now):   # ratchet, swing
                r['pending'].remove(p)
                arp_play(st, g, snd, p[1], p[2], p[3])
            if st.playing:                            # en lecture : sur la grille de la mesure
                if not r['anchor_playing']:
                    r['anchor_playing'], r['last'] = True, None
                pos = st.playhead - 1 + (now - (st.next_row_time - row_sec)) / row_sec   # position en lignes
                t = math.floor(pos / step + 1e-6)
                # la ligne doit etre passee par l'horloge (sinon, en REC, la note serait jouee 2 fois)
                if t != r['last'] and pos - t * step < step * 0.5 and int(t * step + 1e-6) <= st.playhead - 1:
                    r['last'] = t
                    arp_step(st, g, snd, r, cfg, step * row_sec * 1000, now)
            else:
                if r['anchor'] is None or r['anchor_playing']:   # la lecture vient de s'arreter : repart d'ici
                    r['anchor'], r['anchor_playing'], r['last'] = now, False, -1
                k = math.floor((now - r['anchor']) / (step * row_sec) + 1e-9)
                if k != r['last']:
                    r['last'] = k
                    arp_step(st, g, snd, r, cfg, step * row_sec * 1000, now)


def nr_screen_button(st: State, name: str) -> None:
    """Boutons au-dessus de l'ecran gauche, menu NOTE REPEAT (comme l'appli) : REPEAT : 3 HOLD, 4 ARP >  ;
    ARP : 1 ARP ON / OFF, 2 < REPEAT, 3 HOLD, 4 STEPS >  ;  STEPS (V6s1c) : 2 < ARP, 3 HOLD, 4 RANDOM."""
    b = _as_int(name.split('_')[-1], 0)
    now = time.monotonic()
    if b == 3:
        set_arp_hold(st, not st.arp_hold)
    elif b == 4 and st.nr_page == 2:                  # V6s1c : RANDOM (memes regles que l'appli)
        arp_remember(st, st.group, st.sound)
        cfg = arp_cfg(st, st.group, st.sound)
        lanes, params, amount = arp_random_settings()   # V6y : les reglages RANDOM de l'appli
        arp_randomize(cfg, arp_scale_transposes(st), lanes=lanes, params=params, amount=amount)
        arp_store(st, st.group, st.sound, cfg)
        st.toast = (f'ARP RANDOM {amount}%', now + 1.5)
    elif b == 4 and st.nr_page < 2:
        st.nr_page += 1
        st.nr_step_held = None
        st.toast = (f'ARP SND {st.sound:02d}' if st.nr_page == 1 else 'ARP STEPS', now + 1.5)
    elif b == 2 and st.nr_page > 0:
        st.nr_page -= 1
        st.nr_step_held = None
    elif b == 1 and st.nr_page == 1:
        arp_remember(st, st.group, st.sound)
        cfg = arp_cfg(st, st.group, st.sound)
        cfg['on'] = not cfg['on']
        arp_store(st, st.group, st.sound, cfg)
        st.toast = (f"ARP {'ON' if cfg['on'] else 'OFF'}  SND {st.sound:02d}", now + 1.5)


ARP_LANES = ('Veloc', 'Length', 'Transp', 'Ratch', 'Chance')
ARP_LIMITS = [(10, 200), (0, 2), (-24, 24), (1, 4), (0, 100)]   # force %, duree, transpo, ratchet, chance %


def arp_value_text(step: list, lane: int) -> str:
    """Valeur d'un pas, comme ArpView::valueText de l'appli."""
    v = step[lane + 1]
    if lane == 0 or lane == 4:
        return f'{v}%'
    if lane == 1:
        return ('Short', 'Normal', 'Tied')[v]
    if lane == 2:
        return f'{v:+d}' if v else '0'
    return f'x{v}'


def arp_remember(st: State, g: str, snd: int, coalesce: bool = False) -> None:
    """V6s1c : garde l'Arp du son avant un changement fait sur la Maschine (Shift + pad 1 = annuler).
    coalesce : les tours d'encodeur rapproches (< 0,7 s) sur le meme son font une seule etape."""
    now = time.monotonic()
    if coalesce and st.arp_undo and st.arp_undo[-1][:2] == (g, snd) and now - st.arp_undo_time < 0.7:
        st.arp_undo_time = now
        return
    st.arp_undo_time = now
    raw = st.sound_arps.get((g, snd))
    st.arp_undo.append((g, snd, json.loads(json.dumps(raw)) if raw else None))
    del st.arp_undo[:-20]
    st.arp_redo.clear()


def arp_undo(st: State, redo: bool = False) -> None:
    """V6s1c : Shift + pad 1 / 2 sur les pages ARP et STEPS : annuler / refaire un changement de l'Arp."""
    src, dst = (st.arp_redo, st.arp_undo) if redo else (st.arp_undo, st.arp_redo)
    if not src:
        st.toast = ('Nothing to redo' if redo else 'Nothing to undo', time.monotonic() + 1.5)
        return
    g, snd, raw = src.pop()
    cur = st.sound_arps.get((g, snd))
    dst.append((g, snd, json.loads(json.dumps(cur)) if cur else None))
    if raw:
        st.sound_arps[(g, snd)] = raw
    else:
        st.sound_arps.pop((g, snd), None)
    if not arp_cfg(st, g, snd)['on']:
        with ARP_LOCK:
            st.arp_runs.pop((g, snd), None)
    st.toast = (f"ARP {'REDO' if redo else 'UNDO'}  SND {snd:02d}", time.monotonic() + 1.5)


def arp_scale_transposes(st: State) -> list:
    """Transpositions de RANDOM : -12 a +12 dans la gamme du groupe (comme arpScaleTransposes)."""
    degrees = {d % 12 for d in st.scale()[1]}
    return [d for d in range(-12, 13) if d != 0 and d % 12 in degrees]


ARP_RANDOM_ALL_LANES = 0b111111                     # On, Velocity, Length, Transpose, Ratchet, Chance


def arp_random_settings() -> tuple:
    """V6y : reglages RANDOM de l'appli (menu de RANDOM : arpRandom/lane0-5, param0-3, amount) :
    (lignes, reglages, pourcentage). Sans reglage : les 6 lignes, aucun reglage, 100 %."""
    conf = app_settings()
    lanes = params = 0
    for k in range(6):
        if setting_bool(conf.get(f'arpRandom.lane{k}'), True):
            lanes |= 1 << k
    for k in range(4):
        if setting_bool(conf.get(f'arpRandom.param{k}'), False):
            params |= 1 << k
    return lanes, params, _clamp(_as_int(conf.get('arpRandom.amount', 100), 100), 0, 100)


def arp_randomize(cfg: dict, transposes: list, rng=random, lanes: int = ARP_RANDOM_ALL_LANES,
                  params: int = 0, amount: int = 100) -> None:
    """RANDOM : memes regles que ArpView::randomize ; lanes : un bit par ligne (On ... Chance) ;
    params : 1 vitesse, 2 sens, 4 octaves, 8 nombre de pas ; amount : chaque reglage coche change avec
    cette probabilite (V6y : avant, toujours les reglages par defaut)."""
    p = _clamp(amount, 0, 100) / 100

    def change():
        return rng.random() < p

    def pick(pairs):                                  # (valeur, poids)
        r = int(rng.random() * sum(w for _, w in pairs))
        for v, w in pairs:
            r -= w
            if r < 0:
                return v
        return pairs[0][0]
    if params & 1 and change():
        cfg['rate'] = pick([(3, 2), (4, 1), (5, 4), (6, 1), (7, 1)])   # 1/8 1/8T 1/16 1/16T 1/32
    if params & 2 and change():
        cfg['dir'] = pick([(0, 3), (1, 2), (2, 2), (3, 1), (4, 1)])
    if params & 4 and change():
        cfg['octaves'] = pick([(-1, 1), (0, 3), (1, 3), (2, 1)])
    if params & 8 and change():
        cfg['count'] = pick([(4, 1), (5, 1), (6, 1), (7, 1), (8, 3), (12, 1), (16, 3)])
    for k, step in enumerate(cfg['steps']):
        if lanes & 1 and change():
            step[0] = 1 if rng.random() < 0.75 else 0
        if lanes & 2 and change():
            step[1] = _clamp(70 + int(rng.random() * 60) + (30 if k % 4 == 0 else 0), 10, 200)   # accent sur les temps
        if lanes & 4 and change():
            step[2] = pick([(0, 30), (1, 55), (2, 15)])
        if lanes & 8 and change() and transposes:
            step[3] = 0 if rng.random() < 0.5 else transposes[int(rng.random() * len(transposes)) % len(transposes)]
        if lanes & 16 and change():
            step[4] = 1 if rng.random() < 0.88 else pick([(2, 7), (3, 2), (4, 1)])
        if lanes & 32 and change():
            step[5] = 100 if rng.random() < 0.7 else pick([(25, 1), (50, 2), (75, 3), (90, 2)])
    if lanes & 1:                                     # jouable : le pas 1, et au moins la moitie des pas
        steps, count = cfg['steps'], _clamp(cfg['count'], 1, 16)
        steps[0][0] = 1
        while sum(steps[k][0] for k in range(count)) < (count + 1) // 2:
            steps[int(rng.random() * count) % count][0] = 1


def nr_step_pad(st: State, pad: int, down: bool, pick: bool = False) -> None:
    """V6s1c : page STEPS : un pad = un pas. Appui : ce pas est choisi (encodeurs 1-5) ; relache
    sans avoir tourne d'encodeur : le pas s'allume / s'eteint (comme MainWindow::nrStepPad).
    V6s1e : pick (bouton 1 PICK tenu) : le pas est seulement choisi, jamais inverse."""
    if down:
        st.nr_step, st.nr_step_held, st.nr_step_turned = pad - 1, pad, pick
        return
    if st.nr_step_held != pad:
        return
    if not st.nr_step_turned:
        arp_remember(st, st.group, st.sound)
        cfg = arp_cfg(st, st.group, st.sound)
        cfg['steps'][pad - 1][0] ^= 1
        arp_store(st, st.group, st.sound, cfg)
    st.nr_step_held = None


def nr_knob(st: State, i: int, n: int) -> None:
    """Encodeurs du menu : REPEAT : 1 vitesse ; ARP (son choisi) : 1 vitesse, 2 sens, 3 octaves,
    7 nombre de pas, 8 swing ; STEPS (V6s1c) : 1 force, 2 duree, 3 transpo, 4 ratchet, 5 chance
    du pas choisi, 7 pas, 8 swing (comme MainWindow::nrStepsKnob)."""
    if st.nr_page == 0:
        if i == 0:
            st.nr_rate = (st.nr_rate + n) % len(NR_RATES)
        return
    cfg = arp_cfg(st, st.group, st.sound)
    before = arp_to_json(cfg)
    step = cfg['steps'][_clamp(st.nr_step, 0, 15)]
    if i == 6:
        cfg['count'] = _clamp(cfg['count'] + n, 1, 16)
    elif i == 7:
        cfg['swing'] = _clamp(cfg['swing'] + 5 * n, 0, 100)
    elif st.nr_page == 2 and i <= 4:                  # V6s1c : page STEPS : le pas choisi
        lo, hi = ARP_LIMITS[i]
        step[i + 1] = _clamp(step[i + 1] + (5 * n if i in (0, 4) else n), lo, hi)
        if st.nr_step_held is not None:
            st.nr_step_turned = True                  # pad tenu + encodeur : on regle, on n'inverse pas
    elif st.nr_page == 1 and i == 0:
        cfg['rate'] = _clamp(cfg['rate'] + n, 0, len(NR_RATES) - 1)
    elif st.nr_page == 1 and i == 1:
        cfg['dir'] = _clamp(cfg['dir'] + n, 0, len(ARP_DIRS) - 1)
    elif st.nr_page == 1 and i == 2:
        cfg['octaves'] = _clamp(cfg['octaves'] + n, -3, 3)
    after = arp_to_json(cfg)
    if after != before:
        arp_remember(st, st.group, st.sound, coalesce=True)
        arp_store(st, st.group, st.sound, cfg)


def repeat_tick(st: State) -> None:
    """Note Repeat (NOTE REPEAT, ou LOCK) : les pads tenus se rejouent a la vitesse choisie.
    V6s1b : les pads dont le son a son Arp allume n'ont pas de notes ici (leur arpege les joue)."""
    if not st.nr_active or not (st.held_play or st.rep_hold):
        return
    now = time.monotonic()
    if st.playing:                                   # V6o : en lecture, sur la grille de la mesure (comme l'appli)
        dur = 60 / st.bpm / 4
        pos = st.playhead - 1 + (now - (st.next_row_time - dur)) / dur   # position en lignes
        step = 4 / NR_RATES[st.nr_rate][1]           # intervalle en lignes (1/16 = 1)
        t = int((pos / step) // 1 + (1 if (pos / step) % 1 > 1 - 1e-6 else 0))
        # une seule note par point de grille, et seulement quand sa ligne est passee par l'horloge
        # (sinon, en REC, la note enregistree serait jouee une 2e fois par le pattern)
        if t == st.nr_last_tick or pos - t * step >= step * 0.5 or int(t * step + 1e-6) > st.playhead - 1:
            return
        st.nr_last_tick = t
    else:
        if now < st.nr_next:
            return
        st.nr_next = now + nr_interval(st)
        st.nr_last_tick = None
    try:                                             # V6s1f : + les pads relaches gardes par HOLD
        held = [(h[0], h[1], h[2]) for h in list(st.held_play.values()) + list(st.rep_hold.values())]
    except RuntimeError:                             # pad frappe pendant la lecture : au prochain tour
        return
    for t0, vel, lst in held:
        if st.playing and now - t0 < nr_interval(st) * 0.5:
            continue                                 # V6o : frappe a l'instant : il vient de sonner
        by_sound: dict[int, list] = {}
        for snd, n in lst:
            v = out_vel(st, st.group, snd, vel)
            if v:
                play_note(st, st.group, snd, v, n, nr_interval(st) * 0.8)
            by_sound.setdefault(snd, []).append(n)
        if st.recording and st.playing:              # un accord reste un accord dans la case
            for snd, ns in by_sound.items():
                record(st, snd, tuple(ns) if len(ns) > 1 else ns[0], vel)


def live_pad_on(st: State, pad: int, vel: int, notes: list) -> None:
    """Pad frappe (fil du lecteur, le son part TOUT DE SUITE) : notes [(son, note)] de sound_for.
    V6s1b : si le son a son Arp allume, c'est son arpege qui joue (il passe avant le Repeat)."""
    old = st.held_play.get(pad)
    if old:                          # frappe sans relachement recu : on libere d'abord
        release_notes(st, old[3], old[2])
    # V6s1b : le son a son Arp allume : c'est son arpege qui joue (il passe avant le Repeat)
    group = st.group
    arp_snd = arp_target(st, group, notes)
    st.pad_arp[pad] = arp_snd is not None
    # V6s1f : HOLD + Repeat : une frappe quand aucun pad ne se repete sous les doigts remplace les pads
    # gardes ; le meme pad frappe a nouveau quitte la liste des gardes (il est de nouveau tenu)
    if st.rep_hold and notes and not arp_snd:
        if not any(h[2] for h in list(st.held_play.values())):
            st.rep_hold.clear()
        st.rep_hold.pop(pad, None)
    # le groupe est garde : la fin de note ira au bon groupe meme s'il a change
    st.held_play[pad] = (time.monotonic(), vel, [] if arp_snd else notes, group)
    if arp_snd:
        arp_press(st, ('pad', pad), group, arp_snd, [(n, vel) for _, n in notes])
        notes = []
    elif st.nr_active and notes:
        st.nr_next = time.monotonic() + nr_interval(st)
    linked = []
    for snd, note in notes:
        v = out_vel(st, st.group, snd, vel)
        if v:
            linked += play_note(st, st.group, snd, v, note)   # moteur, ou MIDI OUT
    if linked:
        st.link_held[pad] = linked


def live_pad_off(st: State, pad: int) -> None:
    """Pad relache : fin de ses notes, de ses sons lies ; V6s1b : ses notes quittent l'arpege ;
    V6s1f : Repeat + HOLD : le pad continue de se repeter (st.rep_hold)."""
    held = st.held_play.pop(pad, None)
    if held:
        release_notes(st, held[3], held[2])
        if held[2] and st.nr_active and st.arp_hold:
            st.rep_hold[pad] = held
    arp_release(st, ('pad', pad))  # V6s1b : ses notes quittent l'arpege (sauf HOLD)
    for g2, s2, n2 in st.link_held.pop(pad, []):   # sons lies tenus
        release_notes(st, g2, [(s2, n2)])


def tap_tempo(st: State) -> None:
    """Chaque appui sur TEMPO est un 'tap' : le tempo suit l'ecart moyen des derniers taps."""
    now = time.monotonic()
    st.taps = [t for t in st.taps if now - t < 2.0] + [now]   # au-dela de 2 s : on recommence
    st.taps = st.taps[-5:]
    if len(st.taps) >= 2:
        gaps = [b - a for a, b in zip(st.taps, st.taps[1:])]
        st.bpm = max(40, min(240, round(60 / (sum(gaps) / len(gaps)))))


def edit_cell(st: State, is_note: bool, n: int) -> None:
    """Change la note (demi-tons) ou le volume de la case sous le curseur, si elle existe."""
    cell = st.grid[st.cursor][st.sound - 1]
    if not cell:
        return
    snapshot(st, coalesce=True)
    note, vol = cell[0], cell[1]
    if is_note and isinstance(note, tuple):           # accord : tout l'accord est transpose
        if all(0 <= x + n <= 119 for x in note):
            note = tuple(x + n for x in note)
    elif is_note:
        note = max(0, min(119, note + n))
    else:
        vol = max(1, min(127, vol + n))
    st.grid[st.cursor][st.sound - 1] = (note, vol) + tuple(cell[2:])     # la duree est gardee


OFF = -1                                             # "aucun pattern" (groupe silencieux)


def pattern_length(st: State, g: str) -> int:
    return st.patterns[g][st.pat_index[g]]['length']


def new_pattern(length: int = 16) -> dict:
    return {'grid': [[None] * 16 for _ in range(ROWS)], 'length': length, 'name': ''}


def apply_pattern(st: State, g: str, idx: int) -> None:
    """Le groupe g passe au pattern idx (il repart de sa premiere ligne)."""
    if st.patterns[g][idx] is None:
        st.patterns[g][idx] = new_pattern()
    st.pat_index[g] = idx
    st.pat_off.discard(g)
    st.grids[g] = st.patterns[g][idx]['grid']
    st.pat_start[g] = st.playhead
    if g == st.group:
        st.cursor = min(st.cursor, st.length - 1)
        st.step_manual = None


def select_pattern(st: State, g: str, idx: int) -> None:
    """Choisir un pattern : tout de suite a l'arret, a la fin du pattern en cours en lecture."""
    if idx == OFF:                                   # aucun pattern : le groupe se tait
        set_off(st, g)
        return
    if st.patterns[g][idx] is None:
        st.patterns[g][idx] = new_pattern(pattern_length(st, g))
    if st.playing and (idx != st.pat_index[g] or g in st.pat_off):
        st.pat_queue[g] = idx
    else:
        st.pat_queue.pop(g, None)
        apply_pattern(st, g, idx)


def set_off(st: State, g: str) -> None:
    """Le groupe n'a plus de pattern (silence) : tout de suite a l'arret, a la fin du pattern
    en lecture. Son pattern reste en memoire (on le reprend en le choisissant)."""
    if st.playing and g not in st.pat_off:
        st.pat_queue[g] = OFF
    else:
        st.pat_queue.pop(g, None)
        st.pat_off.add(g)


def reset_playback(st: State) -> None:
    """Retour au debut : tous les patterns repartent de leur premiere ligne."""
    st.playhead = 0
    st.pending = []                                   # notes decalees en attente : oubliees
    st.arr_pos = st.arr_rows = 0                      # SONG : depuis le debut
    for g, idx in list(st.pat_queue.items()):
        if idx == OFF:
            st.pat_off.add(g)
        else:
            apply_pattern(st, g, idx)
    st.pat_queue.clear()
    if st.scene_fx_pending is not None:              # V6t : la scene en attente demarre ici
        apply_scene_fx(st, st.scene_fx_pending)
        st.scene_fx_pending = None
    for g in GROUPS:
        st.pat_start[g] = 0


def pattern_pad(st: State, pad: int, vel: int) -> None:
    """Mode PATTERN : pad = pattern de la banque ; DUPLICATE + pad = copier le pattern choisi
    ici ; ERASE + pad = effacer."""
    g, idx = st.group, st.pat_bank * 16 + pad - 1
    if 'shift' in st.held:                           # Shift + pad : serigraphie, pattern choisi
        pattern_function(st, pad)
        return
    if 'erase' in st.held:
        if idx == st.pat_index[g]:                   # pattern en cours : il devient vide
            st.patterns[g][idx] = new_pattern(st.length)
            apply_pattern(st, g, idx)
        else:
            st.patterns[g][idx] = None
            if st.pat_queue.get(g) == idx:
                st.pat_queue.pop(g)
    elif (idx == st.pat_index[g] and g not in st.pat_off and 'duplicate' not in st.held
          and st.pat_queue.get(g) is None):
        set_off(st, g)                               # re-taper le pattern choisi : aucun pattern
    elif 'duplicate' in st.held:
        src = st.patterns[g][st.pat_index[g]]
        st.patterns[g][idx] = {'grid': [row[:] for row in src['grid']], 'length': src['length'],
                               'name': pattern_copy_name(st, g, src.get('name', ''), st.pat_index[g], idx)}   # V6y4
        select_pattern(st, g, idx)
    else:
        select_pattern(st, g, idx)


def copy_sound(st: State, src: tuple, dst: tuple) -> None:
    """Copie un son (sample, boucle, sens, synthe, enveloppe, volume, reglages) ; comme DAW Pulses."""
    if src == dst:
        return
    for table in (st.samples, st.loops):
        if src in table:
            table[dst] = json.loads(json.dumps(table[src]))
        else:
            table.pop(dst, None)
    st.reverse.discard(dst)
    if src in st.reverse:
        st.reverse.add(dst)
    st.poly.pop(dst, None)
    if src in st.poly:
        st.poly[dst] = st.poly[src]
    eff = st.eff_synth(*src)                         # le synthe reel (celui du pad depend du pad)
    st.synth.pop(dst, None)
    if st.eff_synth(*dst) != eff:
        st.synth[dst] = eff
    st.env[dst] = dict(st.env[src])
    st.sound_vol[dst] = st.sound_vol[src]
    st.params[dst] = list(st.params[src])
    for table in (st.sound_links, st.sound_cuts):   # sons lies et coupures suivent le son
        if src in table:
            table[dst] = list(table[src])
        else:
            table.pop(dst, None)
    if st.sound_names.get(src):                      # V6r : le nom suit le son
        st.sound_names[dst] = st.sound_names[src]
    else:
        st.sound_names.pop(dst, None)
    if st.sound_arps.get(src):                       # V6s1a : l'Arp suit le son (comme DAW Pulses)
        st.sound_arps[dst] = json.loads(json.dumps(st.sound_arps[src]))
    else:
        st.sound_arps.pop(dst, None)


def duplicate_pad(st: State, pad: int) -> None:
    """DUPLICATE tenu : 1er pad = la source, pad suivant = la cible (aussi dans un autre groupe :
    DUPLICATE + pad, groupe, pad)."""
    now = time.monotonic()
    src = st.dup_src
    if not src or src[0] != 'sound':
        st.dup_src = ('sound', st.group, pad)
        st.toast = (f'Copy {st.group} {pad:02d} {st.sound_name(pad)} to ? (pad)', now + 3)
        return
    if (src[1], src[2]) == (st.group, pad):
        return
    sound_undo_push(st, [(st.group, pad)], f'duplicate on {st.group} {pad:02d}')   # V6v7
    copy_sound(st, (src[1], src[2]), (st.group, pad))
    sync_samples(st)
    st.dup_src = None
    st.toast = (f'Sound {src[1]} {src[2]:02d} copied to {st.group} {pad:02d}', now + 2)


def set_group(st: State, g: str) -> None:
    """V6y4 : changer de groupe ; chaque groupe retrouve son dernier son choisi (jamais choisi :
    le 1er pad qui porte un son, sinon 1). Avant : le numero du son restait celui de l'autre groupe."""
    if g == st.group:
        return
    st.group_sound[st.group] = st.sound
    if st.user_edit:                                 # RC4b2e : EDIT des accords : range avant de changer
        st.user_edit = False
        save_user_chords(st)
    store_group_pads(st)                             # RC4b2e : Pad Mode / Keyboard / Chords par groupe
    st.group = g
    apply_group_pads(st)
    st.sound = st.group_sound.get(g) or next((k for k in range(1, 17) if st.instrument(g, k)), 1)


def pattern_copy_name(st: State, g: str, name: str, src: int, dst: int) -> str:
    """V6y4 : nom d'une copie de pattern (DUPLICATE, Paste) : « NOM #2 », « #3 »... le premier libre
    du groupe (la case cible ne compte pas) ; sans nom : « P5 #2 » (P + case de la source) ; NAME_LEN
    lettres au plus. Meme regle que DAW Pulses (Sequencer::copyName)."""
    base = (name or '').strip()
    m = re.match(r'^(.*?)\s*#\d+$', base)
    if m and m.group(1).strip():
        base = m.group(1).strip()
    if not base:
        base = f'P{src + 1}'
    taken = {(p or {}).get('name', '') for k, p in enumerate(st.patterns[g]) if k != dst and p}
    for n in range(2, 1000):
        tag = f'#{n}'
        cand = f'{base} {tag}'
        if len(cand) > NAME_LEN:
            cand = base + tag
        if len(cand) > NAME_LEN:
            cand = base[:NAME_LEN - len(tag)].strip() + tag
        if cand not in taken:
            return cand
    return base


def duplicate_group(st: State, g: str) -> None:
    """DUPLICATE tenu : 1er groupe = la source, groupe suivant = la cible (16 sons, patterns,
    volume). Avec un son en attente (DUPLICATE + pad) : le groupe s'ouvre pour choisir le pad."""
    now = time.monotonic()
    src = st.dup_src
    if src and src[0] == 'sound':                    # son en attente : on va dans ce groupe
        set_group(st, g)
        st.toast = (f'Copy {src[1]} {src[2]:02d} to group {g}: pad ?', now + 3)
        return
    if not src:
        st.dup_src = ('group', g)
        st.toast = (f'Copy group {g} to ? (group)', now + 3)
        return
    if src[1] == g:
        return
    snapshot(st)
    for s in range(1, 17):
        copy_sound(st, (src[1], s), (g, s))
        for table in (st.sound_links, st.sound_cuts):   # vise son propre groupe : vise le nouveau
            if (g, s) in table:
                table[(g, s)] = [(g if x == src[1] else x, y) for x, y in table[(g, s)]]
    st.patterns[g] = [None if p is None else json.loads(json.dumps(p)) for p in st.patterns[src[1]]]
    st.pat_index[g] = st.pat_index[src[1]]
    st.grids[g] = st.patterns[g][st.pat_index[g]]['grid']   # V6y : la grille jouee = le pattern copie
    if g == st.group:                                # (avant : l'ancienne grille restait jouee / modifiee)
        st.cursor = min(st.cursor, st.length - 1)
    st.group_vol[g] = st.group_vol[src[1]]
    st.kit_names[g] = st.kit_names[src[1]]
    store_group_pads(st)                             # RC4b2e : la copie se joue comme la source
    st.group_pads.pop(g, None)
    if st.group_pads.get(src[1]):
        st.group_pads[g] = dict(st.group_pads[src[1]])
    apply_group_pads(st)
    sync_samples(st)
    st.dup_src = None
    st.toast = (f'Group {src[1]} copied to {g}', now + 2)


def erase_group(st: State, g: str) -> None:
    """V6d1 : SHIFT + ERASE tenus + groupe, deux fois de suite (3 s) : le groupe redevient vide, comme
    Delete Group dans DAW Pulses (16 sons, patterns, volume, nom du kit, effets, mute / solo)."""
    now = time.monotonic()
    ask = st.erase_ask
    if not ask or ask[0] != g or now > ask[1]:       # 1er appui : demander confirmation
        st.erase_ask = (g, now + 3)
        st.toast = (f'DELETE GROUP {g}? press {g} again', now + 3)
        return
    st.erase_ask = None
    for s in range(1, 17):
        snd = (g, s)
        for table in (st.samples, st.loops, st.poly, st.sound_links, st.sound_cuts, st.sound_names,
                      st.sound_arps):                # V6s1a : l'Arp du son aussi
            table.pop(snd, None)
        st.reverse.discard(snd)
        st.sound_muted.discard(snd)
        st.synth[snd] = 0                            # aucun instrument (comme « None »)
        st.env[snd] = default_env(s)
        st.sound_vol[snd] = 100
        st.params[snd] = [100, 64, 64, 90]
        st.fx[sound_chain(g, s)] = [None] * FX_SLOTS
        st.fx_off[sound_chain(g, s)] = False
    st.fx[g] = [None] * FX_SLOTS
    st.fx_off[g] = False
    st.patterns[g] = [None] * PAT_SLOTS
    st.patterns[g][0] = new_pattern(16)
    st.pat_index[g] = 0
    st.grids[g] = st.patterns[g][0]['grid']
    st.pat_queue.pop(g, None)
    st.group_vol[g] = 100
    st.kit_names[g] = ''
    store_group_pads(st)
    st.group_pads.pop(g, None)                       # RC4b2e : comme un groupe neuf : Pad Mode
    apply_group_pads(st)
    st.muted.discard(g)
    st.solo.discard(g)
    if g == st.group:
        st.cursor = min(st.cursor, st.length - 1)
    sync_samples(st)
    sync_mutes(st)
    st.toast = (f'Group {g} erased', now + 2)


def pattern_function(st: State, pad: int) -> None:
    """Mode PATTERN, Shift + pad (serigraphie MK3) sur le pattern choisi du groupe : 1 / 3
    annuler, 2 / 4 refaire, 9 Clear, 11 Copy, 12 Paste, 13 / 14 demi-ton, 15 / 16 octave
    (pistes melodiques 5-16), 5 / 6 Quantize."""
    g, now = st.group, time.monotonic()
    idx = st.pat_index[g]
    pat = st.patterns[g][idx]
    label = f'P{idx + 1:02d} {g}'
    if pad in (1, 2, 3, 4):
        undo(st, redo=pad in (2, 4))
        return
    if pad in (5, 6):                                # Quantize 100 % / 50 % : tout le pattern
        snapshot(st)
        moved = quantize(pat['grid'], range(pat['length']), range(16), 1.0 if pad == 5 else 0.5)
        st.toast = (f"{label} quantized {'100' if pad == 5 else '50'}%"
                    + ('' if moved else ' (already on the grid)'), now + 2)
        return
    if pad == 11:
        st.clip_pattern = {'grid': [row[:] for row in pat['grid']], 'length': pat['length'],
                           'name': pat.get('name', ''), 'slot': st.pat_index[g]}   # V6y4 : case copiee
        st.toast = (f'{label} copied', now + 2)
        return
    if pad == 12 and not st.clip_pattern:
        st.toast = ('Nothing to paste (Shift + pad 11 = copy)', now + 2)
        return
    if pad not in (9, 12, 13, 14, 15, 16):
        return
    snapshot(st)                                     # Shift + pad 1 : annuler
    if pad == 9:                                     # Clear : pattern vide (meme longueur)
        for r in range(ROWS):
            pat['grid'][r] = [None] * 16
        msg = f'{label} cleared'
    elif pad == 12:                                  # Paste : contenu, longueur et nom
        clip = st.clip_pattern
        for r in range(ROWS):
            pat['grid'][r] = clip['grid'][r][:]
        pat['length'] = clip['length']
        pat['name'] = pattern_copy_name(st, g, clip['name'], clip.get('slot', 0), st.pat_index[g])   # V6y4 : « #2 »
        st.cursor = min(st.cursor, pat['length'] - 1)
        msg = f'Pasted into {label}'
    else:                                            # transposer les pistes melodiques
        n = {13: -1, 14: 1, 15: -12, 16: 12}[pad]
        for r in range(ROWS):
            for t in range(4, 16):
                cell = pat['grid'][r][t]
                if cell:
                    notes = tuple(max(0, min(127, x + n)) for x in cell_notes(cell[0]))
                    pat['grid'][r][t] = (notes if len(notes) > 1 else notes[0],) + tuple(cell[1:])
        amount = f"Oct {'+' if n > 0 else '-'}1" if abs(n) == 12 else f"{'+' if n > 0 else ''}{n} semitone"
        msg = f'{label} {amount} (tracks 5-16)'
    st.toast = (msg, now + 2)


def scene_lock_label(st: State) -> str:
    """V6y6 : legende de Shift + pad 16 en mode SCENE : LOCK, ou UNLOCK si la scene en cours l'est."""
    return 'UNLOCK' if st.scene_current in st.scene_locked else 'LOCK'


def scene_function(st: State, pad: int) -> None:
    """Mode SCENE, Shift + pad : 9 Clear, 11 Copy, 12 Paste, 16 Lock (V6y6), sur la scene choisie."""
    now, cur = time.monotonic(), st.scene_current
    if cur is None:
        st.toast = ('Choose a scene first', now + 2)
        return
    label = f'S{cur + 1:02d}'
    if pad == 16:                                    # V6y6 : verrouiller / deverrouiller (enregistre)
        if not st.scenes[cur]:
            st.toast = (f'{label} is empty', now + 2)
        elif cur in st.scene_locked:
            st.scene_locked.discard(cur)
            st.toast = (f'{label} unlocked', now + 2)
        else:
            st.scene_locked.add(cur)
            st.toast = (f'{label} locked', now + 2)
        return
    if pad in (9, 12) and cur in st.scene_locked:     # verrouillee : ni coller, ni effacer
        st.toast = (f'{label} is locked', now + 2)
        return
    if pad == 11 and st.scenes[cur]:
        st.clip_scene = (dict(st.scenes[cur]), st.scene_names[cur], dict(st.scene_fx[cur] or {}))   # V6t : + effets
        st.toast = (f'{label} copied', now + 2)
    elif pad == 12:
        if not st.clip_scene:
            st.toast = ('Nothing to paste (Shift + pad 11 = copy)', now + 2)
            return
        st.scenes[cur], st.scene_names[cur] = dict(st.clip_scene[0]), st.clip_scene[1]
        st.scene_fx[cur] = dict(st.clip_scene[2]) if len(st.clip_scene) > 2 and st.clip_scene[2] else None
        st.toast = (f'Pasted into {label}', now + 2)
    elif pad == 9:
        st.scenes[cur], st.scene_names[cur], st.scene_fx[cur] = None, '', None
        st.scene_current = None
        st.toast = (f'{label} cleared', now + 2)


def double_pattern(st: State) -> None:
    """Shift + DUPLICATE (DOUBLE) : le pattern choisi double de longueur, contenu recopie."""
    now = time.monotonic()
    if st.length * 2 > ROWS:
        st.toast = (f'Double: {ROWS} lines maximum', now + 2)
        return
    snapshot(st)
    n = st.length
    for r in range(n):
        st.grid[n + r] = st.grid[r][:]
    st.length = n * 2
    st.toast = (f'Doubled: {n} -> {n * 2} lines', now + 2)
    st.len_flash = now + 1.2


# --- Projets (bouton FILE) : patterns, scenes, tempo, sons... dans un dossier .fuzzy -----
PROJECTS_DIR = Path(__file__).with_name('projects')
PROJECT_VERSION = 1


def project_folder(name: str, base: Path | None = None) -> Path:
    """Dossier NOM.fuzzy ; base (RC4b2e) : ailleurs que dans le dossier du pilote."""
    safe = ''.join(c if c.isalnum() or c in '-_' else '_' for c in name.strip()) or 'UNTITLED'
    return (base or PROJECTS_DIR) / f'{safe}.fuzzy'


def list_projects(base: Path | None = None) -> list:
    folder = base or PROJECTS_DIR
    try:
        return sorted(p.stem for p in folder.glob('*.fuzzy') if (p / 'project.json').exists())
    except OSError:
        return []


def opened_folder(st: State) -> Path:
    """RC4b2e : dossier du projet ouvert. Un nom venu de DAW Pulses (accents, espaces) garde son dossier."""
    base = st.project_dir or PROJECTS_DIR
    if st.project_file and project_folder(st.project_name).stem == project_folder(st.project_file).stem:
        return base / f'{st.project_file}.fuzzy'
    return project_folder(st.project_name, st.project_dir)


def project_data(st: State) -> dict:
    """Tout ce qui fait le morceau (pas les reglages de l'appareil : ceux-la restent dans
    fuzzy_settings.json)."""
    groups = {}
    pads = {**st.group_pads, st.group: group_pads_now(st)}   # RC4b2e
    for g in GROUPS:
        pats = []
        for idx, pat in enumerate(st.patterns[g]):
            if pat is None:
                continue
            cells = [[r, t, list(c[0]) if isinstance(c[0], tuple) else c[0], c[1]]
                     + ([c[2]] if len(c) > 2 else [])          # duree (lignes) si > 1
                     + ([c[3]] if len(c) > 3 else [])          # decalage fin (1/24 de ligne)
                     for r in range(ROWS) for t, c in enumerate(pat['grid'][r]) if c]
            pats.append({'index': idx, 'name': pat.get('name', ''), 'length': pat['length'],
                         'cells': cells})
        groups[g] = {'patterns': pats, 'current': st.pat_index[g], 'off': g in st.pat_off,
                     'name': st.group_names[g],
                     **({'fx': fx_list(st, g)} if any(st.fx[g]) else {}),
                     **({'fx_off': True} if any(st.fx[g]) and st.fx_off[g] else {}),
                     'volume': st.group_vol[g], 'pan': st.group_pan[g], 'key': st.keys[g],
                     **({'pad_shift': st.pad_shifts[g]} if st.pad_shifts.get(g) else {}),   # lot 6
                     **({'app_pads': pads[g]} if pads.get(g) else {}),                      # RC4b2e
                     'kit': st.kit_names[g],
                     'sounds': {str(s): {'volume': st.sound_vol[(g, s)], 'params': st.params[(g, s)],
                                         'envelope': st.env[(g, s)],
                                         **({'sample': st.samples[(g, s)]} if (g, s) in st.samples else {}),
                                         **({'name': st.sound_names[(g, s)]} if st.sound_names.get((g, s)) else {}),
                                         **({'arp': st.sound_arps[(g, s)]} if st.sound_arps.get((g, s)) else {}),   # V6s1a
                                         **({'loop': st.loops[(g, s)]} if (g, s) in st.loops else {}),
                                         **({'reverse': True} if (g, s) in st.reverse else {}),
                                         **({'polyphony': st.poly[(g, s)]} if st.poly.get((g, s), 4) != 4 else {}),
                                         **({'links': [f'{x}-{y:02d}' for x, y in st.sound_links[(g, s)]]}
                                            if st.sound_links.get((g, s)) else {}),
                                         **({'cuts': [f'{x}-{y:02d}' for x, y in st.sound_cuts[(g, s)]]}
                                            if st.sound_cuts.get((g, s)) else {}),
                                         **({'synth': SYNTHS[st.synth[(g, s)] - 1] if st.synth[(g, s)] else 'None'}
                                            if (g, s) in st.synth else {}),
                                         **({'fx': fx_list(st, sound_chain(g, s))}      # V5g
                                            if any(st.fx[sound_chain(g, s)]) else {}),
                                         **({'fx_off': True} if any(st.fx[sound_chain(g, s)])
                                            and st.fx_off[sound_chain(g, s)] else {})}
                                for s in range(1, 17)}}
    scenes = [{'index': i, 'name': st.scene_names[i], 'groups': sc,
               **({'locked': True} if i in st.scene_locked else {}),
               **({'fx': {c: 'off' if off else 'on' for c, off in st.scene_fx[i].items()}}   # V6t
                  if st.scene_fx[i] else {})}
              for i, sc in enumerate(st.scenes) if sc]
    return {'format': 'fuzzy-proto', 'version': PROJECT_VERSION, 'name': st.project_name,
            'bpm': st.bpm, 'swing': st.swing, 'master': st.master, 'linked': sorted(st.linked),
            'groups': groups, 'scenes': scenes,
            **({'master_fx': fx_list(st, 'MASTER')} if any(st.fx['MASTER']) else {}),
            **({'master_fx_off': True} if any(st.fx['MASTER']) and st.fx_off['MASTER'] else {}),
            'arrangement': st.arrangement, 'arr_loop': st.arr_loop, 'song_mode': st.arr_on}


def project_text(st: State) -> str:
    return json.dumps(project_data(st), indent=1, sort_keys=True)


# 08/12 : un projet de DAW Pulses contient des choses que le pilote ne gere pas (pistes du Multi,
# Songs, couleurs des groupes et des scenes, « Solo affects all », futures cles...). A l'enregistrement,
# le pilote les reprend du projet lu ; seules les cles qu'il gere lui-meme sont remplacees (une cle
# geree absente = effacee par le pilote, elle ne revient pas).
TOP_KEYS = {'format', 'version', 'name', 'bpm', 'swing', 'master', 'linked', 'groups', 'scenes',
            'master_fx', 'master_fx_off', 'arrangement', 'arr_loop', 'song_mode'}
GROUP_KEYS = {'patterns', 'current', 'off', 'name', 'fx', 'fx_off', 'volume', 'pan', 'key', 'kit', 'sounds', 'pad_shift',
              'app_pads'}
SOUND_KEYS = {'volume', 'params', 'envelope', 'sample', 'name', 'arp', 'loop', 'reverse', 'polyphony',
              'links', 'cuts', 'synth', 'fx', 'fx_off'}
SCENE_KEYS = {'index', 'name', 'groups', 'locked', 'fx'}   # V6t : fx
PATTERN_KEYS = {'index', 'name', 'length', 'cells'}


def _keep(new: dict, old, known: set) -> dict:
    """new + les cles de old que le pilote ne gere pas."""
    if isinstance(old, dict):
        for k, v in old.items():
            if k not in known and k not in new:
                new[k] = v
    return new


def _by_index(items) -> dict:
    return {it.get('index'): it for it in items or [] if isinstance(it, dict)}


def merge_project(data: dict, raw: dict) -> dict:
    """Le projet a ecrire = ce que le pilote gere (data) + le reste du projet lu (raw)."""
    if not raw:
        return data
    out = _keep(dict(data), raw, TOP_KEYS)
    raw_groups = raw.get('groups') or {}
    for g, gd in out['groups'].items():
        old = raw_groups.get(g) or {}
        _keep(gd, old, GROUP_KEYS)
        old_sounds = old.get('sounds') or {}
        for s, sd in gd['sounds'].items():
            _keep(sd, old_sounds.get(s), SOUND_KEYS)
        old_pats = _by_index(old.get('patterns'))
        for pd in gd['patterns']:
            _keep(pd, old_pats.get(pd['index']), PATTERN_KEYS)
    old_scenes = _by_index(raw.get('scenes'))
    for sc in out['scenes']:
        _keep(sc, old_scenes.get(sc['index']), SCENE_KEYS)
    return out


# 08/12 (comme DAW Pulses) : un fichier range DANS le dossier du projet (plugins/, samples/, effets)
# est ecrit en chemin relatif ; le projet peut etre deplace ou renomme. En memoire : chemins complets.
def map_paths(obj, fn):
    """Applique fn aux valeurs des cles « sample » et « file » (sons, effets, clips du Multi)."""
    if isinstance(obj, list):
        return [map_paths(v, fn) for v in obj]
    if not isinstance(obj, dict):
        return obj
    return {k: (fn(v) if k in ('sample', 'file') and isinstance(v, str) and v else map_paths(v, fn))
            for k, v in obj.items()}


def rel_path(path: str, folder: Path) -> str:
    p = Path(path)
    if not p.is_absolute():
        return path
    # 08/12 : un raccourci dans le chemin (Mac : /var -> /private/var) : on compare les chemins tels
    # qu'ecrits, puis depliés (raccourcis suivis) ; l'un des deux suffit
    for full, base in ((os.path.normpath(str(p)), os.path.normpath(os.path.abspath(str(folder)))),
                       (os.path.realpath(str(p)), os.path.realpath(str(folder)))):
        try:
            return Path(full).relative_to(Path(base)).as_posix()
        except ValueError:
            pass
    return path


def abs_path(path: str, folder: Path) -> str:
    p = Path(path)
    if not p.is_absolute():
        return os.path.normpath(str(folder.resolve() / p))
    if p.exists():
        return path
    kit = path.replace('/Fuzzy Test Kit/', '/Fuzzy Base Kit/')   # 25/12 : le kit a change de nom (memes sons)
    if kit != path and Path(kit).exists():
        return kit
    at = path.lower().rfind('.fuzzy/')                # ancien projet deplace : meme place dans ce projet
    if at >= 0:
        moved = folder.resolve() / path[at + 7:]
        if moved.exists():
            return os.path.normpath(str(moved))
    return path


def project_modified(st: State) -> bool:
    return project_text(st) != st.saved_text or bool(st.fx_dirty)   # V6v1 / V6v8 : plugin regle par EDIT


def save_project(st: State) -> str:
    """Ecrit projects/<NOM>.fuzzy/project.json (l'ancienne version devient project.bak.json)."""
    if st.project_dir and not st.project_dir.is_dir():   # RC4b2e : disque debranche
        raise OSError(f'{st.project_dir} not found')
    folder = opened_folder(st)
    folder.mkdir(parents=True, exist_ok=True)
    fx_save_states(st, folder)                        # V6v1 : reglages des effets ouverts par EDIT
    plugin_save_states(st, folder)                    # V6v8 : et des plugins instruments
    path = folder / 'project.json'
    text = project_text(st)
    if path.exists():
        path.replace(folder / 'project.bak.json')
    disk = map_paths(merge_project(project_data(st), st.project_raw),      # 08/12 : garde le reste du projet
                     lambda p: rel_path(p, folder))                         # 08/12 : chemins relatifs
    path.write_text(json.dumps(disk, indent=1, sort_keys=True))
    st.saved_text = text
    st.project_file = folder.stem                     # le fichier de ce projet
    return str(path)


def would_overwrite(st: State) -> bool:
    """Enregistrer ecraserait un AUTRE projet (meme nom) que celui qu'on a ouvert ?"""
    stem = opened_folder(st).stem
    return stem in list_projects(st.project_dir) and stem != st.project_file


def quick_save(st: State, note: str = '') -> None:
    """Shift + FILE : enregistrer tout de suite, avec un message (RC4b2e : disque debranche aussi)."""
    if would_overwrite(st):
        st.toast = (f'{st.project_name} exists: use FILE > SAVE', time.monotonic() + 2)
        return
    try:
        save_project(st)
        st.toast = (f'Saved: {st.project_name}{note}', time.monotonic() + 2)
    except OSError as e:
        st.toast = ('NOT saved: disk or folder not found', time.monotonic() + 4)
        print('Projet NON enregistre :', e)


def save_on_quit(st: State) -> str:
    """En quittant : le morceau est toujours enregistre. RC4b2e : son disque n'est plus la : une copie
    dans le dossier du pilote, sous un nom libre."""
    if would_overwrite(st):                          # jamais par-dessus un autre projet
        st.project_name = unique_name(st.project_name, st.project_dir)
    try:
        return save_project(st)
    except OSError:
        if st.project_dir is None:
            raise
        st.project_dir, st.project_file = None, None
        st.project_name = unique_name(st.project_name)
        return save_project(st)


def unique_name(base: str, folder: Path | None = None) -> str:
    names = set(list_projects(folder))
    if project_folder(base).stem not in names:
        return base
    n = 2
    while project_folder(f'{base}-{n}').stem in names:
        n += 1
    return f'{base}-{n}'


def copy_project(name: str, base: Path | None = None) -> str:
    """Copie le projet `name` sous un nouveau nom (NOM-2, NOM-3...), dans le meme dossier."""
    import shutil
    new = unique_name(name, base)
    shutil.copytree((base or PROJECTS_DIR) / f'{name}.fuzzy', project_folder(new, base))
    path = project_folder(new, base) / 'project.json'
    data = json.loads(path.read_text())
    data['name'] = new
    path.write_text(json.dumps(data, indent=1, sort_keys=True))
    return new


def delete_project(name: str) -> None:
    """Supprime projects/<name>.fuzzy (et rien en dehors du dossier projects)."""
    import shutil
    folder = (PROJECTS_DIR / f'{name}.fuzzy').resolve()
    if folder.parent == PROJECTS_DIR.resolve() and folder.suffix == '.fuzzy' and folder.is_dir():
        shutil.rmtree(folder)


def load_project(st: State, name: str, base: Path | None = None) -> None:
    """Ouvre projects/<name>.fuzzy (RC4b2e : ou <base>/<name>.fuzzy) : la lecture s'arrete, tout le
    morceau est remplace."""
    base = base or PROJECTS_DIR
    folder = base / f'{name}.fuzzy'
    data = json.loads((folder / 'project.json').read_text())
    data = map_paths(data, lambda p: abs_path(p, folder))   # 08/12 : chemins relatifs -> complets
    st.project_raw = data                                    # 08/12 : garde pour l'enregistrement
    st.playing = False
    st.group_sound.clear()                                   # V6y4 : memoire des sons : projet neuf
    st.pat_queue.clear()
    st.undo_stack.clear()
    st.redo_stack.clear()
    reset_playback(st)
    st.bpm = int(data.get('bpm', 120))
    st.swing = max(0, min(100, int(data.get('swing', 0))))
    st.master = int(data.get('master', st.master))
    st.linked = set(data.get('linked', [])) & set(GROUPS)
    st.project_name = str(data.get('name') or name)
    if project_folder(st.project_name).stem != project_folder(name).stem:
        st.project_name = name                       # RC4b2e : dossier renomme : SAVE reste dans ce dossier
    st.fx['MASTER'] = read_fx(data.get('master_fx'))   # effets du master (V5b)
    st.fx_off['MASTER'] = bool(data.get('master_fx_off', False))   # V5d
    for g in GROUPS:
        gd = data.get('groups', {}).get(g, {})
        st.patterns[g] = [None] * PAT_SLOTS
        for pd in gd.get('patterns', []):
            grid = [[None] * 16 for _ in range(ROWS)]
            for cell in pd.get('cells', []):
                r, t, note, vel = cell[:4]
                if 0 <= r < ROWS and 0 <= t < 16:
                    grid[r][t] = make_cell(tuple(note) if isinstance(note, list) else note, vel,
                                           int(cell[4]) if len(cell) > 4 else 1,
                                           int(cell[5]) if len(cell) > 5 else 0)
            st.patterns[g][pd['index']] = {'grid': grid, 'length': pd.get('length', 16),
                                           'name': pd.get('name', '')}
        cur = gd.get('current', 0)
        if st.patterns[g][cur] is None:
            st.patterns[g][cur] = new_pattern(16)
        st.pat_index[g] = cur
        st.grids[g] = st.patterns[g][cur]['grid']
        (st.pat_off.add if gd.get('off') else st.pat_off.discard)(g)
        st.group_vol[g] = gd.get('volume', 100)
        st.group_pan[g] = gd.get('pan', 64)
        st.pad_shifts[g] = max(-48, min(48, int(gd.get('pad_shift', 0) or 0)))   # lot 6
        st.group_pads[g] = read_group_pads(gd.get('app_pads'))   # RC4b2e
        st.group_names[g] = gd.get('name', '')
        if isinstance(gd.get('hue'), int) and 1 <= gd['hue'] <= 16:   # couleur choisie dans DAW Pulses
            st.group_hue[g] = gd['hue']
        st.kit_names[g] = gd.get('kit', '')
        st.fx[g] = read_fx(gd.get('fx'))               # effets en insert (V5b)
        st.fx_off[g] = bool(gd.get('fx_off', False))   # V5d : chaine court-circuitee
        for snd in range(1, 17):
            st.samples.pop((g, snd), None)
            st.synth.pop((g, snd), None)
            st.loops.pop((g, snd), None)
            st.reverse.discard((g, snd))
            st.poly.pop((g, snd), None)
            st.sound_names.pop((g, snd), None)          # V6r
            st.sound_arps.pop((g, snd), None)           # V6s1a
        if gd.get('key'):
            st.keys[g].update(gd['key'])
        for s, sd in gd.get('sounds', {}).items():
            st.params[(g, int(s))] = list(sd.get('params', st.params[(g, int(s))]))
            st.sound_vol[(g, int(s))] = sd.get('volume', st.params[(g, int(s))][0])   # comme l'appli
            st.params[(g, int(s))][0] = st.sound_vol[(g, int(s))]                   # V6v6 : une seule valeur
            e = sd.get('envelope', {})
            st.env[(g, int(s))] = {'mode': e.get('mode', default_env(int(s))['mode']),
                                   'release': int(e.get('release', 150))}
            if sd.get('sample'):
                st.samples[(g, int(s))] = sd['sample']
            if isinstance(sd.get('name'), str) and sd['name'].strip():   # V6r : nom donne dans DAW Pulses
                st.sound_names[(g, int(s))] = ' '.join(sd['name'].split())[:16]
            if isinstance(sd.get('arp'), dict) and sd['arp']:   # V6s1a : Arp du son (DAW Pulses), garde tel quel
                st.sound_arps[(g, int(s))] = json.loads(json.dumps(sd['arp']))
            if sd.get('reverse'):                         # a l'envers (DAW Pulses)
                st.reverse.add((g, int(s)))
            for key, table in (('links', st.sound_links), ('cuts', st.sound_cuts)):   # DAW Pulses
                lst = []
                for v in sd.get(key) or []:
                    gx, _, sx = str(v).partition('-')
                    if gx in GROUPS and sx.isdigit() and 1 <= int(sx) <= 16:
                        lst.append((gx, int(sx)))
                if lst:
                    table[(g, int(s))] = lst
                else:
                    table.pop((g, int(s)), None)
            if sd.get('polyphony'):                       # polyphonie (DAW Pulses)
                st.poly[(g, int(s))] = max(1, min(16, int(sd['polyphony'])))
            if isinstance(sd.get('loop'), dict):         # boucle reglee dans DAW Pulses
                st.loops[(g, int(s))] = {'on': bool(sd['loop'].get('on')),
                                         'start': float(sd['loop'].get('start', 0)),
                                         'end': float(sd['loop'].get('end', 1)),
                                         **({'sp': True} if sd['loop'].get('sp') else {})}
            st.fx[sound_chain(g, int(s))] = read_fx(sd.get('fx'))        # effets du son (V5g)
            st.fx_off[sound_chain(g, int(s))] = bool(sd.get('fx_off', False))
            if sd.get('synth') in SYNTHS:
                st.synth[(g, int(s))] = SYNTHS.index(sd['synth']) + 1
            elif sd.get('synth') == 'None':
                st.synth[(g, int(s))] = 0
    st.scenes = [None] * PAT_SLOTS
    st.scene_names = [''] * PAT_SLOTS
    st.scene_locked = set()
    st.scene_fx, st.scene_fx_pending = [None] * PAT_SLOTS, None
    for sd in data.get('scenes', []):
        st.scenes[sd['index']] = dict(sd.get('groups', {}))
        st.scene_names[sd['index']] = sd.get('name', '')
        if sd.get('locked'):
            st.scene_locked.add(sd['index'])
        st.scene_fx[sd['index']] = read_scene_fx(sd.get('fx'))   # V6t
    st.scene_current = None
    st.arrangement = [{'scene': int(e['scene']), 'repeats': float(e.get('repeats', 1)),
                       **({'bars': float(e['bars'])} if e.get('bars') else {})}
                      for e in data.get('arrangement', []) if 0 <= int(e['scene']) < PAT_SLOTS]
    st.arr_loop = bool(data.get('arr_loop', True))
    st.arr_on = bool(data.get('song_mode', False))
    st.arr_sel = 0
    st.cursor = 0
    apply_group_pads(st)                             # RC4b2e
    sync_samples(st)
    st.saved_text = project_text(st)
    st.project_file = name
    st.project_dir = None if base.resolve() == PROJECTS_DIR.resolve() else base


def new_project(st: State) -> None:
    """Projet vide : patterns, scenes et noms effaces (sons et reglages gardes)."""
    st.playing = False
    st.pad_shifts = {g: 0 for g in GROUPS}           # lot 6 : le decalage des pads est dans le projet
    st.pat_queue.clear()
    st.undo_stack.clear()
    st.redo_stack.clear()
    reset_playback(st)
    for g in GROUPS:
        st.patterns[g] = [None] * PAT_SLOTS
        st.patterns[g][0] = new_pattern(16)
        st.pat_index[g] = 0
        st.grids[g] = st.patterns[g][0]['grid']
    st.pat_off.clear()
    st.scenes = [None] * PAT_SLOTS
    st.scene_names = [''] * PAT_SLOTS
    st.scene_locked = set()
    st.scene_fx, st.scene_fx_pending = [None] * PAT_SLOTS, None   # V6t
    st.scene_current = None
    st.arrangement, st.arr_on, st.arr_sel = [], False, 0
    st.project_raw = {}                              # 08/12 : rien a garder d'un autre projet
    st.linked = set()                                # V6y4 : tonalite actuelle, aucun groupe lie
    for g in GROUPS:
        st.keys[g] = dict(st.keys[st.group])
    st.group_sound.clear()
    st.group_pads.clear()                            # RC4b2e : tous les groupes en Pad Mode
    apply_group_pads(st)
    st.project_dir = None                            # un nouveau projet va dans le dossier du pilote
    existing = set(list_projects())
    n = 1
    while project_folder(f'SONG{n:02d}').stem in existing:
        n += 1
    st.project_name = f'SONG{n:02d}'
    st.cursor = 0
    st.saved_text = ''                                  # jamais enregistre
    st.project_file = None


# RC4b2e : FILE montre un dossier (projets d'abord, puis sous-dossiers) ou la liste des lieux : projets recents
# de DAW Pulses (5), dossier du pilote (RC4b2f : FILE commence par les lieux, puis revient au dernier dossier ;
# 1re ligne d'un dossier : retour), dossier Projects de DAW Pulses, disques externes, dossier personnel.
# 4D tourne / encodeur 1 : choisir ; 4D droite ou clic : entrer dans le dossier ; 4D gauche ou < : remonter ;
# Shift + < : liste des lieux. 6 LOAD ouvre le projet (ou le dossier).
def app_projects_dir(conf: dict) -> Path:
    """Dossier des projets de DAW Pulses (cle projectsDir, sinon Documents/Fuzzy Projects)."""
    value = conf.get('projectsDir') or conf.get('General.projectsDir')
    return Path(str(value).strip('"')).expanduser() if value else Path.home() / 'Documents' / 'Fuzzy Projects'


def file_places() -> list:
    """[(sorte, texte, chemin, info)] : les lieux qui existent, sans doublon."""
    conf = app_settings()
    cands = []
    for f in setting_list(conf.get('recentProjects') or conf.get('General.recentProjects')):
        p = Path(f)
        p = p.parent if p.name == 'project.json' else p
        if p.suffix == '.fuzzy' and len(cands) < 5 and (p / 'project.json').exists():
            cands.append(('project', p.stem, p, 'recent'))
    cands += [('place', 'Driver projects', PROJECTS_DIR, 'folder'),
              ('place', 'DAW Pulses projects', app_projects_dir(conf), 'folder')]
    cands += [('place', name, d, 'disk') for name, d in external_disks()]
    cands.append(('place', 'My folders', Path.home(), 'folder'))
    found, seen = [], set()
    for kind, label, p, info in cands:
        try:
            if not (p / 'project.json').exists() if kind == 'project' else not p.is_dir():
                continue
            key = p.resolve()
        except OSError:
            continue
        if key not in seen:
            seen.add(key)
            found.append((kind, label, p, info))
    return found


def file_refresh(st: State, select: Path | None = None) -> None:
    """Relit la liste (pas a chaque image : un disque externe peut etre lent) ; select : le choisir."""
    st.file_error = ''
    if st.file_dir is None:
        st.file_items = file_places()
    else:
        try:
            dirs = sorted((e for e in st.file_dir.iterdir() if not e.name.startswith('.') and e.is_dir()),
                          key=lambda e: e.name.lower())
            projects = [e for e in dirs if e.suffix == '.fuzzy' and (e / 'project.json').exists()]
            st.file_items = [('up', '', None, '')] + [('project', e.stem, e, '') for e in projects] \
                + [('dir', e.name, e, 'folder') for e in dirs if e not in projects
                   and e.suffix not in ('.fuzzy', '.app')]
        except OSError:
            st.file_items = [('up', '', None, '')]
            if st.file_dir != PROJECTS_DIR:          # dossier du pilote : cree au premier SAVE
                st.file_error = 'Cannot read this folder (macOS rights?)'
    paths = [it[2] for it in st.file_items]
    if select is not None and select in paths:
        st.file_sel = paths.index(select)
    else:                                            # dossier : la 1re ligne apres « retour »
        st.file_sel = max(int(st.file_dir is not None and len(paths) > 1), min(st.file_sel, len(paths) - 1), 0)
    st.file_moved = False


def file_open(st: State) -> None:
    """Bouton FILE. RC4b2f : comme l'appli : la 1re fois, les lieux (disques, dossiers) ; ensuite le
    dernier dossier montre (avant : le dossier du pilote, sans aucun autre dossier a voir)."""
    st.file_ask = None
    st.file_sel = 0
    if st.file_dir is not None and not st.file_dir.is_dir():   # disque debranche
        st.file_dir = None
    file_refresh(st, opened_folder(st))


def file_item(st: State):
    return st.file_items[st.file_sel] if 0 <= st.file_sel < len(st.file_items) else None


def file_move(st: State, n: int) -> None:
    if n and not st.file_ask and st.file_items:
        st.file_sel = max(0, min(len(st.file_items) - 1, st.file_sel + n))
        st.file_moved = True


def file_enter(st: State) -> None:
    item = file_item(st)
    if item and item[0] == 'up':                     # RC4b2f : 1re ligne : dossier du dessus
        file_back(st)
    elif item and item[0] != 'project':
        st.file_dir, st.file_sel = item[2], 0
        file_refresh(st)


def file_back(st: State, places: bool = False) -> None:
    """4D gauche / < : dossier du dessus ; depuis le haut d'un lieu (ou Shift + <) : les lieux."""
    came = st.file_dir
    if came is None:
        return
    inside = False
    try:
        here = came.resolve()
        inside = any(k == 'place' and p.resolve() in here.parents for k, _l, p, _i in file_places())
        top = any(k == 'place' and p.resolve() == here for k, _l, p, _i in file_places())
        inside = inside and not top                  # un lieu revient toujours a la liste des lieux
    except OSError:
        pass
    st.file_dir = came.parent if inside and not places else None
    st.file_sel = 0
    file_refresh(st, came)


def file_nav(st: State, name: str) -> None:
    """Poussees de la molette 4D et < dans FILE (pas pendant une question ou le nom)."""
    if st.file_ask or st.name_edit:
        return
    if name in ('nav_up', 'nav_down'):
        file_move(st, 1 if name == 'nav_down' else -1)
    elif name == 'nav_right':
        file_enter(st)
    elif name == 'nav_click':                        # RC4b2g : clic = LOAD (Shift + clic : rien, pas COPY)
        if 'shift' not in st.held:
            file_button(st, 'screen_6')
    else:
        file_back(st, places=name == 'nav_prev' and 'shift' in st.held)


def file_button(st: State, name: str) -> None:
    """Mode FILE : 5 SAVE, 6 LOAD, 7 NEW, 8 NAME ; Shift + 6 COPY, Shift + 7 DELETE (projet
    choisi). Question YES (bouton 5) / NO (bouton 6) : SAVE sur un projet qui existe deja,
    LOAD / NEW avec des changements non enregistres, DELETE."""
    now = time.monotonic()
    item = file_item(st)
    selected = item[2] if item and item[0] == 'project' else None
    if st.file_ask:                                  # une question est posee : YES / NO
        action, target = st.file_ask
        if name == 'screen_5':
            st.file_ask = None
            file_do(st, action, target)
        elif name == 'screen_6':                     # RC4b2e : 7 et 8 (sans nom) ne repondent plus NO
            st.file_ask = None
            st.toast = ('Cancelled', now + 2)
        return
    shift = 'shift' in st.held
    action = {'screen_5': 'SAVE', 'screen_6': 'COPY' if shift else 'LOAD',
              'screen_7': 'DELETE' if shift else 'NEW', 'screen_8': 'NAME'}[name]
    if action == 'NAME':
        st.name_edit, st.name_pos = (None, 0) if st.name_edit else (('project',), 0)
        st.file_moved = False                        # SAVE : sous le nouveau nom
        return
    if action == 'LOAD' and item and selected is None:   # RC4b2e : un dossier : on y entre
        file_enter(st)
        return
    if action in ('LOAD', 'COPY', 'DELETE') and selected is None:
        st.toast = ('Choose a project first' if item else 'No project here', now + 2)
        return
    if action == 'DELETE' and selected.parent.resolve() != PROJECTS_DIR.resolve():
        st.toast = ('DELETE: only in Driver projects', now + 3)   # jamais ailleurs sur l'ordinateur
        return
    if action == 'SAVE' and st.file_moved and selected and selected != opened_folder(st):
        st.file_ask = ('SAVE', selected)             # projet choisi dans la liste : on ecrase lui
    elif action == 'SAVE' and (opened_folder(st) / 'project.json').exists():
        st.file_ask = ('SAVE', None)                 # le fichier existe : on demande
    elif action in ('LOAD', 'NEW') and project_modified(st):
        st.file_ask = (action, selected)
    elif action == 'DELETE':
        st.file_ask = ('DELETE', selected)
    else:
        file_do(st, action, None if action == 'SAVE' else selected)


def file_question(st: State) -> str:
    action, target = st.file_ask
    name = short(target.stem, 24) if target else st.project_name
    return {'SAVE': f'Overwrite {name}?',
            'LOAD': 'Not saved! Load anyway?', 'NEW': 'Not saved! New project anyway?',
            'DELETE': f'Delete {name}?'}[action]


def file_do(st: State, action: str, selected: Path | None) -> None:
    now = time.monotonic()
    show = selected
    before = st.project_name, st.project_file, st.project_dir
    try:
        if action == 'SAVE':
            if selected:                             # enregistrer sous le nom choisi dans la liste
                st.project_name = st.project_file = selected.stem
                st.project_dir = None if selected.parent.resolve() == PROJECTS_DIR.resolve() else selected.parent
            path = save_project(st)
            show = opened_folder(st)
            st.toast = (f'Saved: {st.project_name}', now + 2)
            print(f'Projet enregistre : {path}')
        elif action == 'LOAD':
            load_project(st, selected.stem, selected.parent)
            st.toast = (f'Loaded: {st.project_name}', now + 2)
        elif action == 'NEW':
            new_project(st)
            show = None
            st.toast = (f'New project: {st.project_name}', now + 2)
        elif action == 'COPY':
            new = copy_project(selected.stem, selected.parent)
            st.toast = (f'Copy: {new}', now + 2)
            print(f'Projet copie : {selected.stem} -> {new}')
            show = selected.with_name(f'{new}.fuzzy')
        elif action == 'DELETE':
            opened = st.project_file and opened_folder(st) == selected
            delete_project(selected.stem)
            if opened:                               # le projet ouvert n'a plus de fichier
                st.project_file, st.saved_text = None, ''
            st.toast = (f'Deleted: {selected.stem}', now + 2)
            print(f'Projet supprime : {selected.stem}')
            show = opened_folder(st)
    except (OSError, ValueError, KeyError, TypeError, AttributeError) as e:   # RC4b2e : disque debranche...
        st.toast = ({'SAVE': 'NOT saved: disk or folder not found', 'LOAD': 'Cannot read this project',
                     'COPY': 'Copy failed'}.get(action, f'{action} failed'), now + 4)
        print(f'FILE {action} : {e}')
        if action == 'SAVE':
            st.project_name, st.project_file, st.project_dir = before
    file_refresh(st, show)


def draw_file(st: State, half: int) -> Image.Image:
    acc = group_rgb(st)
    img = Image.new('RGB', (W, H), (10, 10, 14))
    d = ImageDraw.Draw(img)
    if half == 0:
        items = st.file_items
        n = sum(1 for it in items if it[0] == 'project')
        place = ('Places' if st.file_dir is None else 'Driver projects' if st.file_dir == PROJECTS_DIR
                 else st.file_dir.name or str(st.file_dir))
        header(d, f'FILE  {short(place, 28)}', f'{n} project' + ('s' if n != 1 else ''), acc)
        if st.file_error:
            d.text((12, 66), st.file_error, font=font(14), fill=(230, 90, 90))
        elif all(it[0] == 'up' for it in items):
            d.text((12, 66), 'No project and no folder here.', font=font(14), fill=(170, 170, 170))
        top = max(0, min(st.file_sel - 4, len(items) - 8))
        current = opened_folder(st)
        for k, (kind, label, p, info) in enumerate(items[top:top + 8]):
            y = 34 + k * 24
            chosen = top + k == st.file_sel
            if chosen:
                d.rectangle((4, y - 2, W - 4, y + 20), fill=shade(acc, 0.5))
            ink = 'white' if chosen else (190, 190, 190)
            if kind == 'up':                         # RC4b2f : retour
                d.text((16, y), '<', font=font(15), fill=ink)
                d.text((38, y), 'Back (folder above, disks)', font=font(15), fill=ink)
                continue
            if kind != 'project':                    # petit dossier dessine
                d.rectangle((14, y + 3, 21, y + 6), fill=ink)
                d.rectangle((14, y + 6, 30, y + 15), fill=ink)
            elif p == current:
                d.text((16, y), '>', font=font(15), fill=(40, 220, 90))
            d.text((38, y), short(label, 36), font=font(15), fill=ink)
            if info:
                d.text((W - 12 - d.textlength(info, font=font(12)), y + 2), info, font=font(12), fill=ink)
        d.text((10, 232), '4D wheel / encoder 1: choose.  4D click: LOAD / open',
               font=font(12), fill=(170, 170, 170))
        d.text((10, 250), '4D left or < : folder above.  Shift + < : places, disks',
               font=font(12), fill=(170, 170, 170))
        return img
    modified = project_modified(st)
    header(d, '', '', acc)
    shift = 'shift' in st.held
    labels = (('YES', 'NO', '', '') if st.file_ask else
              ('SAVE', 'COPY', 'DELETE', 'NAME') if shift else
              ('SAVE', 'OPEN' if (file_item(st) or ('project',))[0] != 'project' else 'LOAD', 'NEW', 'NAME'))
    if labels[1] == 'OPEN' and file_item(st)[0] == 'up':
        labels = ('SAVE', 'BACK', 'NEW', 'NAME')
    for k, label in enumerate(labels):
        if label:
            softkey(d, st, k, label, label == 'NAME' and st.name_edit is not None)
    pats = sum(1 for g in GROUPS for p in st.patterns[g]
               if p and any(c for r in p['grid'][:p['length']] for c in r))
    scenes = sum(1 for sc in st.scenes if sc)
    d.text((12, 34), st.project_name, font=font(22), fill='white')
    d.text((12, 64), 'not saved' if modified else 'everything is saved', font=font(14),
           fill=(240, 160, 30) if modified else (40, 200, 90))
    where = 'Driver projects' if st.project_dir is None else str(st.project_dir)
    if st.project_dir and where.startswith(str(Path.home()) + os.sep):
        where = '~' + where[len(str(Path.home())):]
    lines = [f'{pats} patterns with notes, {scenes} scenes, {len(st.arrangement)} song blocks',
             f'{st.bpm} BPM', 'in ' + (where if len(where) <= 54 else '...' + where[-51:]),
             'SAVE: under the name chosen in the list (if moved).',
             'SHIFT: copy or delete the selected project.',
             'SHIFT + FILE: quick save from any mode.',
             'Quitting saves automatically (old version',
             'kept as project.bak.json).']
    for k, line in enumerate(lines):
        d.text((12, 92 + k * 20), line, font=font(13), fill=(190, 190, 190))
    if st.file_ask:                                  # question YES / NO
        rounded(d, (40, 100, 440, 190), fill=(14, 14, 20), outline=acc, width=2)
        q = file_question(st)
        d.text((240 - d.textlength(q, font=font(18)) / 2, 115), q, font=font(18), fill='white')
        d.text((240 - d.textlength('YES  /  NO', font=font(14)) / 2, 152), 'YES  /  NO', font=font(14), fill=acc)
    else:
        toast_box(st, d, acc)
    name_overlay(st, d)
    return img


ARR_MAX = 64                                          # entrees dans l'arrangement


def scene_rows(st: State, idx: int) -> int:
    """Longueur d'une scene : le plus long de ses patterns (16 lignes si aucun)."""
    sc = st.scenes[idx] if 0 <= idx < PAT_SLOTS else None
    lengths = [st.patterns[g][p]['length'] for g, p in (sc or {}).items()
               if p is not None and p != OFF and st.patterns[g][p]]
    return max(lengths, default=16)


def entry_rows(st: State, e: dict) -> int:
    """Duree d'une entree : longueur choisie (encodeur 4, en mesures), sinon scene x repetitions."""
    return round(e['bars'] * 16) if e.get('bars') else round(scene_rows(st, e['scene']) * e['repeats'])


def arr_start_entry(st: State) -> None:
    """Debut d'une entree : tous les groupes passent ensemble aux patterns de sa scene."""
    entry = st.arrangement[st.arr_pos]
    sc = st.scenes[entry['scene']]
    st.pat_queue.clear()
    for g, p in (sc or {}).items():
        if p is None:                                # FREE : le groupe garde son pattern
            continue
        if p == OFF:
            st.pat_off.add(g)
            st.pat_start[g] = st.playhead
        else:
            apply_pattern(st, g, p)
    if sc:
        st.scene_current = entry['scene']
        st.scene_fx_pending = None
        apply_scene_fx(st, entry['scene'])           # V6t : morceau : la scene de l'entree demarre
    st.arr_len = entry_rows(st, entry)
    st.arr_rows = 0


def arr_step(st: State) -> bool:
    """Appele a chaque ligne en mode SONG, avant de la jouer. False : fin du morceau."""
    if not st.arrangement:
        return True
    if st.arr_rows == 0 or st.arr_pos >= len(st.arrangement):
        if st.arr_pos >= len(st.arrangement):
            if not st.arr_loop:
                return False
            st.arr_pos = 0
        arr_start_entry(st)
    return True


def arr_after_row(st: State) -> None:
    st.arr_rows += 1
    if st.arr_rows >= st.arr_len:                    # entree finie : la suivante
        st.arr_pos += 1
        st.arr_rows = 0


def arranger_pad(st: State, pad: int) -> None:
    """Mode ARRANGER : pad = ajouter cette scene apres l'entree choisie."""
    idx = st.scene_bank * 16 + pad - 1
    now = time.monotonic()
    if st.scenes[idx] is None:
        st.toast = (f'S{idx + 1:02d} is empty (make it in SCENE)', now + 2)
        return
    if len(st.arrangement) >= ARR_MAX:
        st.toast = (f'{ARR_MAX} entries maximum', now + 2)
        return
    pos = st.arr_sel + 1 if st.arrangement else 0
    st.arrangement.insert(pos, {'scene': idx, 'repeats': 1})
    st.arr_sel = pos


def arranger_button(st: State, name: str) -> bool:
    """Boutons du mode ARRANGER. True si le bouton est utilise ici."""
    now = time.monotonic()
    if name == 'screen_5':                           # SONG : la lecture suit l'arrangement
        st.arr_on = not st.arr_on
        st.arr_pos, st.arr_rows = 0, 0
        st.toast = ('SONG mode ON' if st.arr_on else 'SONG mode OFF', now + 2)
    elif name == 'screen_6' and st.arrangement:      # GO : jouer a partir de l'entree choisie
        st.arr_on = True
        st.arr_pos, st.arr_rows = st.arr_sel, 0
        if not st.playing:
            st.playing = True
            st.next_row_time = now
    elif name == 'screen_7':                         # LOOP
        st.arr_loop = not st.arr_loop
    elif name == 'screen_3':                         # HALF : repetitions et longueur par demi
        st.arr_half = not st.arr_half
    elif name == 'erase' and st.arrangement:         # ERASE : enlever l'entree choisie
        del st.arrangement[st.arr_sel]
        st.arr_sel = max(0, min(st.arr_sel, len(st.arrangement) - 1))
    elif name == 'duplicate' and st.arrangement and 'shift' not in st.held:
        if len(st.arrangement) < ARR_MAX:            # DUPLICATE : doubler l'entree choisie
            st.arrangement.insert(st.arr_sel + 1, dict(st.arrangement[st.arr_sel]))
            st.arr_sel += 1
    elif name in ('nav_prev', 'nav_next'):           # < > : banque de scenes des pads
        st.scene_bank = max(0, min(PAT_BANKS - 1, st.scene_bank + (1 if name == 'nav_next' else -1)))
    else:
        return False
    return True


def arranger_knob(st: State, i: int, delta: int) -> None:
    """Encodeurs sous l'ecran de droite (RC4b2e, comme l'appli) : 5 longueur en mesures, 6 bloc choisi,
    7 sa scene, 8 repetitions."""
    if i not in st.arr_knobs:
        return
    n = st.arr_knobs[i].steps(delta)
    if not n or not st.arrangement:
        return
    if i == 5:
        st.arr_sel = max(0, min(len(st.arrangement) - 1, st.arr_sel + n))
        return
    e = st.arrangement[st.arr_sel]
    step = 0.5 if st.arr_half else 1                # bouton 3 (HALF) : par demi
    if i == 7:                                       # repetitions : longueur auto
        e['repeats'] = max(0.5, min(16, e['repeats'] + n * step))
        e.pop('bars', None)
    elif i == 4:                                     # longueur choisie, en mesures
        auto = scene_rows(st, e['scene']) * e['repeats'] / 16
        bars = (e.get('bars') or auto) + n * step
        bars = round(bars * 2) / 2                   # toujours un multiple de 0,5
        if bars < 0.5 or bars == auto:
            e.pop('bars', None)                      # retour a la longueur automatique
        else:
            e['bars'] = min(64, bars)
    else:
        used = [k for k, sc in enumerate(st.scenes) if sc]
        if used:
            k = used.index(e['scene']) if e['scene'] in used else 0
            e['scene'] = used[(k + n) % len(used)]


def draw_arranger(st: State, half: int) -> Image.Image:
    acc = group_rgb(st)
    img = Image.new('RGB', (W, H), (10, 10, 14))
    d = ImageDraw.Draw(img)
    arr = st.arrangement
    playing_entry = st.arr_pos if st.arr_on and st.playing else None
    if half == 0:                                    # RC4b2e : a gauche : lecture et aide ; a droite : la liste
        total = sum(entry_rows(st, e) for e in arr)
        header(d, f'ARRANGER  {total / 16:g} bars', '', acc)      # a droite : bouton HALF
        softkey(d, st, 2, 'HALF', st.arr_half)       # bouton 3 : repetitions et longueur par demi
        if playing_entry is not None and playing_entry < len(arr):
            e = arr[playing_entry]
            rows = scene_rows(st, e['scene'])
            rep_now = st.arr_rows // max(1, rows) + 1
            d.text((12, 34), f"Playing {playing_entry + 1}/{len(arr)}: S{e['scene'] + 1:02d} "
                             f"{st.scene_names[e['scene']]}", font=font(16), fill='white')
            d.text((12, 58), f"repeat {min(rep_now, max(1, round(e['repeats'] + 0.49)))}/{e['repeats']:g}",
                   font=font(14), fill=acc)
            frac = st.arr_rows / max(1, st.arr_len)
            d.rectangle((12, 80, 468, 90), outline=(70, 70, 80))
            d.rectangle((12, 80, 12 + round(456 * frac), 90), fill=acc)
        else:
            d.text((12, 34), 'SONG mode ON: PLAY follows the song' if st.arr_on
                   else 'SONG mode OFF: scenes are played by hand', font=font(14), fill='white')
        lines = ['SELECT + pad: add a scene after the selected block',
                 '(< > : scene bank).  ERASE: remove the block.',
                 'DUPLICATE: double the block.',
                 'SONG: on / off.  GO: play from the selected block.',
                 'LOOP: start again at the end (otherwise stop).']
        for k, line in enumerate(lines):
            d.text((12, 104 + k * 20), line, font=font(13), fill=(180, 180, 180))
        d.text((12, 210), 'Block length: longest pattern x repeats, or set', font=font(12), fill=(140, 140, 140))
        d.text((12, 226), 'with encoder 5 (Length, in bars).', font=font(12), fill=(140, 140, 140))
        toast_box(st, d, acc)
        return img
    header(d, '', '', acc)
    softkey(d, st, 0, 'SONG', st.arr_on)
    softkey(d, st, 1, 'GO', False)
    softkey(d, st, 2, 'LOOP', st.arr_loop)
    if not arr:
        d.text((12, 50), 'Empty song.', font=font(16), fill='white')
        d.text((12, 76), 'SELECT + pad: add a scene, in order.', font=font(13), fill=(170, 170, 170))
    top = max(0, min(st.arr_sel - 4, len(arr) - 9))
    for k, e in enumerate(arr[top:top + 9]):
        i, y = top + k, 32 + k * 24
        if i == st.arr_sel:
            d.rectangle((4, y - 2, W - 4, y + 20), fill=shade(acc, 0.5))
        name = st.scene_names[e['scene']] if st.scenes[e['scene']] else '(empty)'
        bars = entry_rows(st, e) / 16
        ink = 'white' if i == st.arr_sel else (190, 190, 190)
        # colonnes au-dessus des encodeurs 5-8 (Length / Block / Scene / Repeats)
        d.text((14, y), f'{bars:g} bar' + ('s' if bars != 1 else ''), font=font(15),
               fill=ink if e.get('bars') else (150, 150, 150))   # blanc : longueur choisie
        if i == playing_entry:
            d.text((146, y), '>', font=font(15), fill=(40, 220, 90))
        d.text((164, y), f'{i + 1:2d}', font=font(15), fill=ink)
        label = f"S{e['scene'] + 1:02d} {name}"       # nom long : lettres un peu plus petites
        size = 15 if d.textlength(label, font=font(15)) <= 172 else 13
        d.text((220, y + (15 - size) / 2), fit_text(d, label, font(size), 178), font=font(size), fill=ink)
        d.text((402, y), f"x{e['repeats']:g}", font=font(15), fill=ink)
    for k, t in enumerate(['Length', 'Block', 'Scene', 'Repeats']):
        d.text((k * 120 + 60 - d.textlength(t, font=font(12)) / 2, 252), t, font=font(12), fill=(170, 170, 170))
    toast_box(st, d, acc)
    return img


def plugin_targets(st: State) -> list:
    """Sons modifies en PLUG-IN : la selection (SELECT + pads), sinon le son choisi."""
    return sorted(st.plugin_sel) or [st.sound]


def browse_move(st: State, n: int) -> None:
    """Liste ouverte de PLUG-IN : kit ou synthe suivant / precedent (molette 4D, encodeur 5)."""
    if st.browse == 'kit':
        st.kit_sel = max(0, min(len(list_kits()) - 1, st.kit_sel + n))
    elif st.browse == 'synth':
        st.synth_sel = max(0, min(len(SYNTHS), st.synth_sel + n))      # + None
    elif st.browse == 'plugin':                      # V6v8 : plugins instruments
        st.inst_sel = max(0, min(len(st.inst_items) - 1, st.inst_sel + n))


def plugin_edit(st: State, key: tuple) -> None:
    """Fenetre du plugin instrument du son `key` sur l'ordinateur ; ses reglages seront enregistres
    avec le projet (PLUG-IN > 7 EDIT ; V6y : aussi 8 EDIT en Keyboard / Chords)."""
    sync_samples(st)                                 # le plugin doit etre charge dans le moteur
    SOUND.send('/fuzzy/proto/plugin/edit', GROUPS.index(key[0]), key[1])
    st.fx_dirty.add(st.samples[key])
    st.toast = (f'{plugin_label(st.samples[key])}: window on the computer', time.monotonic() + 2)


def kb_plugin_key(st: State):
    """V6y : Keyboard / Chords (sauf Chord Set USER, ou son 8 = EDIT des accords), ecran du clavier
    affiche : le son choisi porte un plugin instrument ? -> (groupe, son), sinon None."""
    if (not st.melodic() or st.settings or st.br_open or st.mixer or st.file_mode or st.plugin_mode
            or st.arranger_mode or st.scene_mode or st.pattern_mode or st.events_mode or st.tracker16
            or (st.right_view == 'chords' and st.chord_mode == 'USER')):
        return None
    key = (st.group, st.sound)
    return key if str(st.samples.get(key, '')).lower().endswith('.fzplugin') else None


def plugin_button(st: State, name: str) -> None:
    """PLUG-IN : 5 PLUGIN (liste des plugins instruments ; 2e appui = LOAD, V6v8), 6 KIT (liste des
    kits ; 2e appui = LOAD), 8 SYNTH (liste des synthes ; 2e appui = LOAD), 7 CANCEL ; sans liste
    ouverte, 7 EDIT : fenetre du plugin du son choisi sur l'ordinateur (V6v8)."""
    now = time.monotonic()
    targets = plugin_targets(st)
    if name == 'screen_7' and st.browse is None:     # V6v8 : EDIT
        key = plugin_sound_key(st)
        if key:
            plugin_edit(st, key)
    elif name == 'screen_7':                         # CANCEL
        st.browse = None
    elif name == 'screen_5' and st.browse is None:   # V6v8 : ouvrir la liste des plugins instruments
        st.inst_items = known_instruments()
        if not st.inst_items:
            st.toast = ('No instrument plugin: scan them in DAW Pulses (Settings > Plugins)', now + 3)
            return
        names = [p['name'] for p in st.inst_items]
        cur = st.samples.get((st.group, targets[0]), '')
        cur = fx_name(cur) if str(cur).lower().endswith('.fzplugin') else ''
        st.inst_sel = names.index(cur) if cur in names else min(st.inst_sel, len(names) - 1)
        st.browse = 'plugin'
    elif name == 'screen_5' and st.browse == 'plugin':   # LOAD : un plugin par son choisi
        if not st.inst_items:
            st.browse = None
            return
        chosen = st.inst_items[min(st.inst_sel, len(st.inst_items) - 1)]
        sound_undo_push(st, [(st.group, t) for t in targets], 'plugin')
        try:
            for snd in targets:
                st.samples[(st.group, snd)] = new_fx_file(chosen)   # une instance par son
                st.env[(st.group, snd)]['mode'] = 'ADSR'            # la note tient
        except OSError as e:
            st.toast = (f'Cannot create the plugin file ({e.strerror})', now + 3)
            return
        sync_samples(st)
        st.browse = None
        st.toast = (f"PLUGIN {chosen['name'].upper()}: PLAY IT WITH THE KEYBOARD"[:44], now + 2.5)
    elif name == 'screen_6' and st.browse is None:   # ouvrir la liste des kits
        kits = list_kits()
        if not kits:
            st.toast = ('No kit: folders of .wav in prototypes/kits or ~/Music/Fuzzy Kits', now + 3)
            return
        names = [k[0] for k in kits]
        cur = st.kit_names[st.group]
        st.kit_sel = names.index(cur) if cur in names else min(st.kit_sel, len(kits) - 1)
        st.browse = 'kit'
    elif name == 'screen_6' and st.browse == 'kit':  # LOAD : le kit choisi sur le groupe
        kits = list_kits()
        if kits:
            sound_undo_push(st, [(st.group, s) for s in range(1, 17)], f'kit on group {st.group}',
                            kits=(st.group,))        # V6v7
            load_kit(st, kits[min(st.kit_sel, len(kits) - 1)][1])
        st.browse = None
    elif name == 'screen_8' and st.browse is None:   # ouvrir la liste des synthes
        eff = st.eff_synth(st.group, targets[0])
        st.synth_sel = eff - 1 if eff else len(SYNTHS)     # dernier de la liste : None
        st.browse = 'synth'
    elif name == 'screen_8' and st.browse == 'synth':   # LOAD : ce synthe sur les sons choisis
        synth = st.synth_sel + 1 if st.synth_sel < len(SYNTHS) else 0     # 0 = None (aucun)
        sound_undo_push(st, [(st.group, t) for t in targets], 'synth', kits=(st.group,))   # V6v7
        for snd in targets:
            st.samples.pop((st.group, snd), None)
            if synth == default_synth(snd) and not st.group.endswith('2'):
                st.synth.pop((st.group, snd), None)
            else:
                st.synth[(st.group, snd)] = synth
            if synth:
                st.env[(st.group, snd)]['mode'] = 'ONE-SHOT' if synth <= 4 else 'ADSR'
        if not any((st.group, snd) in st.samples for snd in range(1, 17)):
            st.kit_names[st.group] = ''
        sync_samples(st)
        st.browse = None
        st.toast = (f"{SYNTHS[synth - 1] if synth else 'No instrument'} on sound{'s' if len(targets) > 1 else ''} "
                    + ', '.join(f'{snd:02d}' for snd in targets), now + 2)


def plugin_knob(st: State, i: int, delta: int) -> None:
    """PLUG-IN : 1 = mode d'enveloppe, 2 = relachement, 3 = polyphonie (V6v6), pour tous les sons
    choisis ; 5 = kit ou synthe dans la liste ouverte (KIT / SYNTH), sinon Volume (V6v6) ;
    6 = Pan, 7 = Pitch (V6v6). Plusieurs sons : ils prennent tous la valeur du premier, modifiee."""
    if i not in st.plugin_knobs:
        return
    if i == 4 and st.browse is None:                 # V6v6 : encodeur 5 = Volume
        n = st.plugin_vol_knob.steps(delta)
    else:
        n = st.plugin_knobs[i].steps(delta)
    if not n:
        return
    if i == 4 and st.browse:
        browse_move(st, n)
        return
    targets = plugin_targets(st)
    if i in (2, 4, 5, 6):                            # V6v6 : Poly, Volume, Pan, Pitch
        first = (st.group, targets[0])
        if i == 2:
            v = max(1, min(16, st.poly.get(first, 4) + n))
        elif i == 4:
            v = max(0, min(127, st.sound_vol[first] + n))
        elif i == 5:
            v = max(0, min(127, st.params[first][1] + n))
        else:
            v = max(40, min(88, st.params[first][2] + n))   # +-24 demi-tons
        for snd in targets:
            k = (st.group, snd)
            if i == 2:
                if v == 4:
                    st.poly.pop(k, None)             # 4 = valeur par defaut (pas ecrite dans le projet)
                else:
                    st.poly[k] = v
            elif i == 4:
                st.sound_vol[k] = st.params[k][0] = v
            elif i == 5:
                st.params[k][1] = v
            else:
                st.params[k][2] = v
        return
    first = st.env[(st.group, targets[0])]
    if i == 0:
        mode = ENV_MODES[(ENV_MODES.index(first['mode']) + n) % len(ENV_MODES)]
        for s in targets:
            st.env[(st.group, s)]['mode'] = mode
        sync_samples(st)                             # V5f : AUDIO recharge le son en entier
    else:
        k = min(range(len(RELEASES)), key=lambda j: abs(RELEASES[j] - first['release']))
        rel = RELEASES[max(0, min(len(RELEASES) - 1, k + n))]
        for s in targets:
            st.env[(st.group, s)]['release'] = rel


def pan_label(v: int) -> str:
    return 'C' if v == 64 else f'L{64 - v}' if v < 64 else f'R{v - 64}'


def pitch_label(v: int) -> str:
    semis = max(-24, min(24, v - 64))
    return f'{semis:+d} st' if semis else '0 st'


def plugin_left_labels(st: State, targets: list) -> list:
    """V6v6 : sous les encodeurs 1-4 de PLUG-IN : Mode, Release, Poly (valeur, ou « mixed »)."""
    def one(values):
        values = set(values)
        return str(values.pop()) if len(values) == 1 else 'mixed'
    keys_ = [(st.group, s) for s in targets]
    mode = one(st.env[k]['mode'] for k in keys_)
    rel = one(st.env[k]['release'] for k in keys_)
    poly = one(st.poly.get(k, 4) for k in keys_)
    return [f'Mode {mode}', f'Release {rel}' + (' ms' if rel != 'mixed' else ''), f'Poly {poly}', '']


def draw_plugin(st: State, half: int) -> Image.Image:
    """PLUG-IN : enveloppe des sons du groupe (ONE-SHOT / ADSR, relachement)."""
    acc = group_rgb(st)
    img = Image.new('RGB', (W, H), (10, 10, 14))
    d = ImageDraw.Draw(img)
    targets = plugin_targets(st)
    if half == 0:
        header(d, f'PLUG-IN  Group {st.group}', f'{len(targets)} sound' + ('s' if len(targets) > 1 else ''), acc)
        for i in range(16):
            pad = 13 + i % 4 - 4 * (i // 4)            # pad 13 en haut a gauche
            x, y = 8 + (i % 4) * 117, 32 + (i // 4) * 52
            env = st.env[(st.group, pad)]
            chosen = pad in targets
            rounded(d, (x, y, x + 110, y + 46), fill=acc if chosen else (24, 24, 32),
                    outline=shade(acc, 0.6))
            silent = not st.sound_audible(st.group, pad) or not st.instrument(st.group, pad)
            tag = st.sound_tag(pad)
            ink = 'black' if chosen else (110, 110, 110) if silent else 'white'
            name = f'{pad:02d} {st.sound_name(pad)}'
            d.text((x + 55 - d.textlength(name, font=font(12)) / 2, y + 5), name, font=font(12), fill=ink)
            mode = {'M': 'MUTE', 'S': 'SOLO'}.get(tag) or ('ADSR' if env['mode'] == 'ADSR' else 'ONE-SHOT')
            color = ((230, 70, 70) if tag == 'M' else (240, 200, 40) if tag == 'S'
                     else (90, 90, 90) if silent else (170, 170, 170))
            d.text((x + 55 - d.textlength(mode, font=font(13)) / 2, y + 25), mode, font=font(13),
                   fill=ink if chosen else color)
            draw_shift_tags(st, d, x, y, pad, chosen, acc)   # V6v7 : Shift tenu
        for k, t in enumerate(plugin_left_labels(st, targets)):   # V6v6 : la valeur sous l'encodeur
            t = fit_text(d, t, font(12), 114)
            d.text((k * 120 + 60 - d.textlength(t, font=font(12)) / 2, 252), t, font=font(12), fill=(170, 170, 170))
        return img
    def keys(labels, title):                         # etiquettes des boutons 5-8, en haut
        header(d, title, '', acc)
        for k, t in enumerate(labels):
            if t:
                softkey(d, st, k, t, False)

    if st.browse:                                      # liste des kits / des synthes
        if st.browse == 'kit':
            items = [(kname, f'{len(kit_files(folder))} sounds') for kname, folder in list_kits()]
            sel, labels = st.kit_sel, ['', 'LOAD', 'CANCEL', '']
            hint = '4D wheel / encoder 5: choose.  Own kits: ~/Music/Fuzzy Kits'
        elif st.browse == 'plugin':                  # V6v8 : plugins instruments
            items = [(p['name'], short(f"{p['maker']} {p['format']}".strip(), 24)) for p in st.inst_items]
            sel, labels = st.inst_sel, ['LOAD', '', 'CANCEL', '']
            hint = 'LOAD: on the chosen sounds.  Settings: 7 EDIT, after LOAD'
        else:
            items = ([(name, 'drum' if k < 4 else 'notes') for k, name in enumerate(SYNTHS)]
                     + [('None', 'empty')])
            sel, labels = st.synth_sel, ['', '', 'CANCEL', 'LOAD']
            hint = '4D wheel / encoder 5: choose.  LOAD: on the chosen sounds'
        keys(labels, {'kit': 'KIT', 'plugin': ''}.get(st.browse, 'SYNTH'))
        top = max(0, min(sel - 4, len(items) - 9))
        for k, (iname, info) in enumerate(items[top:top + 9]):
            y = 34 + k * 21
            chosen = top + k == sel
            if chosen:
                d.rectangle((6, y - 1, W - 6, y + 18), fill=acc)
            ink = 'black' if chosen else 'white'
            if st.browse == 'plugin':                # V6v8 : fabricant et format a droite
                d.text((12, y), short(iname, 26), font=font(14), fill=ink)
                d.text((W - 12 - d.textlength(info, font=font(12)), y + 1), info, font=font(12),
                       fill=ink if chosen else (150, 150, 150))
                continue
            d.text((12, y), short(iname, 40), font=font(14), fill=ink)
            d.text((W - 80, y), info, font=font(12), fill=ink if chosen else (150, 150, 150))
        if not items:
            d.text((12, 40), 'Nothing found.', font=font(14), fill='white')
        if st.browse == 'plugin' and items:
            d.text((12, 234), f'{sel + 1} / {len(items)} instrument plugins', font=font(11), fill=(140, 140, 140))
        d.text((12, 250), hint, font=font(11), fill=(140, 140, 140))
        return img
    keys(['PLUGIN', 'KIT', 'EDIT' if plugin_sound_key(st) else '', 'SYNTH'], '')   # V6v8 : 5 PLUGIN, 7 EDIT
    names = ', '.join(f'{s:02d}' for s in targets)
    d.text((12, 34), short('Sounds: ' + names, 52), font=font(14), fill='white')
    def one(values, fmt):                            # une valeur, ou « mixed » (sons differents)
        values = set(values)
        return fmt(values.pop()) if len(values) == 1 else 'mixed'
    keys_ = [(st.group, s) for s in targets]         # V6v6 : encodeurs 5-7 sous leurs cases
    param_box(d, 0, 'Volume', one((st.sound_vol[k] for k in keys_), str), acc, y=60)
    param_box(d, 1, 'Pan', one((st.params[k][1] for k in keys_), pan_label), acc, y=60)
    param_box(d, 2, 'Pitch', one((st.params[k][2] for k in keys_), pitch_label), acc, y=60)
    src = st.samples.get((st.group, targets[0]))
    eff = st.eff_synth(st.group, targets[0])
    synth = SYNTHS[eff - 1] if eff else 'none (empty sound)'
    if src and str(src).lower().endswith('.fzplugin'):     # V6v8 : plugin instrument
        what = f'Plugin: {plugin_label(src)}'
    elif src and is_instrument_file(src):                  # V6v8 : instrument (.sfz, .sf2...)
        what = f'Instrument: {instrument_label(src)}'
    else:
        what = ('Sample: ' + Path(src).name) if src else f'Synth: {synth}'
    d.text((12, 150), short(what, 52), font=font(13), fill='white')
    if st.kit_names[st.group]:
        d.text((12, 168), short(f'Kit on group {st.group}: {st.kit_names[st.group]}', 52),
               font=font(12), fill=(170, 170, 170))
    lines = ['ONE-SHOT: plays to its end. ADSR: holds the note,',
             'then fades out with the release.',
             'AUDIO: long file played whole. AUDIO-SP: press = on / off.',
             'SELECT + pads: several sounds at once.',
             'PLUGIN: instrument plugin.  KIT: 16 samples.  SYNTH: synth.']
    for k, line in enumerate(lines):
        d.text((12, 192 + k * 15), line, font=font(12), fill=(170, 170, 170))
    return img


# --- V6v : navigateur de samples (bouton BROWSER) ----------------------------------------
# Ecran gauche : les 16 pads (son vise en couleur) ; ecran droit : dossiers puis fichiers audio.
# 4D tourne / encodeur 5 / 4D haut-bas : choisir ; 4D droite ou clic : entrer ; 4D gauche : remonter.
# Pre-ecoute (bouton 5 PREHEAR, encodeur 6 = volume) : le fichier choisi est pose a l'essai sur le
# son vise puis joue une fois. 6 LOAD : garder ; 7 CANCEL (ou BROWSER) : remettre les essais, fermer.
BROWSER_TRY_DELAY = 0.25                    # s sur un fichier avant de le poser a l'essai
BROWSER_PLAY_DELAY = 0.12                   # s entre l'essai et la note de pre-ecoute
BROWSER_GATE = 1.5                          # duree de la note de pre-ecoute (s)
INSTRUMENT_EXT = ('.fzplugin', '.sfz', '.dspreset', '.sf2', '.sf3')   # plugin / instrument sur un pad
BROWSER_MUSIC = Path.home() / 'Music'
# Reglages de DAW Pulses (QSettings « Fuzzy Turtle Software » / « DAW Pulses ») : Samples Folder
APP_PLIST_DIR = Path.home() / 'Library' / 'Preferences'                    # macOS
APP_CONF_FILE = Path.home() / '.config' / 'Fuzzy Turtle Software' / 'DAW Pulses.conf'   # Linux / Pi
# V6v3 : disques externes (macOS : /Volumes ; Linux / Pi : /media/<utilisateur>/..., /mnt/...)
# RC4b2f : /run/media : Maschine+ (sa carte SD : /run/media/mmcblk0p1) et d'autres Linux
VOLUME_DIRS = (Path('/Volumes'), Path('/media'), Path('/mnt'), Path('/run/media'))
SD_CARD = 'mmcblk0p1'                        # carte SD de la Maschine+
volume_is_mount = os.path.ismount


def external_disks() -> list:
    """[(nom, dossier)] des disques branches, sans le disque systeme ni les dossiers caches."""
    found = []
    for base in VOLUME_DIRS:
        try:
            entries = sorted(base.iterdir(), key=lambda e: e.name.lower())
        except OSError:
            continue
        for e in entries:
            if e.name.startswith(('.', 'com.apple')):
                continue
            try:
                if not e.is_dir() or e.resolve() == Path('/').resolve():
                    continue                           # « Macintosh HD » = le disque systeme
                if volume_is_mount(e):
                    found.append(('SD card' if e.name == SD_CARD else e.name, e))
                    continue
                for sub in sorted(e.iterdir(), key=lambda x: x.name.lower()):   # /media/<utilisateur>/<disque>
                    if not sub.name.startswith('.') and sub.is_dir() and volume_is_mount(sub):
                        found.append((sub.name, sub))
            except OSError:
                continue
    return found


def app_samples_dir() -> Path | None:
    """Samples Folder choisi dans DAW Pulses (cle general/samplesDir), s'il est trouve."""
    value = None
    try:
        import plistlib
        for plist in sorted(APP_PLIST_DIR.glob('*DAW Pulses*.plist')):
            with plist.open('rb') as fh:
                data = plistlib.load(fh)
            value = data.get('general.samplesDir') or value
    except Exception:                                # pas de Mac, fichier illisible : on continue
        pass
    if not value and APP_CONF_FILE.is_file():
        try:
            import configparser
            cp = configparser.ConfigParser(interpolation=None, strict=False)
            cp.read(APP_CONF_FILE, encoding='utf-8')
            value = cp.get('general', 'samplesDir', fallback=None)
        except (configparser.Error, OSError, UnicodeError):
            value = None
        if value:
            value = value.strip().strip('"').replace('\\\\', '\\')
    if value and isinstance(value, str):
        p = Path(value).expanduser()
        if p.is_dir():
            return p
    return None


def browser_roots(st: State, kinds: bool = False) -> list:
    """[(libelle, dossier)] : seulement les dossiers qui existent, sans doublon ; kinds=True :
    [(libelle, dossier, sorte)]. V6v3 : favoris (PIN) apres le Samples Folder, disques externes."""
    found, seen = [], set()
    cands = [('Samples Folder (DAW Pulses)', app_samples_dir(), 'samples')]
    cands += [(Path(f).name or f, Path(f), 'pinned') for f in st.br_pins]
    cands += [(f'Project samples ({st.project_name})', opened_folder(st) / 'samples', 'project')]
    cands += [(f'Disk {name}', d, 'disk') for name, d in external_disks()]
    cands += [('Fuzzy Kits', KIT_DIRS[1], 'kits'), ('Test kits', KIT_DIRS[0], 'kits'),
              ('Music', BROWSER_MUSIC, 'music')]
    for label, p, kind in cands:
        try:
            if p is None or not p.is_dir():
                continue
            key = p.resolve()
        except OSError:
            continue
        if key not in seen:
            seen.add(key)
            found.append((label, p, kind) if kinds else (label, p))
    return found


def browser_list(st: State) -> None:
    """Remplit st.br_items : [(nom, chemin, dossier ?)] du dossier ouvert (ou les racines)."""
    st.br_error = ''
    if st.br_dir is None:
        roots = browser_roots(st, kinds=True)
        st.br_items = [(label, p, True) for label, p, _k in roots]
        st.br_kinds = [k for _l, _p, k in roots]
    else:
        try:
            entries = [e for e in st.br_dir.iterdir() if not e.name.startswith('.')]
            dirs = sorted((e for e in entries if e.is_dir()), key=lambda e: e.name.lower())
            files = sorted((e for e in entries if e.is_file()
                            and (e.suffix.lower() in AUDIO_EXT or e.suffix.lower() in INST_FILE_EXT)),
                           key=lambda e: e.name.lower())
            st.br_items = [(e.name, e, True) for e in dirs] + [(e.name, e, False) for e in files]
        except OSError:
            st.br_items = []
            st.br_error = 'Cannot read this folder (macOS rights?)'
    st.br_sel = max(0, min(st.br_sel, len(st.br_items) - 1))


def browser_root_of(st: State, path: Path) -> Path | None:
    """La racine qui contient ce dossier (ou None)."""
    try:
        p = path.resolve()
    except OSError:
        return None
    roots = browser_roots(st)
    for _label, root in roots:                       # V6v3 : une racine elle-meme d'abord (favori dans
        if p == root.resolve():                      # un autre dossier : 4D gauche revient aux racines)
            return root
    for _label, root in roots:
        r = root.resolve()
        if r in p.parents:
            return root
    return None


def browser_pin_target(st: State):
    """V6v3 : (dossier, deja epingle ?) pour le bouton 8 ; None : le bouton n'a pas de fonction.
    Dans un dossier : ce dossier ; dans la liste des racines : seulement un favori (UNPIN)."""
    if st.br_dir is not None:
        return st.br_dir, str(st.br_dir) in st.br_pins
    item = browser_item(st)
    if item and st.br_kinds[st.br_sel:st.br_sel + 1] == ['pinned']:
        return item[1], True
    return None


def browser_pin(st: State) -> None:
    """V6v3 : 8 PIN (dossier ouvert ajoute aux racines) / UNPIN (retire) ; garde tout de suite."""
    target = browser_pin_target(st)
    if target is None:
        return
    folder, pinned = target
    if pinned:
        st.br_pins = [f for f in st.br_pins if f != str(folder)]
    else:
        st.br_pins.append(str(folder))
    st.toast = (f"{'Unpinned' if pinned else 'Pinned'}: {short(folder.name, 30)}", time.monotonic() + 1.5)
    if st.br_dir is None:                            # liste des racines : elle change
        browser_list(st)
    save_settings(st)


def browser_open(st: State) -> None:
    """BROWSER : ouvre le navigateur (ferme PATTERN, SCENE, FILE, PLUG-IN, MIXER, ARRANGER, EVENTS,
    menu NOTE REPEAT) ; reprend le dernier dossier s'il existe encore."""
    st.pattern_mode = st.scene_mode = st.file_mode = st.plugin_mode = False
    st.mixer = st.arranger_mode = st.events_mode = st.nr_menu = False
    st.mix_pan = st.mix_fx = False
    st.browse = st.name_edit = None
    st.br_open = True
    st.br_trial.clear()
    st.br_due = st.br_play_at = None
    st.br_target = (st.group, st.sound)
    last = Path(st.br_last_dir) if st.br_last_dir else None
    st.br_dir = last if last is not None and last.is_dir() and browser_root_of(st, last) else None
    st.br_sel = 0
    browser_list(st)


def browser_cut(st: State) -> None:
    """V6v2 : coupe la pre-ecoute qui joue encore (commande « cut » du moteur, comme les pads Cuts)."""
    if st.br_sounding:
        g, s = st.br_sounding
        SOUND.send('/fuzzy/proto/cut', s, GROUPS.index(g))
        st.br_sounding = None


def browser_undo_trial(st: State) -> None:
    """Remet les sons essayes (non gardes par LOAD)."""
    if not st.br_trial:
        return
    for key, old in st.br_trial.items():
        if old:
            st.samples[key] = old
        else:
            st.samples.pop(key, None)
    st.br_trial.clear()
    sync_samples(st)


def browser_close(st: State) -> None:
    """CANCEL / BROWSER : coupe la pre-ecoute, remet les essais, ferme, garde les reglages."""
    browser_cut(st)                                  # V6v2
    browser_undo_trial(st)
    st.br_open = False
    st.br_presets = None                             # V6v8
    st.br_due = st.br_play_at = None
    st.br_last_dir = str(st.br_dir) if st.br_dir is not None else ''
    save_settings(st)


def browser_item(st: State):
    return st.br_items[st.br_sel] if 0 <= st.br_sel < len(st.br_items) else None


def browser_schedule(st: State) -> None:
    """Un fichier vient d'etre choisi : essai dans BROWSER_TRY_DELAY (pre-ecoute en marche)."""
    item = browser_item(st)
    if (item and not item[2] and st.prehear and st.prehear_vol > 0
            and not is_instrument_file(item[1])):    # V6v8 : pas d'essai d'un instrument (long a charger)
        st.br_due = (item[1], time.monotonic() + BROWSER_TRY_DELAY)
    else:
        st.br_due = None


def browser_move(st: State, n: int) -> None:
    if st.br_presets is not None:                    # V6v8 : liste des instruments d'un SoundFont
        browser_presets_move(st, n)
        return
    if not n or not st.br_items:
        return
    sel = max(0, min(len(st.br_items) - 1, st.br_sel + n))
    if sel != st.br_sel:
        st.br_sel = sel
        browser_cut(st)                              # V6v2 : autre fichier : l'ancien s'arrete
        browser_schedule(st)


def browser_enter(st: State) -> None:
    item = browser_item(st)
    if item and item[2]:
        st.br_dir, st.br_sel = item[1], 0
        st.br_due = None
        browser_list(st)


def browser_back(st: State) -> None:
    """4D a gauche / < : dossier du dessus, meme dans un favori (V6v4) ; la liste des racines
    seulement depuis le haut d'une racine (disque, Samples Folder, Music...) ou d'un favori isole."""
    if st.br_dir is None:
        return
    came = st.br_dir
    inside = False                                   # dans une racine (hors favoris) : on remonte
    try:
        here = came.resolve()
        for _label, root, kind in browser_roots(st, kinds=True):
            if kind != 'pinned' and root.resolve() in here.parents:
                inside = True
                break
    except OSError:
        pass
    st.br_dir = came.parent if inside else None
    browser_list(st)
    names = [p for _n, p, _d in st.br_items]
    st.br_sel = names.index(came) if came in names else 0
    st.br_due = None


def browser_go_roots(st: State) -> None:
    """V6v4 : Shift + < : retour direct a la liste des racines."""
    came = st.br_dir
    st.br_dir = None
    browser_list(st)
    names = [p for _n, p, _d in st.br_items]
    st.br_sel = names.index(came) if came in names else 0
    if came is not None and came not in names:       # la racine qui contenait le dossier
        root = browser_root_of(st, came)
        st.br_sel = names.index(root) if root in names else 0
    st.br_due = None


def browser_load(st: State) -> None:
    """6 LOAD : le fichier choisi reste sur le son vise (le navigateur reste ouvert)."""
    item = browser_item(st)
    if not item or item[2]:
        st.toast = ('Choose an audio file', time.monotonic() + 1.5)
        return
    if is_instrument_file(item[1]):                  # V6v8 : instrument (Shift + LOAD : kit)
        if is_soundfont(item[1]):
            browser_presets_open(st, item[1])
        else:
            browser_instrument_load(st, str(item[1]))
        return
    key = st.br_target
    before = sound_state(st, key)                    # V6v7 : Undo (le son d'avant l'essai)
    if key in st.br_trial:
        before['sample'] = st.br_trial[key] or None
    st.sound_undo.append({'label': f'load {key[0]} {key[1]:02d}', 'sounds': [(key, before)], 'kits': {}})
    del st.sound_undo[:-SOUND_UNDO_MAX]
    st.sound_redo.clear()
    st.br_trial.pop(key, None)                       # garde : plus rien a remettre
    st.samples[key] = str(item[1])
    st.br_due = None
    sync_samples(st)
    st.toast = (f'Sound {key[1]:02d}: {short(item[0], 30)}', time.monotonic() + 1.5)


def browser_save(st: State) -> None:
    """Shift + FILE pendant un essai : le projet est enregistre sans les essais."""
    trial = {k: st.samples.get(k, '') for k in st.br_trial}
    for k, old in st.br_trial.items():
        if old:
            st.samples[k] = old
        else:
            st.samples.pop(k, None)
    try:
        quick_save(st, ' (without prehear)' if trial else '')
    finally:
        for k, cur in trial.items():
            if cur:
                st.samples[k] = cur


def browser_button(st: State, name: str) -> bool:
    """Boutons pendant que le navigateur est ouvert ; True si le bouton est pris."""
    if st.br_presets is not None:                    # V6v8 : instruments d'un SoundFont
        pl = st.br_presets
        if name == 'screen_6' and pl['items']:       # LOAD (Shift + LOAD : kit)
            b, prog, _n = pl['items'][pl['sel']]
            browser_instrument_load(st, f"{pl['file']}#preset={b}:{prog}")
        elif name in ('screen_7', 'nav_left', 'nav_prev'):   # CANCEL / retour : la liste des fichiers
            st.br_presets = None
        elif name in ('nav_up', 'nav_down'):
            browser_move(st, 1 if name == 'nav_down' else -1)
        elif name == 'file' and 'shift' in st.held:
            browser_save(st)
        else:
            return name.startswith(('screen_', 'nav_'))
        return True
    if name == 'screen_5':                           # PREHEAR marche / arret
        st.prehear = not st.prehear
        st.br_due = None
        if st.prehear:
            browser_schedule(st)
        return True
    if name == 'screen_6':                           # LOAD
        browser_load(st)
        return True
    if name == 'screen_7':                           # CANCEL
        browser_close(st)
        return True
    if name == 'screen_8':                           # V6v3 : 8 PIN / UNPIN
        browser_pin(st)
        return True
    if name in ('nav_up', 'nav_down'):
        browser_move(st, 1 if name == 'nav_down' else -1)
        return True
    if name in ('nav_right', 'nav_click'):
        browser_enter(st)
        return True
    if name == 'nav_left':
        browser_back(st)
        return True
    if name == 'nav_prev':                           # V6v4 : < : dossier du dessus ; Shift + < : racines
        (browser_go_roots if 'shift' in st.held else browser_back)(st)
        return True
    if name == 'nav_next':                           # V6v4 : > : rien (ne transpose plus les pads)
        return True
    if name == 'file' and 'shift' in st.held:        # enregistrer, sans les essais
        browser_save(st)
        return True
    return False


def browser_knob(st: State, i: int, delta: int) -> None:
    """Encodeur 5 : choisir ; encodeur 6 : volume de la pre-ecoute (0-100 %, pas de 10)."""
    if i not in st.br_knobs:
        return
    n = st.br_knobs[i].steps(delta)
    if not n:
        return
    if i == 4:
        browser_move(st, n)
    else:
        vol = max(0, min(100, st.prehear_vol + 10 * n))
        if vol != st.prehear_vol:
            st.prehear_vol = vol
            if vol == 0:
                st.br_due = st.br_play_at = None


def browser_follow(st: State) -> None:
    """Le navigateur se ferme si un autre mode s'ouvre ; changer de son vise (pad, groupe)
    remet l'essai de l'ancien son."""
    if not st.br_open:
        return
    if (st.pattern_mode or st.scene_mode or st.file_mode or st.plugin_mode or st.mixer
            or st.arranger_mode or st.events_mode or st.nr_menu):
        browser_close(st)
        return
    cur = (st.group, st.sound)
    if cur != st.br_target:
        browser_cut(st)                              # V6v2 : la pre-ecoute de l'ancien son s'arrete
        browser_undo_trial(st)
        st.br_target = cur
        st.br_due = st.br_play_at = None


def browser_tick(st: State) -> bool:
    """Fil du lecteur : pose l'essai puis joue la note de pre-ecoute. True : a redessiner."""
    if not st.br_open:
        return False
    browser_follow(st)
    now = time.monotonic()
    changed = False
    if st.br_due and now >= st.br_due[1]:
        path, st.br_due = st.br_due[0], None
        key = st.br_target
        orig = st.br_trial.get(key, st.samples.get(key, ''))
        if orig and str(orig).split('#')[0].lower().endswith(INSTRUMENT_EXT):
            st.toast = ('Plugin on this pad: LOAD to replace', now + 2)    # pas d'essai (rechargement long)
            return True
        if key not in st.br_trial:
            st.br_trial[key] = st.samples.get(key, '')
        st.samples[key] = str(path)
        sync_samples(st)
        st.br_play_at = now + BROWSER_PLAY_DELAY
        changed = True
    if st.br_play_at is not None and now >= st.br_play_at:
        st.br_play_at = None
        g, s = st.br_target
        if not st.prehear or st.prehear_vol <= 0:
            return changed
        if not (st.sound_audible(g, s) and st.audible(g)):
            st.toast = ('Sound muted: no prehear', now + 1.5)
            return True
        vel = max(1, min(127, round(127 * st.prehear_vol / 100)))
        play_note(st, g, s, vel, default_note(s), BROWSER_GATE, chain=False)
        st.br_sounding = (g, s)                      # V6v2 : a couper au prochain changement
        st.flash[s] = now + 0.1
        changed = True
    return changed


def draw_browser(st: State, half: int) -> Image.Image:
    """BROWSER : ecran gauche = les 16 pads ; ecran droit = dossiers et fichiers audio."""
    acc = group_rgb(st)
    img = Image.new('RGB', (W, H), (10, 10, 14))
    d = ImageDraw.Draw(img)
    g, target = st.br_target
    if half == 0:
        header(d, f'BROWSER  Group {g}', f'Sound {target:02d}', acc)
        for i in range(16):
            pad = 13 + i % 4 - 4 * (i // 4)            # pad 13 en haut a gauche
            x, y = 8 + (i % 4) * 117, 32 + (i // 4) * 52
            chosen = pad == target
            rounded(d, (x, y, x + 110, y + 46), fill=acc if chosen else (24, 24, 32),
                    outline=shade(acc, 0.6))
            silent = not st.sound_audible(g, pad) or not st.instrument(g, pad)
            ink = 'black' if chosen else (110, 110, 110) if silent else 'white'
            name = f'{pad:02d} {st.sound_name(pad)}'
            d.text((x + 55 - d.textlength(name, font=font(12)) / 2, y + 5), name, font=font(12), fill=ink)
            src = st.samples.get((g, pad))
            if src and str(src).lower().endswith('.fzplugin'):   # V6v8 : plugin, fichier de l'instrument
                what = 'plugin'
            elif src and is_instrument_file(src):
                what = Path(str(src).split('#')[0]).name
            else:
                what = Path(src).stem if src else ('synth' if st.instrument(g, pad) else '-')
            info = ('TRY ' if (g, pad) in st.br_trial else '') + what
            d.text((x + 55 - d.textlength(short(info, 14), font=font(12)) / 2, y + 26), short(info, 14),
                   font=font(12), fill=ink if chosen else (170, 170, 170))
            draw_shift_tags(st, d, x, y, pad, chosen, acc)   # V6v7 : Shift tenu
        hint = 'Pads: choose the sound' if not st.melodic() else 'SELECT + pad: choose the sound'
        d.text((12, 244), hint, font=font(12), fill=(170, 170, 170))
        toast_box(st, d, acc)
        return img
    if st.br_presets is not None:                    # V6v8 : instruments d'un SoundFont
        draw_browser_presets(st, d, acc)
        toast_box(st, d, acc)
        return img
    softkey(d, st, 0, 'PREHEAR', st.prehear)
    softkey(d, st, 1, 'LOAD', False)
    softkey(d, st, 2, 'CANCEL', False)
    pin = browser_pin_target(st)                     # V6v3 : 8 PIN / UNPIN
    if pin is not None:
        softkey(d, st, 3, 'UNPIN' if pin[1] else 'PIN', False)
    path = 'Roots' if st.br_dir is None else str(st.br_dir)
    home = str(Path.home())
    if path == home or path.startswith(home + os.sep):  # ~/Music/... (le debut seulement)
        path = '~' + path[len(home):]
    d.text((8, 28), path if len(path) <= 52 else '...' + path[-49:], font=font(12), fill=acc)
    items = st.br_items
    top = max(0, min(st.br_sel - 4, len(items) - 8))     # V6v4 : 8 lignes (aide sur 2 lignes)
    for k, (iname, p, is_dir) in enumerate(items[top:top + 8]):
        y = 46 + k * 21
        chosen = top + k == st.br_sel
        if chosen:
            d.rectangle((6, y - 1, W - 6, y + 18), fill=acc)
        ink = 'black' if chosen else 'white' if is_dir else (210, 210, 210)
        d.text((12, y), short(iname + ('/' if is_dir and st.br_dir is not None else ''), 44),
               font=font(14), fill=ink)
        if st.br_dir is None:                        # V6v3 : sorte de racine
            kind = st.br_kinds[top + k] if top + k < len(st.br_kinds) else ''
            info = {'pinned': 'pinned', 'disk': 'disk'}.get(kind, 'folder')
        else:
            info = 'folder' if is_dir else 'INST' if is_instrument_file(p) else p.suffix[1:].upper()
        d.text((W - 70, y), info, font=font(12), fill=ink if chosen else (150, 150, 150))
    if st.br_error:
        d.text((12, 60), st.br_error, font=font(14), fill=(230, 90, 90))
    elif not items:
        d.text((12, 60), 'No folder found.' if st.br_dir is None else 'No audio file or instrument here.',
               font=font(14), fill='white')
    vol = 'muted' if st.prehear_vol == 0 else f'{st.prehear_vol} %'
    for k, t in enumerate(['Choose', f'Prehear {vol}', '', '']):
        if t:
            d.text((k * 120 + 60 - d.textlength(t, font=font(12)) / 2, 252), t, font=font(12),
                   fill=(170, 170, 170))
    sel_item = browser_item(st)
    if sel_item and not sel_item[2] and is_instrument_file(sel_item[1]):   # V6v8 : instrument choisi
        hint = ('Instrument: LOAD lists its sounds (Shift: drum kit)' if is_soundfont(sel_item[1])
                else 'Instrument: LOAD one sound, Shift + LOAD drum kit')
        d.text((12, 222), hint, font=font(11), fill=(200, 200, 140))
    else:
        d.text((12, 222), '4D: turn / up-down choose, right / click open', font=font(11),
               fill=(140, 140, 140))
    d.text((12, 236), '4D left or <: back.  Shift + <: roots', font=font(11), fill=(140, 140, 140))
    toast_box(st, d, acc)
    return img


# --- V6v8 : instruments sur un pad (.sfz, .sf2 / .sf3, .dspreset ; plugins instruments) ---------
# Lecture des fichiers comme fzinst (libs/fuzzy-core/include/fuzzy/instrument_format.h) : seulement
# ce qu'il faut au pilote (nom, notes ou il y a un sample, relachement, presets d'un SoundFont).
INST_FILE_EXT = ('.sfz', '.dspreset', '.sf2', '.sf3')       # instruments (fichiers) du navigateur
_inst_cache: dict = {}                                       # chemin -> infos (fichier deja lu)
_APP_NOTES = ('C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B')


def app_note_name(n: int) -> str:
    """Nom d'une note comme DAW Pulses (session::noteName) : 36 -> C2."""
    return f'{_APP_NOTES[n % 12]}{n // 12 - 1}'


def is_instrument_file(path) -> bool:
    return str(path).split('#')[0].lower().endswith(INST_FILE_EXT)


def is_soundfont(path) -> bool:
    return str(path).split('#')[0].lower().endswith(('.sf2', '.sf3'))


def _note_value(text: str, fallback: int) -> int:
    """Note : nombre (60) ou nom (c4, C#4, db4 ; c4 = 60), comme fzinst::noteValue."""
    t = str(text).strip().lower()
    if not t:
        return fallback
    if t[0].isdigit() or t[0] == '-':
        try:
            return max(-1, min(127, int(t)))
        except ValueError:
            m = re.match(r'-?\d+', t)
            return max(-1, min(127, int(m.group()))) if m else fallback
    base = {'c': 0, 'd': 2, 'e': 4, 'f': 5, 'g': 7, 'a': 9, 'b': 11}.get(t[0])
    if base is None:
        return fallback
    i = 1
    if i < len(t) and t[i] == '#':
        base, i = base + 1, i + 1
    elif i + 1 < len(t) and t[i] == 'b' and (t[i + 1].isdigit() or t[i + 1] == '-'):
        base, i = base - 1, i + 1
    m = re.match(r'-?\d+', t[i:])
    return max(0, min(127, base + 12 * (int(m.group()) + 1))) if m else fallback


def _number(text, fallback: float) -> float:
    m = re.match(r'\s*[-+]?(\d+\.?\d*|\.\d+)([eE][-+]?\d+)?', str(text))
    return float(m.group()) if m else fallback


def _sfz_text(file: Path, depth: int, defines: dict) -> str:
    if depth > 8:
        return ''
    try:
        raw = file.read_bytes().decode('utf-8', 'replace')
    except OSError:
        return ''
    raw = re.sub(r'/\*.*?\*/', '', raw, flags=re.S)
    raw = re.sub(r'//[^\n]*', '', raw)
    out = []
    for line in raw.split('\n'):
        t = line.strip()
        if t.startswith('#define'):
            parts = t[7:].split(None, 1)
            if parts:
                defines[parts[0]] = parts[1].strip() if len(parts) > 1 else ''
            continue
        if t.startswith('#include'):
            a, b = t.find('"'), t.rfind('"')
            if a >= 0 and b > a:
                inc = t[a + 1:b].replace('\\', '/')
                out.append(_sfz_text(file.parent / inc, depth + 1, defines))
            continue
        for name in sorted(defines):                 # comme la map triee de fzinst
            line = line.replace(name, defines[name])
        out.append(line)
    return '\n'.join(out)


def _read_sfz(file: Path) -> dict:
    info = {'name': file.stem, 'zones': [], 'release': -1.0, 'error': ''}
    text = _sfz_text(file, 0, {})
    if not text:
        info['error'] = 'cannot read the file'
        return info
    control, glob, master, group, region = {}, {}, {}, {}, {}
    scope, regions = '', []
    tables = {'control': control, 'global': glob, 'master': master, 'group': group, 'region': region}

    def flush():
        if scope == 'region':
            regions.append({**glob, **master, **group, **region})
    i, n = 0, len(text)
    is_name = lambda c: c.isalnum() or c == '_'
    while i < n:
        c = text[i]
        if c.isspace():
            i += 1
            continue
        if c == '<':
            e = text.find('>', i)
            if e < 0:
                break
            flush()
            scope = text[i + 1:e].strip().lower()
            if scope == 'region':
                region.clear()
            elif scope == 'group':
                group.clear()
            elif scope == 'master':
                master.clear()
                group.clear()
            elif scope == 'global':
                glob.clear()
                master.clear()
                group.clear()
            i = e + 1
            continue
        a = i
        while i < n and is_name(text[i]):
            i += 1
        if i >= n or text[i] != '=' or i == a:
            while i < n and text[i] not in '\n<':
                i += 1
            continue
        key = text[a:i].lower()
        i += 1
        v = end = i
        while end < n and text[end] not in '\n\r<':
            if text[end].isspace():
                k = end
                while k < n and text[k] in ' \t':
                    k += 1
                m = k
                while m < n and is_name(text[m]):
                    m += 1
                if m > k and m < n and text[m] == '=':
                    break
            end += 1
        if scope in tables:
            tables[scope][key] = text[v:end].strip()
        i = end
    flush()
    cc_default = {}
    for k, v in control.items():
        if k.startswith('set_cc'):
            m = re.match(r'\d+', k[6:])
            cc_default[int(m.group()) if m else 0] = _number(v, 0)
    sw_default = -1
    for r in regions:
        if 'sw_default' in r:
            sw_default = _note_value(r['sw_default'], -1)
    if sw_default < 0:
        for r in regions:
            if 'sw_last' in r:
                v = _note_value(r['sw_last'], -1)
                sw_default = v if sw_default < 0 else min(sw_default, _note_value(r['sw_last'], 127))
    for r in regions:
        sample = r.get('sample', '')
        if not sample or sample.startswith('*') or r.get('trigger', '').lower() == 'release':
            continue
        if 'sw_last' in r and _note_value(r['sw_last'], -1) != sw_default:
            continue
        ok = True
        for k, v in r.items():
            lo, hi = k.startswith('locc'), k.startswith('hicc')
            if not lo and not hi:
                continue
            m = re.match(r'\d+', k[4:])
            now = cc_default.get(int(m.group()) if m else 0, 0)
            if (lo and now < _number(v, 0)) or (hi and now > _number(v, 127)):
                ok = False
        if not ok:
            continue
        lokey = hikey = 0
        if 'key' in r:
            lokey = hikey = _note_value(r['key'], 60)
        else:
            hikey = 127
        lokey = _note_value(r.get('lokey', ''), lokey)
        hikey = _note_value(r.get('hikey', ''), hikey if 'key' in r else 127)
        if lokey < 0 or hikey < 0:
            continue
        if 'end' in r and int(_number(r['end'], -1)) < 0:
            continue                                  # end=-1 : region muette
        info['zones'].append((lokey, hikey))
        if info['release'] < 0 and 'ampeg_release' in r:
            info['release'] = _number(r['ampeg_release'], -1)
    if not info['zones']:
        info['error'] = 'no playable sample in this file'
    return info


def _xml_decode(s: str) -> str:
    for e, c in (('&apos;', "'"), ('&quot;', '"'), ('&lt;', '<'), ('&gt;', '>'), ('&amp;', '&')):
        s = s.replace(e, c)
    return s


def _read_decent(file: Path) -> dict:
    info = {'name': file.stem, 'zones': [], 'release': -1.0, 'error': ''}
    try:
        text = file.read_bytes().decode('utf-8', 'replace')
    except OSError:
        info['error'] = 'cannot read the file'
        return info
    stack = []
    i = text.find('<')
    while i >= 0:
        if text.startswith('<!--', i):
            i = text.find('-->', i)
            if i < 0:
                break
            i = text.find('<', i + 1)
            continue
        if text.startswith('<?', i):
            i = text.find('<', i + 1)
            continue
        e = text.find('>', i)
        if e < 0:
            break
        tag = text[i + 1:e]
        i = text.find('<', i + 1)
        if tag.startswith('/'):
            name = tag[1:].strip().lower()
            if stack and stack[-1][0] == name:
                stack.pop()
            continue
        closed = tag.endswith('/')
        if closed:
            tag = tag[:-1]
        m = re.match(r'\S*', tag)
        name = m.group().lower()
        attrs = {k: _xml_decode(v1 if q1 else v2)
                 for k, q1, v1, q2, v2 in re.findall(r"""([^\s=]+)\s*=\s*(?:(")([^"]*)"|(')([^']*)')""", tag[m.end():])}
        if name in ('groups', 'group'):
            if not closed:
                stack.append((name, attrs))
            continue
        if name != 'sample' or not any(s[0] == 'groups' for s in stack):
            continue
        all_: dict = {}
        for tag_name, a in stack:
            all_.update({k: v for k, v in a.items() if k not in ('volume', 'tuning')})
            if tag_name == 'group' and a.get('enabled', '').lower() == 'false':
                all_['__off'] = '1'
        all_.update({k: v for k, v in attrs.items() if k not in ('volume', 'tuning')})
        if '__off' in all_ or 'path' not in all_:
            continue
        ok = True
        for k, v in all_.items():
            lk = k.lower()
            if (lk.startswith('locc') and 0 < _number(v, 0)) or (lk.startswith('hicc') and 0 > _number(v, 127)):
                ok = False
        if not ok or all_.get('trigger', '').lower() == 'release':
            continue
        info['zones'].append((_note_value(all_.get('loNote', '0'), 0), _note_value(all_.get('hiNote', '127'), 127)))
        if info['release'] < 0 and 'release' in all_:
            info['release'] = _number(all_['release'], -1)
    if not info['zones']:
        info['error'] = 'no playable sample in this file'
    return info


def _read_sf2(file: Path) -> dict | None:
    """SoundFont : presets, sacs (bags) et generateurs ; None si le fichier n'est pas lisible."""
    import struct
    try:
        fh = file.open('rb')
    except OSError:
        return None
    with fh:
        head = fh.read(12)
        if len(head) < 12 or head[:4] != b'RIFF' or head[8:12] != b'sfbk':
            return None
        pdta, smpl = b'', False
        while True:                                  # sans lire le chunk smpl (souvent des centaines de Mo)
            ch = fh.read(8)
            if len(ch) < 8:
                break
            cid, size = ch[:4], struct.unpack('<I', ch[4:])[0]
            body = fh.tell()
            if cid == b'LIST':
                kind = fh.read(4)
                if kind == b'sdta':
                    p = body + 4
                    while p + 8 <= body + size:
                        fh.seek(p)
                        c = fh.read(8)
                        if len(c) < 8:
                            break
                        s2 = struct.unpack('<I', c[4:])[0]
                        smpl = smpl or c[:4] == b'smpl'
                        p += 8 + s2 + (s2 & 1)
                elif kind == b'pdta':
                    pdta = fh.read(size - 4)
            fh.seek(body + size + (size & 1))
    chunks, p = {}, 0
    while p + 8 <= len(pdta):
        sz = struct.unpack('<I', pdta[p + 4:p + 8])[0]
        chunks[pdta[p:p + 4].decode('latin-1')] = (p + 8, sz)
        p += 8 + sz + (sz & 1)
    for cid in ('phdr', 'pbag', 'pgen', 'inst', 'ibag', 'igen', 'shdr'):
        if cid not in chunks or sum(chunks[cid]) > len(pdta):
            return None
    u16 = lambda at: struct.unpack('<H', pdta[at:at + 2])[0]

    def name(at):
        return pdta[at:at + 20].split(b'\0')[0].decode('latin-1').strip()

    def gens(gen_id, a, b):
        at, sz = chunks[gen_id]
        out = []
        for k in range(a, b):
            if (k + 1) * 4 > sz:
                break
            op, am = u16(at + k * 4), u16(at + k * 4 + 2)
            out.append((op, am if op in (43, 44) else struct.unpack('<h', pdta[at + k * 4 + 2:at + k * 4 + 4])[0]))
        return out

    def bags(bag_id, gen_id):
        at, sz = chunks[bag_id]
        n = sz // 4
        return [gens(gen_id, u16(at + k * 4), u16(at + (k + 1) * 4)) for k in range(n - 1)]
    at, sz = chunks['phdr']
    presets = [(name(at + k * 38), u16(at + k * 38 + 24), u16(at + k * 38 + 22), u16(at + k * 38 + 20))
               for k in range(sz // 38)]            # (nom, premier sac, banque, numero)
    at, sz = chunks['inst']
    insts = [(name(at + k * 22), u16(at + k * 22 + 20)) for k in range(sz // 22)]
    at, sz = chunks['shdr']
    samples = [(u16(at + k * 46 + 42), u16(at + k * 46 + 44)) for k in range(sz // 46)]   # (lien, type)
    if not smpl or len(presets) <= 1:
        return None
    return {'presets': presets, 'insts': insts, 'samples': samples,
            'pbags': bags('pbag', 'pgen'), 'ibags': bags('ibag', 'igen')}


def soundfont_presets(path) -> list:
    """[(banque, numero, nom)] tries (comme fzinst::listPresets) ; [] si illisible."""
    sf = _read_sf2(Path(str(path).split('#')[0]))
    if not sf:
        return []
    return sorted(((b, prog, n) for n, _i, b, prog in sf['presets'][:-1]), key=lambda x: (x[0], x[1]))


def _read_sf2_preset(path: str) -> dict:
    file = Path(path.split('#')[0])
    info = {'name': file.stem, 'zones': [], 'release': -1.0, 'error': ''}
    sf = _read_sf2(file)
    if not sf:
        info['error'] = 'not a readable SoundFont'
        return info
    bank = program = -1
    m = re.search(r'#preset=(\d+):(\d+)', path)
    if m:
        bank, program = int(m.group(1)), int(m.group(2))
    presets = sf['presets']
    which = -1
    for k in range(len(presets) - 1):
        if ((bank < 0 and (which < 0 or presets[k][2:] < presets[which][2:]))
                or (presets[k][2] == bank and presets[k][3] == program)):
            which = k
    if which < 0:
        info['error'] = 'preset not found in this SoundFont'
        return info
    info['name'] = presets[which][0]
    find = lambda g, op, fb: next((a for o, a in g if o == op), fb)
    has = lambda g, op: any(o == op for o, _a in g)

    def merged(base, over):
        out = dict(base)
        out.update(dict(over))
        return list(out.items())
    p_first, p_last = presets[which][1], presets[which + 1][1]
    p_global = []
    for pb in range(p_first, min(p_last, len(sf['pbags']))):
        pz = sf['pbags'][pb]
        if not has(pz, 41):
            if pb == p_first:
                p_global = pz
            continue
        pg = merged(p_global, pz)
        ii = find(pg, 41, -1)
        if ii < 0 or ii + 1 >= len(sf['insts']):
            continue
        pkr, pvr = find(pg, 43, 127 << 8), find(pg, 44, 127 << 8)
        i_first, i_last = sf['insts'][ii][1], sf['insts'][ii + 1][1]
        i_global = []
        for ib in range(i_first, min(i_last, len(sf['ibags']))):
            iz = sf['ibags'][ib]
            if not has(iz, 53):
                if ib == i_first:
                    i_global = iz
                continue
            g = merged(i_global, iz)
            si = find(g, 53, -1)
            if si < 0 or si >= len(sf['samples']):
                continue
            link, kind = sf['samples'][si]
            if (kind & 0x7FFF & ~0x10) == 2 and link < len(sf['samples']):
                continue                             # canal droit : lu avec le gauche
            ikr, ivr = find(g, 43, 127 << 8), find(g, 44, 127 << 8)
            lokey, hikey = max(ikr & 255, pkr & 255), min(ikr >> 8, pkr >> 8)
            lovel, hivel = max(1, ivr & 255, pvr & 255), min(ivr >> 8, pvr >> 8)
            if lokey > hikey or lovel > hivel:
                continue
            info['zones'].append((lokey, hikey))
            if info['release'] < 0:
                info['release'] = 2.0 ** (find(g, 38, -12000) / 1200.0)
    if not info['zones']:
        info['error'] = 'this preset has no playable sample'
    return info


def instrument_info(path) -> dict:
    """{'name', 'keys' (notes avec un sample), 'release' (s, -1 : non precise), 'error'} d'un
    instrument (sans « #key= ») ; garde en memoire tant que le fichier ne change pas."""
    path = str(path).split('#key=')[0]
    file = Path(path.split('#')[0])
    try:
        stamp = file.stat().st_mtime
    except OSError:
        stamp = None
    hit = _inst_cache.get(path)
    if hit and hit[0] == stamp:
        return hit[1]
    low = file.name.lower()
    if stamp is None:
        info = {'name': file.stem, 'zones': [], 'release': -1.0, 'error': 'cannot read the file'}
    elif low.endswith(('.sf2', '.sf3')):
        info = _read_sf2_preset(path)
    elif low.endswith('.dspreset'):
        info = _read_decent(file)
    else:
        info = _read_sfz(file)
    keys = set()
    for lo, hi in info.pop('zones'):
        keys.update(range(max(0, lo), min(127, hi) + 1))
    info['keys'] = sorted(keys)
    _inst_cache[path] = (stamp, info)
    return info


def instrument_label(path: str) -> str:
    """Nom d'un son instrument, comme padName de DAW Pulses : nom du fichier, du preset d'un
    SoundFont, et la note pour un pad de kit (« C2 Standard ») ; 16 lettres au plus."""
    name = Path(path.split('#')[0]).stem
    if '#preset=' in path:
        name = instrument_info(path).get('name') or name
    m = re.search(r'#key=(\d+)', path)
    return (f'{app_note_name(int(m.group(1)))} {name}' if m else name)[:16]


def instrument_release_ms(info: dict) -> int:
    """Relachement d'un son melodique, comme l'Import Instrument de DAW Pulses (300 ms par defaut)."""
    rel = info.get('release', -1)
    return max(20, min(5000, round(rel * 1000))) if rel > 0 else 300


def kit_first_note(keys: list) -> int:
    """Note du pad 1 d'un kit : C2 (36) si l'instrument en a une, sinon sa premiere note."""
    return 36 if 36 in keys else keys[0]


def load_instrument(st: State, key: tuple, path: str, kit: bool) -> None:
    """Pose un instrument : un son melodique sur `key` (joue au clavier, la note tient), ou un kit
    (une note par pad sur les 16 pads du groupe ; un pad sans sample reste tel quel)."""
    now = time.monotonic()
    info = instrument_info(path)
    if info['error'] or not info['keys']:
        st.toast = (f"{short(Path(path.split('#')[0]).name, 20)}: {info['error'] or 'no sample'}", now + 3)
        return
    name = info['name'].upper()
    g = key[0]
    if not kit:
        sound_undo_push(st, [key], f'instrument {g} {key[1]:02d}')
        st.samples[key] = path
        st.env[key]['mode'] = 'ADSR'                 # la note tient tant que le pad est enfonce
        st.env[key]['release'] = instrument_release_ms(info)
        sync_samples(st)
        st.toast = (f'INSTRUMENT {name}: PLAY IT WITH THE KEYBOARD'[:44], now + 2.5)
        return
    first = kit_first_note(info['keys'])
    sound_undo_push(st, [(g, p) for p in range(1, 17)], f'drum kit {g}')
    placed = 0
    for p in range(1, 17):
        note = first + p - 1
        if note not in info['keys']:
            continue                                 # pas de sample sur cette note : pad laisse tel quel
        st.samples[(g, p)] = f'{path}#key={note}'
        st.env[(g, p)]['mode'] = 'ONE-SHOT'
        placed += 1
    sync_samples(st)
    st.toast = (f'KIT {name}: {placed} PADS (PAD 1 = {app_note_name(first)})'[:44], now + 2.5)


def known_instruments() -> list:
    """Plugins instruments de plugins.xml, filtres comme Load Instrument Plugin de DAW Pulses."""
    return known_plugins(instrument=True)


def plugin_sound_key(st: State):
    """Le son choisi porte un plugin instrument (.fzplugin) ? -> (groupe, son), sinon None."""
    key = (st.group, plugin_targets(st)[0])
    path = st.samples.get(key, '')
    return key if str(path).lower().endswith('.fzplugin') else None


def plugin_save_states(st: State, folder: Path) -> int:
    """Avant d'enregistrer le projet : les plugins instruments ouverts par EDIT ecrivent leurs
    reglages dans NOM.fuzzy/plugins/A-05.fzplugin (comme DAW Pulses). Renvoie le nombre d'echecs."""
    todo = {}
    for key, path in st.samples.items():
        if (str(path).lower().endswith('.fzplugin') and path in st.fx_dirty
                and st.sent_samples.get(key, ('',))[0] == path):
            todo[str(folder / 'plugins' / f'{key[0]}-{key[1]:02d}.fzplugin')] = (key, path)
    if not todo:
        return 0
    (folder / 'plugins').mkdir(parents=True, exist_ok=True)
    for target, (key, _old) in todo.items():
        FX_SAVED.pop(target, None)
        SOUND.send('/fuzzy/proto/plugin/save', GROUPS.index(key[0]), key[1], target)
    for _ in range(int(FX_SAVE_TIMEOUT / 0.05)):    # attente des reponses (/fuzzy/proto/plugin/saved)
        if all(t in FX_SAVED for t in todo):
            break
        FX_SAVED_EVENT.wait(0.05)
        FX_SAVED_EVENT.clear()
    failed = 0
    for target, (key, old) in todo.items():
        if FX_SAVED.pop(target, False):
            st.samples[key] = target                 # le son pointe sur le fichier du projet
            st.sent_samples[key] = (target, st.sent_samples[key][1])   # deja charge : pas de rechargement
            st.fx_dirty.discard(old)
            _fx_names.pop(target, None)
        else:
            failed += 1
    if failed:
        st.toast = (f'Settings of {failed} plugin(s) not saved', time.monotonic() + 3)
    return failed


def browser_presets_open(st: State, path: Path) -> None:
    """LOAD sur un SoundFont : la liste de ses instruments (presets) ; un seul : charge tout de suite."""
    presets = soundfont_presets(path)
    if not presets:
        st.toast = (f'{short(path.name, 24)}: not a readable SoundFont', time.monotonic() + 3)
        return
    if len(presets) == 1:
        b, prog, _n = presets[0]
        browser_instrument_load(st, f'{path}#preset={b}:{prog}')
        return
    st.br_presets = {'file': path, 'items': presets, 'sel': 0}
    st.br_due = None


def browser_presets_move(st: State, n: int) -> None:
    """Choisir un preset ; Shift + 4D : banque suivante / precedente (Bank 128 = batteries)."""
    pl = st.br_presets
    items, sel = pl['items'], pl['sel']
    if not n or not items:
        return
    if 'shift' not in st.held:
        pl['sel'] = max(0, min(len(items) - 1, sel + n))
        return
    bank = items[sel][0]
    if n > 0:
        nxt = [k for k, it in enumerate(items) if it[0] > bank]
        pl['sel'] = nxt[0] if nxt else sel
    else:
        before = [it[0] for it in items if it[0] < bank]
        target = before[-1] if before else bank
        pl['sel'] = next(k for k, it in enumerate(items) if it[0] == target)


def browser_instrument_load(st: State, path: str) -> None:
    """LOAD (son melodique) ou Shift + LOAD (kit) d'un instrument sur le son vise."""
    browser_cut(st)
    browser_undo_trial(st)                           # un essai en cours est d'abord remis
    st.br_presets = None
    load_instrument(st, st.br_target, path, kit='shift' in st.held)


def draw_browser_presets(st: State, d: ImageDraw.ImageDraw, acc) -> None:
    """Ecran droit : les instruments d'un SoundFont (comme Choose an instrument de DAW Pulses)."""
    pl = st.br_presets
    softkey(d, st, 1, 'LOAD', False)
    softkey(d, st, 2, 'CANCEL', False)
    d.text((8, 28), short(f"SoundFont {pl['file'].name}", 52), font=font(12), fill=acc)
    items, sel = pl['items'], pl['sel']
    top = max(0, min(sel - 4, len(items) - 8))
    for k, (bank, prog, pname) in enumerate(items[top:top + 8]):
        y = 46 + k * 21
        chosen = top + k == sel
        if chosen:
            d.rectangle((6, y - 1, W - 6, y + 18), fill=acc)
        ink = 'black' if chosen else 'white'
        tag = 'Drums' if bank == 128 else f'Bank {bank}' if bank else ''
        d.text((12, y), f'{prog + 1:03d}  {short(pname, 34)}', font=font(14), fill=ink)
        if tag:
            d.text((W - 12 - d.textlength(tag, font=font(12)), y + 1), tag, font=font(12),
                   fill=ink if chosen else (150, 150, 150))
    d.text((12, 222), f'{sel + 1} / {len(items)} instruments.  Shift + 4D: next bank', font=font(11),
           fill=(140, 140, 140))
    d.text((12, 236), 'LOAD: one sound.  Shift + LOAD: drum kit on 16 pads', font=font(11),
           fill=(140, 140, 140))


# --- V6v1 : effets depuis le pilote (MIXER > FX) -------------------------------------------
# 5 ADD FX / REPLACE : liste des effets connus (comme Add Effect de DAW Pulses) ; 6 EDIT : fenetre
# du plugin sur l'ordinateur (ses reglages sont enregistres avec le projet) ; 8 REMOVE (2e appui).
# Liste : 4D / encodeur 5 choisir, Shift + 4D lettre suivante / precedente, 6 LOAD, 7 CANCEL.
# 3e page de la vue FX (< >) : le MASTER.
PLUGINS_XML = Path.home() / '.config' / 'fuzzy-turtle' / 'plugins.xml'        # scan du moteur
PLUGIN_SOUNDS_DIR = Path.home() / '.config' / 'fuzzy-turtle' / 'plugin-sounds'
FX_PAGES = 3                                     # vue FX : 2 pages de voies + le MASTER
FX_REMOVE_DELAY = 3.0                            # s pour confirmer REMOVE
FX_SAVE_TIMEOUT = 5.0                            # s d'attente du moteur (comme DAW Pulses)
FX_SAVED: dict = {}                              # fichier -> enregistre ? (reponses du moteur)
FX_SAVED_EVENT = threading.Event()


def app_settings() -> dict:
    """Reglages de DAW Pulses : {'general.samplesDir': ..., 'plugins.disabled': [...], ...}
    (plist sur macOS, DAW Pulses.conf sur Linux / Pi). Vide si rien n'est trouve."""
    out: dict = {}
    try:
        import plistlib
        for plist in sorted(APP_PLIST_DIR.glob('*DAW Pulses*.plist')):
            with plist.open('rb') as fh:
                out.update(plistlib.load(fh))
    except Exception:                                # pas de Mac, fichier illisible : on continue
        pass
    if APP_CONF_FILE.is_file():
        try:
            import configparser
            cp = configparser.ConfigParser(interpolation=None, strict=False)
            cp.optionxform = str                     # garder les majuscules (useVST3)
            cp.read(APP_CONF_FILE, encoding='utf-8')
            for sec in cp.sections():
                for key, val in cp.items(sec):
                    out.setdefault(f'{sec}.{key}', val)
        except (configparser.Error, OSError, UnicodeError):
            pass
    return out


def setting_list(value) -> list:
    """Liste de QSettings : tableau (plist) ou « a, b, "c, d" » (fichier .conf)."""
    if isinstance(value, (list, tuple)):
        return [str(v) for v in value]
    if not isinstance(value, str) or not value.strip() or value.startswith('@Invalid'):
        return []
    import csv
    row = next(csv.reader([value], skipinitialspace=True), [])
    return [v.replace('\\\\', '\\') for v in row if v]


def setting_bool(value, default: bool = True) -> bool:
    if isinstance(value, bool):
        return value
    if isinstance(value, str):
        return value.strip().lower() not in ('false', '0', 'no', 'off', '')
    return default if value is None else bool(value)


def known_effects() -> list:
    """Effets de plugins.xml (pas les instruments), sans ceux decoches ou dont le format est coupe
    dans DAW Pulses (Settings > Plugins), tries par nom : [{'name', 'maker', 'format', 'attrs'}]."""
    return known_plugins(instrument=False)


def known_plugins(instrument: bool) -> list:
    """V6v8 : effets (instrument=False) ou instruments (True) de plugins.xml, filtres et tries
    comme dans DAW Pulses."""
    try:
        import xml.etree.ElementTree as ET
        root = ET.parse(PLUGINS_XML).getroot()
    except (OSError, Exception):
        return []
    cfg = app_settings()
    disabled = set(setting_list(cfg.get('plugins.disabled')))
    found = []
    for el in root.iter('PLUGIN'):
        a = dict(el.attrib)
        if (a.get('isInstrument') == '1') != instrument:
            continue
        fmt, name = a.get('format', ''), a.get('name', '')
        if not name or not setting_bool(cfg.get(f'plugins.use{fmt}'), True):
            continue
        if f"{fmt}|{a.get('file', '')}|{name}" in disabled:
            continue
        found.append({'name': name, 'maker': a.get('manufacturer', ''), 'format': fmt,
                      'attrs': list(el.attrib.items())})
    return sorted(found, key=lambda p: p['name'].lower())


def fzplugin_text(effect: dict) -> str:
    """Contenu d'un .fzplugin neuf, comme plugins::newSound de DAW Pulses."""
    from xml.sax.saxutils import quoteattr
    attrs = ''.join(f' {k}={quoteattr(v, {chr(10): "&#10;", chr(13): "&#13;", chr(9): "&#9;"})}'
                    for k, v in effect['attrs'])
    return (f'<?xml version="1.0" encoding="UTF-8"?><FUZZYPLUGIN name={quoteattr(effect["name"])}>'
            f'<PLUGIN{attrs}/></FUZZYPLUGIN>')


def new_fx_file(effect: dict) -> str:
    import uuid
    PLUGIN_SOUNDS_DIR.mkdir(parents=True, exist_ok=True)
    path = PLUGIN_SOUNDS_DIR / f'{uuid.uuid4()}.fzplugin'
    path.write_text(fzplugin_text(effect), encoding='utf-8')
    return str(path)


def fx_list_open(st: State) -> None:
    """5 ADD FX / REPLACE : liste des effets pour la case choisie."""
    items = known_effects()
    st.fxl = {'items': items, 'sel': 0, 'target': st.fx_sel}
    e = st.fx[st.fx_sel[0]][st.fx_sel[1]]
    if e:                                            # REPLACE : la liste s'ouvre sur l'effet en place
        names = [p['name'] for p in items]
        cur = fx_name(e['file'])
        st.fxl['sel'] = names.index(cur) if cur in names else 0
    st.fx_remove_ask = None


def fx_list_move(st: State, n: int, letter: bool = False) -> None:
    """Choisir dans la liste ; letter=True (Shift + 4D) : lettre suivante / precedente."""
    items, sel = st.fxl['items'], st.fxl['sel']
    if not items or not n:
        return
    if not letter:
        st.fxl['sel'] = max(0, min(len(items) - 1, sel + n))
        return
    first = lambda i: items[i]['name'][:1].upper()
    j, cur = sel, first(sel)
    if n > 0:
        while j < len(items) - 1 and first(j) == cur:
            j += 1
    else:
        while j > 0 and first(j) == cur:             # au debut du groupe de la lettre d'avant
            j -= 1
        lead = first(j)
        while j > 0 and first(j - 1) == lead:
            j -= 1
    st.fxl['sel'] = j


def fx_list_load(st: State) -> None:
    """6 LOAD : l'effet choisi dans la case (reglages de depart du plugin)."""
    items = st.fxl['items']
    if not items:
        return
    effect = items[st.fxl['sel']]
    chain, slot = st.fxl['target']
    try:
        path = new_fx_file(effect)
    except OSError as e:
        st.toast = (f'Cannot create the effect file ({e.strerror})', time.monotonic() + 3)
        return
    fx_undo_push(st, chain, 'replace FX' if st.fx[chain][slot] else 'add FX')   # V6x
    st.fx[chain][slot] = {'file': path, 'bypass': False}
    st.fxl = None
    sync_samples(st)
    st.toast = (f"EFFECT {effect['name'].upper()} ON {chain}"[:40], time.monotonic() + 2)


def fx_list_button(st: State, name: str) -> bool:
    """Boutons quand la liste des effets est ouverte ; True si le bouton est pris."""
    if name == 'screen_6':
        fx_list_load(st)
        return True
    if name == 'screen_7':                           # CANCEL
        st.fxl = None
        return True
    # les autres boutons d'ecran et les pages restent sans effet tant que la liste est ouverte
    return name.startswith('screen_') or name.startswith('nav_')


def fx_button(st: State, name: str) -> None:
    """MIXER > FX : 5 ADD FX / REPLACE, 6 EDIT, 8 REMOVE (confirme par un 2e appui)."""
    chain, slot = st.fx_sel
    e = st.fx[chain][slot]
    now = time.monotonic()
    if name == 'screen_5':
        fx_list_open(st)
    elif name == 'screen_6' and e:                   # EDIT : fenetre du plugin sur l'ordinateur
        sync_samples(st)                             # l'effet doit etre charge dans le moteur
        SOUND.send('/fuzzy/proto/fx/edit', fx_chain_index(chain), slot)
        st.fx_dirty.add(e['file'])                   # ses reglages seront enregistres avec le projet
        st.toast = (f"{fx_name(e['file'])}: window on the computer", now + 2)
    elif name == 'screen_8' and e:
        ask = st.fx_remove_ask
        if ask and ask[:2] == (chain, slot) and now < ask[2]:
            fx_undo_push(st, chain, 'remove FX')     # V6x
            st.fx[chain][slot] = None
            st.fx_remove_ask = None
            sync_samples(st)
            st.toast = (f"{fx_name(e['file'])} removed from {chain}", now + 2)
        else:
            st.fx_remove_ask = (chain, slot, now + FX_REMOVE_DELAY)
            st.toast = (f"Press REMOVE again: {fx_name(e['file'])}"[:40], now + FX_REMOVE_DELAY)


def fx_remove_pending(st: State) -> bool:
    ask = st.fx_remove_ask
    return bool(ask) and ask[:2] == st.fx_sel and time.monotonic() < ask[2]


def fx_follow(st: State) -> None:
    """La liste se ferme hors de MIXER > FX ; la 3e page (MASTER) n'existe que dans la vue FX ;
    la question REMOVE tombe si la case choisie change."""
    in_fx = st.mixer and st.mix_fx
    if st.fxl is not None and not in_fx:
        st.fxl = None
    if not in_fx and st.mixer_page >= 2:
        st.mixer_page = 1
    if st.fx_remove_ask and (not in_fx or st.fx_remove_ask[:2] != st.fx_sel):
        st.fx_remove_ask = None


def fx_save_states(st: State, folder: Path) -> int:
    """Avant d'enregistrer le projet : les effets ouverts par EDIT ecrivent leurs reglages dans
    NOM.fuzzy/plugins/FX-<voie>-<n>.fzplugin (comme DAW Pulses). Renvoie le nombre d'echecs."""
    todo = {}
    for c in FX_CHAINS:
        for k, e in enumerate(st.fx[c]):
            if e and e['file'] in st.fx_dirty and st.sent_fx.get((c, k), ('', False))[0] == e['file']:
                todo[str(folder / 'plugins' / f'FX-{c}-{k + 1}.fzplugin')] = (c, k, e['file'])
    if not todo:
        return 0
    (folder / 'plugins').mkdir(parents=True, exist_ok=True)
    for target, (c, k, _old) in todo.items():
        FX_SAVED.pop(target, None)
        SOUND.send('/fuzzy/proto/fx/save', fx_chain_index(c), k, target)
    for _ in range(int(FX_SAVE_TIMEOUT / 0.05)):    # attente des reponses (/fuzzy/proto/fx/saved)
        if all(t in FX_SAVED for t in todo):
            break
        FX_SAVED_EVENT.wait(0.05)
        FX_SAVED_EVENT.clear()
    failed = 0
    for target, (c, k, old) in todo.items():
        if FX_SAVED.pop(target, False):
            e = st.fx[c][k]
            e['file'] = target                       # l'effet pointe sur le fichier du projet
            st.sent_fx[(c, k)] = (target, e['bypass'])   # deja charge : pas de rechargement
            st.fx_dirty.discard(old)
            _fx_names.pop(target, None)
        else:
            failed += 1
    if failed:
        st.toast = (f'Settings of {failed} effect(s) not saved', time.monotonic() + 3)
    return failed


def draw_fx_list(st: State) -> Image.Image:
    """Liste des effets (ecran droit) : 6 LOAD, 7 CANCEL."""
    acc = group_rgb(st)
    img = Image.new('RGB', (W, H), (10, 10, 14))
    d = ImageDraw.Draw(img)
    chain, slot = st.fxl['target']
    header(d, f'FX {chain} {slot + 1}', '', acc)     # titre avant la 1re legende (bouton 6)
    softkey(d, st, 1, 'LOAD', False)
    softkey(d, st, 2, 'CANCEL', False)
    items, sel = st.fxl['items'], st.fxl['sel']
    top = max(0, min(sel - 4, len(items) - 8))
    for k, p in enumerate(items[top:top + 8]):
        y = 34 + k * 21
        chosen = top + k == sel
        if chosen:
            d.rectangle((6, y - 1, W - 6, y + 18), fill=acc)
        ink = 'black' if chosen else 'white'
        d.text((12, y), short(p['name'], 30), font=font(14), fill=ink)
        info = short(f"{p['maker']} {p['format']}".strip(), 20)
        d.text((W - 12 - d.textlength(info, font=font(12)), y + 1), info, font=font(12),
               fill=ink if chosen else (150, 150, 150))
    if not items:
        d.text((12, 40), 'No effect found.', font=font(14), fill='white')
        d.text((12, 62), 'Scan the plugins in DAW Pulses', font=font(13), fill=(170, 170, 170))
        d.text((12, 80), '(Settings > Plugins), then come back.', font=font(13), fill=(170, 170, 170))
    else:
        d.text((12, 210), f'{sel + 1} / {len(items)} effects', font=font(11), fill=(140, 140, 140))
    d.text((12, 224), '4D / encoder 5: choose.  Shift + 4D: next letter', font=font(11), fill=(140, 140, 140))
    d.text((12, 238), 'Settings of the plugin: EDIT, after LOAD', font=font(11), fill=(140, 140, 140))
    toast_box(st, d, acc)
    return img


# --- V6v5 : logo au demarrage, page ABOUT (SETTINGS), noms des groupes et des plugins ---------
DRIVER_VERSION = 'V6v8'
REPO_ROOT = Path(__file__).resolve().parent.parent.parent
LOGO_FILE = REPO_ROOT / 'apps' / 'daw-pulses' / 'resources' / 'logo.png'
APP_VERSION = REPO_ROOT / 'apps' / 'daw-pulses' / 'src' / 'version.cpp'
SPLASH_SECONDS = 5.0                             # V6v6 : 5 s (le 1er geste l'efface)
CONTACT_EMAIL = 'fuzzyturtlesoftware@gmail.com'
SOURCE_URL = 'github.com/harrytuttle21/fuzzy-turtle'
_logo_cache: dict = {}


def logo_image(size: int, bg=(0, 0, 0)):
    """Logo de DAW Pulses sur la couleur du fond `bg`, size x size ; None si le fichier manque."""
    key = (size, bg)
    if key not in _logo_cache:
        try:
            src = Image.open(LOGO_FILE).convert('RGBA')
            src.thumbnail((size, size), Image.LANCZOS)
            img = Image.new('RGB', src.size, bg)
            img.paste(src, mask=src.split()[3])
            _logo_cache[key] = img
        except (OSError, ValueError):
            _logo_cache[key] = None
    return _logo_cache[key]


def app_version() -> str:
    """Version de DAW Pulses (src/version.cpp de l'appli, depuis la 0.9.1) ; '?' si introuvable."""
    try:
        import re
        found = re.search(r'kVersion\[\]\s*=\s*"([\d.]+)"', APP_VERSION.read_text())
        return found.group(1) if found else '?'
    except OSError:
        return '?'


def group_title(st: State, g: str) -> str:
    """Comme groupTitle de DAW Pulses : « A POLAWIND » ; « Group A » si le groupe n'a pas de nom."""
    name = st.group_names.get(g, '')
    return f'{g} {name}' if name else f'Group {g}'


def plugin_label(path: str) -> str:
    """Nom du plugin d'un son (.fzplugin), comme padName de DAW Pulses ; 16 lettres au plus."""
    name = fx_name(path.split('#')[0])
    return 'Plugin' if not name or name.startswith('? ') else name[:16]


def fit_text(d: ImageDraw.ImageDraw, text: str, f, width: float) -> str:
    """Texte coupe (avec un point) pour tenir dans `width` pixels."""
    if d.textlength(text, font=f) <= width:
        return text
    while text and d.textlength(text + '.', font=f) > width:
        text = text[:-1]
    return text.rstrip() + '.'


def fit_label(d: ImageDraw.ImageDraw, text: str, width: float):
    """Nom d'une voie du mixeur : police 13, sinon 12, sinon coupe. Renvoie (texte, police)."""
    for size in (13, 12):
        if d.textlength(text, font=font(size)) <= width:
            return text, font(size)
    return fit_text(d, text, font(12), width), font(12)


def splash_on(st: State) -> bool:
    return time.monotonic() < st.splash_until


def splash_tick(st: State) -> bool:
    """Fil du lecteur : le logo s'efface au bout de SPLASH_SECONDS ; True : a redessiner."""
    if st.splash_until and not splash_on(st):
        st.splash_until = 0.0
        return True
    return False


def draw_splash(st: State) -> Image.Image:
    """Ecran droit au demarrage : le logo de DAW Pulses."""
    img = Image.new('RGB', (W, H), (0, 0, 0))
    d = ImageDraw.Draw(img)
    logo = logo_image(H - 16)
    if logo is not None:
        img.paste(logo, ((W - logo.width) // 2, (H - logo.height) // 2))
    else:
        for y, text, size in ((90, 'FUZZY JOHN', 30), (135, 'DAW Pulses', 26)):
            d.text(((W - d.textlength(text, font=font(size))) / 2, y), text, font=font(size), fill=(255, 128, 0))
    return img


def draw_about(st: State, img: Image.Image, d: ImageDraw.ImageDraw, half: int, acc) -> None:
    """SETTINGS > ABOUT (2e appui sur le bouton 4) : logo a gauche, textes a droite."""
    if half == 0:
        logo = logo_image(210, (10, 10, 14))        # fond des pages SETTINGS
        if logo is not None:
            img.paste(logo, ((W - logo.width) // 2, 34 + (H - 34 - logo.height) // 2))
        else:
            d.text((140, 120), 'FUZZY JOHN DAW Pulses', font=font(18), fill=acc)
        return
    header(d, 'ABOUT', f'driver {DRIVER_VERSION}', acc)
    lines = [('Fuzzy John DAW Pulses', 18, 'white'),
             (f'Version {app_version()}  -  Maschine driver {DRIVER_VERSION}', 13, (190, 190, 190)),
             ('Fuzzy Turtle Software', 15, 'white'),
             ('Free software, GPLv3 license', 13, (190, 190, 190)),
             ('Contact', 12, (140, 140, 140)),
             (CONTACT_EMAIL, 15, 'white'),
             ('Source code', 12, (140, 140, 140)),
             (SOURCE_URL, 15, 'white')]
    y = 36
    for text, size, ink in lines:
        d.text((14, y), text, font=font(size), fill=ink)
        y += size + (12 if size >= 15 else 8)
    d.text((14, 246), 'Button 4: back to STATUS', font=font(11), fill=(140, 140, 140))


# --- V6v7 : supprimer / copier / coller / annuler des sons (BROWSER et PLUG-IN) -------------------
# ERASE + pad, puis ERASE + le meme pad dans les 3 s : le son devient vide (Undo le remet).
# Shift + pad : 1 / 3 UNDO, 2 / 4 REDO (sons), 11 COPY (son choisi), 12 PASTE (sur le ou les sons choisis).
SOUND_UNDO_MAX = 20
ERASE_PAD_DELAY = 3.0
SOUND_SHIFT_NAMES = {1: 'UNDO', 2: 'REDO', 3: 'UNDO', 4: 'REDO', 11: 'COPY', 12: 'PASTE'}


def sound_state(st: State, key: tuple) -> dict:
    """Tout ce qui fait un son (comme copy_sound), et ses effets."""
    chain = sound_chain(*key)
    return {'sample': st.samples.get(key), 'loop': json.loads(json.dumps(st.loops.get(key))),
            'reverse': key in st.reverse, 'poly': st.poly.get(key), 'synth': st.synth.get(key),
            'env': dict(st.env[key]), 'vol': st.sound_vol[key], 'params': list(st.params[key]),
            'links': list(st.sound_links[key]) if key in st.sound_links else None,
            'cuts': list(st.sound_cuts[key]) if key in st.sound_cuts else None,
            'name': st.sound_names.get(key), 'arp': json.loads(json.dumps(st.sound_arps.get(key))),
            'fx': json.loads(json.dumps(st.fx[chain])), 'fx_off': st.fx_off[chain]}


def set_sound_state(st: State, key: tuple, s: dict, fx: bool = True) -> None:
    """Remet un son tel que `sound_state` l'a garde ; fx=False : ses effets ne changent pas (PASTE,
    comme DUPLICATE)."""
    def put(table, value):
        if value is None:
            table.pop(key, None)
        else:
            table[key] = json.loads(json.dumps(value)) if isinstance(value, (dict, list)) else value
    put(st.samples, s['sample'])
    put(st.loops, s['loop'])
    (st.reverse.add if s['reverse'] else st.reverse.discard)(key)
    put(st.poly, s['poly'])
    put(st.synth, s['synth'])
    st.env[key] = dict(s['env'])
    st.sound_vol[key] = s['vol']
    st.params[key] = list(s['params'])
    put(st.sound_links, s['links'])
    put(st.sound_cuts, s['cuts'])
    put(st.sound_names, s['name'])
    put(st.sound_arps, s['arp'])
    if fx:
        chain = sound_chain(*key)
        st.fx[chain] = json.loads(json.dumps(s['fx']))
        st.fx_off[chain] = s['fx_off']


def sound_undo_push(st: State, keys: list, label: str, kits: tuple = ()) -> None:
    """Garde l'etat des sons (et des noms de kit des groupes `kits`) avant un changement."""
    st.sound_undo.append({'label': label, 'sounds': [(k, sound_state(st, k)) for k in keys],
                          'kits': {g: st.kit_names[g] for g in kits}})
    del st.sound_undo[:-SOUND_UNDO_MAX]
    st.sound_redo.clear()


def sound_undo(st: State, redo: bool = False) -> None:
    """Shift + pad 1 / 3 : UNDO ; 2 / 4 : REDO (sons, dans BROWSER et PLUG-IN)."""
    src, dst = (st.sound_redo, st.sound_undo) if redo else (st.sound_undo, st.sound_redo)
    now = time.monotonic()
    if not src:
        st.toast = ('Nothing to redo' if redo else 'Nothing to undo', now + 1.5)
        return
    if st.br_open:
        browser_undo_trial(st)                       # un essai du navigateur n'est pas garde
    step = src.pop()
    dst.append({'label': step['label'], 'sounds': [(k, sound_state(st, k)) for k, _s in step['sounds']],
                'kits': {g: st.kit_names[g] for g in step['kits']}})
    for k, s in step['sounds']:
        set_sound_state(st, k, s)
    st.kit_names.update(step['kits'])
    sync_samples(st)
    st.toast = (f"{'REDO' if redo else 'UNDO'}: {step['label']}", now + 1.5)


def erase_sound(st: State, key: tuple) -> None:
    """Le son devient vide, comme un son de Delete Group (sample, plugin, nom, boucle, effets...)."""
    g, s = key
    for table in (st.samples, st.loops, st.poly, st.sound_links, st.sound_cuts, st.sound_names,
                  st.sound_arps):
        table.pop(key, None)
    st.reverse.discard(key)
    st.sound_muted.discard(key)
    st.synth[key] = 0                                # aucun instrument (comme « None »)
    st.env[key] = default_env(s)
    st.sound_vol[key] = 100
    st.params[key] = [100, 64, 64, 90]
    st.fx[sound_chain(g, s)] = [None] * FX_SLOTS
    st.fx_off[sound_chain(g, s)] = False


def erase_pad(st: State, pad: int) -> None:
    """ERASE + pad (BROWSER, PLUG-IN) ; le meme geste dans les 3 s confirme."""
    now = time.monotonic()
    key = (st.group, pad)
    ask = st.pad_erase_ask
    if not ask or ask[0] != key or now > ask[1]:
        st.pad_erase_ask = (key, now + ERASE_PAD_DELAY)
        st.toast = (f'DELETE {pad:02d} {st.sound_name(pad)}? ERASE + pad again'[:44], now + ERASE_PAD_DELAY)
        return
    st.pad_erase_ask = None
    if st.br_open:
        browser_undo_trial(st)                       # l'essai en cours est d'abord remis
    sound_undo_push(st, [key], f'delete {key[0]} {pad:02d}')
    erase_sound(st, key)
    sync_samples(st)
    sync_mutes(st)
    st.toast = (f'Sound {key[0]} {pad:02d} deleted', now + 2)


def sound_shift_pad(st: State, pad: int) -> None:
    """Shift + pad dans BROWSER et PLUG-IN : fonctions des sons (les autres pads : rien)."""
    now = time.monotonic()
    if pad in (1, 2, 3, 4):
        sound_undo(st, redo=pad in (2, 4))
    elif pad == 11:                                  # COPY : le son choisi
        if st.br_open:
            browser_undo_trial(st)
        st.sound_clip = (st.group, st.sound, sound_state(st, (st.group, st.sound)))
        st.toast = (f'Copy {st.group} {st.sound:02d} {st.sound_name(st.sound)}', now + 1.5)
    elif pad == 12:                                  # PASTE : sur le ou les sons choisis
        if not st.sound_clip:
            st.toast = ('Nothing copied: Shift + pad 11 first', now + 2)
            return
        if st.br_open:
            browser_undo_trial(st)
        targets = plugin_targets(st) if st.plugin_mode else [st.sound]
        keys = [(st.group, t) for t in targets]
        sound_undo_push(st, keys, 'paste')
        for k in keys:
            set_sound_state(st, k, st.sound_clip[2], fx=False)   # effets de la cible gardes (comme DUPLICATE)
        sync_samples(st)
        src = st.sound_clip
        st.toast = (f'{src[0]} {src[1]:02d} pasted on ' + ', '.join(f'{t:02d}' for t in targets), now + 2)


def sound_tools_on(st: State) -> bool:
    return (st.br_open or st.plugin_mode) and not st.settings


def draw_shift_tags(st: State, d: ImageDraw.ImageDraw, x: int, y: int, pad: int, dark: bool, acc) -> None:
    """Shift tenu (BROWSER, PLUG-IN) : la fonction du pad a la place de la 2e ligne de sa case."""
    if 'shift' not in st.held or pad not in SOUND_SHIFT_NAMES:
        return
    t = SOUND_SHIFT_NAMES[pad]
    d.rectangle((x + 4, y + 22, x + 106, y + 42), fill=acc if dark else (24, 24, 32))
    d.text((x + 55 - d.textlength(t, font=font(13)) / 2, y + 25), t, font=font(13),
           fill='black' if dark else (235, 190, 110))


# --- EVENTS : vue piano roll de la piste choisie ---------------------------------------
PR_ZOOMS = (16, 32, 48, 64, 128, 256)                 # lignes visibles
PR_ROWS = 18                                          # hauteurs visibles (demi-tons)


def pr_window(st: State) -> tuple:
    cols = st.pr_zoom                                # meme plus long que le pattern (zone grisee)
    start = (st.cursor // cols) * cols
    return start, cols


def pr_follow_pitch(st: State) -> None:
    """La vue suit la note choisie si elle sort de l'ecran."""
    cell = st.grid[st.cursor][st.sound - 1]
    if cell:
        notes = cell_notes(cell[0])
        if min(notes) < st.pr_low:
            st.pr_low = max(0, min(notes) - 2)
        elif max(notes) >= st.pr_low + PR_ROWS:
            st.pr_low = min(127 - PR_ROWS, max(notes) - PR_ROWS + 3)


def events_knob(st: State, i: int, delta: int) -> None:
    """Gauche : 1 ligne, 2 zoom, 3 hauteur de la vue, 4 piste.
    Droite : 5 deplacer la note, 6 hauteur, 7 velocite, 8 duree."""
    if i not in st.pr_knobs:
        return
    n = st.pr_knobs[i].steps(delta)
    if not n:
        return
    t = st.sound - 1
    if i == 0:
        st.cursor = max(0, min(st.length - 1, st.cursor + n))
        pr_follow_pitch(st)
    elif i == 1:
        k = PR_ZOOMS.index(st.pr_zoom) if st.pr_zoom in PR_ZOOMS else 1
        st.pr_zoom = PR_ZOOMS[max(0, min(len(PR_ZOOMS) - 1, k + n))]
    elif i == 2:
        st.pr_low = max(0, min(127 - PR_ROWS, st.pr_low + n))
    elif i == 3:
        st.sound = max(1, min(16, st.sound + n))
        pr_follow_pitch(st)
    elif i == 4 and 'shift' in st.held:              # Shift : decalage fin (1/24 de ligne)
        cell = st.grid[st.cursor][t]
        if cell:
            snapshot(st, coalesce=True)
            st.grid[st.cursor][t] = with_off(cell, cell_off(cell) + n)
    elif i == 4:                                     # deplacer la note dans le temps
        cell = st.grid[st.cursor][t]
        to = st.cursor + n
        if cell and 0 <= to < st.length and not st.grid[to][t]:
            snapshot(st, coalesce=True)
            st.grid[to][t], st.grid[st.cursor][t] = cell, None
            st.cursor = to
    elif i in (5, 6):                                # hauteur / velocite
        edit_cell(st, i == 5, n)
        pr_follow_pitch(st)
    elif i == 7 and 'shift' in st.held:              # V6y : Shift : longueur du pattern
        st.length = max(1, min(ROWS, st.length + n))
        st.cursor = min(st.cursor, st.length - 1)
        st.len_flash = time.monotonic() + 1.2        # grand affichage LENGTH
    elif i == 7:                                     # duree (lignes)
        cell = st.grid[st.cursor][t]
        if cell:
            snapshot(st, coalesce=True)
            st.grid[st.cursor][t] = with_len(cell, max(1, min(st.length, cell_len(cell) + n)))


def draw_events(st: State, half: int) -> Image.Image:
    acc = group_rgb(st)
    img = Image.new('RGB', (W, H), (10, 10, 14))
    d = ImageDraw.Draw(img)
    t = st.sound - 1
    cell = st.grid[st.cursor][t]
    if half == 0:
        rec = step_label(st) + ('REC  ' if st.recording else '') + f'Len {st.length}'   # V6y
        header(d, f'{pattern_title(st)}  T{st.sound:02d}', f'{rec}', acc)
        softkey(d, st, 2, 'TRACKER', False)         # bouton 3 : passer au tracker
        start, cols = pr_window(st)
        x0, y0, gw, rh = 34, 30, 440, 12
        cw = gw / cols
        top = st.pr_low + PR_ROWS - 1                # hauteur du haut de l'ecran
        end = x0 + max(0, min(cols, st.length - start)) * cw   # fin du pattern dans la vue
        for k in range(PR_ROWS):                     # lignes de hauteur (touches noires sombres)
            pitch = top - k
            y = y0 + k * rh
            black = pitch % 12 in (1, 3, 6, 8, 10)
            d.rectangle((x0, y, x0 + gw, y + rh - 1), fill=(16, 16, 22) if black else (24, 24, 32))
            if end < x0 + gw:                        # au-dela de la longueur du pattern
                d.rectangle((end, y, x0 + gw, y + rh - 1), fill=(6, 6, 8))
            if pitch % 12 == 0 or k == PR_ROWS - 1:
                d.text((2, y - 1), note_name(pitch), font=font(10), fill=(150, 150, 150))
        for c in range(cols + 1):                    # temps, mesures
            r = start + c
            if r % 4 == 0:
                x = x0 + c * cw
                d.line((x, y0, x, y0 + PR_ROWS * rh), fill=(70, 70, 85) if r % 16 == 0 else (40, 40, 50))
        playing = play_row(st)
        if start <= playing < start + cols:
            x = x0 + (playing - start) * cw
            d.rectangle((x, y0, x + max(1, cw - 1), y0 + PR_ROWS * rh), fill=(0, 70, 45))
        x = x0 + (st.cursor - start) * cw            # curseur
        d.rectangle((x, y0, x + max(2, cw - 1), y0 + PR_ROWS * rh), outline=(120, 120, 140))
        for r in range(st.length):                   # notes (barres), meme celles qui debordent
            c = st.grid[r][t]
            if not c:
                continue
            length = cell_len(c)
            off = cell_off(c) / TIMING                   # decalage fin : la barre glisse
            if r + off + length <= start or r + off >= start + cols:
                continue
            a = max(r + off, start) - start
            b = min(r + off + length, start + cols) - start
            for n in cell_notes(c[0]):
                if not st.pr_low <= n <= top:
                    continue
                y = y0 + (top - n) * rh
                bright = 0.45 + 0.55 * c[1] / 127    # velocite = luminosite
                sel = r == st.cursor
                left = x0 + a * cw + 1                   # V6y1 : un bout de note tres court (note decalee
                right = max(left, x0 + b * cw - 1)       # au bord de la vue) : 1 pixel au moins (avant :
                d.rectangle((left, y + 1, right, y + rh - 2),   # plantage « x1 must be greater... »)
                            fill='white' if sel else shade(acc, bright), outline=None)
        for k, label in enumerate(['Line', f'Zoom {cols}', 'View', 'Track']):
            d.text((k * 120 + 60 - d.textlength(label, font=font(12)) / 2, 252), label, font=font(12), fill=(170, 170, 170))
        length_overlay(st, d)                        # V6y : Shift + encodeur 8 : grand LENGTH
        return img
    header(d, 'NOTE', f'Line {st.cursor:02X}', acc)
    if cell:
        param_box(d, 0, 'Position', f'{st.cursor:02X}', acc, y=40)
        param_box(d, 1, 'Note', cell_label(cell[0]).strip(), acc, y=40)
        param_box(d, 2, 'Velocity', f'{cell[1]}', acc, y=40)
        n = cell_len(cell)
        param_box(d, 3, 'Length', f'{n} line' + ('s' if n > 1 else ''), acc, y=40)
        o = cell_off(cell)
        d.text((W - 180, 128), 'Timing: ' + ('on the line' if not o else f'{o:+d}/24 line'),
               font=font(12), fill=acc if o else (150, 150, 150))
    else:
        d.text((12, 60), 'No note on this line.', font=font(16), fill='white')
        d.text((12, 86), 'Turn encoder 1 (Line) or the 4D wheel.', font=font(13), fill=(170, 170, 170))
    env = st.env[(st.group, st.sound)]['mode']
    lines = [f'Sound {st.sound:02d} envelope: {env} (PLUG-IN to change).',
             'Pads: play, REC: record (held = length).',
             'FIXED VEL + 4D wheel: velocity.  ERASE: delete.',
             'Shift + encoder 5: fine timing.  Shift + 8: pattern length.',
             'Stopped: Shift + pads = Quantize / Clear / Copy...', 'EVENTS again: back.']
    for k, line in enumerate(lines):
        d.text((12, 140 + k * 20), line, font=font(12), fill=(180, 180, 180))
    toast_box(st, d, acc)
    return img


def current_combo(st: State) -> dict:
    """Les patterns qui jouent (ou joueront) maintenant, groupe par groupe."""
    return {g: st.pat_queue.get(g, OFF if g in st.pat_off else st.pat_index[g]) for g in GROUPS}


def launch_scene(st: State, idx: int) -> None:
    """Chaque groupe passe au pattern de la scene (en lecture : a la fin de son pattern).
    Un groupe LIBRE (None) garde le pattern qu'il joue : pratique en live.
    V6t : ses effets s'appliquent quand elle demarre vraiment : a l'arret, tout de suite ; en
    lecture, quand plus aucun pattern n'attend (comme DAW Pulses)."""
    for g, p in st.scenes[idx].items():
        if p is not None:
            select_pattern(st, g, p)
    st.scene_current = idx
    if st.playing and st.pat_queue:
        st.scene_fx_pending = idx
    else:
        st.scene_fx_pending = None
        apply_scene_fx(st, idx)


def scene_fx_key_ok(key: str) -> bool:
    """V6t : voie (groupe, MASTER) ; V6t1 : ou « voie.n », n-ieme effet de la voie (1-4)."""
    voice, dot, slot = key.partition('.')
    return (voice in GROUPS or voice == 'MASTER') and (not dot or slot in ('1', '2', '3', '4'))


def read_scene_fx(raw) -> dict | None:
    """V6t : cle « fx » d'une scene : {voie: 'off' / 'on'} -> {voie: coupee ?} ; voies : groupes, MASTER ;
    V6t1 : aussi {« A.2 »: 'off'} = 2e effet du groupe A en bypass."""
    if not isinstance(raw, dict):
        return None
    out = {c: v == 'off' for c, v in raw.items() if scene_fx_key_ok(c) and v in ('off', 'on')}
    return out or None


def apply_scene_fx(st: State, idx: int | None) -> None:
    """V6t : la scene regle le bouton FX (toute la chaine) des voies qu'elle a gardees, comme si on les
    appuyait ; l'etat reste ensuite. Sans reglage : rien ne change. L'envoi au moteur suit (fx_off)."""
    if idx is None or not (0 <= idx < PAT_SLOTS) or not st.scene_fx[idx]:
        return
    for c, off in st.scene_fx[idx].items():
        voice, _, slot = c.partition('.')
        if not slot:
            st.fx_off[voice] = off
            continue
        e = st.fx[voice][int(slot) - 1]                # V6t1 : un effet : bypass ou non (vide : ignore)
        if e:
            e['bypass'] = off


# --- V6t2 : page SCENE FX (mode SCENE, bouton 6) : les effets de la scene choisie, depuis la Maschine ---
SFX_ROWS = 5                                     # lignes visibles (la page defile)


def sfx_voices(st: State) -> list:
    """Voies qui ont des effets, dans l'ordre de la fenetre « Edit FX... » de l'appli : groupes, puis MASTER."""
    return [v for v in GROUPS + ('MASTER',) if any(st.fx[v])]


def sfx_key(voice: str, col: int) -> str:
    """Cle de la scene : la voie (bouton FX) ou « voie.n » (n-ieme effet)."""
    return voice if col == 0 else f'{voice}.{col}'


def sfx_label(st: State, voice: str, col: int) -> str:
    """Nom court d'une case : « A FX », « A delay »."""
    if col == 0:
        return f'{voice} FX'
    e = st.fx[voice][col - 1]
    return f"{voice} {fx_name(e['file']) if e else '-'}"


def sfx_target(st: State, change: bool) -> int | None:
    """La scene reglee par la page (la scene choisie) ; None (avec un message) si on ne peut pas."""
    cur, now = st.scene_current, time.monotonic()
    if cur is None or not st.scenes[cur]:
        st.toast = ('Choose a scene first', now + 2)
        return None
    if change and cur in st.scene_locked:            # verrouillee : effets fixes, comme son nom
        st.toast = (f'S{cur + 1:02d} is locked', now + 2)
        return None
    return cur


def sfx_clamp(st: State, voices: list) -> None:
    st.sfx_row = max(0, min(len(voices) - 1, st.sfx_row))
    st.sfx_col = max(0, min(FX_SLOTS, st.sfx_col))


def sfx_turn(st: State, n: int) -> None:
    """Molette 4D : la case choisie passe de « — » (la scene n'y touche pas) a ON, puis OFF."""
    voices = sfx_voices(st)
    cur = sfx_target(st, True)
    if cur is None or not voices or not n:
        if cur is not None and not voices:
            st.toast = ('No effects: add them in DAW Pulses', time.monotonic() + 2)
        return
    sfx_clamp(st, voices)
    voice, col = voices[st.sfx_row], st.sfx_col
    if col and not st.fx[voice][col - 1]:
        st.toast = ('No effect here', time.monotonic() + 2)
        return
    fx = dict(st.scene_fx[cur] or {})
    cycle = [None, False, True]                      # —, ON, OFF
    k = sfx_key(voice, col)
    v = cycle[(cycle.index(fx.get(k)) + n) % 3]
    if v is None:
        fx.pop(k, None)
    else:
        fx[k] = v
    st.scene_fx[cur] = fx or None
    st.toast = (f"S{cur + 1:02d} {sfx_label(st, voice, col)}: {'-' if v is None else 'OFF' if v else 'ON'}",
                time.monotonic() + 2)


def sfx_move(st: State, name: str) -> None:
    """4D pousse : haut / bas = voie, gauche / droite = case."""
    voices = sfx_voices(st)
    if not voices:
        return
    if name in ('nav_up', 'nav_down'):
        st.sfx_row += 1 if name == 'nav_down' else -1
    else:
        st.sfx_col += 1 if name == 'nav_right' else -1
    sfx_clamp(st, voices)


def sfx_take(st: State) -> None:
    """Bouton 5 TAKE : la scene prend l'etat actuel du Mixer (bouton FX et chaque effet charge)."""
    cur = sfx_target(st, True)
    if cur is None:
        return
    voices = sfx_voices(st)
    if not voices:
        st.toast = ('No effects: add them in DAW Pulses', time.monotonic() + 2)
        return
    fx = dict(st.scene_fx[cur] or {})
    for v in voices:
        fx[v] = bool(st.fx_off[v])
        for k, e in enumerate(st.fx[v]):
            if e:
                fx[f'{v}.{k + 1}'] = bool(e['bypass'])
    st.scene_fx[cur] = fx
    st.toast = (f'S{cur + 1:02d}: FX taken from the Mixer', time.monotonic() + 2)


def sfx_clear(st: State) -> None:
    """Shift + bouton 5 ALL — : la scene ne touche plus a aucun effet."""
    cur = sfx_target(st, True)
    if cur is None:
        return
    st.scene_fx[cur] = None
    st.toast = (f'S{cur + 1:02d}: FX all -', time.monotonic() + 2)


def scene_fx_button(st: State, name: str) -> None:
    """Mode SCENE : 6 = page SCENE FX (ouvrir / fermer) ; dans la page, 5 = TAKE, Shift + 5 = ALL —."""
    if name == 'screen_6':
        if st.scene_fx_page:
            st.scene_fx_page = False
        elif sfx_target(st, False) is not None:
            st.scene_fx_page, st.scene_grid, st.name_edit = True, False, None
            sfx_clamp(st, sfx_voices(st))
        return
    if st.scene_fx_page:                             # 5
        (sfx_clear if 'shift' in st.held else sfx_take)(st)


def draw_scene_fx(st: State) -> Image.Image:
    """V6t2 : ecran droit, page SCENE FX : une ligne par voie avec effets ; cases FX et effets 1-4,
    chacune « — » (la scene n'y touche pas), ON ou OFF."""
    acc = group_rgb(st)
    img = Image.new('RGB', (W, H), (10, 10, 14))
    d = ImageDraw.Draw(img)
    d.rectangle((0, 0, W, 26), fill=(10, 10, 14))
    softkey(d, st, 0, 'ALL -' if 'shift' in st.held else 'TAKE', False)
    softkey(d, st, 1, 'FX', True)
    softkey(d, st, 2, 'GRID', st.scene_grid)
    softkey(d, st, 3, 'NAME', st.name_edit is not None)
    cur = st.scene_current
    title = (f'SCENE FX  S{cur + 1:02d} {st.scene_names[cur]}' if cur is not None and st.scenes[cur]
             else 'SCENE FX  no scene')
    d.text((10, 30), title, font=font(16), fill=acc)
    if cur is not None and cur in st.scene_locked:
        d.text((W - 10 - d.textlength('LOCK', font=font(14)), 32), 'LOCK', font=font(14), fill=(230, 160, 70))
    voices = sfx_voices(st)
    fx = (st.scene_fx[cur] or {}) if cur is not None else {}
    if not voices:
        d.text((12, 90), 'No effects in this project.', font=font(14), fill='white')
        d.text((12, 112), 'Effects are added in DAW Pulses (Mixer).', font=font(13), fill=(170, 170, 170))
    else:
        sfx_clamp(st, voices)
        top = max(0, min(st.sfx_row - 2, len(voices) - SFX_ROWS))
        for r, voice in enumerate(voices[top:top + SFX_ROWS]):
            row = top + r
            y = 54 + r * 38
            lab = 'MST' if voice == 'MASTER' else voice
            d.text((8, y + 9), lab, font=font(15), fill=acc if row == st.sfx_row else 'white')
            for col in range(FX_SLOTS + 1):
                x = 52 + col * 85
                sel = row == st.sfx_row and col == st.sfx_col
                e = st.fx[voice][col - 1] if col else True
                if col == 0:
                    name = 'FX button'
                elif e:
                    name = fx_name(e['file']) or 'effect'
                else:
                    name = ''
                v = fx.get(sfx_key(voice, col)) if e else None
                txt = '.' if not e else '-' if v is None else 'OFF' if v else 'ON'
                ink = ((110, 110, 118) if (not e or v is None) else (240, 140, 60) if v else (90, 210, 120))
                if sel:
                    rounded(d, (x, y, x + 81, y + 34), fill=acc, r=6)
                    ink = 'black'
                else:
                    rounded(d, (x, y, x + 81, y + 34), outline=(55, 55, 66), r=6)
                f = font(10)
                while name and d.textlength(name, font=f) > 75:
                    name = name[:-2] + '.'
                d.text((x + 41 - d.textlength(name, font=f) / 2, y + 2), name, font=f,
                       fill='black' if sel else (170, 170, 178))
                d.text((x + 41 - d.textlength(txt, font=font(14)) / 2, y + 15), txt, font=font(14), fill=ink)
        if len(voices) > SFX_ROWS:
            d.text((8, 244), f'{top + 1}-{min(top + SFX_ROWS, len(voices))}/{len(voices)}', font=font(11),
                   fill=(150, 150, 150))
    d.text((70, 248), '4D: push = choose, turn = - / ON / OFF.  - = scene leaves it', font=font(11),
           fill=(170, 170, 170))
    toast_box(st, d, acc)
    return img


def grid_scene_pad(st: State, pad: int) -> None:
    """SCENE GRID, mode SCENE : le pad choisit la scene (pleine : elle se lance aussi)."""
    idx = st.scene_bank * 16 + pad - 1
    st.grid_scene = idx
    if st.scenes[idx]:
        launch_scene(st, idx)
    else:
        st.toast = (f'S{idx + 1:02d} empty: PATTERN + pad to fill it', time.monotonic() + 2)


def grid_pattern_pad(st: State, pad: int) -> None:
    """SCENE GRID, mode PATTERN : le pattern du groupe choisi entre dans la derniere scene choisie
    (il remplace l'ancien de ce groupe : un seul par groupe et par scene) ou en sort s'il y est."""
    grid_pattern_toggle(st, st.group, st.pat_bank * 16 + pad - 1)


def grid_pattern_toggle(st: State, g: str, idx: int) -> None:
    """V6y7 : le travail de grid_pattern_pad, aussi pour ENTER du 4D (inchange)."""
    si = st.grid_scene
    now = time.monotonic()
    if st.scenes[si] and si in st.scene_locked:      # verrouillee : essai en live, la scene ne change pas
        if st.patterns[g][idx] is None:
            st.toast = (f'Pattern {idx + 1} is empty', now + 2)
            return
        on = st.pat_index[g] == idx and g not in st.pat_off and g not in st.pat_queue
        set_off(st, g) if on else select_pattern(st, g, idx)
        st.toast = (f"LIVE {g} {'off' if on else idx + 1} (S{si + 1:02d} locked)", now + 2)
        return
    if st.patterns[g][idx] is None:                  # pad vide : un nouveau pattern vide
        st.patterns[g][idx] = new_pattern(pattern_length(st, g))
    sc = st.scenes[si] if st.scenes[si] else {x: OFF for x in GROUPS}   # scene vide : tout se tait
    out = sc.get(g) == idx
    sc[g] = OFF if out else idx
    st.scenes[si] = sc
    if st.scene_current == si:                       # la scene qui joue : on l'entend tout de suite
        set_off(st, g) if out else select_pattern(st, g, idx)
    name = st.patterns[g][idx].get('name') or f'Pattern {idx + 1}'
    st.toast = (f"S{si + 1:02d} {g} {'out' if out else 'in'}: {name}", now + 2)


GRID_NAV = ('nav_up', 'nav_down', 'nav_left', 'nav_right', 'nav_click')


def grid_nav_on(st: State) -> bool:
    """V6y7 : la SCENE GRID est a l'ecran et prend le 4D et les encodeurs."""
    return (st.scene_grid and (st.scene_mode or st.pattern_mode) and st.name_edit is None
            and not st.settings and not st.mixer and not st.br_open)


def grid_bank(st: State) -> tuple:
    """Les 8 groupes affiches par la grille (A-H, ou A2-H2 si le groupe choisi en fait partie)."""
    return GROUPS[8:] if st.group.endswith('2') else GROUPS[:8]


def grid_pats(st: State, g: str) -> list:
    """Les patterns du groupe que la grille affiche (cases non vides)."""
    return [i for i in range(PAT_SLOTS) if st.patterns[g][i]]


def grid_slot_of(st: State, g: str):
    """V6y7 : pattern sous le cadre dans la colonne g : le dernier choisi, sinon celui de la scene,
    sinon le premier ; None si le groupe n'a aucun pattern."""
    pats = grid_pats(st, g)
    if st.grid_slot.get(g) in pats:
        return st.grid_slot[g]
    sc = st.scenes[st.grid_scene]
    member = sc.get(g) if sc else None
    return member if member in pats else (pats[0] if pats else None)


def grid_move_scene(st: State, n: int) -> None:
    """V6y7 : le cadre passe a la scene suivante / precedente (S01-S64) ; la banque suit.
    La scene n'est ni choisie ni lancee (choix 1a) : ENTER la choisit."""
    st.grid_cur = max(0, min(len(st.scenes) - 1, st.grid_cur + n))
    st.scene_bank = st.grid_cur // 16


def grid_move_pattern(st: State, n: int) -> None:
    """V6y7 : le cadre descend / monte dans les patterns du groupe choisi."""
    g = st.group
    pats = grid_pats(st, g)
    s = grid_slot_of(st, g)
    if s is None:
        st.toast = (f'Group {g}: no pattern', time.monotonic() + 2)
        return
    k = max(0, min(len(pats) - 1, pats.index(s) + n))
    st.grid_slot[g] = pats[k]


def grid_turn(st: State, n: int) -> None:
    """V6y7 : 4D tourne : scene (cadre sur les scenes) ou pattern (cadre sur les patterns)."""
    if st.grid_level == 'scene':
        grid_move_scene(st, n)
    else:
        grid_move_pattern(st, n)


def grid_column(st: State, n: int) -> None:
    """V6y7 : 4D a gauche / a droite : groupe voisin ; s'arrete au 1er et au 8e (choix 3b)."""
    bank = grid_bank(st)
    k = max(0, min(len(bank) - 1, bank.index(st.group) + n))
    set_group(st, bank[k])


def grid_enter(st: State) -> None:
    """V6y7 : clic 4D (ENTER). Scenes : choisir la scene sous le cadre, sans la lancer (choix 1a),
    et passer a ses patterns. Patterns : le pattern sous le cadre entre dans la scene, ou en sort
    s'il y est (choix 2a) ; scene verrouillee : essai LIVE (grid_pattern_toggle)."""
    now = time.monotonic()
    if st.grid_level == 'scene':
        st.grid_scene, st.grid_level = st.grid_cur, 'pattern'
        st.grid_slot.clear()                         # le cadre part du pattern de la scene
        sc = st.scenes[st.grid_scene]
        label = f'S{st.grid_scene + 1:02d}'
        st.toast = (f'{label} chosen: pick its patterns' if sc else f'{label} empty: pick its patterns', now + 2)
        return
    s = grid_slot_of(st, st.group)
    if s is None:
        st.toast = (f'Group {st.group}: no pattern', now + 2)
        return
    st.grid_slot[st.group] = s
    grid_pattern_toggle(st, st.group, s)


def grid_nav_button(st: State, name: str) -> None:
    """V6y7 : 4D pousse / clic dans la SCENE GRID."""
    if name == 'nav_click':
        grid_enter(st)
    elif st.grid_level == 'scene':
        if name in ('nav_left', 'nav_right'):
            grid_move_scene(st, 1 if name == 'nav_right' else -1)
        elif name == 'nav_down':                     # vers les patterns de la scene deja choisie
            st.grid_level = 'pattern'
    elif name in ('nav_left', 'nav_right'):
        grid_column(st, 1 if name == 'nav_right' else -1)
    elif name == 'nav_down':
        grid_move_pattern(st, 1)
    else:                                            # en haut : du 1er pattern, retour aux scenes
        pats, s = grid_pats(st, st.group), grid_slot_of(st, st.group)
        if s is None or pats.index(s) == 0:
            st.grid_level, st.grid_cur = 'scene', st.grid_scene
            st.scene_bank = st.grid_cur // 16
        else:
            grid_move_pattern(st, -1)


def grid_knob(st: State, i: int, delta: int) -> None:
    """V6y7 : encodeur 1-8 = la colonne du dessus (4 par ecran) : le cadre y va et descend /
    monte dans ses patterns ; ENTER valide."""
    if i not in st.grid_knobs:
        return
    n = st.grid_knobs[i].steps(delta)
    if not n:
        return
    st.grid_level = 'pattern'
    set_group(st, grid_bank(st)[i])
    grid_move_pattern(st, n)


def draw_scene_grid(st: State, half: int) -> Image.Image:
    """SCENE GRID sur les 2 ecrans : en haut 8 scenes de la banque par ecran (la choisie vive),
    au milieu 4 groupes par ecran avec leurs patterns (dans la scene : couleur ; sinon gris),
    en bas les groupes et leur nom."""
    acc = group_rgb(st)
    img = Image.new('RGB', (W, H), (10, 10, 14))
    d = ImageDraw.Draw(img)
    si = st.grid_scene
    sc = st.scenes[si]
    on_scenes = st.grid_level == 'scene'            # V6y7 : ou est le cadre du 4D
    if half == 0:
        header(d, ('' if len(st.scene_names[si]) > 8 else 'GRID ')
               + f"S{si + 1:02d} {st.scene_names[si] if sc else '(empty)'}",
               'TURN: scene  CLICK: choose' if on_scenes else 'TURN/ENC: pattern  CLICK: in/out', acc)
    else:
        header(d, f'Bank {st.scene_bank + 1}/{PAT_BANKS}',
               '4D L/R: scene  7: GRID off' if on_scenes else '4D L/R: group  UP: scenes', acc)
    for k in range(8):                               # scenes de la banque : 8 par ecran
        idx = st.scene_bank * 16 + half * 8 + k
        x, y = 4 + k * 59, 30
        if idx == si:
            rounded(d, (x, y, x + 55, y + 20), fill=acc, r=4)
        elif st.scenes[idx]:
            rounded(d, (x, y, x + 55, y + 20), fill=shade(acc, 0.3), r=4)
        else:
            rounded(d, (x, y, x + 55, y + 20), outline=(50, 50, 60), r=4)
        if on_scenes and idx == st.grid_cur:            # V6y7 : cadre du 4D
            rounded(d, (x - 2, y - 2, x + 57, y + 22), outline='white', width=2, r=5)
        ink = 'black' if idx == si else ('white' if st.scenes[idx] else (90, 90, 100))
        txt = ('>' if idx == st.scene_current else '') + f'S{idx + 1}' + ('*' if idx in st.scene_locked else '') \
            + ('FX' if st.scenes[idx] and st.scene_fx[idx] else '')   # V6t : effets regles
        d.text((x + 28 - d.textlength(txt, font=font(12)) / 2, y + 3), txt, font=font(12), fill=ink)
    bank = GROUPS[8:] if st.group.endswith('2') else GROUPS[:8]
    for c in range(4):                               # 4 groupes par ecran
        g = bank[half * 4 + c]
        color = hue_rgb(st.group_hue[g])
        x = 4 + c * 119
        pats = [i for i in range(PAT_SLOTS) if st.patterns[g][i]]
        member = sc.get(g) if sc else None
        framed = not on_scenes and g == st.group        # V6y7 : le cadre du 4D est dans cette colonne
        cur = grid_slot_of(st, g) if framed else None
        keep = cur if cur is not None else member
        first = 0
        if keep in pats and pats.index(keep) >= 8:   # le pattern de la scene (ou du cadre) reste visible
            first = pats.index(keep) - 7
        if framed and not pats:
            rounded(d, (x - 2, 54, x + 115, 76), outline='white', width=2, r=5)
            d.text((x + 5, 58), 'no pattern', font=font(12), fill=(150, 150, 160))
        for row, i in enumerate(pats[first:first + 8]):
            y = 56 + row * 21
            on = member == i
            rounded(d, (x, y, x + 113, y + 18), fill=color if on else (40, 40, 48), r=4)
            if i == cur:
                rounded(d, (x - 2, y - 2, x + 115, y + 20), outline='white', width=2, r=5)
            name = st.patterns[g][i].get('name') or f'Pattern {i + 1}'
            d.text((x + 5, y + 2), name[:14], font=font(12), fill='black' if on else (150, 150, 160))
        if sc and member is None:                    # libre dans cette scene : cadre pointille
            for yy in range(56, 222, 8):
                d.line((x, yy, x, yy + 3), fill=color)
                d.line((x + 113, yy, x + 113, yy + 3), fill=color)
        if len(pats) > first + 8:
            d.text((x + 100, 222), '..', font=font(12), fill=(150, 150, 160))
        chosen = g == st.group                       # en bas : le groupe et son nom
        rounded(d, (x, 236, x + 113, 268), fill=color if chosen else (30, 30, 36), r=4)
        d.text((x + 5, 238), g, font=font(13), fill='black' if chosen else color)
        d.text((x + 5, 253), (st.group_names.get(g) or '')[:12], font=font(11),
               fill='black' if chosen else (210, 210, 216))
    toast_box(st, d, acc)
    return img


def scene_free_toggle(st: State, g: str) -> None:
    """Shift + groupe (mode SCENE) : dans la scene en cours, ce groupe devient libre (il garde
    son pattern quand on lance la scene) ou redevient fixe (pattern qu'il joue maintenant)."""
    if st.scene_current is None or not st.scenes[st.scene_current]:
        return
    sc = st.scenes[st.scene_current]
    sc[g] = current_combo(st)[g] if sc.get(g) is None else None


def scene_pad(st: State, pad: int) -> None:
    """Mode SCENE : pad vide = y ranger les patterns en cours ; pad plein = lancer la scene ;
    SELECT + pad = remplacer par les patterns en cours ; DUPLICATE + pad = copier la scene
    choisie ici ; ERASE + pad = effacer ; Shift + pad = fonctions de la serigraphie."""
    idx = st.scene_bank * 16 + pad - 1
    if 'shift' in st.held:                           # Shift + pad : serigraphie, scene choisie
        scene_function(st, pad)
        return
    if idx in st.scene_locked and st.scenes[idx] and ({'erase', 'duplicate', 'select'} & st.held):
        st.toast = (f'S{idx + 1:02d} is locked', time.monotonic() + 2)   # verrouillee : se lance seulement
        return
    if 'erase' in st.held:
        st.scenes[idx] = None
        st.scene_names[idx] = ''
        st.scene_fx[idx] = None                      # V6t
        if st.scene_current == idx:
            st.scene_current = None
    elif 'duplicate' in st.held:
        if st.scene_current is not None and st.scenes[st.scene_current]:
            st.scenes[idx] = dict(st.scenes[st.scene_current])
            st.scene_names[idx] = st.scene_names[st.scene_current]
            st.scene_fx[idx] = dict(st.scene_fx[st.scene_current]) if st.scene_fx[st.scene_current] else None   # V6t
            st.scene_current = idx
    elif st.scenes[idx] is None or 'select' in st.held:   # vide, ou SELECT + pad : remplacer
        old = st.scenes[idx] or {}
        combo = current_combo(st)                    # les groupes libres le restent
        st.scenes[idx] = {g: (None if g in old and old[g] is None else p) for g, p in combo.items()}
        st.scene_current = idx
    else:
        launch_scene(st, idx)


def name_target(st: State):
    """Nom modifie par l'editeur (bouton 8 en mode PATTERN / SCENE) : (texte, enregistrer)."""
    t = st.name_edit
    if t is None:
        return None
    if t[0] == 'project':
        return st.project_name, lambda v: setattr(st, 'project_name', v or 'SONG01')
    if t[0] == 'group':
        return st.group_names[t[1]], lambda v: st.group_names.__setitem__(t[1], v)
    if t[0] == 'pattern':
        pat = st.patterns[t[1]][t[2]]
        if pat is None:
            return None
        return pat.get('name', ''), lambda v: pat.__setitem__('name', v)
    if t[1] in st.scene_locked:                      # verrouillee : nom fixe
        return None
    return st.scene_names[t[1]], lambda v: st.scene_names.__setitem__(t[1], v)


def name_limits(st: State) -> tuple:
    """(longueur, lettres) du nom en cours de reglage (RC4b2f), comme DAW Pulses."""
    kind = st.name_edit[0] if st.name_edit else ''
    if kind == 'project':                            # DAW Pulses coupe et met en majuscules : pareil ici
        return SHORT_NAME_LEN, PROJECT_CHARS
    if kind == 'group':
        return SHORT_NAME_LEN, NAME_CHARS.replace('/', '')
    return NAME_LEN, NAME_CHARS


def name_lines(text: str, width: int = 14) -> list:
    """Nom sur 2 lignes s'il est long, coupe a un espace si possible (RC4b2f)."""
    text = ' '.join(text.split())
    if len(text) <= width:
        return [text]
    cut = text[:width + 1].rfind(' ')
    cut = cut if cut > 0 else width
    return [text[:cut].strip(), text[cut:].strip()[:width]]


def name_knob(st: State, i: int, delta: int) -> None:
    """Editeur de nom (encodeurs sous l'ecran droit) : 5 position, 6 lettre, 7 noms tout prets."""
    target = name_target(st)
    if target is None or i not in st.name_knobs:
        return
    n = st.name_knobs[i].steps(delta)
    if not n:
        return
    text, save = target
    size, letters = name_limits(st)
    chars = list(text.ljust(size))
    names_knob = 7 if st.name_edit[0] == 'project' else 6     # projet : noms sur l'encodeur 8
    if i in (6, 7) and i != names_knob:
        return
    if i == 4:
        st.name_pos = max(0, min(size - 1, st.name_pos + n))
    elif i == 5:
        if 'shift' in st.held and letters != PROJECT_CHARS:   # RC4b2f : Shift : a droite minuscule, a gauche majuscule
            chars[st.name_pos] = chars[st.name_pos].lower() if n > 0 else chars[st.name_pos].upper()
        else:
            k = letters.find(chars[st.name_pos])
            chars[st.name_pos] = letters[(max(k, 0) + n) % len(letters)]
        save(''.join(chars).rstrip())
    else:
        k = NAME_PRESETS.index(text.upper()) if text.upper() in NAME_PRESETS else 0
        save(NAME_PRESETS[(k + n) % len(NAME_PRESETS)])
        st.name_pos = 0


def name_overlay(st: State, d: ImageDraw.ImageDraw) -> None:
    """Cadre de l'editeur de nom (ecran droit)."""
    target = name_target(st)
    if target is None:
        return
    acc = group_rgb(st)
    t = st.name_edit
    what = (f'Pattern {t[2] + 1:02d} {t[1]}' if t[0] == 'pattern' else 'Project' if t[0] == 'project'
            else f'Group {t[1]}' if t[0] == 'group' else f'Scene {t[1] + 1:02d}')
    d.rectangle((20, 40, 460, 230), fill=(15, 15, 20), outline=acc, width=3)
    d.text((40, 50), f'NAME  {what}', font=font(16), fill=acc)
    size, letters = name_limits(st)
    text = target[0].ljust(size)
    step, box, big = (46, 40, 30) if size <= 8 else (27, 24, 20)
    left = 60 if size <= 8 else 24
    for k, ch in enumerate(text[:size]):
        x = left + k * step
        d.rectangle((x, 90, x + box, 140), fill=acc if k == st.name_pos else (30, 30, 40))
        d.text((x + box / 2 - d.textlength(ch, font=font(big)) / 2, 96 if size <= 8 else 102), ch, font=font(big),
               fill='black' if k == st.name_pos else 'white')
    d.text((40, 160), 'Encoders below: position / letter / ready names', font=font(13), fill=(180, 180, 180))
    if letters != PROJECT_CHARS:
        d.text((40, 180), 'Shift + Letter: right = a, left = A', font=font(13), fill=(180, 180, 180))
    d.text((40, 202), 'Press the same button again: done', font=font(13), fill=acc)
    d.rectangle((0, 248, W, H), fill=(15, 15, 20))
    labels = (('Position', 'Letter', '', 'Names') if st.name_edit[0] == 'project'
              else ('Position', 'Letter', 'Names'))
    for k, label in enumerate(labels):                  # sous les encodeurs 5-7 (projet : 5, 6, 8)
        d.text((k * 120 + 60 - d.textlength(label, font=font(12)) / 2, 252), label, font=font(12), fill=acc)


def schedule_cell(st: State, g: str, t: int, cell, when: float, now: float) -> None:
    """Joue une case maintenant, ou plus tard si elle est decalee (timing fin)."""
    if when <= now + 0.0005:
        play_cell(st, g, t, cell, now)
    else:
        st.pending.append((when, g, t, cell))


def play_cell(st: State, g: str, t: int, cell, now: float) -> None:
    note, vol = cell[0], cell[1]
    current = g == st.group
    if current:
        st.flash[t + 1] = now + 0.08
    v = out_vel(st, g, t + 1, vol)
    gate = 60 / st.bpm / 4 * (cell_len(cell) - 0.1)    # duree de la note (lignes)
    for n in cell_notes(note):                         # une note ou un accord
        if v:
            play_note(st, g, t + 1, v, n, gate)
        if current and t + 1 == st.sound:              # le clavier montre le son choisi
            st.note_flash[n] = (now + 0.15, vol)


def pending_tick(st: State) -> None:
    """Joue les notes decalees dont l'heure est venue."""
    if not st.pending:
        return
    if not st.playing:
        st.pending.clear()
        return
    now = time.monotonic()
    due = [p for p in st.pending if p[0] <= now]
    if due:
        st.pending = [p for p in st.pending if p[0] > now]
        for _, g, t, cell in due:
            play_cell(st, g, t, cell, now)


def click(st: State, accent: bool) -> None:
    """Un coup de metronome (synthe Click du moteur ; ni Mute ni Solo ne le coupent)."""
    vel = round((127 if accent else 95) * st.metro_vol / 127 * st.master / 127)
    if vel < 1:
        return
    SOUND.hit(1, vel, 96 if accent else 84, -1, 0, 50, 0, 6, 64)


def countin_tick(st: State) -> bool:
    """Decompte avant l'enregistrement : 4 temps (4 3 2 1), puis la lecture demarre."""
    start, done = st.countin
    beat = 60 / st.bpm
    now = time.monotonic()
    if done < 4 and now >= start + done * beat:
        click(st, done == 0)
        st.countin = (start, done + 1)
        return True
    if done >= 4 and now >= start + 4 * beat:          # fin du decompte : on enregistre
        st.countin = None
        st.recording = st.playing = True
        st.step_manual = None
        st.next_row_time = start + 4 * beat
        return True
    return False


def tick(st: State) -> bool:
    """Fait avancer la lecture : 4 lignes par temps. Renvoie True si une ligne a joue."""
    pending_tick(st)
    if st.countin is not None:
        return countin_tick(st)
    if not st.playing:
        return False
    now = time.monotonic()
    moved = False
    while now >= st.next_row_time:
        if st.arr_on and not arr_step(st):                  # SONG : fin du morceau (sans LOOP)
            st.playing = False
            SOUND.send('/fuzzy/proto/stop_notes')           # 03/12 : les notes longues s'arretent
            reset_playback(st)
            return True
        for g in GROUPS:                                    # tous les groupes qui sonnent
            row = (st.playhead - st.pat_start[g]) % pattern_length(st, g)
            if row == 0 and g in st.pat_queue:              # pattern suivant : a la fin du pattern
                nxt = st.pat_queue.pop(g)
                if nxt == OFF:
                    st.pat_off.add(g)
                    st.pat_start[g] = st.playhead
                else:
                    apply_pattern(st, g, nxt)
                row = 0
                if st.scene_fx_pending is not None and not st.pat_queue:   # V6t : la scene est partie
                    apply_scene_fx(st, st.scene_fx_pending)
                    st.scene_fx_pending = None
            if not st.audible(g) or g in st.pat_off:    # groupe sans pattern : silence
                continue
            dur = 60 / st.bpm / 4
            at = st.next_row_time                           # heure prevue de cette ligne
            nxt = (row + 1) % pattern_length(st, g)
            swing = st.swing / 100 * 0.5 * dur              # SWING : les lignes impaires un peu plus tard
            here = swing if st.playhead % 2 == 1 else 0
            later = swing if (st.playhead + 1) % 2 == 1 else 0
            for t in range(16):                             # toutes les pistes
                cell = st.grids[g][row][t]
                if cell and cell_off(cell) >= 0:            # a l'heure ou en retard
                    schedule_cell(st, g, t, cell, at + cell_off(cell) / TIMING * dur + here, now)
                early = st.grids[g][nxt][t]                 # ligne suivante, en avance
                if early and cell_off(early) < 0:
                    schedule_cell(st, g, t, early, at + (1 + cell_off(early) / TIMING) * dur + later, now)
        if st.metro and st.playhead % 4 == 0:              # TAP : un coup par temps, accent sur la mesure
            click(st, st.playhead % 16 == 0)
        st.playhead += 1
        if st.arr_on and st.arrangement:
            arr_after_row(st)
        st.next_row_time += 60 / st.bpm / 4
        moved = True
    return moved


# Retro-eclairage des boutons (rapport 0x80, 63 octets) - emplacements et
# niveaux repris du pilote r22yb3m (MIT). Boutons mono : 4 = doux, 7 = vif.
# Groupes A-H : couleurs de la palette NI, (douce, vive) pour chaque groupe.
BUTTON_SLOTS = {'swing': 21, 'fixed_vel': 45, 'plug_in': 1, 'events': 52, 'arranger': 2, 'file': 8, 'select': 55, 'restart': 37, 'pattern': 51, 'scene': 50, 'duplicate': 54, 'erase': 38, 'tempo': 23, 'play': 41, 'rec': 42, 'stop': 43, 'shift': 44, 'pad_mode': 46, 'keyboard': 47,
                'chords': 48, 'step': 49, 'nav_prev': 6, 'nav_next': 7,
                'mute': 57, 'solo': 56,
                'mixer': 3, 'volume': 20,  # MIXER / VOLUME : emplacements supposes (21 = SWING)
                'screen_3': 14, 'screen_5': 16, 'screen_6': 17, 'screen_7': 18, 'screen_8': 19,
                'browser': 4,                # V6v (voyant 4, comme libs/fuzzy-control/src/lights.cpp)
                'midi_channel': 0, 'settings': 9, 'tap': 39, 'screen_1': 12, 'screen_2': 13, 'screen_4': 15, 'follow': 40, 'note_repeat': 22, 'lock': 24}
                # LOCK : emplacement suppose (apres TEMPO 23) ; verifier avec --led-scan
                # FOLLOW et NOTE REPEAT : emplacements de lumiere supposes, a confirmer   # SOLO : emplacement suppose (a cote de MUTE), a confirmer   # STEP : emplacement suppose (apres CHORDS 48), a confirmer
SCREEN_IDLE, SCREEN_ACTIVE = 12, 50     # niveaux des boutons d'ecran (pilote r22yb3m)
# Palette NI : 16 teintes, 4 nuances chacune ; teinte n -> indices 4+4n a 7+4n
# (+1 = douce, +2 = vive, +3 = pale). Le pilote d'origine melangeait deux teintes
# pour E, G et H (bouton jaune puis vert clair) : corrige ici.
# Couleurs des groupes comme sur la Maschine+, choisies au nuancier (--palette) le 18/11 :
# numero de pad du nuancier - 1 = teinte.  A 2, B 3, C 6, D 7, E 10, F 13, G 14, H 16
GROUP_HUES = tuple(p - 1 for p in (2, 3, 6, 7, 10, 13, 14, 16))
GROUP_PALETTE = tuple((5 + 4 * h, 6 + 4 * h) for h in GROUP_HUES)
STEP_SOUND = 70                                        # blanc vif : son choisi (STEP + SELECT)
GROUP_SLOT = 29
# Couleur d'ecran de chaque groupe, proche de celle de son bouton (meme ordre).
GROUP_RGB = ((235, 35, 25), (252, 95, 0), (235, 200, 40), (0, 200, 165),
             (25, 90, 240), (105, 55, 240), (230, 40, 225), (240, 20, 70))
BTN_DIM, BTN_BRIGHT = 4, 7
# Couleur d'ecran approximative de chacune des 16 teintes de la palette NI (Settings > couleurs).
# Les teintes des groupes reprennent GROUP_RGB ; les autres sont estimees.
HUE_RGB = [(230, 30, 60), (235, 35, 25), (252, 95, 0), (250, 150, 30), (245, 180, 30),
           (235, 200, 40), (0, 200, 165), (0, 210, 120), (0, 180, 230), (25, 90, 240),
           (60, 60, 235), (85, 55, 240), (105, 55, 240), (230, 40, 225), (240, 60, 150),
           (240, 20, 70)]
SETTINGS_FILE = Path(__file__).with_name('fuzzy_settings.json')


def load_hardware() -> dict:
    """Settings > Hardware de DAW Pulses (fichier partage) : courbe des pads, velocite
    minimale, luminosite des boutons (0 faible, 1 normale, 2 forte, 3 maximale)."""
    home = os.path.expanduser('~' + os.environ['SUDO_USER']) if os.environ.get('SUDO_USER') else os.path.expanduser('~')
    hw = {'curve': 0.5, 'min_velocity': 1, 'brightness': 1}
    try:
        data = json.loads(Path(home, '.config', 'fuzzy-turtle', 'hardware.json').read_text())
        hw['curve'] = min(3.0, max(0.2, float(data.get('curve', 0.5))))
        hw['min_velocity'] = min(127, max(1, int(data.get('min_velocity', 1))))
        hw['brightness'] = min(3, max(0, int(data.get('brightness', 1))))
    except (OSError, ValueError, TypeError, AttributeError):
        pass
    return hw


HARDWARE = load_hardware()
# niveaux (doux, vif, ecran repos, ecran actif) ; normale = valeurs ci-dessus
BTN_DIM, BTN_BRIGHT, SCREEN_IDLE, SCREEN_ACTIVE = ((2, 5, 6, 25), (BTN_DIM, BTN_BRIGHT, SCREEN_IDLE, SCREEN_ACTIVE),
                                                   (8, 24, 24, 90), (16, 64, 40, 127))[HARDWARE['brightness']]
# Vitesses (notes par temps) ; T = triolet
NR_RATES = [('1/2', 0.5), ('1/4', 1), ('1/4T', 1.5), ('1/8', 2), ('1/8T', 3), ('1/16', 4), ('1/16T', 6),
            ('1/32', 8), ('1/32T', 12)]
ARP_DIRS = ['Up', 'Down', 'Up&Down', 'Down&Up', 'Random']


def available_buttons(st: State) -> set:
    """Boutons qui ont une fonction dans le mode en cours (les autres restent eteints)."""
    on = {'play', 'rec', 'stop', 'shift', 'pad_mode', 'keyboard', 'chords', 'step', 'mixer',
          'volume', 'swing', 'tempo', 'mute', 'solo', 'follow', 'note_repeat'}
    on.add('restart')                                  # RESTART : toujours possible
    on.add('tap')                                      # TAP : metronome
    on.add('file')                                     # FILE : projets ; Shift + FILE : enregistrer
    on.add('arranger')                                 # ARRANGER : l'ordre des scenes
    on.add('plug_in')                                  # PLUG-IN : enveloppe des sons
    on.add('events')                                   # EVENTS : piano roll
    if st.events_mode:
        on |= {'erase', 'fixed_vel'}                   # FIXED VEL + molette : velocite
    on.add('settings')                                 # SETTINGS : couleurs, Maschine, audio, MIDI
    on.add('midi_channel')                             # MIDI : SETTINGS > MIDI
    if st.settings and not st.set_confirm:
        on |= {'screen_1', 'screen_2', 'screen_3', 'screen_4'}     # onglets
        if st.set_tab == 'STATUS':
            on |= {'screen_5', 'screen_8'}             # REFRESH, Shift + 8 : rendre a NI
        return on
    if st.nr_on:
        on.add('lock')                                 # LOCK : utile quand Note Repeat tourne
    if st.set_confirm:
        return on | {'screen_5', 'screen_6'}           # YES / NO
    on.add('browser')                                  # V6v : BROWSER
    if st.br_open and st.br_presets is not None:       # V6v8 : instruments d'un SoundFont : 6 LOAD, 7 CANCEL
        return on | {'pattern', 'scene', 'select', 'screen_6', 'screen_7', 'nav_prev', 'erase'}
    if st.br_open:                                     # 5 PREHEAR, 6 LOAD, 7 CANCEL ; SELECT + pad
        return on | {'pattern', 'scene', 'select', 'screen_5', 'screen_6', 'screen_7', 'nav_prev', 'erase'} \
            | ({'screen_8'} if browser_pin_target(st) is not None else set())     # V6v3 : PIN
    if st.nr_menu:                                     # menu Note Repeat : tout aux encodeurs ;
        return on | ({'select'} if st.nr_page >= 1 else set()) \
            | ({'screen_1'} if st.nr_page == 2 else set())   # V6s1d/e : SELECT + pad = son ; STEPS : 1 PICK
    on |= {'pattern', 'scene'}                         # PATTERN / SCENE
    if st.file_mode:
        return on | {'screen_5', 'screen_6', 'nav_prev'} | (set() if st.file_ask else {'screen_7', 'screen_8'})
    if st.plugin_mode:
        return on | {'erase'} | {None: {'select', 'screen_5', 'screen_6', 'screen_8'}
                                 | ({'screen_7'} if plugin_sound_key(st) else set()),   # V6v8 : 5 PLUGIN, 7 EDIT
                                 'kit': {'screen_6', 'screen_7'}, 'synth': {'screen_7', 'screen_8'},
                                 'plugin': {'screen_5', 'screen_7'}}[st.browse]       # V6v7 : ERASE + pad
    if st.arranger_mode:                               # V6y : SELECT + pad = ajouter la scene
        return on | {'screen_3', 'screen_5', 'screen_6', 'screen_7', 'nav_prev', 'nav_next', 'erase',
                     'duplicate', 'select'}
    if st.pattern_mode or st.scene_mode:
        return on | {'nav_prev', 'nav_next', 'duplicate', 'erase', 'screen_8'} \
            | ({'screen_7'} if (st.pattern_mode or st.scene_mode) else set()) \
            | ({'select', 'screen_6'} if st.scene_mode else set()) \
            | ({'screen_5'} if st.scene_mode and st.scene_fx_page else set())   # 8 : NAME ; SELECT + groupe : FREE ;
                                                           # V6t2 : 6 FX, 5 TAKE
    on.add('duplicate')                                # Shift + DUPLICATE : DOUBLE (pattern x 2)
    if kb_tracker(st):
        on |= {'nav_prev', 'nav_next'}                 # < > : pistes 1-8 / 9-16
    on.add('select')                                   # SELECT + pad : choisir le son
    if st.step_mode or st.mixer:
        on |= {'nav_prev', 'nav_next'}                 # < > : pages STEP ou pages du mixeur
    if st.mixer:
        on |= {'screen_2', 'screen_3', 'screen_4'}     # 2 FX, 3 TRACKER, 4 PAN
        on.add('screen_7')                             # V6v1b : 7 GROUPS
        if st.mix_fx:
            on.add('screen_1')                         # 1 BYPASS
            if st.fxl is not None:                     # V6v1 : liste : 6 LOAD, 7 CANCEL seulement
                on -= {'screen_1', 'screen_2', 'screen_3', 'screen_4', 'nav_prev', 'nav_next'}
                on |= {'screen_6', 'screen_7'}
            else:                                      # V6v1 : 5 ADD FX / REPLACE, 6 EDIT, 8 REMOVE
                on.add('screen_5')
                if st.fx[st.fx_sel[0]][st.fx_sel[1]]:
                    on |= {'screen_6', 'screen_8'}
    if not st.mixer:
        on.add('screen_3')                             # TRACKER
        if st.right_view == 'keyboard' and not st.tracker16:
            on.add('screen_6')                         # PC KEYS
        if st.right_view == 'chords' and st.chord_mode == 'USER':
            on.add('screen_8')                         # EDIT des accords User
        if kb_plugin_key(st):
            on.add('screen_8')                         # V6y : EDIT du plugin du son
        if st.melodic():
            on.add('screen_7')                         # LINK des tonalites
    return on


def button_frame(st: State) -> bytes:
    """Boutons qui ont une fonction dans le mode : doux ; fonction active ou tenu : vif ;
    sans fonction : eteint."""
    f = bytearray(63)
    f[0] = 0x80
    active = {'play': st.playing, 'rec': st.recording, 'stop': not st.playing,
              'shift': 'shift' in st.held, 'keyboard': st.right_view == 'keyboard',
              'pad_mode': not st.melodic(), 'chords': st.right_view == 'chords',
              'step': st.step_mode, 'tempo': False, 'swing': st.swing > 0, 'nav_prev': False, 'nav_next': False,
              'pattern': st.pattern_mode, 'scene': st.scene_mode, 'select': 'select' in st.held, 'file': st.file_mode,
              # V6v7 : ARRANGER vif si la page est ouverte ; fermee avec SONG en marche : clignote lentement
              'arranger': st.arranger_mode or (st.arr_on and int(time.monotonic() / 0.8) % 2 == 0), 'plug_in': st.plugin_mode, 'events': st.events_mode, 'fixed_vel': False, 'restart': False, 'duplicate': False, 'erase': False,
              'mute': bool(st.muted), 'solo': bool(st.solo),
              'mixer': st.mixer, 'volume': False,
              'screen_3': (st.set_tab in ('COLORS', 'KEYS')) if st.settings else
                          (not st.mixer and (st.tracker16 or kb_tracker(st))),
              'screen_8': (st.name_edit is not None) if (st.pattern_mode or st.scene_mode)
                          else (st.user_edit and not st.settings),
              'screen_7': st.scene_grid if st.scene_mode else st.link_edit,
              'settings': st.settings, 'follow': st.follow,
              'midi_channel': st.settings and st.set_tab == 'MIDI',
              'screen_1': st.settings and st.set_tab == SET_TABS[0],
              'screen_2': (st.set_tab == SET_TABS[1]) if st.settings else (st.mixer and st.mix_fx),
              'screen_4': (st.set_tab in (SET_TABS[3], 'ABOUT')) if st.settings else (st.mixer and st.mix_pan),
              'note_repeat': st.nr_active or st.nr_menu, 'lock': st.nr_lock,
              'tap': st.metro or st.countin is not None,
              'screen_5': st.arranger_mode and st.arr_on,
              'screen_6': st.scene_fx_page if st.scene_mode else
                          (st.right_view == 'keyboard' and st.pc['keys'] and not st.settings)}
    if st.arranger_mode:
        active['screen_7'] = st.arr_loop
        active['screen_3'] = st.arr_half
    active['browser'] = st.br_open                     # V6v
    if st.mixer and st.mix_fx and not st.settings:     # V6v1 : SURE? (REMOVE a confirmer) vif
        active.update(screen_5=False, screen_6=False, screen_7=False, screen_8=fx_remove_pending(st))
    if st.mixer and not st.settings and st.fxl is None:  # V6v1b : 7 GROUPS vif = vue des groupes
        active['screen_7'] = mixer_groups(st)
    if st.br_open and not st.settings:
        active.update(screen_5=st.prehear, screen_6=False, screen_7=False, screen_8=False)
    for name in available_buttons(st):
        slot = BUTTON_SLOTS[name]
        lit = active[name] or name in st.held
        if name.startswith('screen_'):
            f[1 + slot] = SCREEN_ACTIVE if lit else SCREEN_IDLE
        else:
            f[1 + slot] = BTN_BRIGHT if lit else BTN_DIM
    for i, g in enumerate(bank_groups(st)):           # 8 boutons = banque du groupe choisi
        dim, bright = hue_pair(st.group_hue[g])
        if st.link_edit:                               # LINK : groupes lies vifs, autres doux
            f[1 + GROUP_SLOT + i] = bright if (g in st.linked or g == st.group) else dim
            continue
        if not st.group_filled(g):                     # groupe sans instrument : eteint
            f[1 + GROUP_SLOT + i] = dim if g == st.group else 0      # (doux s'il est choisi)
        elif not st.audible(g):
            f[1 + GROUP_SLOT + i] = 0                  # groupe coupe (Mute, ou hors Solo) : eteint
        else:                                          # choisi ou en Solo : vif
            f[1 + GROUP_SLOT + i] = bright if (g == st.group or g in st.solo) else dim
    return bytes(f)


STEP_PLAYHEAD = 69          # blanc doux (teinte 16 de la palette NI) : pas en cours de lecture


def led_frame(st: State) -> bytes:
    """Pads dans la couleur du groupe : douce au repos, vive si frappe, joue ou choisi.
    Mode STEP : pas avec note = vif, pas vide = eteint, pas en lecture = blanc."""
    now = time.monotonic()
    dim, bright = hue_pair(st.group_hue[st.group])
    if st.settings and st.set_tab != 'COLORS':         # AUDIO / MIDI / KEYS : pads pour tester le son
        return pad_led_frame({p: bright if p in st.down else dim for p in range(1, 17)})
    if st.nr_menu and st.nr_page == 2 and not st.settings:   # V6s1c : page STEPS : les 16 pas
        cfg = arp_cfg(st, st.group, st.sound)
        playing = arp_shown_step(st, st.group, st.sound)
        return pad_led_frame({p: bright if p - 1 in (playing, st.nr_step) else
                              dim if p <= cfg['count'] and cfg['steps'][p - 1][0] else 0 for p in range(1, 17)})
    if st.settings:
        if st.set_target == 'GROUP':                   # pad n = teinte n (vive)
            return pad_led_frame({p: hue_pair(p - 1)[1] for p in range(1, 17)})
        return pad_led_frame({p: pad_pair(st, p)[1 if p in st.set_selected else 0]
                              for p in range(1, 17)})
    if ({'mute', 'solo'} & st.held) and not (st.pattern_mode or st.scene_mode or st.arranger_mode
                                              or st.settings):
        # MUTE / SOLO tenu : coupe = eteint, en solo = vif, les autres = doux
        return pad_led_frame({p: 0 if (st.group, p) in st.sound_muted or not st.instrument(st.group, p)
                              else pad_pair(st, p)[1] if (st.group, p) in st.sound_solo
                              else pad_pair(st, p)[0] for p in range(1, 17)})
    if st.plugin_mode:                                 # PLUG-IN : sons choisis vifs, coupes eteints
        targets = plugin_targets(st)
        return pad_led_frame({p: pad_pair(st, p)[1] if (p in targets or p in st.down)
                              else 0 if not (st.sound_audible(st.group, p) and st.instrument(st.group, p))
                              else pad_pair(st, p)[0] for p in range(1, 17)})
    if st.arranger_mode:                               # ARRANGER : scenes pleines douces,
        colors = {}                                    # celle de l'entree choisie vive
        sel = st.arrangement[st.arr_sel]['scene'] if st.arrangement else None
        for p in range(1, 17):
            idx = st.scene_bank * 16 + p - 1
            colors[p] = bright if idx == sel else (dim if st.scenes[idx] else 0)
        return pad_led_frame(colors)
    if st.scene_grid and st.scene_mode:                # SCENE GRID : la scene choisie vive
        return pad_led_frame({p: bright if st.scene_bank * 16 + p - 1 == st.grid_scene
                              else dim if st.scenes[st.scene_bank * 16 + p - 1] else 0 for p in range(1, 17)})
    if st.scene_grid and st.pattern_mode:              # SCENE GRID : dans la scene = vif
        gsc = st.scenes[st.grid_scene] or {}
        return pad_led_frame({p: bright if gsc.get(st.group) == st.pat_bank * 16 + p - 1
                              else dim if st.patterns[st.group][st.pat_bank * 16 + p - 1] else 0
                              for p in range(1, 17)})
    if st.scene_mode:                                  # SCENE : vide eteint, pleine douce,
        colors = {}                                    # en cours vive (clignote en attente)
        blink = int(now * 4) % 2 == 0
        waiting = bool(st.pat_queue)
        for p in range(1, 17):
            idx = st.scene_bank * 16 + p - 1
            if idx == st.scene_current:
                colors[p] = (bright if blink else dim) if waiting else bright
            else:
                colors[p] = dim if st.scenes[idx] else 0
        return pad_led_frame(colors)
    if st.pattern_mode:                                # PATTERN : vide eteint, plein doux,
        colors = {}                                    # choisi vif, en attente clignote
        blink = int(now * 4) % 2 == 0
        for p in range(1, 17):
            idx = st.pat_bank * 16 + p - 1
            if st.pat_queue.get(st.group) == idx:
                colors[p] = bright if blink else dim
            elif idx == st.pat_index[st.group] and st.pat_queue.get(st.group) == OFF:
                colors[p] = bright if blink else 0     # va s'arreter
            elif idx == st.pat_index[st.group] and st.group not in st.pat_off:
                colors[p] = bright
            else:
                colors[p] = dim if st.patterns[st.group][idx] else 0
        return pad_led_frame(colors)
    if st.melodic() and not st.step_mode:
        shift = 'shift' in st.held
        colors = {}
        for p in range(1, 17):
            if shift:                                  # Shift : pads 13-16 = root / octave
                colors[p] = bright if p >= 13 else 0
            elif st.right_view == 'chords' and st.user_edit:
                on = (p - 1) in st.user_chords[st.user_bank][st.user_slot - 1]
                colors[p] = bright if on else dim
            elif st.right_view == 'chords' and st.chord_mode != 'HARM' and (
                    p > 12 or not st.chord_notes(p)):
                colors[p] = 0                          # SET / USER : pads 1-12 (accords definis)
            else:
                colors[p] = bright if (p in st.down or st.flash.get(p, 0) > now) else dim
            if (not st.sound_audible(st.group, st.sound) or not st.instrument(st.group, st.melodic_sound())) \
                    and p not in st.down and not shift:
                colors[p] = 0                          # son joue coupe (MUTE / SOLO) : eteint
        return pad_led_frame(colors)
    if 'select' in st.held and not (st.pattern_mode or st.scene_mode or st.file_mode
                                    or st.arranger_mode or st.plugin_mode or st.settings):
        # SELECT tenu (Pad mode, Keyboard, Chords, STEP) : les 16 sons, le choisi en blanc
        return pad_led_frame({p: STEP_SOUND if p == st.sound else pad_pair(st, p)[0]   # en blanc
                              for p in range(1, 17)})
    if st.step_mode:
        page = step_page(st) * 16
        playing = play_row(st)
        colors = {}
        for p in range(1, 17):
            r = page + step_of_pad(p)
            if r >= st.length:
                colors[p] = 0                          # au-dela de la longueur du pattern
            elif r == playing:
                colors[p] = STEP_PLAYHEAD
            elif st.grid[r][st.sound - 1]:
                colors[p] = bright
            else:
                colors[p] = 0
        return pad_led_frame(colors)
    blink = int(now * 3) % 2 == 0                      # Loop SP en marche : le pad clignote
    sp_pair = hue_pair(LOOP_SP_HUE)                    # V6y9 : en vert (avant : couleur du groupe)
    return pad_led_frame({p: (sp_pair[1] if blink else sp_pair[0])
                          if any(k[0] == st.group and k[1] == p for k in st.sp_latched) else
                          (pad_pair(st, p)[0] if p == st.sound else 0)     # son vide : eteint
                          if not st.instrument(st.group, p) and p not in st.down
                          else pad_pair(st, p)[1] if (p in st.down or st.flash.get(p, 0) > now
                                                   or p == st.sound or (st.group, p) in st.sound_solo)
                          else 0 if not (st.sound_audible(st.group, p) and st.instrument(st.group, p))
                          else pad_pair(st, p)[0]
                          for p in range(1, 17)})


def led_scan(dev, screens, dec) -> int:
    """--led-scan : allume UN emplacement de lumiere de bouton a la fois (rapport 0x80).
    Encodeur 1 : emplacement suivant / precedent. Sert a trouver la lumiere d'un bouton."""
    slot, knob = 0, Knob(20)

    def show():
        f = bytearray(63); f[0] = 0x80; f[1 + slot] = 63
        dev.write(bytes(f))
        img = Image.new('RGB', (W, H), 'black')
        d = ImageDraw.Draw(img)
        header(d, 'LED SCAN', 'encoder 1 = next', (252, 95, 0))
        d.text((150, 80), f'slot {slot}', font=font(48), fill='white')
        d.text((40, 200), 'Which button is lit? Note the slot number.', font=font(14), fill=(180, 180, 180))
        screens.send(0, img)
        print(f'emplacement {slot} allume')
    show()
    try:
        while True:
            data = dev.read(50)
            for ev in dec.parse(data) if data else []:
                if ev[0] == 'knob' and ev[1] == 1:
                    n = knob.steps(ev[2])
                    if n:
                        slot = max(0, min(61, slot + n))
                        show()
    except KeyboardInterrupt:
        pass
    finally:
        try: dev.write(bytes([0x80]) + bytes(62))
        except Exception: pass
        dev.close(); screens.close()
    return 0


ENGINE = Path(__file__).resolve().parent.parent / 'pad-sound' / 'build' / \
    'fuzzy_pad_sound_artefacts' / 'Release' / 'fuzzy_pad_sound'


def start_engine(output: str | None):
    """Demarre le moteur audio (avec ton compte, meme si l'interface a ete lancee sous sudo)."""
    if not ENGINE.exists():
        print(f'Moteur audio introuvable : {ENGINE}')
        print('Compile-le : cd prototypes/pad-sound && cmake --build build   (interface sans son)')
        return None
    cmd = [str(ENGINE), '--osc', '--quiet'] + (['--output', output] if output else [])
    uid, gid = os.environ.get('SUDO_UID'), os.environ.get('SUDO_GID')

    def drop_root():                                   # lance sous sudo : revenir a ton compte
        os.setsid()                                    # Ctrl+C est gere par l'interface
        if gid and uid:
            os.setgid(int(gid))
            os.setuid(int(uid))
    env = dict(os.environ)
    if os.environ.get('SUDO_USER'):
        env['HOME'] = os.path.expanduser('~' + os.environ['SUDO_USER'])
        env['USER'] = env['LOGNAME'] = os.environ['SUDO_USER']
    try:
        proc = subprocess.Popen(cmd, preexec_fn=drop_root, env=env)
    except OSError as e:
        print('Impossible de demarrer le moteur audio :', e)
        return None
    time.sleep(0.8)                                    # le temps d'ouvrir la sortie audio
    if proc.poll() is not None:
        print('Le moteur audio s\'est arrete au demarrage (voir le message ci-dessus).')
        return None
    return proc


def stop_engine(proc) -> None:
    if proc and proc.poll() is None:
        proc.send_signal(signal.SIGINT)                # arret propre (fondu, fermeture audio)
        try:
            proc.wait(timeout=3)
        except subprocess.TimeoutExpired:
            proc.kill()


def palette_mode(dev, screens, dec) -> int:
    """Nuancier : pad n = teinte n-1 en vif. Frapper un pad l'affiche en doux / vif / pale."""
    shown = {p: 6 + 4 * (p - 1) for p in range(1, 17)}
    def draw():
        img = Image.new('RGB', (W, H), 'black')
        d = ImageDraw.Draw(img)
        header(d, 'MASCHINE PALETTE', 'pad = hue')
        for i in range(16):
            pad = 13 + i % 4 - 4 * (i // 4)
            x, y = 8 + (i % 4) * 117, 34 + (i // 4) * 58
            d.rectangle((x, y, x + 110, y + 52), outline=(90, 90, 90), width=2)
            d.text((x + 6, y + 16), f'Pad {pad}', font=font(15), fill='white')
        return img
    img = draw()
    screens.send(0, img); screens.send(1, img)
    print('Nuancier : chaque pad montre une teinte. Frappe un pad pour voir ses nuances '
          '(douce, vive, pale). Ctrl+C pour quitter.')
    level = {p: 2 for p in range(1, 17)}
    try:
        dev.write(pad_led_frame(shown))
        while True:
            data = dev.read()
            for ev in dec.parse(data) if data else []:
                if ev[0] == 'pad_on':
                    p = ev[1]
                    level[p] = level[p] % 3 + 1          # 1 douce -> 2 vive -> 3 pale
                    shown[p] = 4 + 4 * (p - 1) + level[p]
                    print(f'Pad {p:2d} : nuance '
                          f'{("douce", "vive", "pale")[level[p] - 1]}, code {shown[p]}')
                    dev.write(pad_led_frame(shown))
            if not data:
                time.sleep(0.005)
    except KeyboardInterrupt:
        pass
    finally:
        try: dev.write(pad_led_frame({}))
        except Exception: pass
        dev.close(); screens.close()
    return 0


def open_last_project(st: State) -> None:
    """Demarrage : le dernier projet, ou qu'il soit (RC4b2e). Son disque n'est pas branche : un projet
    vide, sous un nom libre, dans le dossier du pilote (jamais un autre projet du meme nom)."""
    stem = st.last_file or project_folder(st.project_name).stem
    if st.project_dir and stem not in list_projects(st.project_dir):
        print(f'Projet {st.project_name} introuvable dans {st.project_dir} (disque branche ?) : projet vide')
        st.toast = (f'{short(st.project_name, 20)}: disk or folder not found', time.monotonic() + SPLASH_SECONDS + 5)
        st.project_dir = None
        st.project_name = unique_name(st.project_name)
        return
    if stem in list_projects(st.project_dir):
        try:
            load_project(st, stem, st.project_dir)
            print(f'Projet ouvert : {st.project_name}')
            return
        except (OSError, ValueError, KeyError, TypeError) as e:
            print(f'Projet {st.project_name} illisible ({e}) : projet vide')


def main() -> int:
    ap = argparse.ArgumentParser(description='Fuzzy Turtle - mini DAW Pulses sur Maschine MK3')
    ap.add_argument('--preview', action='store_true', help='sans Maschine : enregistrer des PNG')
    ap.add_argument('--curve', choices=CURVES, default=None,
                    help='courbe des pads (sinon : Settings > Hardware de DAW Pulses, ou soft)')
    ap.add_argument('--no-sound', action='store_true',
                    help='ne pas demarrer le moteur audio (fuzzy_pad_sound)')
    ap.add_argument('--output', metavar='NOM',
                    help='sortie audio du moteur (ex. "Haut-parleurs"), sinon automatique')
    ap.add_argument('--vert', type=int, choices=range(1, 9), metavar='1-8',
                    help="correction de couleur des ecrans (voir mk3_screens.py couleurs)")
    ap.add_argument('--led-scan', action='store_true',
                    help="allumer les lumieres des boutons une par une (calibration)")
    ap.add_argument('--exclusive', action='store_true',
                    help='ancien acces exclusif (sudo ; la carte son de la Maschine disparait)')
    ap.add_argument('--palette', action='store_true',
                    help='nuancier : les 16 pads montrent les 16 teintes de la Maschine')
    a = ap.parse_args()
    if a.vert:
        import mk3_screens
        mk3_screens.GREEN_GAMMA = mk3_screens.GREEN_GAMMAS[a.vert - 1]
    st = State()
    st.splash_until = time.monotonic() + SPLASH_SECONDS   # V6v5 : logo au demarrage (ecran droit)
    open_last_project(st)                            # rouvrir le dernier projet

    if a.preview:
        st.recording, st.cursor = True, 4
        Preview().send(0, draw_left(st))
        Preview().send(1, draw_tracker(st))
        st.right_view, st.sound = 'keyboard', 1
        st.held_notes = {1: [(60, 110)], 3: [(63, 80)], 5: [(67, 100)], 7: [(70, 60)]}
        draw_keyboard(st).save('mk3_ecran_clavier.png')
        print('Apercu enregistre : mk3_ecran_clavier.png')
        st.right_view, st.tracker16, st.cursor = 'tracker', True, 4
        draw_left(st).save('mk3_tracker_gauche.png'); draw_right(st).save('mk3_tracker_droit.png')
        print('Apercus enregistres : mk3_tracker_gauche.png, mk3_tracker_droit.png')
        return 0

    st.ni_paused, st.exclusive = False, a.exclusive
    try:
        if a.exclusive:                                # ancien mode : sudo, detache tout
            screens = Screens(detach=True)
            dev = UsbHid(screens)
        else:
            dev = HidDev()
            st.device_info = (dev.product, dev.firmware)
            try:
                screens = Screens()
            except MK3Error:
                if not ni_agent_running():
                    raise
                print("Ecrans tenus par l'agent Native Instruments : mise en pause (relance en quittant).")
                st.ni_paused = ni_agent_pause()
                if st.ni_paused:
                    atexit.register(ni_agent_resume)   # meme en cas d'erreur
                screens = Screens()
    except MK3Error as e:
        print('Erreur :', e)
        print('Quitte les logiciels qui utilisent la Maschine (Maschine, Mixxx...) et reessaie.')
        if 'dev' in locals():
            dev.close()
        return 1
    dec = Decoder(CURVES[a.curve] if a.curve else HARDWARE['curve'])
    if a.palette:
        return palette_mode(dev, screens, dec)
    if a.led_scan:
        return led_scan(dev, screens, dec)
    engine = None if a.no_sound else start_engine(a.output)
    print('Mini DAW Pulses lance. Ctrl+C pour quitter.')

    # Trois taches en parallele, pour que le dessin des ecrans ne retarde jamais le jeu :
    #  - lecteur : lit la Maschine en continu et declenche le son TOUT DE SUITE ;
    #  - lecture du pattern : avance au rythme du tempo ;
    #  - boucle principale : etat, lumieres et ecrans (peut prendre ~30 ms par image).
    lock = threading.Lock()
    events: queue.Queue = queue.Queue()
    running = threading.Event(); running.set()

    def reader():
        while running.is_set():
            data = dev.read(50)
            evs = dec.parse(data) if data else []
            for ev in dec.expire():                  # relachements perdus (jeu tres rapide)
                print(f'[maschine] pad {ev[1]} : relachement perdu, note arretee '
                      f'(plus grand ecart normal entre deux pressions : {dec.max_gap * 1000:.0f} ms)')
                evs.append(ev)
            if HARDWARE['min_velocity'] > 1:            # Settings > Hardware : velocite minimale
                evs = [(e[0], e[1], max(e[2], HARDWARE['min_velocity'])) + tuple(e[3:]) if e[0] == 'pad_on' else e
                       for e in evs]
            for ev in evs:
                if ev[0] == 'pad_on':
                    # Lecture simple de l'etat, sans attendre le verrou (pris pendant le dessin)
                    notes = sound_for(st, ev[1])
                    sp = [(snd, n) for snd, n in notes if is_loop_sp(st, st.group, snd)]
                    if sp and len(notes) == 1:       # Loop SP : un appui = marche / arret (jamais d'Arp)
                        snd, note = sp[0]
                        key = (st.group, snd, note)          # clavier : chaque note a sa boucle
                        if key in st.sp_latched:
                            release_notes(st, st.group, [(snd, st.sp_latched.pop(key))])
                            for g2, s2 in st.sound_links.get((st.group, snd), []):   # ses sons lies s'arretent
                                SOUND.send('/fuzzy/proto/cut', s2, GROUPS.index(g2))
                        else:
                            v = out_vel(st, st.group, snd, ev[2])
                            if v:
                                st.sp_latched[key] = note
                                play_note(st, st.group, snd, v, note, -0.001)   # -1 ms : Loop SP
                        events.put(ev)
                        continue
                    live_pad_on(st, ev[1], ev[2], notes)
                elif ev[0] == 'pad_off':
                    live_pad_off(st, ev[1])
                    if not dec.down and not st.held_play and not st.midi_held:
                        # plus aucun pad tenu : filet de securite, aucune note jouee en
                        # direct ne doit rester tenue (fins de note perdues quand on joue vite)
                        SOUND.send('/fuzzy/proto/off_live')
                events.put(ev)

    def player():
        while running.is_set():
            with lock:
                if tick(st):
                    events.put(('redraw',))
                repeat_tick(st)
                arp_tick(st)                         # V6s1b : les arpeges des sons
                if browser_tick(st):                 # V6v : pre-ecoute du navigateur
                    events.put(('redraw',))
                if splash_tick(st):                  # V6v5 : fin du logo de demarrage
                    events.put(('redraw',))
                sync_sound_volumes(st)               # 08/12 : volume des sons
            time.sleep(0.001)

    threads = [threading.Thread(target=reader, daemon=True), threading.Thread(target=player, daemon=True),
               threading.Thread(target=engine_listener, args=(st, events, running), daemon=True),
               threading.Thread(target=pc_keys_listener, args=(events, running), daemon=True)]
    for t in threads:
        t.start()

    dirty, last_draw, last_leds, last_buttons = True, 0.0, b'', b''
    last_imgs: list = [None, None]                    # dernieres images envoyees aux ecrans
    last_transport = None
    try:
        while not st.quit_request:
            try:
                ev = events.get(timeout=0.01)
                while True:                               # vider tout ce qui attend
                    with lock:
                        if ev[0] == 'engine' and ev[1] == 'first' and not st.engine_synced:
                            engine_sync(st, keep_output=bool(a.output))
                        if ev[0] != 'redraw':
                            handle(st, ev)
                    # l'etat du moteur (2 fois par seconde) ne redessine que s'il est affiche :
                    # chaque envoi aux ecrans fait passer beaucoup de donnees sur l'USB
                    if ev[0] != 'engine' or (st.settings and st.set_tab in ('STATUS', 'AUDIO', 'MIDI')):
                        dirty = True
                    ev = events.get_nowait()
            except queue.Empty:
                pass
            now = time.monotonic()
            # SETTINGS > AUDIO / MIDI : reglages envoyes au moteur apres un court repos
            if st.audio_pending and now - st.audio_pending > 1.0:
                st.audio_pending = 0.0
                send_audio(st)
                dirty = True
            if st.midi_pending and now - st.midi_pending > 0.3:
                st.midi_pending = 0.0
                send_midi(st)
            transport = (st.playing, st.bpm)               # horloge MIDI / Start-Stop envoyes
            if transport != last_transport:
                SOUND.send('/fuzzy/proto/transport', int(st.playing), float(st.bpm))
                last_transport = transport
            if st.toast[1] and now > st.toast[1]:        # fin d'un message : l'effacer de l'ecran
                st.toast = ('', 0.0)
                dirty = True
            if st.len_flash and now > st.len_flash:        # fin du grand cadre LENGTH
                st.len_flash = 0.0
                dirty = True
            if st.settings and st.set_tab in ('STATUS', 'AUDIO', 'MIDI') and now - last_draw > 0.5:
                dirty = True                               # etat qui change tout seul
            with lock:
                if (any(t > now - 0.1 for t in st.flash.values())
                        or any(e > now - 0.1 for e, _ in st.note_flash.values())
                        or st.pending_scale):            # liste des gammes : compte a rebours
                    dirty = True
                if apply_pending_scale(st):
                    dirty = True
                leds, buttons = led_frame(st), button_frame(st)
                images = None
                if dirty and now - last_draw >= 1 / 25:   # 25 images/s maximum
                    images = draw_left(st), draw_right(st)
            if leds != last_leds:
                dev.write(leds); last_leds = leds
            if buttons != last_buttons:
                dev.write(buttons); last_buttons = buttons
            if images:                                    # envoi USB hors du verrou
                for k in (0, 1):                          # seulement les lignes qui ont change
                    box = (ImageChops.difference(images[k], last_imgs[k]).getbbox()
                           if last_imgs[k] is not None else (0, 0, W, H))
                    if box:
                        top, bottom = box[1], box[3]
                        screens.send(k, images[k].crop((0, top, W, bottom)), 0, top)
                last_imgs = list(images)
                dirty, last_draw = False, now
    except KeyboardInterrupt:
        pass
    except MK3Error as e:
        print('Erreur :', e)
    finally:
        running.clear()
        for t in threads:
            t.join(timeout=0.5)
        stop_engine(engine)
        save_settings(st)                              # tonalites et liens des groupes
        if project_modified(st):                       # le morceau est enregistre en quittant
            try:
                print('Projet enregistre :', save_on_quit(st))
            except OSError as e:
                print('Projet NON enregistre :', e)
        try:
            dev.write(pad_led_frame({}))
            dev.write(bytes([0x80]) + bytes(62))       # eteindre les boutons
        except Exception:
            pass
        black = Image.new('RGB', (W, H), 'black')
        try:
            screens.send(0, black); screens.send(1, black)
        except MK3Error:
            pass
        dev.close()
        screens.close()
        if st.quit_request and not st.ni_paused and sys.platform == 'darwin' and not ni_agent_running():
            ni_agent_resume()                          # Shift + 8 : rendre la Maschine a NI
        print('\nArrete.' + ('' if st.ni_paused or not a.exclusive else
                               ' Debranche / rebranche la Maschine pour la rendre au pilote NI.'))
    return 0


if __name__ == '__main__':
    sys.exit(main())
