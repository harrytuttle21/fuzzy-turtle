#!/usr/bin/env python3
"""Fuzzy Turtle — tests du pilote Maschine (mk3_live.py), sans Maschine et sans moteur.

    python3 prototypes/maschine-hid/tests/test_driver.py        (depuis la racine du depot)

Le pilote est charge comme un module ; ses messages au moteur sont gardes par un faux SOUND ;
les projets sont ecrits dans un dossier temporaire. Les images des ecrans vont dans
tests/out/ (non suivi par git). Licence : GPLv3.
"""
import json
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import mk3_live as m                                  # noqa: E402

OUT = HERE / 'out'


# ---- V6v8 : fichiers d'instruments d'essai (SoundFont fabrique ici, comme un vrai : RIFF sfbk)
import struct

def chunk(cid, data):
    data = bytes(data)
    return cid + struct.pack('<I', len(data)) + data + (b'\0' if len(data) & 1 else b'')

def make_sf2(path, presets):
    """presets : [(nom, banque, numero, [(lokey, hikey), ...])] ; un instrument par preset."""
    smpl = b'\0' * 200
    phdr, pbag, pgen, inst, ibag, igen, shdr = b'', b'', b'', b'', b'', b'', b''
    pb = pg = ib = ig = 0
    for k, (name, bank, prog, zones) in enumerate(presets):
        phdr += name.encode()[:20].ljust(20, b'\0') + struct.pack('<HHHIII', prog, bank, pb, 0, 0, 0)
        pbag += struct.pack('<HH', pg, 0); pb += 1
        pgen += struct.pack('<HH', 41, k); pg += 1          # instrument k
        inst += name.encode()[:20].ljust(20, b'\0') + struct.pack('<H', ib)
        for lo, hi in zones:
            ibag += struct.pack('<HH', ig, 0); ib += 1
            igen += struct.pack('<HBB', 43, lo, hi) + struct.pack('<HH', 38, 0) + struct.pack('<HH', 53, 0); ig += 3
    phdr += b'EOP'.ljust(20, b'\0') + struct.pack('<HHHIII', 0, 0, pb, 0, 0, 0)
    pbag += struct.pack('<HH', pg, 0)
    pgen += struct.pack('<HH', 0, 0)
    inst += b'EOI'.ljust(20, b'\0') + struct.pack('<H', ib)
    ibag += struct.pack('<HH', ig, 0)
    igen += struct.pack('<HH', 0, 0)
    shdr += b'S1'.ljust(20, b'\0') + struct.pack('<IIIII', 0, 50, 10, 40, 44100) + struct.pack('<BbHH', 60, 0, 0, 1)
    shdr += b'EOS'.ljust(20, b'\0') + struct.pack('<IIIII', 0, 0, 0, 0, 0) + struct.pack('<BbHH', 0, 0, 0, 0)
    pmod = imod = b'\0' * 10
    info = chunk(b'LIST', b'INFO' + chunk(b'ifil', struct.pack('<HH', 2, 1)))
    sdta = chunk(b'LIST', b'sdta' + chunk(b'smpl', smpl))
    pdta = chunk(b'LIST', b'pdta' + chunk(b'phdr', phdr) + chunk(b'pbag', pbag) + chunk(b'pmod', pmod)
                 + chunk(b'pgen', pgen) + chunk(b'inst', inst) + chunk(b'ibag', ibag) + chunk(b'imod', imod)
                 + chunk(b'igen', igen) + chunk(b'shdr', shdr))
    Path(path).write_bytes(chunk(b'RIFF', b'sfbk' + info + sdta + pdta))


class FakeSound:
    """Remplace SOUND : garde les messages au lieu de les envoyer au moteur."""
    def __init__(self):
        self.sent = []

    def hit(self, *a, **k):
        self.sent.append(('hit',) + a)

    def send(self, address, *args):
        self.sent.append((address,) + args)

    def panic(self):
        self.sent.append(('panic',))

    def __getattr__(self, name):                      # autres envois (off, cut...) : gardes aussi
        return lambda *a, **k: self.sent.append((name,) + a)

    def count(self, kind):
        return sum(1 for s in self.sent if s[0] == kind)


def press(st, name):
    m.handle(st, ('button', name, True))
    m.handle(st, ('button', name, False))


class FakeTime:
    """Remplace le module time du pilote : une horloge qu'on avance a la main (V6s1b)."""
    def __init__(self, t=1000.0):
        self.t = t

    def monotonic(self):
        return self.t

    def __getattr__(self, name):
        import time
        return getattr(time, name)


class DriverTest(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())
        self._dir, m.PROJECTS_DIR = m.PROJECTS_DIR, self.tmp
        self._sound, m.SOUND = m.SOUND, FakeSound()
        self._settings, m.SETTINGS_FILE = m.SETTINGS_FILE, self.tmp / 'fuzzy_settings.json'   # V6s1b
        self._time = m.time
        self.st = m.State()

    def tearDown(self):
        m.PROJECTS_DIR, m.SOUND = self._dir, self._sound
        m.SETTINGS_FILE, m.time = self._settings, self._time
        shutil.rmtree(self.tmp, ignore_errors=True)

    def save_and_load(self, name='T1'):
        self.st.project_name = name
        m.save_project(self.st)
        st2 = m.State()
        m.load_project(st2, name)
        return st2, json.loads((self.tmp / f'{name}.fuzzy' / 'project.json').read_text())

    # ---- RC4b2e : mode des pads par groupe, ARRANGER sous l'ecran de droite, FILE dans tous les dossiers
    def test_rc4b2e_pad_mode_per_group(self):
        st = self.st
        m.set_group(st, 'B')
        press(st, 'keyboard')
        m.set_group(st, 'C')
        self.assertEqual(st.right_view, 'tracker')             # jamais regle : Pad Mode
        press(st, 'chords')
        st.chord_mode, st.chord_set, st.position = 'SET', 5, 1
        m.set_group(st, 'D')
        press(st, 'chords')
        st.chord_mode, st.harm_type, st.position = 'HARM', 4, 0
        for g, view in (('A', 'tracker'), ('B', 'keyboard'), ('C', 'chords'), ('D', 'chords')):
            m.set_group(st, g)
            self.assertEqual(st.right_view, view, g)
        self.assertEqual((st.chord_mode, st.harm_type), ('HARM', 4))
        m.set_group(st, 'C')
        self.assertEqual((st.chord_mode, st.chord_set, st.position), ('SET', 5, 1))
        st2, data = self.save_and_load('PADS')                 # dans le projet, au format de DAW Pulses
        self.assertNotIn('app_pads', data['groups']['A'])
        self.assertEqual(data['groups']['B']['app_pads'], {'mode': 'KEYBOARD'})
        c = data['groups']['C']['app_pads']
        self.assertEqual((c['mode'], c['chords'], c['last'], c['set']), ('CHORDS', 2, 2, 5))
        self.assertEqual(st2.right_view, 'tracker')            # groupe A
        m.set_group(st2, 'D')
        self.assertEqual((st2.right_view, st2.chord_mode, st2.harm_type), ('chords', 'HARM', 4))
        self.assertFalse(m.project_modified(st2))              # regarder un groupe ne change pas le projet

    def test_rc4b2e_pad_mode_with_app_values(self):
        """Accords perso de DAW Pulses (3) : le pilote ne les joue pas mais les garde ; copie et effacement."""
        st = self.st
        st.group_pads['B'] = {'mode': 'CHORDS', 'chords': 3, 'last': 3, 'harmony': 2, 'set': 0, 'custom': 4, 'user': 0}
        st.group_pads['C'] = {'mode': 'KEYBOARD', 'chords': 1, 'last': 1, 'harmony': 6, 'set': 0, 'custom': 0, 'user': 0}
        before = json.dumps(st.group_pads, sort_keys=True)
        for g in 'BCA':
            m.set_group(st, g)
        self.assertEqual(json.dumps(st.group_pads, sort_keys=True), before)
        m.duplicate_group(st, 'C')
        m.duplicate_group(st, 'D')
        m.set_group(st, 'D')
        self.assertEqual((st.right_view, st.harm_type), ('keyboard', 6))
        m.erase_group(st, 'D')
        m.erase_group(st, 'D')
        self.assertEqual(st.right_view, 'tracker')
        self.assertNotIn('D', st.group_pads)
        m.new_project(st)
        self.assertEqual(st.group_pads, {})
        self.assertEqual(m.read_group_pads('x'), {})

    def test_rc4b2e_tracker_view_stays(self):
        st = self.st
        m.set_group(st, 'B')
        press(st, 'keyboard')
        m.set_group(st, 'A')
        press(st, 'screen_3')                                  # tracker 16 pistes
        self.assertTrue(st.tracker16)
        m.set_group(st, 'B')
        self.assertTrue(st.tracker16 and st.melodic())
        for half in (0, 1):
            m.draw_left(st) if half == 0 else m.draw_right(st)

    def test_rc4b2e_arranger_knobs(self):
        st = self.st
        st.scenes[0], st.scenes[1] = {'A': 0}, {'A': 0}
        st.arrangement = [{'scene': 0, 'repeats': 1}, {'scene': 0, 'repeats': 1}]
        press(st, 'arranger')
        before = json.dumps(st.arrangement)
        for n in (1, 2, 3, 4):                                 # 1-4 : plus rien
            m.handle(st, ('knob', n, 200))
        self.assertEqual((json.dumps(st.arrangement), st.arr_sel), (before, 0))
        m.handle(st, ('knob', 6, 40))
        self.assertEqual(st.arr_sel, 1)
        m.handle(st, ('knob', 7, 40))
        m.handle(st, ('knob', 8, 70))
        self.assertEqual((st.arrangement[1]['scene'], st.arrangement[1]['repeats']), (1, 2))
        m.handle(st, ('knob', 5, 70))
        self.assertEqual(st.arrangement[1]['bars'], 5)       # 2 mesures x 2, + 1
        right = self.drawn_texts(lambda s: m.draw_arranger(s, 1), st)
        for t in ('Length', 'Block', 'Scene', 'Repeats', '5 bars', 'x2'):
            self.assertIn(t, right)
        self.assertNotIn('Repeats', self.drawn_texts(lambda s: m.draw_arranger(s, 0), st))

    def _file_setup(self):
        """Dossier du pilote, projets de l'appli et un disque, avec un projet dans un sous-dossier."""
        self._places = m.external_disks, m.app_settings, m.Path.home
        drv, app, disk = self.tmp / 'driver', self.tmp / 'app', self.tmp / 'LIVE'
        for d in (drv, app, disk / 'Sets' / 'Deep', self.tmp / 'home'):
            d.mkdir(parents=True)
        m.PROJECTS_DIR = drv
        for name, base, bpm in (('APPSONG', app, 101), ('GIG 1', disk / 'Sets', 102), ('HERE', drv, 103)):
            st = m.State()
            st.project_name, st.bpm = name, bpm
            m.save_project(st)
            if base != drv:
                (drv / f"{name.replace(' ', '_')}.fuzzy").rename(base / f'{name}.fuzzy')
        m.external_disks = lambda: [('LIVE', disk)] if disk.is_dir() else []
        m.app_settings = lambda: {'projectsDir': str(app),
                                  'recentProjects': [str(disk / 'Sets' / 'GIG 1.fuzzy' / 'project.json'), '/no/X.fuzzy']}
        home = self.tmp / 'home'
        m.Path.home = classmethod(lambda cls: home)
        def back():
            m.external_disks, m.app_settings, m.Path.home = self._places
        self.addCleanup(back)
        return drv, app, disk

    def _choose(self, label):
        self.st.file_sel = [it[1] for it in self.st.file_items].index(label)

    def test_rc4b2e_file_browse_disk(self):
        drv, app, disk = self._file_setup()
        st = self.st
        st.saved_text = m.project_text(st)
        press(st, 'file')                                      # RC4b2f : les lieux d'abord, disques compris
        self.assertEqual([it[1] for it in st.file_items],
                         ['GIG 1', 'Driver projects', 'DAW Pulses projects', 'LIVE', 'My folders'])
        self._choose('LIVE')
        press(st, 'nav_right')
        self._choose('Sets')
        press(st, 'screen_6')                                  # LOAD sur un dossier : on y entre
        self.assertEqual([(it[0], it[1]) for it in st.file_items], [('up', ''), ('project', 'GIG 1'), ('dir', 'Deep')])
        self.assertEqual(m.file_item(st)[1], 'GIG 1')
        press(st, 'nav_right')                                 # 4D sur un projet : rien (LOAD l'ouvre)
        self.assertNotEqual(st.bpm, 102)
        st.held.add('shift'); press(st, 'nav_click'); st.held.discard('shift')   # RC4b2g : pas de COPY par erreur
        self.assertEqual(len(st.file_items), 3)
        press(st, 'nav_click')                                 # RC4b2g : clic 4D = LOAD
        self.assertEqual((st.bpm, st.project_name), (102, 'GIG 1'))
        st.bpm = 90                                            # SAVE : la ou il a ete ouvert
        self.st.held.add('shift'); press(st, 'file'); self.st.held.discard('shift')
        self.assertEqual(json.loads((disk / 'Sets' / 'GIG 1.fuzzy' / 'project.json').read_text())['bpm'], 90)
        self.assertEqual(sorted(p.name for p in drv.iterdir()), ['HERE.fuzzy'])
        press(st, 'file'); press(st, 'file')                   # RC4b2f : FILE revient au dernier dossier
        self.assertEqual((st.file_dir, m.file_item(st)[1]), (disk / 'Sets', 'GIG 1'))
        m.handle(st, ('jog', -1))                              # 1re ligne « retour » : LOAD remonte
        self.assertEqual(m.file_item(st)[0], 'up')
        self.assertIn('BACK', self.drawn_texts(lambda s: m.draw_file(s, 1), st))
        press(st, 'screen_6')
        self.assertEqual(m.file_item(st)[1], 'Sets')
        press(st, 'nav_right')
        press(st, 'nav_left')                                  # remonter : le dossier quitte reste choisi
        self.assertEqual(m.file_item(st)[1], 'Sets')
        press(st, 'nav_left')
        self.assertEqual(m.file_item(st)[1], 'LIVE')
        self._choose('DAW Pulses projects')
        press(st, 'nav_click')
        st.bpm = 91                                            # non enregistre : question
        press(st, 'screen_6')
        self.assertEqual(st.file_ask[0], 'LOAD')
        press(st, 'nav_click')                                 # RC4b2g : 2e clic : ne repond pas YES
        self.assertTrue(st.file_ask)
        press(st, 'screen_7')                                  # sans nom a l'ecran : rien
        self.assertTrue(st.file_ask)
        press(st, 'screen_5')
        self.assertEqual((st.bpm, st.project_dir), (101, app))

    def test_rc4b2e_file_delete_only_driver_projects(self):
        drv, app, disk = self._file_setup()
        st = self.st
        press(st, 'file')
        st.file_dir = app
        m.file_refresh(st)
        st.held.add('shift')
        press(st, 'screen_7')
        self.assertIsNone(st.file_ask)
        self.assertTrue((app / 'APPSONG.fuzzy').is_dir())
        press(st, 'screen_6')                                  # COPY : dans le meme dossier
        st.held.discard('shift')
        self.assertTrue((app / 'APPSONG-2.fuzzy' / 'project.json').is_file())
        st.file_dir = drv
        m.file_refresh(st)
        st.held.add('shift')
        press(st, 'screen_7')
        st.held.discard('shift')
        press(st, 'screen_5')
        self.assertFalse((drv / 'HERE.fuzzy').exists())

    def test_rc4b2e_disk_unplugged(self):
        drv, app, disk = self._file_setup()
        st = self.st
        m.load_project(st, 'GIG 1', disk / 'Sets')
        m.save_settings(st)
        st2 = m.State()                                        # demarrage : le dernier projet du disque
        m.open_last_project(st2)
        self.assertEqual((st2.bpm, st2.project_file), (102, 'GIG 1'))
        shutil.rmtree(disk)
        press(st, 'file')
        self.assertIsNone(st.file_dir)                         # disque absent : la liste des lieux
        st.bpm = 77
        m.quick_save(st)
        self.assertIn('NOT saved', st.toast[0])
        path = Path(m.save_on_quit(st))                        # en quittant : copie dans le dossier du pilote
        self.assertEqual(path.parent.parent, drv)
        self.assertEqual(json.loads(path.read_text())['bpm'], 77)
        st3 = m.State()
        m.open_last_project(st3)
        self.assertIsNone(st3.project_dir)
        self.assertIn('not found', st3.toast[0])

    # ---- RC4b2f : noms comme DAW Pulses, carte SD de la Maschine+
    def test_rc4b2f_names(self):
        st = self.st
        st.name_edit, st.name_pos = ('pattern', 'A', 0), 0
        self.assertEqual(m.name_limits(st)[0], 16)
        st.patterns['A'][0]['name'] = 'Refrain explosif'
        m.handle(st, ('knob', 5, 40 * 15))                     # 16e lettre
        self.assertEqual(st.name_pos, 15)
        m.handle(st, ('knob', 6, 25))
        self.assertEqual(st.patterns['A'][0]['name'], 'Refrain explosig')   # rien n'est coupe
        st.held.add('shift')
        m.handle(st, ('knob', 6, -25))
        self.assertEqual(st.patterns['A'][0]['name'], 'Refrain explosiG')
        m.handle(st, ('knob', 6, 25))
        st.held.discard('shift')
        self.assertEqual(st.patterns['A'][0]['name'], 'Refrain explosig')
        st.name_edit = ('group', 'A')
        self.assertEqual(m.name_limits(st)[0], 8)
        self.assertNotIn('/', m.name_limits(st)[1])
        st.name_edit = ('project',)                            # DAW Pulses : 8 majuscules
        self.assertEqual(m.name_limits(st), (8, m.PROJECT_CHARS))
        self.assertEqual(m.name_lines('Refrain explosif'), ['Refrain', 'explosif'])
        self.assertEqual(m.name_lines('ABCDEFGHIJKLMNOP'), ['ABCDEFGHIJKLMN', 'OP'])
        self.assertEqual(m.name_lines('INTRO'), ['INTRO'])

    def test_rc4b2f_sd_card(self):
        real = m.VOLUME_DIRS, m.volume_is_mount
        base = self.tmp / 'media'
        (base / 'mmcblk0p1').mkdir(parents=True)
        (base / 'sda1').mkdir()
        m.VOLUME_DIRS, m.volume_is_mount = (base,), lambda p: True
        try:
            self.assertEqual([n for n, _p in m.external_disks()], ['SD card', 'sda1'])
        finally:
            m.VOLUME_DIRS, m.volume_is_mount = real

    def test_rc4b2h_font_loaded_once(self):
        """Police gardee en memoire (avant : relue sur le disque a chaque texte dessine)."""
        calls = []
        import mk3_screens
        m.draw_left(self.st), m.draw_right(self.st)
        real = mk3_screens.ImageFont.truetype
        mk3_screens.ImageFont.truetype = lambda *a, **k: calls.append(a) or real(*a, **k)
        try:
            for _ in range(3):
                m.draw_left(self.st), m.draw_right(self.st)
        finally:
            mk3_screens.ImageFont.truetype = real
        self.assertEqual(calls, [])
        self.assertIs(m.font(16), mk3_screens.font(16))

    def test_rc4b2i_wheel_touch(self):
        """Bit 71 = doigt pose sur la molette 4D : ni « bouton inconnu », ni action."""
        import mk3_probe
        dec = mk3_probe.Decoder()
        report = bytearray(42)
        report[0] = 1
        dec.parse(bytes(report))
        report[1 + 71 // 8] |= 1 << (71 % 8)
        self.assertEqual(dec.parse(bytes(report)), [('button', 'nav_touch', True)])
        before = m.project_text(self.st), self.st.right_view, set(self.st.held)
        m.handle(self.st, ('button', 'nav_touch', True))
        m.handle(self.st, ('button', 'nav_touch', False))
        self.assertEqual((m.project_text(self.st), self.st.right_view, set(self.st.held)), before)

    # ---- V6s3 : vitesses
    def test_rates_start_with_half(self):
        names = [r[0] for r in m.NR_RATES]
        self.assertEqual(names, ['1/2', '1/4', '1/4T', '1/8', '1/8T', '1/16', '1/16T', '1/32', '1/32T'])
        self.assertEqual(m.NR_RATES[0][1], 0.5)
        self.assertEqual(self.st.nr_rate, 5)          # 1/16 par defaut

    # ---- V6r : noms des sons
    def test_sound_name_saved_and_read(self):
        self.st.sound_names[('A', 3)] = 'MY BASS'
        st2, data = self.save_and_load()
        self.assertEqual(data['groups']['A']['sounds']['3']['name'], 'MY BASS')
        self.assertNotIn('name', data['groups']['A']['sounds']['4'])
        self.assertEqual(st2.sound_names.get(('A', 3)), 'MY BASS')
        self.assertEqual(st2.sound_name(3), 'MY BASS')

    # ---- projets
    def test_project_roundtrip_pattern(self):
        st2, data = self.save_and_load()
        self.assertEqual(data['format'], 'fuzzy-proto')
        self.assertEqual(st2.grids['A'][0][0], self.st.grids['A'][0][0])   # le kick de la demo
        self.assertEqual(st2.grids['A'][4][1], self.st.grids['A'][4][1])   # la snare

    # ---- Shift + MUTE : panique
    def test_shift_mute_panic(self):
        m.handle(self.st, ('button', 'shift', True))
        press(self.st, 'mute')
        m.handle(self.st, ('button', 'shift', False))
        self.assertEqual(m.SOUND.count('panic'), 1)

    # ---- ecrans : dessins sans erreur (et images pour les regarder)
    def test_screens_draw(self):
        OUT.mkdir(exist_ok=True)
        m.draw_left(self.st).save(OUT / 'left_pad.png')
        m.draw_right(self.st).save(OUT / 'right_pad.png')
        press(self.st, 'note_repeat')
        self.assertTrue(self.st.nr_menu)
        m.draw_left(self.st).save(OUT / 'left_note_repeat.png')

    # ---- V6s1a : l'Arp des sons (cle « arp » de DAW Pulses) est garde tel quel
    ARP = {'on': True, 'rate': '1/32', 'dir': 2, 'octaves': -1, 'count': 12, 'swing': 30,
           'steps': [[1, 100, 1, 0, 1, 100]] * 16}

    def test_v6s1_arp_key_survives_resave(self):
        """Un projet de DAW Pulses avec l'Arp d'un son, ouvert puis reenregistre par le pilote :
        la cle « arp » du son doit rester."""
        arp = self.ARP
        self.st.project_name = 'ARP'
        m.save_project(self.st)
        path = self.tmp / 'ARP.fuzzy' / 'project.json'
        data = json.loads(path.read_text())
        data['groups']['A']['sounds']['3']['arp'] = arp
        path.write_text(json.dumps(data))
        st2 = m.State()
        m.load_project(st2, 'ARP')
        m.save_project(st2)
        again = json.loads(path.read_text())
        self.assertEqual(again['groups']['A']['sounds']['3'].get('arp'), arp)

    def test_v6s1_shift_mute_stops_repeat(self):
        """Shift + MUTE doit aussi arreter le Note Repeat / l'arpege du pilote (comme l'appli V6s4) :
        les pads encore tenus ne se rejouent plus. Le mode REPEAT lui-meme reste allume."""
        import time
        self.st.nr_on = True
        self.st.held_play[1] = (time.monotonic() - 1, 100, [(1, 60)], 'A')   # pad 1 tenu
        self.st.nr_next = 0
        m.repeat_tick(self.st)
        self.assertEqual(m.SOUND.count('hit'), 1)    # le Repeat joue
        m.handle(self.st, ('button', 'shift', True))
        press(self.st, 'mute')
        m.handle(self.st, ('button', 'shift', False))
        before = m.SOUND.count('hit')
        self.st.nr_next = 0
        m.repeat_tick(self.st)
        self.assertEqual(m.SOUND.count('hit'), before)   # plus rien ne se rejoue
        self.assertTrue(self.st.nr_on)

    def test_v6s1_shift_mute_releases_held_notes(self):
        """Shift + MUTE : les notes des pads tenus recoivent leur fin de note (MIDI OUT compris)."""
        import time
        self.st.held_play[2] = (time.monotonic(), 100, [(2, 62)], 'A')
        self.st.link_held[2] = [('B', 5, 60)]
        m.handle(self.st, ('button', 'shift', True))
        press(self.st, 'mute')
        m.handle(self.st, ('button', 'shift', False))
        offs = [s for s in m.SOUND.sent if s[0] == '/fuzzy/proto/off']
        self.assertIn(('/fuzzy/proto/off', 2, 62, 0), offs)
        self.assertIn(('/fuzzy/proto/off', 5, 60, 1), offs)
        self.assertFalse(self.st.held_play)
        self.assertFalse(self.st.link_held)

    def test_v6s1_arp_follows_duplicate(self):
        """DUPLICATE + pad + pad (et copie de groupe) : l'Arp suit le son ; vers un son sans Arp :
        la cible perd le sien."""
        self.st.sound_arps[('A', 3)] = dict(self.ARP)
        m.copy_sound(self.st, ('A', 3), ('B', 7))
        self.assertEqual(self.st.sound_arps.get(('B', 7)), self.ARP)
        self.st.sound_arps[('B', 7)]['dir'] = 0      # une vraie copie (pas le meme objet)
        self.assertEqual(self.st.sound_arps[('A', 3)]['dir'], 2)
        m.copy_sound(self.st, ('A', 4), ('B', 7))     # son 4 : pas d'Arp
        self.assertNotIn(('B', 7), self.st.sound_arps)
        self.st.dup_src = ('group', 'A')              # DUPLICATE + groupe A + groupe C
        m.duplicate_group(self.st, 'C')
        self.assertEqual(self.st.sound_arps.get(('C', 3)), self.ARP)

    def test_v6s1_erase_group_clears_arps(self):
        self.st.sound_arps[('D', 1)] = dict(self.ARP)
        m.erase_group(self.st, 'D')
        m.erase_group(self.st, 'D')                   # 2e appui : confirme
        self.assertNotIn(('D', 1), self.st.sound_arps)

    def test_v6s1_load_project_replaces_arps(self):
        """Ouvrir un autre projet : les Arps de l'ancien ne restent pas."""
        self.st.project_name = 'EMPTY'
        m.save_project(self.st)
        st2 = m.State()
        st2.sound_arps[('A', 1)] = dict(self.ARP)
        m.load_project(st2, 'EMPTY')
        self.assertEqual(st2.sound_arps, {})
    # ---- 08/12 : chemins relatifs dans le dossier du projet (comme DAW Pulses)
    def _files(self, folder):
        for rel in ('plugins/A-05.fzplugin', 'samples/snare.wav', 'plugins/FX-A-1.fzplugin'):
            (folder / rel).parent.mkdir(parents=True, exist_ok=True)
            (folder / rel).write_text('x')

    def test_paths_relative_on_disk(self):
        folder = m.project_folder('PATHS')
        self._files(folder)
        outside = self.tmp / 'elsewhere' / 'kick.wav'
        outside.parent.mkdir()
        outside.write_text('x')
        self.st.samples[('A', 5)] = str(folder / 'plugins/A-05.fzplugin')
        self.st.samples[('A', 6)] = str(folder / 'samples/snare.wav')
        self.st.samples[('A', 7)] = str(outside)
        self.st.fx['A'][0] = {'file': str(folder / 'plugins/FX-A-1.fzplugin'), 'bypass': False}
        st2, data = self.save_and_load('PATHS')
        snd = data['groups']['A']['sounds']
        self.assertEqual(snd['5']['sample'], 'plugins/A-05.fzplugin')
        self.assertEqual(snd['6']['sample'], 'samples/snare.wav')
        self.assertEqual(snd['7']['sample'], str(outside))
        self.assertEqual(data['groups']['A']['fx'][0]['file'], 'plugins/FX-A-1.fzplugin')
        self.assertFalse(m.project_modified(self.st))  # juste enregistre : pas « modifie »
        self.assertEqual(st2.samples[('A', 5)], str((folder / 'plugins/A-05.fzplugin').resolve()))

    def test_moved_project_finds_its_files(self):
        folder = m.project_folder('MOVEME')
        self._files(folder)
        self.st.samples[('A', 5)] = str(folder / 'plugins/A-05.fzplugin')
        self.st.fx['A'][0] = {'file': str(folder / 'plugins/FX-A-1.fzplugin'), 'bypass': False}
        self.st.project_name = 'MOVEME'
        m.save_project(self.st)
        folder.rename(self.tmp / 'MOVED.fuzzy')
        st2 = m.State()
        m.load_project(st2, 'MOVED')
        new = (self.tmp / 'MOVED.fuzzy').resolve()
        self.assertEqual(st2.samples[('A', 5)], str(new / 'plugins/A-05.fzplugin'))
        self.assertEqual(st2.fx['A'][0]['file'], str(new / 'plugins/FX-A-1.fzplugin'))

    def test_old_absolute_paths_repaired(self):
        """Projet d'avant le 08/12 (chemins complets), enregistre dans TEST.fuzzy puis sorti."""
        self.st.project_name = 'COMPO1'
        m.save_project(self.st)
        folder = m.project_folder('COMPO1')
        (folder / 'plugins').mkdir()
        (folder / 'plugins/B-01.fzplugin').write_text('x')
        data = json.loads((folder / 'project.json').read_text())
        data['groups']['B']['sounds']['1']['sample'] = '/Old/place/TEST.fuzzy/COMPO1.fuzzy/plugins/B-01.fzplugin'
        (folder / 'project.json').write_text(json.dumps(data))
        st2 = m.State()
        m.load_project(st2, 'COMPO1')
        self.assertEqual(st2.samples[('B', 1)], str(folder.resolve() / 'plugins/B-01.fzplugin'))

    def test_copy_project_keeps_own_files(self):
        """FILE > copie (NOM-2) : la copie pointe sur SES fichiers."""
        folder = m.project_folder('ORIG')
        self._files(folder)
        self.st.samples[('A', 5)] = str(folder / 'plugins/A-05.fzplugin')
        self.st.project_name = 'ORIG'
        m.save_project(self.st)
        new = m.copy_project('ORIG')
        st2 = m.State()
        m.load_project(st2, new)
        self.assertEqual(st2.samples[('A', 5)], str((self.tmp / f'{new}.fuzzy').resolve() / 'plugins/A-05.fzplugin'))

    def test_paths_through_link(self):
        """Dossier des projets atteint par un raccourci (sur le Mac : /var -> /private/var)."""
        real = self.tmp / 'real'
        real.mkdir()
        (self.tmp / 'link').symlink_to(real)
        m.PROJECTS_DIR = self.tmp / 'link'
        folder = m.project_folder('LINKED')
        self._files(folder)
        for plugin in (str(folder / 'plugins/A-05.fzplugin'),                 # par le raccourci
                       str((folder / 'plugins/A-05.fzplugin').resolve())):    # chemin deplie
            self.st.samples[('A', 5)] = plugin
            self.st.project_name = 'LINKED'
            m.save_project(self.st)
            data = json.loads((folder / 'project.json').read_text())
            self.assertEqual(data['groups']['A']['sounds']['5']['sample'], 'plugins/A-05.fzplugin', plugin)

    # ---- 08/12 : le pilote garde ce qu'il ne gere pas (projet de DAW Pulses)
    def _app_project(self, name='APP'):
        self.st.project_name = name
        self.st.sound_names[('A', 2)] = 'KEEP ME'
        m.save_project(self.st)
        path = m.project_folder(name) / 'project.json'
        data = json.loads(path.read_text())
        data['multi'] = [{'name': 'Track 1', 'pan': 30, 'clips': [{'file': '/x/take.wav', 'start': 0}]}]   # lot 3 : pan
        data['songs'] = [{'name': 'Song 1', 'blocks': [[0, 4]]}]
        data['song_loop_from'], data['song_loop_to'], data['solo_all'] = 2, 6, True
        data['future_key'] = {'a': 1}
        data['groups']['A']['hue'] = 210
        data['groups']['A']['sounds']['3']['future_sound_key'] = 7
        data['groups']['A']['patterns'][0]['color'] = 'red'
        data['scenes'] = [{'index': 0, 'name': 'INTRO', 'groups': {'A': 0}, 'color': 5},
                          {'index': 1, 'name': 'VERSE', 'groups': {'A': 0}, 'color': 9}]
        path.write_text(json.dumps(data))
        return path

    def test_keeps_app_data_on_resave(self):
        path = self._app_project()
        st2 = m.State()
        m.load_project(st2, 'APP')
        st2.bpm = 133                                # une vraie modification par le pilote
        m.save_project(st2)
        a = json.loads(path.read_text())
        self.assertEqual(a['bpm'], 133)
        self.assertEqual(a['multi'][0]['name'], 'Track 1')
        self.assertEqual(a['multi'][0].get('pan'), 30)               # lot 3 : le pan du Multi est garde
        self.assertEqual(a['songs'][0]['name'], 'Song 1')
        self.assertEqual((a['song_loop_from'], a['song_loop_to'], a['solo_all']), (2, 6, True))
        self.assertEqual(a['future_key'], {'a': 1})
        self.assertEqual(a['groups']['A']['hue'], 210)
        self.assertEqual(a['groups']['A']['sounds']['3']['future_sound_key'], 7)
        self.assertEqual(a['groups']['A']['patterns'][0]['color'], 'red')
        self.assertEqual([sc.get('color') for sc in a['scenes']], [5, 9])

    def test_v6z1_keeps_param_links(self):
        """V6z1 : les liens PARAMS de DAW Pulses (son, effet du groupe, effet du son) restent quand le pilote enregistre."""
        path = self._app_project()
        data = json.loads(path.read_text())
        links = {'plugin': 'Lofi Keys 2', 'links': [[0, 12, 'Cutoff'], [1, 3, 'Wave']]}
        data['groups']['A']['sounds']['3']['param_links'] = links
        data['groups']['A']['fx'] = [{'file': '/x/rev.fzplugin', 'bypass': False, 'param_links': {'plugin': 'Rev', 'links': [[0, 1, 'Mix']]}}, {}, {}, {}]
        data['groups']['A']['sounds']['5']['fx'] = [{}, {'file': '/x/eq.fzplugin', 'bypass': True, 'param_links': {'plugin': 'EQ', 'links': [[0, 0, 'Low']]}}, {}, {}]
        path.write_text(json.dumps(data))
        st2 = m.State()
        m.load_project(st2, 'APP')
        st2.bpm = 133
        m.save_project(st2)
        a = json.loads(path.read_text())
        self.assertEqual(a['groups']['A']['sounds']['3']['param_links'], links)
        self.assertEqual(a['groups']['A']['fx'][0]['param_links']['links'], [[0, 1, 'Mix']])
        self.assertEqual(a['groups']['A']['sounds']['5']['fx'][1]['param_links']['plugin'], 'EQ')
        self.assertTrue(a['groups']['A']['sounds']['5']['fx'][1]['bypass'])

    def test_drums2d_keeps_signature(self):
        """Drums 2d : la signature d'un pattern (cle de l'appli) reste quand le pilote enregistre."""
        path = self._app_project()
        data = json.loads(path.read_text())
        pat = data['groups']['A']['patterns'][0]
        pat['signature'], pat['length'] = '7/8', 14
        path.write_text(json.dumps(data))
        st2 = m.State()
        m.load_project(st2, 'APP')
        st2.bpm = 133
        m.save_project(st2)
        a = {p['index']: p for p in json.loads(path.read_text())['groups']['A']['patterns']}[pat['index']]
        self.assertEqual((a['signature'], a['length']), ('7/8', 14))

    def test_driver_deletions_stay_deleted(self):
        """Ce que le pilote efface (nom d'un son, une scene) ne revient pas du projet lu."""
        path = self._app_project()
        st2 = m.State()
        m.load_project(st2, 'APP')
        st2.sound_names.pop(('A', 2), None)
        st2.scenes[1] = None
        m.save_project(st2)
        a = json.loads(path.read_text())
        self.assertNotIn('name', a['groups']['A']['sounds']['2'])
        self.assertEqual([sc['index'] for sc in a['scenes']], [0])

    def test_new_project_forgets_app_data(self):
        self._app_project()
        st2 = m.State()
        m.load_project(st2, 'APP')
        m.new_project(st2)
        m.save_project(st2)
        a = json.loads((m.project_folder(st2.project_name) / 'project.json').read_text())
        self.assertNotIn('multi', a)
        self.assertNotIn('hue', a['groups']['A'])

    # ---- 08/12 : volume des sons (option A : plugins ; option B : tous les sons)
    def test_sound_volume(self):
        self.st.samples[('A', 5)] = '/x/A-05.fzplugin'
        self.st.samples[('A', 6)] = '/x/snare.wav'
        self.st.sound_vol[('A', 5)] = 50
        self.st.sound_vol[('A', 6)] = 50
        self.st.group_vol['A'] = 50
        m.sync_sound_volumes(self.st, force=True)
        vols = [s for s in m.SOUND.sent if s[0] == '/fuzzy/proto/sound/volume']
        self.assertIn(('/fuzzy/proto/sound/volume', 0, 5, 250), vols)       # plugin
        self.assertIn(('/fuzzy/proto/sound/volume', 0, 6, 250), vols)       # sample aussi
        self.assertIn(('/fuzzy/proto/sound/volume', 0, 7, 500), vols)       # groupe a 50 %
        self.assertFalse(any(s[1] == 1 for s in vols))                       # groupe B a 100 % : rien
        self.assertEqual(m.out_vel(self.st, 'A', 5, 100), 100)               # force de frappe gardee
        self.assertEqual(m.out_vel(self.st, 'A', 6, 100), 100)
        n = len(m.SOUND.sent)
        m.sync_sound_volumes(self.st, force=True)
        self.assertEqual(len(m.SOUND.sent), n)                               # rien ne change : rien envoye
        self.st.sound_vol[('A', 5)] = 0
        self.assertEqual(m.out_vel(self.st, 'A', 5, 100), 0)                 # volume 0 : pas de note
    # ---- lot 2b : PLAY sans rien a jouer
    # ---- lot 7 (09/12) : KEYBOARD / CHORDS gardent le son choisi (meme une batterie de synthese)
    def test_keyboard_keeps_chosen_sound(self):
        self.st.sound = 3                                  # Closed HH (synthese, sans sample)
        press(self.st, 'keyboard')
        self.assertEqual(self.st.right_view, 'keyboard')
        self.assertEqual(self.st.sound, 3)
        self.assertEqual(self.st.melodic_sound(), 3)
        press(self.st, 'pad_mode')
        self.st.sound = 1
        press(self.st, 'chords')
        self.assertEqual(self.st.sound, 1)

    # ---- lot 6 (09/12) : decalage des notes des pads, par groupe, garde dans le projet
    def test_pad_shift_per_group(self):
        st = self.st
        st.group = 'A'
        st.right_view = 'tracker' if hasattr(st, 'right_view') else None
        self.assertFalse(st.melodic())
        press(st, 'nav_next')
        press(st, 'nav_next')
        self.assertEqual(st.pad_shifts['A'], 2)
        m.handle(st, ('button', 'shift', True))
        press(st, 'nav_prev')
        m.handle(st, ('button', 'shift', False))
        self.assertEqual(st.pad_shifts['A'], -10)
        self.assertEqual(st.pad_shifts['B'], 0)
        # son 5 (synthe melodique) suit ; son 1 (grosse caisse de synthese) ne suit pas
        self.assertEqual(m.pad_mode_note(st, 5), m.default_note(5) - 10)
        self.assertEqual(m.pad_mode_note(st, 1), m.default_note(1))
        st.samples[('A', 6)] = '/x/piano.wav'
        self.assertEqual(m.pad_mode_note(st, 6), m.default_note(6))   # sample simple : pas decale
        st.samples[('A', 7)] = '/x/A-07.fzplugin'
        self.assertEqual(m.pad_mode_note(st, 7), m.default_note(7) - 10)
        st.group = 'B'
        self.assertEqual(m.pad_mode_note(st, 5), m.default_note(5))
        st.group = 'A'
        st2, data = self.save_and_load()
        self.assertEqual(data['groups']['A']['pad_shift'], -10)
        self.assertNotIn('pad_shift', data['groups']['B'])
        self.assertEqual(st2.pad_shifts['A'], -10)
        m.new_project(st2)
        self.assertEqual(st2.pad_shifts['A'], 0)

    # ---- lot 6b (09/12) : tonalite par groupe et LINK dans le projet, ecrits par DAW Pulses
    def test_app_keys_and_links(self):
        st = self.st
        st.keys['A'].update(root=7, octave=5, bank_idx=0, type_idx=5)
        st.linked = {'A', 'C'}
        _, data = self.save_and_load()
        d = self.tmp / 'T1.fuzzy' / 'project.json'
        data['groups']['B']['key'] = {'root': 2, 'octave': 3, 'bank_idx': 0, 'type_idx': 0, 'app_scale': -1}
        d.write_text(json.dumps(data))
        st2 = m.State()
        m.load_project(st2, 'T1')
        self.assertEqual(st2.keys['A']['root'], 7)
        self.assertEqual(st2.keys['A']['octave'], 5)
        self.assertEqual(st2.keys['A']['type_idx'], 5)
        self.assertEqual(st2.keys['B']['root'], 2)
        self.assertEqual(st2.linked, {'A', 'C'})
        st2.group = 'A'
        st2.root = 9                                       # groupe lie : C suit
        self.assertEqual(st2.keys['C']['root'], 9)
        self.assertEqual(st2.keys['B']['root'], 2)
        st2.project_name = 'T1'
        m.save_project(st2)
        again = json.loads(d.read_text())
        self.assertEqual(again['linked'], ['A', 'C'])
        self.assertEqual(again['groups']['B']['key'].get('app_scale'), -1)   # gamme perso de l'appli gardee

    def test_play_with_nothing(self):
        for g in m.GROUPS:                            # projet vide (la demo a des notes)
            st_grid = self.st.grids[g]
            for row in st_grid:
                for t in range(len(row)):
                    row[t] = None
        press(self.st, 'play')
        self.assertFalse(self.st.playing)
        self.assertIn('Select something to play', self.st.toast[0])
        self.st.recording = True                      # REC arme : PLAY demarre quand meme
        press(self.st, 'play')
        self.assertTrue(self.st.playing)

    def test_play_with_notes(self):
        press(self.st, 'play')                        # la demo a des notes
        self.assertTrue(self.st.playing)


    # ---- V6s1b : l'Arp par son dans le pilote -------------------------------------------------
    def arp_on(self, g='A', snd=3, **changes):
        cfg = m.arp_cfg(self.st, g, snd)
        cfg['on'] = True
        cfg.update(changes)
        m.arp_store(self.st, g, snd, cfg)

    def clock(self):
        m.time = FakeTime()
        return m.time

    def hits(self):
        """Notes jouees : (son, note, force, groupe, duree ms)."""
        return [(h[1], h[3], h[2], h[4], h[7]) for h in m.SOUND.sent if h[0] == 'hit']

    def run_arp(self, clk, seconds, dt=0.001):
        for _ in range(int(seconds / dt)):
            m.arp_tick(self.st)
            clk.t += dt

    def test_v6s1b_arp_key_read_like_app(self):
        """Cle « arp » lue comme DAW Pulses : vitesse par nom, ancien numero +1, valeurs bornees ;
        ecrite par nom ; revenue au reglage par defaut : la cle disparait."""
        st = self.st
        st.sound_arps[('A', 1)] = {'on': True, 'rate': '1/8T', 'dir': 9, 'octaves': -7, 'count': 40,
                                   'steps': [[0, 500, 2, -99, 9, 50]]}
        cfg = m.arp_cfg(st, 'A', 1)
        self.assertEqual((cfg['rate'], cfg['dir'], cfg['octaves'], cfg['count'], cfg['swing']), (4, 4, -3, 16, 0))
        self.assertEqual(cfg['steps'][0], [0, 200, 2, -24, 4, 50])
        self.assertEqual(cfg['steps'][1], [1, 100, 1, 0, 1, 100])
        st.sound_arps[('A', 2)] = {'on': True, 'rate': 4}            # V6s : ancien numero (1/16) -> +1
        self.assertEqual(m.NR_RATES[m.arp_cfg(st, 'A', 2)['rate']][0], '1/16')
        self.assertEqual(m.arp_cfg(st, 'A', 9)['rate'], 5)          # pas de cle : 1/16
        self.arp_on('A', 3, rate=7)
        self.assertEqual(st.sound_arps[('A', 3)]['rate'], '1/32')
        cfg = m.arp_cfg(st, 'A', 3)
        cfg['on'], cfg['rate'] = False, 5
        m.arp_store(st, 'A', 3, cfg)
        self.assertNotIn(('A', 3), st.sound_arps)

    def test_v6s1b_sequence_like_app(self):
        """Ordre des notes : sens et octaves, comme NoteRepeat::tickArp."""
        cfg = m.arp_cfg(self.st, 'A', 1)
        held = [(64, 100), (60, 90), (67, 80)]
        seq = lambda **c: [n for n, _ in m.arp_sequence({**cfg, **c}, held)]
        self.assertEqual(seq(dir=0), [60, 64, 67])
        self.assertEqual(seq(dir=1), [67, 64, 60])
        self.assertEqual(seq(dir=2), [60, 64, 67, 64])
        self.assertEqual(seq(dir=3), [67, 64, 60, 64])
        self.assertEqual(seq(dir=0, octaves=1), [60, 64, 67, 72, 76, 79])
        self.assertEqual(seq(dir=0, octaves=-1), [48, 52, 55, 60, 64, 67])
        self.assertEqual([v for _, v in m.arp_sequence(cfg, held)], [90, 100, 80])   # chaque note garde sa force

    def test_v6s1b_pad_arpeggio_when_stopped(self):
        """Son avec Arp : le pad ne sonne pas tout de suite en direct ; son arpege joue une note
        par pas (1/16 a 120 BPM = 125 ms), la 1re tout de suite, meme sans Repeat."""
        clk = self.clock()
        st = self.st
        st.bpm = 120
        self.arp_on('A', 3)
        m.live_pad_on(st, 3, 100, m.sound_for(st, 3))
        self.assertEqual(self.hits(), [])                       # rien en direct : l'arpege joue
        self.assertEqual(st.held_play[3][2], [])                # le Repeat n'a rien a rejouer
        self.run_arp(clk, 0.51)
        notes = self.hits()
        self.assertEqual(len(notes), 5)                         # 0, 125, 250, 375, 500 ms
        self.assertTrue(all(h[0] == 3 and h[3] == 0 for h in notes))
        self.assertEqual(notes[0][4], 100)                      # duree : 80 % du pas
        m.live_pad_off(st, 3)
        self.assertFalse(st.arp_runs)
        self.run_arp(clk, 0.5)
        self.assertEqual(len(self.hits()), 5)                   # relache : l'arpege s'arrete

    def test_v6s1b_chord_in_keyboard_mode(self):
        """Chords : les notes de l'accord tenu, une par une, avec le son choisi."""
        clk = self.clock()
        st = self.st
        st.bpm, st.sound, st.right_view = 120, 5, 'chords'
        self.arp_on('A', 5)
        notes = m.sound_for(st, 1)
        self.assertGreater(len(notes), 2)
        m.live_pad_on(st, 1, 100, notes)
        self.run_arp(clk, 0.126 * len(notes))
        played = [h[1] for h in self.hits()][:len(notes)]
        self.assertEqual(played, sorted(n for _, n in notes))

    def test_v6s1b_steps_velocity_ratchet_swing(self):
        """Les 16 pas regles dans l'appli sont joues : pas eteint = silence, force %, transposition,
        ratchet (notes rapides), duree courte, swing (pas pairs en retard)."""
        clk = self.clock()
        st = self.st
        st.bpm = 120
        steps = [[1, 100, 1, 0, 1, 100] for _ in range(16)]
        steps[1] = [0, 100, 1, 0, 1, 100]                       # pas 2 eteint
        steps[2] = [1, 50, 0, 12, 2, 100]                       # pas 3 : 50 %, courte, +12, 2 notes
        self.arp_on('A', 3, count=3, steps=steps)
        m.live_pad_on(st, 3, 100, [(3, 60)])
        self.run_arp(clk, 0.374)                                # pas 1, 2 (silence), 3
        notes = self.hits()
        self.assertEqual([(h[1], h[2]) for h in notes], [(60, 100), (72, 50), (72, 50)])
        self.assertEqual(notes[1][4], 19)                       # courte : 30 % de 62,5 ms
        m.live_pad_off(st, 3)
        m.SOUND.sent.clear()
        self.arp_on('A', 3, count=16, swing=100, steps=[[1, 100, 1, 0, 1, 100]] * 16)
        m.live_pad_on(st, 3, 100, [(3, 60)])
        times, t0 = [], clk.t
        for _ in range(300):
            before = len(self.hits())
            m.arp_tick(st)
            if len(self.hits()) > before:
                times.append(round(clk.t - t0, 3))
            clk.t += 0.001
        self.assertEqual(times, [0.0, 0.188, 0.25])             # 2e pas : 125 + 62,5 ms ; 3e : a l'heure

    def test_v6s1b_two_sounds_and_repeat(self):
        """Deux sons avec Arp : deux arpeges a la fois ; un son sans Arp avec le Repeat : repete,
        le son avec Arp n'est pas repete."""
        clk = self.clock()
        st = self.st
        st.bpm = 120
        self.arp_on('A', 3, rate=3)                             # 1/8
        self.arp_on('A', 4)                                     # 1/16
        st.nr_on = True
        m.live_pad_on(st, 3, 100, [(3, 60)])
        m.live_pad_on(st, 4, 100, [(4, 62)])
        m.live_pad_on(st, 6, 100, [(6, 65)])                    # sans Arp : sonne tout de suite
        self.assertEqual(set(st.arp_runs), {('A', 3), ('A', 4)})
        self.run_arp(clk, 0.501)
        by = {}
        for h in self.hits():
            by[h[0]] = by.get(h[0], 0) + 1
        self.assertEqual((by.get(3), by.get(4), by.get(6)), (3, 5, 1))

    def test_v6s1b_hold(self):
        """HOLD : apres le relachement l'arpege continue ; un nouvel accord remplace les notes ;
        HOLD eteint : les notes relachees s'arretent. HOLD est enregistre dans les reglages."""
        clk = self.clock()
        st = self.st
        st.bpm = 120
        self.arp_on('A', 5)
        st.sound, st.right_view = 5, 'keyboard'
        m.set_arp_hold(st, True)
        m.live_pad_on(st, 1, 100, [(5, 60)])
        m.live_pad_on(st, 2, 100, [(5, 62)])
        m.live_pad_off(st, 1)
        m.live_pad_off(st, 2)
        self.assertIn(('A', 5), st.arp_runs)                    # gardees
        self.run_arp(clk, 0.26)
        self.assertEqual([h[1] for h in self.hits()], [60, 62, 60])
        m.live_pad_on(st, 3, 100, [(5, 64)])                    # nouvel accord : remplace
        self.assertEqual([k for k in st.arp_runs[('A', 5)]['held']], [('pad', 3)])
        m.live_pad_off(st, 3)
        self.assertEqual(json.loads(m.SETTINGS_FILE.read_text())['arp_hold'], True)
        st2 = m.State()
        m.load_settings(st2)
        self.assertTrue(st2.arp_hold)
        m.set_arp_hold(st, False)
        self.assertFalse(st.arp_runs)

    def test_v6s1b_shift_mute_stops_arps_hold_stays(self):
        self.clock()
        st = self.st
        self.arp_on('A', 3)
        m.set_arp_hold(st, True)
        m.live_pad_on(st, 3, 100, [(3, 60)])
        m.live_pad_off(st, 3)
        self.assertTrue(st.arp_runs)
        m.handle(st, ('button', 'shift', True))
        press(st, 'mute')
        m.handle(st, ('button', 'shift', False))
        self.assertFalse(st.arp_runs)
        self.assertTrue(st.arp_hold)

    def test_v6s1b_loop_sp_not_arpeggiated(self):
        st = self.st
        st.env[('A', 3)]['mode'] = 'AUDIO-SP'
        self.arp_on('A', 3)
        self.assertTrue(m.is_loop_sp(st, 'A', 3))
        self.assertIsNone(m.arp_target(st, 'A', [(3, 60)]))

    def test_v6s1b_midi_in_notes_and_pads(self):
        """MIDI IN : mode NOTES (son choisi) et mode PADS : au son avec Arp ; pas de REC direct."""
        import queue
        clk = self.clock()
        st = self.st
        st.bpm, st.sound = 120, 5
        self.arp_on('A', 5)
        ev = queue.Queue()
        st.midi['notes'] = 'NOTES'
        m.midi_in_note(st, ev, 1, 60, 100)
        m.midi_in_note(st, ev, 1, 64, 100)
        self.assertEqual(self.hits(), [])
        self.assertEqual(ev.get()[4], True)                     # evenement : note arpegee
        self.run_arp(clk, 0.26)
        self.assertEqual([h[1] for h in self.hits()], [60, 64, 60])
        m.midi_in_note(st, ev, 1, 60, 0)
        m.midi_in_note(st, ev, 1, 64, 0)
        self.assertFalse(st.arp_runs)
        # mode PADS : note 38 = pad 3 (Pad mode : son 3)
        self.arp_on('A', 3)
        st.midi['notes'] = 'PADS'
        m.midi_in_note(st, ev, 1, 38, 100)
        self.assertIn(('A', 3), st.arp_runs)
        self.assertTrue(st.pad_arp[3])
        m.midi_in_note(st, ev, 1, 38, 0)
        self.assertFalse(st.arp_runs)
        # sans Arp : la note sonne tout de suite, comme avant
        m.SOUND.sent.clear()
        st.midi['notes'] = 'NOTES'
        st.sound = 6
        m.midi_in_note(st, ev, 1, 60, 100)
        self.assertEqual(len(self.hits()), 1)

    def test_v6s1b_arp_to_midi_out(self):
        """Groupe envoye au MIDI OUT : les notes de l'arpege partent vers le synthe externe,
        chacune avec sa duree (MIDI IN -> Arp -> MIDI OUT)."""
        import queue
        clk = self.clock()
        st = self.st
        st.bpm, st.sound = 120, 5
        st.midi['out'] = 'Synth'
        st.midi['out_ch']['A'] = 3
        st.midi['notes'] = 'NOTES'
        self.arp_on('A', 5)
        m.midi_in_note(st, queue.Queue(), 1, 60, 100)
        m.midi_in_note(st, queue.Queue(), 1, 67, 90)
        self.run_arp(clk, 0.26)
        out = [x for x in m.SOUND.sent if x[0] == '/fuzzy/proto/midi/note']
        self.assertEqual(out, [('/fuzzy/proto/midi/note', 3, 60, 100, 100), ('/fuzzy/proto/midi/note', 3, 67, 90, 100),
                               ('/fuzzy/proto/midi/note', 3, 60, 100, 100)])
        self.assertEqual(self.hits(), [])                       # rien au moteur interne

    def test_v6s1b_computer_keys(self):
        """Clavier de l'ordinateur : le Terminal ne donne pas le relachement : la touche compte
        comme tenue pendant sa duree de note (SETTINGS > KEYS)."""
        clk = self.clock()
        st = self.st
        st.bpm, st.sound = 120, 5
        st.pc['keys'], st.pc['length'] = True, 300
        self.arp_on('A', 5)
        key = next(k for k, v in m.PC_LAYOUTS[st.pc['layout']]['notes'].items() if v == 0)
        m.pc_key(st, key)
        self.assertEqual(self.hits(), [])
        self.run_arp(clk, 0.5)
        self.assertEqual(len(self.hits()), 3)                   # 0, 125, 250 ms ; relache a 300 ms
        self.assertFalse(st.arp_runs)

    def test_v6s1b_rec_records_arp_notes_not_the_pad(self):
        """REC en lecture : la frappe du pad n'est pas ecrite ; les notes de l'arpege, si."""
        st = self.st
        self.arp_on('A', 3)
        st.recording = True
        m.live_pad_on(st, 3, 100, [(3, 60)])
        before = [row[:] for row in st.grid]
        m.handle(st, ('pad_on', 3, 100))
        self.assertEqual(st.grid, before)
        calls = []
        orig = m.record
        m.record = lambda *a, **k: calls.append(a[1:3])
        try:
            st.playing = True
            m.arp_play(st, 'A', 3, 60, 100, 100)
        finally:
            m.record = orig
        self.assertEqual(calls, [(3, 60)])

    def test_v6s1b_arp_page_buttons_and_knobs(self):
        """Shift + NOTE REPEAT : page ARP sans allumer le REPEAT ; boutons 1 ARP ON, 2 < REPEAT,
        3 HOLD, 4 ARP > ; encodeurs 1 vitesse, 2 sens, 3 octaves, 7 pas, 8 swing ; images."""
        st = self.st
        st.sound = 3
        m.handle(st, ('button', 'shift', True))
        press(st, 'note_repeat')
        m.handle(st, ('button', 'shift', False))
        self.assertTrue(st.nr_menu)
        self.assertEqual(st.nr_page, 1)
        self.assertFalse(st.nr_on)
        OUT.mkdir(exist_ok=True)
        m.draw_left(st).save(OUT / 'v6s1b_arp_off.png')
        press(st, 'screen_1')
        self.assertTrue(m.arp_cfg(st, 'A', 3)['on'])
        for i, delta in ((1, 30), (2, 40), (3, 40), (7, 30), (8, 40)):
            m.handle(st, ('knob', i, delta))
        cfg = m.arp_cfg(st, 'A', 3)
        self.assertEqual((cfg['rate'], cfg['dir'], cfg['octaves'], cfg['count'], cfg['swing']), (6, 1, 1, 16, 10))
        m.handle(st, ('knob', 7, -90))
        self.assertEqual(m.arp_cfg(st, 'A', 3)['count'], 13)
        self.assertEqual(st.sound_arps[('A', 3)]['rate'], '1/16T')
        press(st, 'screen_3')
        self.assertTrue(st.arp_hold)
        m.draw_left(st).save(OUT / 'v6s1b_arp_on.png')
        press(st, 'screen_2')                                   # < REPEAT
        self.assertEqual(st.nr_page, 0)
        m.draw_left(st).save(OUT / 'v6s1b_repeat_page.png')
        rate = st.nr_rate
        m.handle(st, ('knob', 1, 30))
        self.assertEqual(st.nr_rate, rate + 1)                  # page REPEAT : vitesse du Repeat
        m.handle(st, ('knob', 2, 80))
        self.assertEqual(m.arp_cfg(st, 'A', 3)['dir'], 1)       # rien d'autre
        press(st, 'screen_4')                                   # ARP >
        self.assertEqual(st.nr_page, 1)
        m.handle(st, ('button', 'shift', True))
        press(st, 'note_repeat')                                # Shift + NOTE REPEAT encore : fermer
        m.handle(st, ('button', 'shift', False))
        self.assertFalse(st.nr_menu)
        press(st, 'note_repeat')                                # NOTE REPEAT : en marche ; V6s1d : le son 3
        self.assertEqual((st.nr_on, st.nr_menu, st.nr_page), (True, True, 1))   # a son Arp : page ARP
        press(st, 'screen_2')                                   # < REPEAT
        st.sound = 4                                            # un autre son : la page suit
        press(st, 'screen_4')
        self.assertFalse(m.arp_cfg(st, 'A', 4)['on'])
        m.draw_left(st).save(OUT / 'v6s1b_arp_snd4.png')
        m.draw_right(st).save(OUT / 'v6s1b_right_repeat.png')

    def test_v6s1b_playing_on_bar_grid(self):
        """En lecture : une note par point de grille, seulement quand sa ligne est passee par
        l'horloge (pas de 2e note au meme point, rien en 2e moitie de pas)."""
        clk = self.clock()
        st = self.st
        st.bpm, st.playing = 120, True
        dur = 60 / st.bpm / 4
        st.playhead, st.next_row_time = 5, clk.t + dur          # la ligne 4 commence a l'instant
        self.arp_on('A', 3)
        m.live_pad_on(st, 3, 100, [(3, 60)])
        m.arp_tick(st)
        m.arp_tick(st)
        self.assertEqual(len(self.hits()), 1)
        clk.t += dur * 0.6                                      # 2e moitie du pas : rien
        m.arp_tick(st)
        self.assertEqual(len(self.hits()), 1)
        st.playhead, st.next_row_time = 6, clk.t + dur          # ligne suivante
        m.arp_tick(st)
        self.assertEqual(len(self.hits()), 2)

    # ---- V6s1c : page STEPS, RANDOM, annuler / refaire, repere ARP -----------------------------
    def open_steps(self, snd=3):
        st = self.st
        st.sound = snd
        m.handle(st, ('button', 'shift', True))
        press(st, 'note_repeat')
        m.handle(st, ('button', 'shift', False))
        press(st, 'screen_4')                                   # STEPS >
        self.assertEqual(st.nr_page, 2)

    def test_v6s1c_steps_page_pads(self):
        """Page STEPS : un pad tape choisit le pas et l'allume / l'eteint ; tenu + encodeur : on
        regle sans inverser ; les pads ne jouent pas et n'enregistrent rien ; images."""
        st = self.st
        self.arp_on('A', 3)
        self.open_steps(3)
        st.recording = True
        before = [row[:] for row in st.grid]
        self.assertEqual(m.sound_for(st, 5), [])                # le lecteur ne joue rien
        m.handle(st, ('pad_on', 5, 100))
        m.handle(st, ('pad_off', 5, 0))
        self.assertEqual(st.nr_step, 4)
        self.assertEqual(m.arp_cfg(st, 'A', 3)['steps'][4][0], 0)   # pas 5 eteint
        self.assertEqual(st.grid, before)                       # rien d'enregistre
        self.assertEqual(st.sound, 3)                           # le son choisi ne change pas
        m.handle(st, ('pad_on', 7, 100))
        m.handle(st, ('knob', 1, 30))                           # force +5 %
        m.handle(st, ('knob', 2, 40))                           # duree +1 (liee)
        m.handle(st, ('knob', 3, -40))                          # transpo -1
        m.handle(st, ('knob', 4, 40))                           # ratchet 2
        m.handle(st, ('knob', 5, -30))                          # chance -5 %
        m.handle(st, ('pad_off', 7, 0))
        self.assertEqual(m.arp_cfg(st, 'A', 3)['steps'][6], [1, 105, 2, -1, 2, 95])   # reste allume
        for _ in range(60):                                     # bornes
            m.handle(st, ('knob', 1, 30))
            m.handle(st, ('knob', 2, 40))
        step = m.arp_cfg(st, 'A', 3)['steps'][6]
        self.assertEqual((step[1], step[2]), (200, 2))
        m.handle(st, ('knob', 7, -30 * 6))                      # encodeur 7 : nombre de pas (-6)
        self.assertEqual(m.arp_cfg(st, 'A', 3)['count'], 10)
        OUT.mkdir(exist_ok=True)
        m.draw_left(st).save(OUT / 'v6s1c_steps.png')
        frame = m.led_frame(st)                                 # voyants : pas choisi vif, eteint 0
        dim, bright = m.hue_pair(st.group_hue['A'])
        self.assertEqual(frame, m.pad_led_frame({p: bright if p == 7 else 0 if p in (5,) or p > 10 else dim
                                                 for p in range(1, 17)}))
        press(st, 'screen_2')                                   # < ARP
        self.assertEqual(st.nr_page, 1)

    def test_v6s1c_random_like_app(self):
        """RANDOM : pas 1 joue, au moins la moitie des pas, transpositions dans la gamme du groupe,
        valeurs dans les bornes ; vitesse, sens, octaves et nombre de pas ne changent pas."""
        import random as rnd
        st = self.st
        degrees = {d % 12 for d in st.scale()[1]}
        trans = m.arp_scale_transposes(st)
        self.assertTrue(trans and all(d % 12 in degrees and d != 0 and -12 <= d <= 12 for d in trans))
        for seed in range(40):
            cfg = m.arp_cfg(st, 'A', 3)
            cfg.update(count=8, rate=2, dir=3, octaves=1)
            m.arp_randomize(cfg, trans, rnd.Random(seed))
            steps = cfg['steps']
            self.assertEqual(steps[0][0], 1)
            self.assertGreaterEqual(sum(steps[k][0] for k in range(8)), 4)
            for on, vel, length, tr, ratchet, chance in steps:
                self.assertTrue(10 <= vel <= 200 and 0 <= length <= 2 and 1 <= ratchet <= 4 and 0 <= chance <= 100)
                self.assertTrue(tr == 0 or tr in trans)
            self.assertEqual((cfg['count'], cfg['rate'], cfg['dir'], cfg['octaves']), (8, 2, 3, 1))
        self.arp_on('A', 3)
        self.open_steps(3)
        press(self.st, 'screen_4')                              # RANDOM
        self.assertNotEqual(self.st.sound_arps[('A', 3)]['steps'], [[1, 100, 1, 0, 1, 100]] * 16)
        self.assertTrue(self.st.sound_arps[('A', 3)]['on'])

    def test_v6s1c_undo_redo(self):
        """Shift + pad 1 / 2 (pages ARP et STEPS) : annuler / refaire RANDOM, un pas, l'Arp allume ;
        des tours d'encodeur rapproches = une seule etape."""
        clk = self.clock()
        st = self.st
        self.open_steps(3)
        press(st, 'screen_2')                                   # page ARP
        press(st, 'screen_1')                                   # ARP ON (etape 1)
        self.assertTrue(m.arp_cfg(st, 'A', 3)['on'])
        clk.t += 2
        for _ in range(3):                                      # 3 crans rapproches (etape 2)
            m.handle(st, ('knob', 2, 40))
            clk.t += 0.1
        self.assertEqual(m.arp_cfg(st, 'A', 3)['dir'], 3)
        clk.t += 2
        press(st, 'screen_4')                                   # STEPS
        press(st, 'screen_4')                                   # RANDOM (etape 3)
        randomized = st.sound_arps[('A', 3)]
        shift_pad = lambda pad: (m.handle(st, ('button', 'shift', True)), m.handle(st, ('pad_on', pad, 100)),
                                 m.handle(st, ('pad_off', pad, 0)), m.handle(st, ('button', 'shift', False)))
        shift_pad(1)
        self.assertEqual(m.arp_cfg(st, 'A', 3)['steps'], [[1, 100, 1, 0, 1, 100]] * 16)
        self.assertEqual(m.arp_cfg(st, 'A', 3)['dir'], 3)
        shift_pad(1)
        self.assertEqual(m.arp_cfg(st, 'A', 3)['dir'], 0)       # les 3 crans d'un coup
        shift_pad(1)
        self.assertNotIn(('A', 3), st.sound_arps)               # Arp eteint, cle partie
        shift_pad(2)
        shift_pad(2)
        shift_pad(2)
        self.assertEqual(st.sound_arps[('A', 3)], randomized)
        self.assertEqual(st.nr_step_held, None)                 # Shift + pad n'a pas touche aux pas

    def test_v6s1c_arp_marker(self):
        """Repere ARP sur la case du son (ecran gauche, Pad mode)."""
        st = self.st
        plain = m.draw_left(st)
        self.arp_on('A', 6)
        marked = m.draw_left(st)
        OUT.mkdir(exist_ok=True)
        marked.save(OUT / 'v6s1c_marker.png')
        from PIL import ImageChops
        box = ImageChops.difference(plain.convert('RGB'), marked.convert('RGB')).getbbox()
        self.assertIsNotNone(box)
        x, y = 8 + 1 * 117, 34 + 2 * 34                         # pad 6 : 2e colonne, 3e ligne
        self.assertTrue(x < box[0] and box[2] <= x + 111 and y <= box[1] and box[3] <= y + 29, box)

    # ---- V6s1d : NOTE REPEAT ouvre la page ARP ; Pad mode : le son choisi reste -----------------
    def test_v6s1d_note_repeat_opens_arp_page(self):
        """Son choisi avec Arp : NOTE REPEAT allume le Repeat et ouvre la page ARP (aussi a la
        reouverture apres LOCK) ; sans Arp : page REPEAT, comme avant."""
        st = self.st
        st.sound = 4
        press(st, 'note_repeat')
        self.assertEqual((st.nr_on, st.nr_menu, st.nr_page), (True, True, 0))
        press(st, 'note_repeat')                                # 2e appui : arret
        self.assertFalse(st.nr_on)
        self.arp_on('A', 4)
        press(st, 'note_repeat')
        self.assertEqual((st.nr_on, st.nr_menu, st.nr_page), (True, True, 1))
        press(st, 'screen_2')                                   # < REPEAT
        self.assertEqual(st.nr_page, 0)
        press(st, 'lock')                                       # LOCK : menu ferme, il tourne
        self.assertFalse(st.nr_menu)
        press(st, 'note_repeat')                                # rouvrir : page ARP
        self.assertEqual((st.nr_on, st.nr_menu, st.nr_page), (True, True, 1))

    def test_v6s1d_pad_mode_keeps_chosen_sound(self):
        """Pad mode, page ARP ouverte : un pad joue son son sans changer le son choisi ;
        SELECT + pad change le son (sans jouer) ; SELECT allume ; page fermee : comme avant."""
        st = self.st
        self.arp_on('A', 3)
        st.sound = 3
        m.handle(st, ('button', 'shift', True))
        press(st, 'note_repeat')                                # page ARP du son 3
        m.handle(st, ('button', 'shift', False))
        self.assertEqual(st.nr_page, 1)
        notes = m.sound_for(st, 5)
        self.assertEqual(notes, [(5, m.pad_mode_note(st, 5))])  # le pad 5 joue le son 5
        m.live_pad_on(st, 5, 100, notes)
        m.handle(st, ('pad_on', 5, 100))
        m.live_pad_off(st, 5)
        m.handle(st, ('pad_off', 5, 0))
        self.assertEqual([h[1] for h in m.SOUND.sent if h[0] == 'hit'], [5])
        self.assertEqual(st.sound, 3)                           # le son choisi reste
        self.assertNotEqual(m.button_frame(st)[1 + m.BUTTON_SLOTS['select']], 0)   # SELECT allume
        m.handle(st, ('button', 'select', True))
        self.assertEqual(m.sound_for(st, 6), [])                # SELECT + pad : ne joue pas
        m.handle(st, ('pad_on', 6, 100))
        m.handle(st, ('pad_off', 6, 0))
        m.handle(st, ('button', 'select', False))
        self.assertEqual(st.sound, 6)                           # ... et choisit le son 6
        m.handle(st, ('button', 'shift', True))
        press(st, 'note_repeat')                                # fermer la page
        m.handle(st, ('button', 'shift', False))
        self.assertFalse(st.nr_menu)
        m.handle(st, ('pad_on', 7, 100))
        m.handle(st, ('pad_off', 7, 0))
        self.assertEqual(st.sound, 7)                           # page fermee : comme avant

    # ---- V6s1e : PICK + pad (choisir un pas sans l'inverser), SELECT + pad sur la page STEPS -----
    def test_v6s1e_pick_keeps_step_and_hold(self):
        """Page STEPS, HOLD : bouton 1 (PICK) tenu + pad : le pas est choisi sans etre eteint, et
        l'arpege tenu garde tous ses pas ; pad seul : allume / eteint, comme avant ; images."""
        clk = self.clock()
        st = self.st
        st.bpm, st.sound, st.right_view = 120, 5, 'keyboard'
        self.arp_on('A', 5, count=4)
        m.set_arp_hold(st, True)
        for p in (1, 3):
            m.live_pad_on(st, p, 100, m.sound_for(st, p))
            m.handle(st, ('pad_on', p, 100))
        for p in (1, 3):
            m.live_pad_off(st, p)
            m.handle(st, ('pad_off', p, 0))
        self.open_steps(5)
        m.handle(st, ('button', 'screen_1', True))              # PICK tenu
        self.assertNotEqual(m.button_frame(st)[1 + m.BUTTON_SLOTS['screen_1']], 0)
        OUT.mkdir(exist_ok=True)
        m.draw_left(st).save(OUT / 'v6s1e_pick.png')
        m.handle(st, ('pad_on', 2, 100))
        m.handle(st, ('pad_off', 2, 0))
        m.handle(st, ('button', 'screen_1', False))
        self.assertEqual(st.nr_step, 1)                         # pas 2 choisi
        self.assertEqual(m.arp_cfg(st, 'A', 5)['steps'][1][0], 1)   # ... et toujours allume
        m.SOUND.sent.clear()
        self.run_arp(clk, 1.0)
        self.assertEqual(len(self.hits()), 8)                   # 8 pas en 1 s : aucun trou
        m.handle(st, ('knob', 1, 30))                           # les encodeurs reglent le pas 2
        self.assertEqual(m.arp_cfg(st, 'A', 5)['steps'][1][1], 105)
        m.handle(st, ('pad_on', 2, 100))                        # pad seul : eteint, comme avant
        m.handle(st, ('pad_off', 2, 0))
        self.assertEqual(m.arp_cfg(st, 'A', 5)['steps'][1][0], 0)

    def test_v6s1e_select_pad_on_steps_page(self):
        """Page STEPS : SELECT + pad choisit le son (la page suit), sans toucher aux pas ; SELECT allume."""
        st = self.st
        self.arp_on('A', 3)
        self.open_steps(3)
        self.assertNotEqual(m.button_frame(st)[1 + m.BUTTON_SLOTS['select']], 0)
        steps = m.arp_cfg(st, 'A', 3)['steps']
        m.handle(st, ('button', 'select', True))
        self.assertEqual(m.sound_for(st, 6), [])
        m.handle(st, ('pad_on', 6, 100))
        m.handle(st, ('pad_off', 6, 0))
        m.handle(st, ('button', 'select', False))
        self.assertEqual(st.sound, 6)
        self.assertEqual(m.arp_cfg(st, 'A', 3)['steps'], steps)
        self.assertEqual(st.nr_page, 2)

    def test_v6s1e_ratchet_bar_is_solid(self):
        """Page STEPS : un pas avec ratchet garde une barre pleine (avant : des traits noirs la
        coupaient en petits rectangles) ; le ratchet s'ecrit « x2 » ; image."""
        st = self.st
        st.sound = 3
        steps = [[1, 100, 1, 0, 1, 100] for _ in range(16)]
        steps[1][4], steps[2][4], steps[3] = 2, 3, [1, 20, 1, 0, 4, 100]   # pas 4 : barre courte
        self.arp_on('A', 3, count=8, steps=steps)
        st.nr_menu, st.nr_page, st.nr_step = True, 2, 15
        img = m.draw_left(st).convert('RGB')
        OUT.mkdir(exist_ok=True)
        img.save(OUT / 'v6s1e_ratchet.png')
        acc = m.group_rgb(st)
        top, h = 58, 78
        for k in (1, 2):                                        # bord gauche de la barre : rouge du haut en bas
            x, bh = k * 30 + 2 + 4, h * 100 // 200
            col = [img.getpixel((x, y)) for y in range(top + h - bh, top + h)]
            self.assertTrue(all(c == tuple(acc) for c in col), f'pas {k + 1} : barre coupee')

    # ---- V6s1f : HOLD vaut aussi pour le Repeat ------------------------------------------------
    def rep_hits(self, clk, seconds):
        m.SOUND.sent.clear()
        for _ in range(int(seconds * 1000)):
            m.repeat_tick(self.st)
            m.arp_tick(self.st)
            clk.t += 0.001
        return [h[1] for h in m.SOUND.sent if h[0] == 'hit']

    def pad_tap(self, pad, down=True, up=True):
        st = self.st
        if down:
            m.live_pad_on(st, pad, 100, m.sound_for(st, pad))
            m.handle(st, ('pad_on', pad, 100))
        if up:
            m.live_pad_off(st, pad)
            m.handle(st, ('pad_off', pad, 0))

    def test_v6s1f_hold_keeps_repeat(self):
        """Repeat + HOLD : un pad relache continue de se repeter ; une frappe sans pad tenu remplace ;
        deux pads tenus ensemble sont gardes ensemble ; HOLD eteint, NOTE REPEAT arrete, Shift + MUTE :
        arret ; sans HOLD : arret au relachement (comme avant)."""
        clk = self.clock()
        st = self.st
        st.bpm = 120
        press(st, 'note_repeat')                                # Repeat en marche (page REPEAT)
        self.pad_tap(5, up=False)
        self.pad_tap(5, down=False)
        self.assertEqual(self.rep_hits(clk, 0.5), [])           # sans HOLD : arret, comme avant
        m.set_arp_hold(st, True)
        self.pad_tap(5)
        self.assertEqual(set(self.rep_hits(clk, 0.5)), {5})      # relache : se repete encore
        self.pad_tap(6)                                         # aucun pad tenu : remplace
        self.assertEqual(set(self.rep_hits(clk, 0.5)), {6})
        self.pad_tap(7, up=False)                               # 7 et 8 tenus ensemble
        self.pad_tap(8, up=False)
        self.pad_tap(7, down=False)
        self.pad_tap(8, down=False)
        self.assertEqual(set(self.rep_hits(clk, 0.5)), {7, 8})
        m.set_arp_hold(st, False)                               # HOLD eteint : arret
        self.assertEqual(self.rep_hits(clk, 0.5), [])
        m.set_arp_hold(st, True)
        self.pad_tap(9)
        m.handle(st, ('button', 'shift', True))                 # Shift + MUTE : arret
        press(st, 'mute')
        m.handle(st, ('button', 'shift', False))
        self.assertEqual(self.rep_hits(clk, 0.5), [])
        self.assertTrue(st.arp_hold)
        self.pad_tap(10)
        press(st, 'note_repeat')                                # NOTE REPEAT : arret
        self.assertFalse(st.nr_on)
        self.assertEqual(self.rep_hits(clk, 0.5), [])
        self.assertFalse(st.rep_hold)

    def test_v6s1f_hold_repeat_and_arp_sound(self):
        """Repeat + HOLD avec un son a Arp : l'arpege est garde par son coureur, pas par le Repeat."""
        clk = self.clock()
        st = self.st
        st.bpm = 120
        self.arp_on('A', 3)
        press(st, 'note_repeat')
        m.set_arp_hold(st, True)
        self.pad_tap(3)
        self.assertNotIn(3, st.rep_hold)
        self.assertIn(('A', 3), st.arp_runs)
        self.assertTrue(self.rep_hits(clk, 0.5))

    # ---- V6s1g : fonctions Shift affichees sur les pads ; alignements de Shift + pad -----------
    def test_v6s1g_shift_labels_by_mode(self):
        """Etiquettes selon le mode ; Shift tenu : sur l'ecran gauche, a la place du repere ARP ;
        relache : le repere revient ; images."""
        st = self.st
        lab = m.shift_labels(st)                                # Pad mode, a l'arret
        self.assertEqual((lab[1], lab[2], lab[5], lab[9], lab[11], lab[13], lab[16]),
                         ('UNDO', 'REDO', 'QUANT', 'CLEAR', 'COPY', '-1 ST', '+1 OCT'))
        self.assertNotIn(10, lab)
        st.playing = True
        self.assertEqual(m.shift_labels(st)[13], 'PADS -1')     # pilote : Pad mode en lecture
        st.playing = False
        st.right_view = 'keyboard'
        self.assertEqual([m.shift_labels(st)[p] for p in (13, 14, 15, 16)], ['ROOT -', 'ROOT +', 'OCT -', 'OCT +'])
        st.right_view = 'tracker'
        st.step_mode = True
        self.assertEqual((m.shift_labels(st)[3], m.shift_labels(st)[7]), ('UNDO', 'TRACK'))
        st.step_mode = False
        st.nr_menu, st.nr_page = True, 2
        self.assertEqual(m.shift_labels(st), {1: 'UNDO', 2: 'REDO', 3: 'UNDO', 4: 'REDO'})
        st.nr_menu, st.nr_page = False, 0
        st.pattern_mode = True                                  # V6u1 : PATTERN a maintenant ses etiquettes
        self.assertEqual(m.shift_labels(st)[9], 'CLEAR')
        st.pattern_mode = False
        self.arp_on('A', 3)
        plain = m.draw_left(st).convert('RGB')
        m.handle(st, ('button', 'shift', True))
        shifted = m.draw_left(st).convert('RGB')
        OUT.mkdir(exist_ok=True)
        shifted.save(OUT / 'v6s1g_shift_pad_mode.png')
        st.right_view = 'keyboard'
        m.draw_left(st).save(OUT / 'v6s1g_shift_keyboard.png')
        st.right_view = 'tracker'
        m.handle(st, ('button', 'shift', False))
        self.assertEqual(list(m.draw_left(st).convert('RGB').getdata()), list(plain.getdata()))   # ARP revient
        self.assertNotEqual(list(shifted.getdata()), list(plain.getdata()))

    def test_v6s1g_shift_pad_alignments(self):
        """Shift + pad 10 : rien ; pages ARP / STEPS : 3 / 4 = annuler / refaire l'Arp, les autres
        rien ; Keyboard sans tracker : Shift + pad 9 = CLEAR de la piste (comme l'appli), plus
        d'effacement par Shift + pad 1-12."""
        st = self.st
        st.grid[st.cursor][9] = (60, 100)
        m.handle(st, ('button', 'shift', True))
        m.handle(st, ('pad_on', 10, 100))
        m.handle(st, ('pad_off', 10, 0))
        m.handle(st, ('button', 'shift', False))
        self.assertEqual(st.grid[st.cursor][9], (60, 100))      # pad 10 : la note reste
        self.open_steps(3)
        press(st, 'screen_4')                                   # RANDOM (une etape d'annulation)
        changed = st.sound_arps[('A', 3)]
        m.handle(st, ('button', 'shift', True))
        for pad in (6, 7, 12):                                  # les autres Shift + pad : rien
            m.handle(st, ('pad_on', pad, 100))
            m.handle(st, ('pad_off', pad, 0))
        self.assertEqual(st.sound_arps[('A', 3)], changed)
        m.handle(st, ('pad_on', 3, 100))                        # 3 : annuler
        m.handle(st, ('pad_off', 3, 0))
        self.assertNotIn(('A', 3), st.sound_arps)
        m.handle(st, ('pad_on', 4, 100))                        # 4 : refaire
        m.handle(st, ('pad_off', 4, 0))
        self.assertEqual(st.sound_arps[('A', 3)], changed)
        m.handle(st, ('button', 'shift', False))
        st.nr_menu, st.nr_page = False, 0
        st.right_view, st.sound = 'keyboard', 5
        self.assertFalse(m.kb_tracker(st) or st.tracker16)
        st.grid[st.cursor][4] = (64, 100)
        m.handle(st, ('button', 'shift', True))
        m.handle(st, ('pad_on', 11, 100))                       # Shift + pad 11 : COPY (ne modifie rien)
        m.handle(st, ('pad_off', 11, 0))
        self.assertEqual(st.grid[st.cursor][4], (64, 100))      # avant : Shift + pad 5-12 effacait la note
        m.handle(st, ('pad_on', 9, 100))                        # Shift + pad 9 : CLEAR de la piste 5
        m.handle(st, ('pad_off', 9, 0))
        m.handle(st, ('button', 'shift', False))
        self.assertIsNone(st.grid[st.cursor][4])

    # ---- V6t : effets par scene -------------------------------------------------------------
    def two_scenes(self):
        """Scene 1 : pattern 1 de A ; scene 2 : pattern 2 de A, effets A coupes, MASTER ON."""
        st = self.st
        st.patterns['A'][1] = m.new_pattern(16)
        st.scenes[0] = {g: None for g in m.GROUPS}
        st.scenes[0]['A'] = 0
        st.scenes[1] = {g: None for g in m.GROUPS}
        st.scenes[1]['A'] = 1
        st.scene_fx[1] = {'A': True, 'MASTER': False}

    def test_v6y7_scene_grid_4d(self):
        """V6y7 : SCENE GRID au 4D : tourner = scene sous le cadre (ni choisie ni lancee, 1a),
        clic = choisir puis ses patterns ; tourner / haut / bas / encodeurs = pattern, clic = entre,
        2e clic = sort (2a) ; gauche / droite = groupe, arret a H (3b) ; haut du 1er = scenes ;
        scene verrouillee : essai LIVE ; le 4D et les encodeurs ne font rien d'autre."""
        st = self.st
        self.two_scenes()
        for k in (0, 2, 5):
            st.patterns['B'][k] = m.new_pattern(16)
        st.patterns['H'] = [None] * m.PAT_SLOTS     # H : aucun pattern
        press(st, 'scene')
        press(st, 'screen_7')                        # GRID
        self.assertTrue(st.scene_grid)
        self.assertEqual((st.grid_level, st.grid_cur), ('scene', 0))
        m.handle(st, ('jog', 1))                     # S02 sous le cadre
        self.assertEqual(st.grid_cur, 1)
        self.assertEqual(st.grid_scene, 0)           # pas choisie
        self.assertIsNone(st.scene_current)          # pas lancee
        m.handle(st, ('jog', 17))                    # S19 : banque 2
        self.assertEqual((st.grid_cur, st.scene_bank), (18, 1))
        press(st, 'nav_left')
        self.assertEqual(st.grid_cur, 17)
        m.handle(st, ('jog', -17))                   # S01
        press(st, 'nav_right')                       # S02
        texts = self.drawn_texts(m.draw_left, st)
        self.assertIn('TURN: scene  CLICK: choose', texts)
        m.draw_left(st).save(OUT / 'v6y7_grid_scenes_left.png')
        press(st, 'nav_click')                       # S02 choisie
        self.assertEqual((st.grid_scene, st.grid_level), (1, 'pattern'))
        self.assertIsNone(st.scene_current)
        self.assertEqual(m.grid_slot_of(st, 'A'), 1) # le cadre part du pattern de la scene
        press(st, 'nav_right')                       # groupe B
        self.assertEqual(st.group, 'B')
        self.assertEqual(m.grid_slot_of(st, 'B'), 0) # B libre dans S02 : 1er pattern
        m.handle(st, ('jog', 1))
        self.assertEqual(m.grid_slot_of(st, 'B'), 2)
        press(st, 'nav_down')
        self.assertEqual(m.grid_slot_of(st, 'B'), 5)
        press(st, 'nav_down')                        # dernier : reste
        self.assertEqual(m.grid_slot_of(st, 'B'), 5)
        press(st, 'nav_click')                       # B pattern 6 entre dans S02
        self.assertEqual(st.scenes[1]['B'], 5)
        m.draw_left(st).save(OUT / 'v6y7_grid_patterns_left.png')
        m.draw_right(st).save(OUT / 'v6y7_grid_patterns_right.png')
        self.assertIn('TURN/ENC: pattern  CLICK: in/out', self.drawn_texts(m.draw_left, st))
        press(st, 'nav_click')                       # 2e clic : sort (groupe muet)
        self.assertEqual(st.scenes[1]['B'], m.OFF)
        press(st, 'nav_click')
        self.assertEqual(st.scenes[1]['B'], 5)
        for _ in range(10):                          # arret a H (3b)
            press(st, 'nav_right')
        self.assertEqual(st.group, 'H')
        self.assertIsNone(m.grid_slot_of(st, 'H'))
        m.draw_right(st).save(OUT / 'v6y7_grid_empty_column_right.png')
        press(st, 'nav_click')                       # aucun pattern : message, rien ne change
        self.assertEqual(st.toast[0], 'Group H: no pattern')
        m.handle(st, ('knob', 2, 40))                # encodeur 2 = colonne B
        self.assertEqual(st.group, 'B')
        self.assertEqual(m.grid_slot_of(st, 'B'), 5) # deja au dernier
        m.handle(st, ('knob', 2, -80))
        self.assertEqual(m.grid_slot_of(st, 'B'), 0)
        m.handle(st, ('knob', 1, 40))                # encodeur 1 = colonne A
        self.assertEqual((st.group, m.grid_slot_of(st, 'A')), ('A', 1))
        self.assertEqual(st.scene_bank, 0)           # l'encodeur 1 ne change plus la banque ici
        press(st, 'nav_up')                          # A : pas le 1er (0 et 1 existent)
        self.assertEqual((st.grid_level, m.grid_slot_of(st, 'A')), ('pattern', 0))
        press(st, 'nav_up')                          # 1er : retour aux scenes, cadre sur S02
        self.assertEqual((st.grid_level, st.grid_cur), ('scene', 1))
        st.scene_locked.add(1)                       # verrouillee : essai LIVE, scene inchangee
        press(st, 'nav_click')
        press(st, 'nav_right')
        before = dict(st.scenes[1])
        press(st, 'nav_click')
        self.assertEqual(st.scenes[1], before)
        self.assertIn('locked', st.toast[0])
        press(st, 'scene')                           # hors grille : le 4D retrouve son role
        self.assertFalse(m.grid_nav_on(st))

    def test_v6y6_scene_lock_gesture(self):
        """V6y6 : mode SCENE, Shift + pad 16 verrouille / deverrouille la scene en cours (message,
        legende LOCK / UNLOCK, LOCK sur l'ecran) ; verrouillee : SELECT + pad refuse ; enregistre."""
        st = self.st
        self.two_scenes()
        press(st, 'scene')
        st.scene_current = 0
        self.assertEqual(m.shift_labels(st)[16], 'LOCK')
        self.shift_pad(16)
        self.assertIn(0, st.scene_locked)
        self.assertEqual(st.toast[0], 'S01 locked')
        self.assertEqual(m.shift_labels(st)[16], 'UNLOCK')
        self.assertIn('S01 LOCK', self.drawn_texts(m.draw_left, st))
        m.handle(st, ('button', 'shift', True))
        m.draw_left(st).save(OUT / 'v6y6_scene_locked_shift.png')
        m.handle(st, ('button', 'shift', False))
        before = dict(st.scenes[0])
        st.pat_index['A'] = 1
        m.handle(st, ('button', 'select', True))
        m.handle(st, ('pad_on', 1, 100))
        m.handle(st, ('pad_off', 1))
        m.handle(st, ('button', 'select', False))
        self.assertEqual(st.scenes[0], before)       # verrouillee : pas remplacee
        st2, data = self.save_and_load('LOCK1')
        self.assertIn(0, st2.scene_locked)
        self.assertTrue(data['scenes'][0].get('locked'))
        st.scene_current = 0
        self.shift_pad(16)
        self.assertNotIn(0, st.scene_locked)
        self.assertEqual(st.toast[0], 'S01 unlocked')
        st2, data = self.save_and_load('LOCK2')
        self.assertNotIn(0, st2.scene_locked)
        self.assertNotIn('locked', data['scenes'][0])
        st.scene_current = 5                          # scene vide : rien
        self.shift_pad(16)
        self.assertNotIn(5, st.scene_locked)
        self.assertEqual(st.toast[0], 'S06 is empty')

    def test_v6t_scene_fx_project(self):
        """Cle « fx » de la scene (format de l'appli) : lue, ecrite, gardee ; sans reglage : pas de cle."""
        self.two_scenes()
        st2, data = self.save_and_load('FXS')
        by = {sc['index']: sc for sc in data['scenes']}
        self.assertEqual(by[1]['fx'], {'A': 'off', 'MASTER': 'on'})
        self.assertNotIn('fx', by[0])
        self.assertEqual(st2.scene_fx[1], {'A': True, 'MASTER': False})
        self.assertIsNone(st2.scene_fx[0])
        path = self.tmp / 'FXS.fuzzy' / 'project.json'             # projet de l'appli : cle inconnue filtree
        data['scenes'][1]['fx'] = {'B': 'off', 'ZZ': 'off', 'C': 'maybe'}
        path.write_text(json.dumps(data))
        st3 = m.State()
        m.load_project(st3, 'FXS')
        self.assertEqual(st3.scene_fx[1], {'B': True})

    def test_v6t_scene_fx_applied_when_stopped(self):
        """A l'arret : la scene lancee regle tout de suite les boutons FX ; sans reglage : rien ne change."""
        self.two_scenes()
        st = self.st
        st.fx_off['B'] = True
        m.launch_scene(st, 1)
        self.assertTrue(st.fx_off['A'])
        self.assertFalse(st.fx_off['MASTER'])
        self.assertTrue(st.fx_off['B'])                          # voie non reglee : inchangee
        st.fx_off['A'] = False
        m.launch_scene(st, 0)                                    # scene sans reglage
        self.assertFalse(st.fx_off['A'])

    def test_v6t_scene_fx_applied_when_patterns_start(self):
        """En lecture : pas avant que les patterns de la scene partent (fin du pattern en cours)."""
        clk = self.clock()
        self.two_scenes()
        st = self.st
        st.bpm = 120
        st.playing, st.next_row_time = True, clk.t
        m.launch_scene(st, 0)
        for _ in range(300):                                     # quelques lignes
            m.tick(st)
            clk.t += 0.01
        m.launch_scene(st, 1)                                    # en attente de la fin du pattern
        self.assertTrue(st.pat_queue)
        self.assertFalse(st.fx_off['A'])
        applied_at = None
        for _ in range(400):                                     # 16 lignes a 120 BPM = 2 s
            m.tick(st)
            if st.fx_off['A'] and applied_at is None:
                applied_at = (bool(st.pat_queue), st.pat_index['A'])
            clk.t += 0.01
        self.assertEqual(applied_at, (False, 1))                 # applique quand le pattern 2 part

    def test_v6t_scene_fx_song_and_copy(self):
        """Morceau : chaque entree applique sa scene ; copier / coller / dupliquer / effacer une scene :
        ses effets suivent ; repere FX a l'ecran."""
        self.two_scenes()
        st = self.st
        st.arrangement = [{'scene': 1, 'repeats': 1}]
        st.arr_pos = 0
        m.arr_start_entry(st)
        self.assertTrue(st.fx_off['A'])
        st.scene_current = 1                                     # copier S2, coller dans S5
        m.scene_function(st, 11)
        st.scene_current = 4
        st.scenes[4] = {g: None for g in m.GROUPS}
        m.scene_function(st, 12)
        self.assertEqual(st.scene_fx[4], {'A': True, 'MASTER': False})
        st.scene_current = 1                                     # DUPLICATE + pad 8 : S2 -> S8
        st.held.add('duplicate')
        m.scene_pad(st, 8)
        st.held.discard('duplicate')
        self.assertEqual(st.scene_fx[7], {'A': True, 'MASTER': False})
        st.held.add('erase')                                     # ERASE + pad 8
        m.scene_pad(st, 8)
        st.held.discard('erase')
        self.assertIsNone(st.scene_fx[7])
        st.scene_mode = True
        OUT.mkdir(exist_ok=True)
        m.draw_left(st).save(OUT / 'v6t_scenes.png')

    def test_v6t1_scene_fx_each_effect(self):
        """V6t1 : « A.2 » = 2e effet du groupe A : lu, ecrit, applique au demarrage de la scene
        (bypass) ; emplacement vide ignore ; autres effets et voies inchanges ; cle invalide filtree."""
        self.two_scenes()
        st = self.st
        st.fx['A'][0] = {'file': 'Reverb.fzplugin', 'bypass': False}
        st.fx['A'][1] = {'file': 'Delay.fzplugin', 'bypass': False}
        st.scene_fx[1] = {'A.2': True, 'A.3': True, 'MASTER.1': False}   # A.3 : vide
        st2, data = self.save_and_load('FX1')
        by = {sc['index']: sc for sc in data['scenes']}
        self.assertEqual(by[1]['fx'], {'A.2': 'off', 'A.3': 'off', 'MASTER.1': 'on'})
        self.assertEqual(st2.scene_fx[1], {'A.2': True, 'A.3': True, 'MASTER.1': False})
        m.launch_scene(st, 1)                                    # a l'arret : tout de suite
        self.assertTrue(st.fx['A'][1]['bypass'])                 # le delay passe en bypass
        self.assertFalse(st.fx['A'][0]['bypass'])                # la reverb reste
        self.assertIsNone(st.fx['A'][2])                         # emplacement vide : rien
        self.assertFalse(st.fx_off['A'])                         # bouton FX de A : inchange
        self.assertEqual(m.read_scene_fx({'A.5': 'off', 'Z.1': 'on', 'B.1': 'off', 'B.': 'off'}), {'B.1': True})

    # ---- V6t2 : page SCENE FX sur la Maschine (mode SCENE, bouton 6)
    def sfx_setup(self):
        """Deux scenes ; effets sur A (reverb, delay), C (comp) et MASTER (limiter) ; mode SCENE, scene 2 choisie."""
        self.two_scenes()
        st = self.st
        for name in ('Reverb', 'Delay', 'Comp', 'Limiter'):
            (self.tmp / f'{name}.fzplugin').write_text(f'<plugin name="{name}"/>')
        plug = lambda n: {'file': str(self.tmp / f'{n}.fzplugin'), 'bypass': False}
        st.fx['A'][0], st.fx['A'][1] = plug('Reverb'), plug('Delay')
        st.fx['C'][2] = plug('Comp')
        st.fx['MASTER'][0] = plug('Limiter')
        st.scene_fx[1] = None
        press(st, 'scene')
        st.scene_current = 1
        return st

    def test_v6t2_scene_fx_page_open_close(self):
        """Bouton 6 : ouvre / ferme la page (bouton allume) ; sans scene ou scene vide : message, pas de page ;
        GRID, NAME et SCENE la ferment."""
        st = self.sfx_setup()
        self.assertEqual(m.sfx_voices(st), ['A', 'C', 'MASTER'])
        lit = lambda b: m.button_frame(st)[1 + m.BUTTON_SLOTS[b]]
        self.assertEqual(lit('screen_5'), 0)                     # TAKE : seulement dans la page
        self.assertEqual(lit('screen_6'), m.SCREEN_IDLE)
        press(st, 'screen_6')
        self.assertTrue(st.scene_fx_page)
        self.assertEqual(lit('screen_6'), m.SCREEN_ACTIVE)
        self.assertEqual(lit('screen_5'), m.SCREEN_IDLE)
        press(st, 'screen_6')
        self.assertFalse(st.scene_fx_page)
        st.scene_current = None
        press(st, 'screen_6')
        self.assertFalse(st.scene_fx_page)
        self.assertEqual(st.toast[0], 'Choose a scene first')
        st.scene_current = 5                                     # scene vide
        press(st, 'screen_6')
        self.assertFalse(st.scene_fx_page)
        st.scene_current = 1
        for b in ('screen_7', 'screen_8', 'scene'):              # GRID, NAME, SCENE : fermee
            press(st, 'screen_6')
            self.assertTrue(st.scene_fx_page, b)
            press(st, b)
            self.assertFalse(st.scene_fx_page, b)
            if b == 'screen_7':
                press(st, 'screen_7')                            # grille refermee
            if b == 'screen_8':
                press(st, 'screen_8')                            # nom referme
        self.assertFalse(st.scene_mode)

    def test_v6t2_scene_fx_edit_with_4d(self):
        """4D pousse : voie / case ; 4D tourne : — -> ON -> OFF -> — ; emplacement vide : rien ;
        le reglage s'enregistre (meme cle que l'appli) et s'applique au demarrage de la scene."""
        st = self.sfx_setup()
        press(st, 'screen_6')
        m.handle(st, ('jog', 1))                                 # A, bouton FX : ON
        self.assertEqual(st.scene_fx[1], {'A': False})
        m.handle(st, ('jog', 1))                                 # OFF
        self.assertEqual(st.scene_fx[1], {'A': True})
        press(st, 'nav_right'); press(st, 'nav_right')           # A, effet 2 (delay)
        m.handle(st, ('jog', -1))                                # en arriere : — -> OFF
        self.assertEqual(st.scene_fx[1], {'A': True, 'A.2': True})
        self.assertIn('Delay: OFF', st.toast[0])
        press(st, 'nav_right')                                   # A, effet 3 : vide
        m.handle(st, ('jog', 1))
        self.assertEqual(st.toast[0], 'No effect here')
        self.assertNotIn('A.3', st.scene_fx[1])
        for _ in range(5):
            press(st, 'nav_down')                                # tout en bas : MASTER (pas plus loin)
        self.assertEqual(st.sfx_row, 2)
        for _ in range(9):
            press(st, 'nav_left')
        self.assertEqual(st.sfx_col, 0)
        press(st, 'nav_right')
        m.handle(st, ('jog', 1))                                 # MASTER, effet 1 : ON
        self.assertEqual(st.scene_fx[1], {'A': True, 'A.2': True, 'MASTER.1': False})
        m.handle(st, ('jog', 2))                                 # ON -> OFF -> — : la cle part
        self.assertEqual(st.scene_fx[1], {'A': True, 'A.2': True})
        st.fx['MASTER'][0]['bypass'] = True
        st2, data = self.save_and_load('SFX')
        by = {sc['index']: sc for sc in data['scenes']}
        self.assertEqual(by[1]['fx'], {'A': 'off', 'A.2': 'off'})
        m.launch_scene(st, 1)                                    # a l'arret : tout de suite
        self.assertTrue(st.fx_off['A'])
        self.assertTrue(st.fx['A'][1]['bypass'])
        self.assertFalse(st.fx['A'][0]['bypass'])                # reverb : la scene n'y touche pas
        self.assertTrue(st.fx['MASTER'][0]['bypass'])            # master : inchange
        press(st, 'nav_up'); press(st, 'nav_up'); press(st, 'nav_left')   # retour : A, bouton FX
        m.handle(st, ('jog', 2))                                 # OFF -> — -> ON (2 crans)
        self.assertFalse(st.scene_fx[1]['A'])

    def test_v6t2_scene_fx_take_and_clear(self):
        """5 TAKE : etat actuel du Mixer (bouton FX et chaque effet charge) ; Shift + 5 : ALL — ;
        les autres cles de la scene restent ; scene verrouillee : rien ne change."""
        st = self.sfx_setup()
        st.scene_fx[1] = {'B': True}                             # voie sans effet : gardee
        st.fx_off['C'] = True
        st.fx['A'][1]['bypass'] = True
        press(st, 'screen_5')                                    # page fermee : 5 ne fait rien
        self.assertEqual(st.scene_fx[1], {'B': True})
        press(st, 'screen_6')
        press(st, 'screen_5')
        self.assertEqual(st.scene_fx[1], {'B': True, 'A': False, 'A.1': False, 'A.2': True,
                                          'C': True, 'C.3': False, 'MASTER': False, 'MASTER.1': False})
        m.handle(st, ('button', 'shift', True))
        press(st, 'screen_5')                                    # ALL —
        m.handle(st, ('button', 'shift', False))
        self.assertIsNone(st.scene_fx[1])
        self.assertTrue(st.scene_fx_page)
        st.scene_locked.add(1)                                   # verrouillee
        press(st, 'screen_5')
        m.handle(st, ('jog', 1))
        self.assertIsNone(st.scene_fx[1])
        self.assertEqual(st.toast[0], 'S02 is locked')
        press(st, 'screen_6'); press(st, 'screen_6')             # on peut quand meme la regarder
        self.assertTrue(st.scene_fx_page)

    def test_v6t2_scene_fx_page_image(self):
        """Image de la page : repere FX sur la scene, scene choisie qui change : la page suit."""
        st = self.sfx_setup()
        st.scene_fx[1] = {'A': True, 'A.2': False, 'MASTER.1': True}
        st.scene_names[1] = 'DROP'
        press(st, 'screen_6')
        press(st, 'nav_right'); press(st, 'nav_right')
        st.toast = ('', 0)
        img = m.draw_right(st)
        img.save(OUT / 'v6t2_scene_fx_page.png')
        m.draw_left(st).save(OUT / 'v6t2_scene_fx_left.png')
        self.assertEqual(img.size, (m.W, m.H))
        m.handle(st, ('button', 'shift', True))
        m.draw_right(st).save(OUT / 'v6t2_scene_fx_shift.png')
        m.handle(st, ('button', 'shift', False))
        for g in 'BDEFGH':                                       # beaucoup de voies : la page defile
            st.fx[g][0] = {'file': str(self.tmp / 'Comp.fzplugin'), 'bypass': False}
        for _ in range(8):
            press(st, 'nav_down')
        m.draw_right(st).save(OUT / 'v6t2_scene_fx_scroll.png')
        st.scene_current = 0                                     # autre scene choisie : la page la montre
        self.assertEqual(m.sfx_voices(st)[st.sfx_row], 'MASTER')
        st.sfx_col = 0
        m.handle(st, ('jog', 1))                                 # MASTER, bouton FX : ON, dans la scene 1
        self.assertEqual(st.scene_fx[0], {'MASTER': False})
        self.assertEqual(st.scene_fx[1], {'A': True, 'A.2': False, 'MASTER.1': True})


    # ---- V6u : FX tails (SETTINGS > AUDIO, encodeur 8)
    def test_v6u_fx_tails_setting(self):
        """FX tails : Ring out au depart ; encodeur 8 = Cut, envoye tout de suite (sans redemarrer la carte
        son) ; enregistre (YES) dans fuzzy_settings.json ; NO = retour ; renvoye au (re)demarrage du moteur."""
        st = self.st
        self.assertTrue(st.audio['fx_tails'])
        press(st, 'settings')
        st.set_tab = 'AUDIO'
        m.SOUND.sent.clear()
        m.handle(st, ('knob', 8, 40))                            # encodeur 8
        self.assertFalse(st.audio['fx_tails'])
        self.assertIn(('/fuzzy/proto/fx/tails', 0), m.SOUND.sent)
        self.assertFalse(any(x[0] == '/fuzzy/proto/audio/set' for x in m.SOUND.sent))
        m.draw_right(st).save(OUT / 'v6u_settings_audio_right.png')
        press(st, 'settings'); press(st, 'screen_5')             # fermer : YES
        data = json.loads(m.SETTINGS_FILE.read_text())
        self.assertFalse(data['audio']['fx_tails'])
        st2 = m.State()
        m.load_settings(st2)
        self.assertFalse(st2.audio['fx_tails'])
        press(st, 'settings')                                    # rouvrir, Ring out, puis NO
        st.set_tab = 'AUDIO'
        m.handle(st, ('knob', 8, 40))
        self.assertTrue(st.audio['fx_tails'])
        m.SOUND.sent.clear()
        press(st, 'settings'); press(st, 'screen_6')             # NO : retour a Cut
        self.assertFalse(st.audio['fx_tails'])
        self.assertIn(('/fuzzy/proto/fx/tails', 0), m.SOUND.sent)
        self.assertFalse(any(x[0] == '/fuzzy/proto/audio/set' for x in m.SOUND.sent))
        m.SOUND.sent.clear()
        m.engine_sync(st, False)                                 # moteur (re)demarre
        self.assertIn(('/fuzzy/proto/fx/tails', 0), m.SOUND.sent)


    # ---- V6u1 : petites corrections
    def test_v6u1_shift_mute_stops_loop_sp(self):
        """Shift + MUTE : les boucles Loop SP s'arretent aussi (comme l'appli) : plus de pad qui clignote,
        et la frappe suivante relancera la boucle (au lieu de l'arreter)."""
        st = self.st
        st.env[('A', 3)]['mode'] = 'AUDIO-SP'
        st.sp_latched[('A', 3, 60)] = 60                         # comme le lecteur des pads a la 1re frappe
        m.SOUND.sent.clear()
        m.handle(st, ('button', 'shift', True))
        press(st, 'mute')
        m.handle(st, ('button', 'shift', False))
        self.assertEqual(st.sp_latched, {})

    def test_v6y9_loop_marks_and_green_pads(self):
        """V6y9 : ecran gauche : LOOP (bleu) / SP (vert, vif s'il tourne) dans la case du pad, a
        gauche de ARP ; pad Loop SP en marche : clignote en vert (avant : couleur du groupe)."""
        st = self.st
        from mk3_probe import pad_slot
        st.loops[('A', 2)] = {'on': True, 'start': 0.0, 'end': 1.0}
        st.loops[('A', 3)] = {'on': True, 'start': 0.0, 'end': 1.0, 'sp': True}
        st.loops[('A', 4)] = {'on': True, 'start': 0.0, 'end': 1.0, 'sp': True}
        for k in (2, 3, 4):
            st.env[('A', k)]['mode'] = 'ADSR'
        st.sound_arps[('A', 3)] = {'on': True}
        st.sp_latched[('A', 4, 60)] = 60             # la boucle du pad 4 tourne
        self.assertEqual([m.loop_kind(st, 'A', k) for k in (1, 2, 3, 4)], ['', 'LOOP', 'SP', 'SP'])
        st.env[('A', 2)]['mode'] = 'ONE-SHOT'        # One-shot : pas de boucle
        self.assertEqual(m.loop_kind(st, 'A', 2), '')
        st.env[('A', 2)]['mode'] = 'ADSR'
        self.assertEqual(m.loop_kind(st, 'B', 2), '')   # autre groupe : rien
        texts = self.drawn_texts(m.draw_left, st)
        self.assertEqual(texts.count('SP'), 2)
        self.assertIn('LOOP', texts)
        self.assertIn('ARP', texts)
        m.draw_left(st).save(OUT / 'v6y9_left_loops.png')
        green = m.hue_pair(m.LOOP_SP_HUE)
        frame = m.led_frame(st)
        self.assertIn(frame[1 + pad_slot(4)], green)            # vert (doux ou vif selon le moment)
        self.assertNotIn(frame[1 + pad_slot(3)], green)         # Loop SP a l'arret : couleur du groupe
        st.sp_latched.clear()
        self.assertNotIn(m.led_frame(st)[1 + pad_slot(4)], green)

    def test_v6u1_shift_labels_pattern_scene(self):
        """Modes PATTERN et SCENE, Shift tenu : la fonction des pads en haut a droite des cases ;
        7, 8, 10 (PATTERN) et tout sauf 9, 11, 12 (SCENE) : rien ; images."""
        st = self.st
        press(st, 'pattern')
        self.assertTrue(st.pattern_mode)
        lab = m.shift_labels(st)
        self.assertEqual(sorted(lab), [1, 2, 3, 4, 5, 6, 9, 11, 12, 13, 14, 15, 16])
        self.assertEqual((lab[1], lab[2], lab[5], lab[6], lab[9], lab[11], lab[12], lab[13], lab[16]),
                         ('UNDO', 'REDO', 'QUANT', 'Q 50%', 'CLEAR', 'COPY', 'PASTE', '-1 ST', '+1 OCT'))
        plain = m.draw_left(st).convert('RGB')
        m.handle(st, ('button', 'shift', True))
        shifted = m.draw_left(st).convert('RGB')
        shifted.save(OUT / 'v6u1_shift_patterns.png')
        self.assertNotEqual(list(shifted.getdata()), list(plain.getdata()))
        m.handle(st, ('button', 'shift', False))
        self.assertEqual(list(m.draw_left(st).convert('RGB').getdata()), list(plain.getdata()))
        press(st, 'pattern')
        self.two_scenes()
        st.scene_locked.add(1)
        st.scene_fx[1] = {'A': True}
        press(st, 'scene')
        st.scene_current = 1
        self.assertEqual(m.shift_labels(st), {9: 'CLEAR', 11: 'COPY', 12: 'PASTE', 16: 'UNLOCK'})   # V6y6 : + 16
        m.handle(st, ('button', 'shift', True))
        m.draw_left(st).save(OUT / 'v6u1_shift_scenes.png')
        m.handle(st, ('button', 'shift', False))


    # ---- V6v : navigateur de samples (BROWSER)
    def browser_setup(self):
        """Racines du navigateur dans le dossier temporaire ; horloge a la main."""
        root = self.tmp / 'roots'
        app, kits, music = root / 'app samples', root / 'kits', root / 'Music'
        for d in (app / 'Drums' / 'Kicks', app / 'Bass', kits / 'Kit1', music):
            d.mkdir(parents=True)
        for f in ('b_snare.wav', 'A_kick.WAV', 'notes.txt', '.hidden.wav'):
            (app / f).write_bytes(b'RIFF')
        (app / 'Drums' / 'Kicks' / 'k1.aif').write_bytes(b'FORM')
        (kits / 'Kit1' / '01.wav').write_bytes(b'RIFF')
        saved = (m.KIT_DIRS, m.BROWSER_MUSIC, m.APP_PLIST_DIR, m.APP_CONF_FILE, m.time,
                 m.VOLUME_DIRS, m.volume_is_mount)
        def restore():
            (m.KIT_DIRS, m.BROWSER_MUSIC, m.APP_PLIST_DIR, m.APP_CONF_FILE, m.time,
             m.VOLUME_DIRS, m.volume_is_mount) = saved
        self.addCleanup(restore)
        m.KIT_DIRS = (kits, root / 'missing Fuzzy Kits')
        m.BROWSER_MUSIC = music
        m.VOLUME_DIRS = (root / 'Volumes', root / 'media')     # V6v3 : pas les disques de l'ordinateur
        m.volume_is_mount = lambda p: False
        m.APP_PLIST_DIR = root / 'Preferences'
        m.APP_CONF_FILE = root / 'config' / 'DAW Pulses.conf'
        m.APP_CONF_FILE.parent.mkdir(parents=True)
        m.APP_CONF_FILE.write_text('[general]\nsamplesDir=' + str(app) + '\n')
        m.time = FakeTime()
        return app

    def browser_names(self):
        return [n for n, _p, _d in self.st.br_items]

    def br_wait(self, seconds):
        m.time.t += seconds
        m.browser_tick(self.st)

    def test_v6v_browser_open_close_and_modes(self):
        st = self.browser_setup() and self.st
        press(st, 'pattern')
        st.nr_menu = st.events_mode = True
        press(st, 'browser')
        self.assertTrue(st.br_open)
        self.assertFalse(st.pattern_mode or st.events_mode or st.nr_menu)
        self.assertEqual(m.button_frame(st)[1 + m.BUTTON_SLOTS['browser']], m.BTN_BRIGHT)
        self.assertEqual(m.button_frame(st)[1 + m.BUTTON_SLOTS['screen_5']], m.SCREEN_ACTIVE)   # PREHEAR
        press(st, 'browser')
        for b in ('pattern', 'scene', 'file', 'plug_in', 'mixer', 'arranger', 'events'):
            press(st, 'browser')
            self.assertTrue(st.br_open, b)
            press(st, b)
            self.assertFalse(st.br_open, b)
            press(st, b)                              # referme le mode
        press(st, 'browser')
        press(st, 'browser')                          # 2e appui : ferme
        self.assertFalse(st.br_open)
        self.assertEqual(m.button_frame(st)[1 + m.BUTTON_SLOTS['browser']], m.BTN_DIM)
        st.settings = True                            # SETTINGS ouvert : BROWSER ignore
        press(st, 'browser')
        self.assertFalse(st.br_open)

    def test_v6v_browser_roots_list_enter_back(self):
        app = self.browser_setup()
        st = self.st
        (self.tmp / 'SONG01.fuzzy' / 'samples').mkdir(parents=True)
        press(st, 'browser')
        self.assertIsNone(st.br_dir)
        self.assertEqual(self.browser_names(), ['Samples Folder (DAW Pulses)', 'Project samples (SONG01)',
                                                'Test kits', 'Music'])     # Fuzzy Kits absent
        m.handle(st, ('button', 'nav_right', True))  # entrer dans le Samples Folder
        self.assertEqual(st.br_dir, app)
        self.assertEqual(self.browser_names(), ['Bass', 'Drums', 'A_kick.WAV', 'b_snare.wav'])
        m.handle(st, ('jog', 1))
        press(st, 'nav_click')                        # clic : entrer dans Drums
        self.assertEqual(st.br_dir, app / 'Drums')
        press(st, 'nav_right')
        self.assertEqual(self.browser_names(), ['k1.aif'])
        press(st, 'nav_left')
        self.assertEqual((st.br_dir, self.browser_names()[st.br_sel]), (app / 'Drums', 'Kicks'))
        press(st, 'nav_left')
        self.assertEqual((st.br_dir, self.browser_names()[st.br_sel]), (app, 'Drums'))
        press(st, 'nav_left')                         # depuis la racine : liste des racines
        self.assertIsNone(st.br_dir)
        self.assertEqual(st.br_sel, 0)
        m.handle(st, ('knob', 5, 40))                 # encodeur 5 : choisir
        self.assertEqual(st.br_sel, 1)
        press(st, 'nav_down')
        press(st, 'nav_up')
        self.assertEqual(st.br_sel, 1)
        st.br_dir = app / 'b_snare.wav'               # dossier illisible : message
        m.browser_list(st)
        self.assertEqual((st.br_items, st.br_error), ([], 'Cannot read this folder (macOS rights?)'))
        # macOS : Samples Folder lu dans le plist de DAW Pulses
        m.APP_CONF_FILE.unlink()
        self.assertIsNone(m.app_samples_dir())
        import plistlib
        m.APP_PLIST_DIR.mkdir()
        with (m.APP_PLIST_DIR / 'com.fuzzy-turtle-software.DAW Pulses.plist').open('wb') as fh:
            plistlib.dump({'general.samplesDir': str(app / 'Bass')}, fh)
        self.assertEqual(m.app_samples_dir(), app / 'Bass')

    def browser_at_snare(self):
        """Navigateur ouvert dans le Samples Folder, sur b_snare.wav (essai en attente)."""
        app = self.browser_setup()
        st = self.st
        press(st, 'browser')
        press(st, 'nav_right')
        m.handle(st, ('jog', 3))                      # Bass, Drums, A_kick, b_snare
        self.assertEqual(self.browser_names()[st.br_sel], 'b_snare.wav')
        return app

    def test_v6v_browser_prehear_load_cancel(self):
        app = self.browser_at_snare()
        st, snd = self.st, m.SOUND
        st.env[('A', 1)]['mode'] = 'ADSR'
        self.br_wait(0.2)                             # trop tot : rien
        self.assertNotIn(('A', 1), st.samples)
        self.br_wait(0.06)                            # 0,26 s : l'essai est pose
        self.assertEqual(st.samples[('A', 1)], str(app / 'b_snare.wav'))
        self.assertEqual(st.br_trial, {('A', 1): ''})
        self.assertEqual(snd.count('hit'), 0)
        self.br_wait(0.13)                            # puis joue une fois, volume 10 % (V6v2)
        hits = [h for h in snd.sent if h[0] == 'hit']
        self.assertEqual(len(hits), 1)
        self.assertEqual(hits[0][1:4], (1, 13, m.default_note(1)))
        self.br_wait(1.0)
        self.assertEqual(snd.count('hit'), 1)
        m.handle(st, ('jog', -1))                     # A_kick.WAV
        self.br_wait(0.3)
        press(st, 'screen_6')                         # LOAD
        self.assertEqual(st.samples[('A', 1)], str(app / 'A_kick.WAV'))
        self.assertEqual(st.br_trial, {})
        self.assertEqual(st.env[('A', 1)]['mode'], 'ADSR')    # mode du son inchange
        self.assertTrue(st.br_open)                   # reste ouvert
        m.handle(st, ('jog', 1))                      # essai de la snare, puis CANCEL
        self.br_wait(0.3)
        self.assertEqual(st.samples[('A', 1)], str(app / 'b_snare.wav'))
        press(st, 'screen_7')
        self.assertFalse(st.br_open)
        self.assertEqual(st.samples[('A', 1)], str(app / 'A_kick.WAV'))   # celui de LOAD
        self.assertEqual(snd.sent[-2][:4], ('/fuzzy/proto/sample', 0, 1, str(app / 'A_kick.WAV')))
        st.samples.pop(('A', 1))                      # BROWSER ferme comme CANCEL
        press(st, 'browser')                          # rouvre dans le dernier dossier
        self.assertEqual(st.br_dir, app)
        m.handle(st, ('jog', 3))
        self.br_wait(0.3)
        self.assertIn(('A', 1), st.samples)
        press(st, 'browser')
        self.assertNotIn(('A', 1), st.samples)

    def test_v6v_browser_target_change_restores(self):
        app = self.browser_at_snare()
        st = self.st
        st.samples[('A', 1)] = '/old/kick.wav'
        self.br_wait(0.3)
        self.assertEqual(st.samples[('A', 1)], str(app / 'b_snare.wav'))
        m.handle(st, ('pad_on', 2, 100))              # Pad mode : le pad 2 devient le son vise
        m.handle(st, ('pad_off', 2))
        self.assertEqual(st.br_target, ('A', 2))
        self.assertEqual(st.samples[('A', 1)], '/old/kick.wav')
        self.assertNotIn(('A', 2), st.samples)        # pas d'essai automatique sur le nouveau son
        m.handle(st, ('jog', -1))
        m.handle(st, ('jog', 1))
        self.br_wait(0.3)
        self.assertIn(('A', 2), st.samples)
        st.group = 'B'                                # autre groupe : l'essai est remis aussi
        m.browser_tick(st)
        self.assertNotIn(('A', 2), st.samples)
        self.assertEqual(st.br_target, ('B', 2))
        st.group = 'A'                                # Keyboard : SELECT + pad change le son vise
        press(st, 'keyboard')
        m.handle(st, ('button', 'select', True))
        m.handle(st, ('pad_on', 5, 100))
        m.handle(st, ('button', 'select', False))
        self.assertEqual(st.br_target, ('A', 5))

    def test_v6v_browser_prehear_off_and_volume(self):
        self.browser_at_snare()
        st, snd = self.st, m.SOUND
        press(st, 'screen_5')                         # PREHEAR arrete : rien avant LOAD
        self.assertFalse(st.prehear)
        self.assertEqual(m.button_frame(st)[1 + m.BUTTON_SLOTS['screen_5']], m.SCREEN_IDLE)
        self.br_wait(0.5)
        self.assertEqual((st.samples, snd.count('hit')), ({}, 0))
        press(st, 'screen_5')
        m.handle(st, ('knob', 6, -40))                # volume 0 = muet (10 % au depart)
        self.assertEqual(st.prehear_vol, 0)
        m.handle(st, ('jog', -1))
        self.br_wait(0.5)
        self.assertEqual((st.samples, snd.count('hit')), ({}, 0))
        m.handle(st, ('knob', 6, 40))
        m.handle(st, ('knob', 6, 40))
        self.assertEqual(st.prehear_vol, 20)
        m.handle(st, ('jog', 1))
        self.br_wait(0.3)
        self.br_wait(0.2)
        self.assertEqual([h[2] for h in snd.sent if h[0] == 'hit'], [25])    # 20 % de 127
        for _ in range(12):
            m.handle(st, ('knob', 6, 40))
        self.assertEqual(st.prehear_vol, 100)

    def test_v6v_browser_settings_kept(self):
        self.browser_at_snare()
        st = self.st
        press(st, 'nav_left')
        press(st, 'nav_down')
        press(st, 'nav_right')                        # Project samples absent : Test kits
        self.assertEqual(st.br_dir, m.KIT_DIRS[0])
        press(st, 'screen_5')
        m.handle(st, ('knob', 6, 40))
        press(st, 'screen_7')
        data = json.loads(m.SETTINGS_FILE.read_text())
        self.assertEqual(data['browser'], {'dir': str(m.KIT_DIRS[0]), 'prehear': False, 'prehear_vol': 20,
                                           'pins': []})       # V6v3 : favoris
        st2 = m.State()
        m.load_settings(st2)
        self.assertEqual((st2.prehear, st2.prehear_vol), (False, 20))
        m.browser_open(st2)
        self.assertEqual((st2.br_dir, [n for n, _p, _d in st2.br_items]), (m.KIT_DIRS[0], ['Kit1']))
        st2.br_open = False
        st2.br_last_dir = str(self.tmp)               # dossier hors des racines : liste des racines
        m.browser_open(st2)
        self.assertIsNone(st2.br_dir)

    def test_v6v_browser_plugin_pad_and_muted(self):
        app = self.browser_at_snare()
        st, snd = self.st, m.SOUND
        st.samples[('A', 1)] = '/proj/plugins/A-01.fzplugin'
        self.br_wait(0.3)                             # pas d'essai sur un plugin (rechargement long)
        self.assertEqual(st.samples[('A', 1)], '/proj/plugins/A-01.fzplugin')
        self.assertEqual(st.toast[0], 'Plugin on this pad: LOAD to replace')
        press(st, 'screen_6')                         # LOAD le remplace
        self.assertEqual(st.samples[('A', 1)], str(app / 'b_snare.wav'))
        st.sound_muted.add(('A', 1))                  # son coupe : message, pas de note
        m.handle(st, ('jog', -1))
        self.br_wait(0.3)
        self.br_wait(0.2)
        self.assertEqual(snd.count('hit'), 0)
        self.assertEqual(st.toast[0], 'Sound muted: no prehear')

    def test_v6v_browser_shift_file_saves_without_trial(self):
        app = self.browser_at_snare()
        st = self.st
        st.samples[('A', 1)] = str(app / 'A_kick.WAV')
        self.br_wait(0.3)
        st.project_name = 'BR1'
        m.handle(st, ('button', 'shift', True))
        press(st, 'file')
        m.handle(st, ('button', 'shift', False))
        self.assertTrue(st.br_open)                   # le navigateur reste ouvert, l'essai aussi
        self.assertEqual(st.samples[('A', 1)], str(app / 'b_snare.wav'))
        st2 = m.State()
        m.load_project(st2, 'BR1')
        self.assertEqual(st2.samples[('A', 1)], str(app / 'A_kick.WAV'))

    def test_v6v_browser_images(self):
        self.browser_at_snare()
        st = self.st
        st.samples[('A', 3)] = '/x/Snare 808.wav'
        self.br_wait(0.3)
        left, right = m.draw_left(st), m.draw_right(st)
        left.save(OUT / 'v6v_browser_left.png')
        right.save(OUT / 'v6v_browser_right.png')
        press(st, 'screen_5')
        off = m.draw_right(st)
        self.assertNotEqual(list(off.getdata()), list(right.getdata()))   # legende PREHEAR eteinte
        press(st, 'nav_left')
        m.draw_right(st).save(OUT / 'v6v_browser_roots.png')
        home = m.Path.home()                          # chemin affiche : ~ au debut seulement
        st.br_dir, st.br_items = home / 'Music' / 'rooty', []
        self.assertIn('~/Music/rooty', [t for t in self.drawn_texts(m.draw_right, st)])

    def drawn_texts(self, draw, st):
        texts = []
        real = m.ImageDraw.ImageDraw.text
        def spy(d, xy, text, *a, **k):
            texts.append(text)
            return real(d, xy, text, *a, **k)
        m.ImageDraw.ImageDraw.text = spy
        try:
            draw(st)
        finally:
            m.ImageDraw.ImageDraw.text = real
        return texts

    def test_v6v2_prehear_default_and_cut(self):
        """V6v2 : pre-ecoute a 10 % au depart ; la pre-ecoute qui joue encore est coupee quand on change
        de fichier, de son vise, de groupe, avec CANCEL et BROWSER ; LOAD ne coupe rien."""
        self.assertEqual(m.State().prehear_vol, 10)
        self.browser_at_snare()
        st, snd = self.st, m.SOUND
        cut = lambda g, s: ('/fuzzy/proto/cut', s, m.GROUPS.index(g))
        def play():                                   # essai + note de pre-ecoute
            self.br_wait(0.3)
            self.br_wait(0.2)
        m.handle(st, ('jog', -1))                     # rien ne joue encore : pas de cut
        self.assertEqual(snd.count('/fuzzy/proto/cut'), 0)
        play()
        self.assertEqual(snd.count('hit'), 1)
        m.handle(st, ('jog', 1))                      # autre fichier : coupe tout de suite
        self.assertEqual(snd.sent[-1], cut('A', 1))
        play()
        m.handle(st, ('knob', 5, -40))                # encodeur 5 aussi
        self.assertEqual(snd.sent[-1], cut('A', 1))
        play()
        press(st, 'nav_down')                         # 4D bas aussi
        self.assertEqual(snd.sent[-1], cut('A', 1))
        press(st, 'nav_up')
        play()
        n = snd.count('/fuzzy/proto/cut')
        press(st, 'screen_6')                         # LOAD : rien de coupe
        self.assertEqual(snd.count('/fuzzy/proto/cut'), n)
        m.handle(st, ('pad_on', 2, 100))              # autre pad vise : la pre-ecoute du pad 1 s'arrete
        m.handle(st, ('pad_off', 2))
        self.assertEqual(snd.count('/fuzzy/proto/cut'), n + 1)
        self.assertIn(cut('A', 1), snd.sent[-6:])
        m.handle(st, ('jog', 1))
        play()                                        # pre-ecoute sur le pad 2
        st.group = 'B'                                # autre groupe
        m.browser_tick(st)
        self.assertIn(cut('A', 2), snd.sent[-4:])
        st.group = 'A'
        m.browser_tick(st)
        m.handle(st, ('jog', -1))
        play()
        press(st, 'screen_7')                         # CANCEL : coupe, puis remet l'ancien son
        i = snd.sent.index(cut('A', 2), len(snd.sent) - 6)
        self.assertEqual(snd.sent[i + 1][0], '/fuzzy/proto/sample')
        press(st, 'browser')
        m.handle(st, ('jog', 1))
        play()
        press(st, 'browser')                          # BROWSER (fermer) : pareil
        self.assertIn(cut('A', 2), snd.sent[-6:])

    # ---- V6v3 : disques externes et favoris dans le navigateur
    def test_v6v3_external_disks(self):
        """Disques branches dans les racines (macOS /Volumes, Linux /media/<utilisateur>) ; ni le disque
        systeme, ni les dossiers caches, ni un dossier qui n'est pas un disque."""
        self.browser_setup()
        st = self.st
        vol, media = m.VOLUME_DIRS
        for d in (vol / 'Nvme4TO' / 'Drums', vol / '1_EFat2G', vol / '.Spotlight', vol / 'com.apple.TimeMachine.x',
                  vol / 'NotADisk', media / 'pi' / 'USBKEY'):
            d.mkdir(parents=True)
        (vol / 'Macintosh HD').symlink_to('/')
        disks = {'Nvme4TO', '1_EFat2G', '.Spotlight', 'com.apple.TimeMachine.x', 'USBKEY', 'Macintosh HD'}
        m.volume_is_mount = lambda p: p.name in disks
        self.assertEqual([n for n, _d in m.external_disks()], ['1_EFat2G', 'Nvme4TO', 'USBKEY'])
        press(st, 'browser')
        self.assertEqual(self.browser_names(), ['Samples Folder (DAW Pulses)', 'Disk 1_EFat2G', 'Disk Nvme4TO',
                                                'Disk USBKEY', 'Test kits', 'Music'])
        self.assertEqual(st.br_kinds[1:4], ['disk'] * 3)
        m.handle(st, ('jog', 2))
        press(st, 'nav_right')
        self.assertEqual((st.br_dir, self.browser_names()), (vol / 'Nvme4TO', ['Drums']))
        press(st, 'nav_left')                         # depuis le disque : retour aux racines
        self.assertIsNone(st.br_dir)
        self.assertEqual(self.browser_names()[st.br_sel], 'Disk Nvme4TO')
        self.assertIn('disk', self.drawn_texts(m.draw_right, st))
        m.draw_right(st).save(OUT / 'v6v3_browser_disks.png')
        m.VOLUME_DIRS = (self.tmp / 'nothing here',)  # aucun dossier de disques : rien, sans erreur
        self.assertEqual(m.external_disks(), [])

    def test_v6v3_pin_unpin(self):
        """8 PIN : le dossier ouvert devient une racine (apres le Samples Folder), garde dans les reglages ;
        8 UNPIN dans ce dossier ou sur la racine ; 8 sans fonction (ni legende, ni voyant) ailleurs."""
        app = self.browser_setup()
        st = self.st
        slot8 = 1 + m.BUTTON_SLOTS['screen_8']
        press(st, 'browser')                          # liste des racines, Samples Folder choisi
        self.assertIsNone(m.browser_pin_target(st))
        self.assertEqual(m.button_frame(st)[slot8], 0)
        self.assertNotIn('PIN', self.drawn_texts(m.draw_right, st))
        press(st, 'screen_8')                         # rien
        self.assertEqual(st.br_pins, [])
        press(st, 'nav_right')
        m.handle(st, ('jog', 1))
        press(st, 'nav_right')                        # dans Drums
        self.assertEqual(st.br_dir, app / 'Drums')
        self.assertEqual(m.button_frame(st)[slot8], m.SCREEN_IDLE)
        self.assertIn('PIN', self.drawn_texts(m.draw_right, st))
        press(st, 'screen_8')                         # PIN
        self.assertEqual(st.br_pins, [str(app / 'Drums')])
        self.assertEqual(st.toast[0], 'Pinned: Drums')
        self.assertEqual(json.loads(m.SETTINGS_FILE.read_text())['browser']['pins'], [str(app / 'Drums')])
        self.assertIn('UNPIN', self.drawn_texts(m.draw_right, st))
        m.draw_right(st).save(OUT / 'v6v3_browser_unpin.png')
        press(st, 'nav_left')                         # V6v4 : depuis un favori, on remonte au dossier parent
        self.assertEqual(st.br_dir, app)
        press(st, 'nav_left')                         # puis aux racines
        self.assertIsNone(st.br_dir)
        self.assertEqual(self.browser_names()[:2], ['Samples Folder (DAW Pulses)', 'Drums'])
        m.handle(st, ('jog', 1))
        self.assertEqual(self.browser_names()[st.br_sel], 'Drums')
        self.assertEqual(st.br_kinds[1], 'pinned')
        self.assertIn('pinned', self.drawn_texts(m.draw_right, st))
        m.draw_right(st).save(OUT / 'v6v3_browser_pinned_root.png')
        st2 = m.State()                               # garde dans les reglages du pilote
        m.load_settings(st2)
        self.assertEqual(st2.br_pins, [str(app / 'Drums')])
        press(st, 'screen_8')                         # UNPIN sur la racine
        self.assertEqual(st.br_pins, [])
        self.assertNotIn('Drums', self.browser_names())
        self.assertEqual(json.loads(m.SETTINGS_FILE.read_text())['browser']['pins'], [])
        st.br_pins = [str(self.tmp / 'unplugged disk' / 'Vocals')]   # disque debranche : pas de racine
        m.browser_list(st)
        self.assertNotIn('Vocals', self.browser_names())

    # ---- V6v4 : revenir en arriere dans le navigateur
    def test_v6v4_back_with_prev_and_roots(self):
        """< = dossier du dessus (comme 4D gauche), sans transposer les pads ; > ne fait rien ;
        Shift + < = racines ; 4D gauche remonte dans un favori jusqu'au disque, puis aux racines."""
        self.browser_setup()
        st = self.st
        vol = m.VOLUME_DIRS[0]
        deep = vol / 'Nvme4TO' / 'Samples' / 'Drums' / 'Kicks'
        deep.mkdir(parents=True)
        (deep / 'k.wav').write_bytes(b'RIFF')
        m.volume_is_mount = lambda p: p == vol / 'Nvme4TO'
        lone = self.tmp / 'elsewhere' / 'Vocals'      # favori hors de toute racine
        lone.mkdir(parents=True)
        st.br_pins = [str(deep), str(lone)]
        press(st, 'browser')
        self.assertEqual(self.browser_names(), ['Samples Folder (DAW Pulses)', 'Kicks', 'Vocals', 'Disk Nvme4TO',
                                                'Test kits', 'Music'])
        self.assertEqual(m.button_frame(st)[1 + m.BUTTON_SLOTS['nav_prev']], m.BTN_DIM)
        m.handle(st, ('jog', 1))
        press(st, 'nav_right')                        # dans le favori Kicks
        self.assertEqual(st.br_dir, deep)
        press(st, 'nav_prev')                         # < : Drums, pads non transposes
        self.assertEqual(st.br_dir, deep.parent)
        self.assertEqual(self.browser_names()[st.br_sel], 'Kicks')
        self.assertEqual(st.pad_shift, 0)
        press(st, 'nav_next')                         # > : rien
        self.assertEqual((st.br_dir, st.pad_shift), (deep.parent, 0))
        press(st, 'nav_left')                         # Samples, puis le disque, puis les racines
        press(st, 'nav_left')
        self.assertEqual(st.br_dir, vol / 'Nvme4TO')
        press(st, 'nav_left')
        self.assertIsNone(st.br_dir)
        self.assertEqual(self.browser_names()[st.br_sel], 'Disk Nvme4TO')
        st.br_dir = deep                              # Shift + < : directement aux racines
        m.browser_list(st)
        m.handle(st, ('button', 'shift', True))
        press(st, 'nav_prev')
        m.handle(st, ('button', 'shift', False))
        self.assertIsNone(st.br_dir)
        self.assertEqual(self.browser_names()[st.br_sel], 'Kicks')
        self.assertEqual(st.pad_shift, 0)
        m.handle(st, ('jog', 1))
        press(st, 'nav_right')                        # favori isole : 4D gauche = racines
        self.assertEqual(st.br_dir, lone)
        press(st, 'nav_left')
        self.assertIsNone(st.br_dir)
        self.assertEqual(self.browser_names()[st.br_sel], 'Vocals')
        texts = self.drawn_texts(m.draw_right, st)
        self.assertIn('4D left or <: back.  Shift + <: roots', texts)
        st.br_dir = deep.parent.parent                # 8 lignes au plus : l'aide reste lisible
        for k in range(12):
            (st.br_dir / f'{k:02d}.wav').write_bytes(b'RIFF')
        m.browser_list(st)
        m.draw_right(st).save(OUT / 'v6v4_browser_help.png')

    # ---- V6v1 : effets depuis le pilote (MIXER > FX)
    PLUGINS = """<?xml version="1.0" encoding="UTF-8"?>
<KNOWNPLUGINS>
  <PLUGIN name="ValhallaRoom" format="VST3" category="Fx" manufacturer="Valhalla DSP" file="/L/VR.vst3" uniqueId="1a2b" isInstrument="0"/>
  <PLUGIN name="AUDelay" format="AudioUnit" category="Effect" manufacturer="Apple" file="AudioUnit:Effects/aumf,dely,appl" isInstrument="0"/>
  <PLUGIN name="Dexed" format="VST3" category="Synth" manufacturer="Digital Suburban" file="/L/Dexed.vst3" isInstrument="1"/>
  <PLUGIN name="Bad Comp" format="VST3" category="Fx" manufacturer="X" file="/L/Bad.vst3" isInstrument="0"/>
  <PLUGIN name="Chorus &amp; Co" format="LV2" category="Fx" manufacturer="Y" file="/L/ch.lv2" isInstrument="0"/>
  <PLUGIN name="Echo" format="VST3" category="Fx" manufacturer="Z" file="/L/echo.vst3" isInstrument="0"/>
  <BLACKLISTED id="/L/crash.vst3"/>
</KNOWNPLUGINS>
"""

    def fx_setup(self):
        """plugins.xml et reglages de DAW Pulses dans le dossier temporaire ; MIXER > FX ouvert."""
        saved = (m.PLUGINS_XML, m.PLUGIN_SOUNDS_DIR, m.APP_PLIST_DIR, m.APP_CONF_FILE, m.time,
                 m.FX_SAVE_TIMEOUT)
        def restore():
            (m.PLUGINS_XML, m.PLUGIN_SOUNDS_DIR, m.APP_PLIST_DIR, m.APP_CONF_FILE, m.time,
             m.FX_SAVE_TIMEOUT) = saved
            m.FX_SAVED.clear()
        self.addCleanup(restore)
        m.PLUGINS_XML = self.tmp / 'plugins.xml'
        m.PLUGINS_XML.write_text(self.PLUGINS)
        m.PLUGIN_SOUNDS_DIR = self.tmp / 'plugin-sounds'
        m.APP_PLIST_DIR = self.tmp / 'Preferences'
        m.APP_CONF_FILE = self.tmp / 'DAW Pulses.conf'
        m.APP_CONF_FILE.write_text('[general]\nsamplesDir=/nowhere\n\n[plugins]\n'
                                   'disabled=VST3|/L/Bad.vst3|Bad Comp\nuseLV2=false\n')
        m.time = FakeTime()
        st = self.st
        press(st, 'mixer')
        press(st, 'screen_2')                         # vue FX
        self.assertTrue(st.mix_fx)
        st.fx_sel = ('A-01', 0)
        return st

    def fx_names(self):
        return [p['name'] for p in self.st.fxl['items']]

    def test_v6v1_effect_list_filter_and_file(self):
        """Liste comme Add Effect de l'appli : pas d'instrument, ni plugin decoche, ni format coupe ;
        triee par nom. Fichier .fzplugin comme plugins::newSound."""
        self.fx_setup()
        self.assertEqual([p['name'] for p in m.known_effects()], ['AUDelay', 'Echo', 'ValhallaRoom'])
        m.APP_CONF_FILE.unlink()                      # macOS : reglages lus dans le plist
        import plistlib
        m.APP_PLIST_DIR.mkdir()
        with (m.APP_PLIST_DIR / 'com.fuzzy-turtle-software.DAW Pulses.plist').open('wb') as fh:
            plistlib.dump({'plugins.disabled': ['VST3|/L/echo.vst3|Echo'], 'plugins.useAudioUnit': False}, fh)
        self.assertEqual([p['name'] for p in m.known_effects()], ['Bad Comp', 'Chorus & Co', 'ValhallaRoom'])
        self.assertEqual(m.setting_list('a|b|c, "d, e|f|g"'), ['a|b|c', 'd, e|f|g'])   # fichier .conf
        self.assertEqual(m.setting_list('@Invalid()'), [])
        vr = [p for p in m.known_effects() if p['name'] == 'ValhallaRoom'][0]
        self.assertEqual(m.fzplugin_text(vr),        # ce qu'ecrit DAW Pulses (QXmlStreamWriter)
                         '<?xml version="1.0" encoding="UTF-8"?><FUZZYPLUGIN name="ValhallaRoom">'
                         '<PLUGIN name="ValhallaRoom" format="VST3" category="Fx" manufacturer="Valhalla DSP" '
                         'file="/L/VR.vst3" uniqueId="1a2b" isInstrument="0"/></FUZZYPLUGIN>')
        import xml.etree.ElementTree as ET
        co = [p for p in m.known_effects() if p['name'] == 'Chorus & Co'][0]
        root = ET.fromstring(m.fzplugin_text(co))     # caracteres speciaux : XML valide
        self.assertEqual((root.get('name'), root[0].get('name')), ('Chorus & Co', 'Chorus & Co'))
        self.assertEqual(m.fx_name(m.new_fx_file(co)), 'Chorus & Co')
        m.PLUGINS_XML.unlink()                        # pas encore de scan : liste vide
        self.assertEqual(m.known_effects(), [])

    def test_v6v1_add_replace_remove(self):
        st = self.fx_setup()
        snd = m.SOUND
        slot = lambda b: m.button_frame(st)[1 + m.BUTTON_SLOTS[b]]
        self.assertEqual((slot('screen_5'), slot('screen_6'), slot('screen_8')), (m.SCREEN_IDLE, 0, 0))
        self.assertIn('ADD FX', self.drawn_texts(m.draw_right, st))
        press(st, 'screen_5')                         # ADD FX : la liste
        self.assertEqual(self.fx_names(), ['AUDelay', 'Echo', 'ValhallaRoom'])
        m.draw_right(st).save(OUT / 'v6v1_fx_list.png')
        self.assertEqual((slot('screen_6'), slot('screen_7'), slot('screen_1')), (m.SCREEN_IDLE, m.SCREEN_IDLE, 0))
        m.handle(st, ('jog', 1))                      # Echo
        m.handle(st, ('button', 'shift', True))
        m.handle(st, ('jog', 1))                      # Shift + 4D : lettre suivante (V)
        self.assertEqual(self.fx_names()[st.fxl['sel']], 'ValhallaRoom')
        m.handle(st, ('jog', -1))                     # lettre d'avant (E)
        self.assertEqual(self.fx_names()[st.fxl['sel']], 'Echo')
        m.handle(st, ('jog', -1))
        self.assertEqual(st.fxl['sel'], 0)
        m.handle(st, ('button', 'shift', False))
        m.handle(st, ('knob', 5, 80))                 # encodeur 5 : 2 crans
        self.assertEqual(self.fx_names()[st.fxl['sel']], 'ValhallaRoom')
        press(st, 'screen_6')                         # LOAD
        self.assertIsNone(st.fxl)
        e = st.fx['A-01'][0]
        self.assertEqual((Path(e['file']).parent, e['bypass']), (m.PLUGIN_SOUNDS_DIR, False))
        self.assertIn('<FUZZYPLUGIN name="ValhallaRoom">', Path(e['file']).read_text())
        self.assertIn(('/fuzzy/proto/fx/set', m.fx_chain_index('A-01'), 0, e['file']), snd.sent)
        self.assertEqual(st.toast[0], 'EFFECT VALHALLAROOM ON A-01')
        self.assertEqual((slot('screen_6'), slot('screen_8')), (m.SCREEN_IDLE, m.SCREEN_IDLE))
        texts = self.drawn_texts(m.draw_right, st)
        self.assertTrue({'REPLACE', 'EDIT', 'REMOVE'} <= set(texts))
        m.draw_left(st).save(OUT / 'v6v1_fx_left.png')
        m.draw_right(st).save(OUT / 'v6v1_fx_right.png')
        press(st, 'screen_5')                         # REPLACE : la liste s'ouvre sur l'effet en place
        self.assertEqual(self.fx_names()[st.fxl['sel']], 'ValhallaRoom')
        m.handle(st, ('jog', -2))
        press(st, 'screen_7')                         # CANCEL : rien ne change
        self.assertEqual((st.fxl, st.fx['A-01'][0]), (None, e))
        press(st, 'screen_8')                         # REMOVE : a confirmer
        self.assertEqual(st.fx['A-01'][0], e)
        self.assertEqual(slot('screen_8'), m.SCREEN_ACTIVE)
        self.assertIn('SURE?', self.drawn_texts(m.draw_right, st))
        self.assertIn('Press REMOVE again: ValhallaRoom', self.drawn_texts(m.draw_right, st))   # message visible
        m.draw_right(st).save(OUT / 'v6v1_fx_sure.png')
        m.time.t += 4                                 # trop tard : il faut redemander
        press(st, 'screen_8')
        self.assertEqual(st.fx['A-01'][0], e)
        m.handle(st, ('knob', 2, 40))                 # autre case choisie : la question tombe
        self.assertIsNone(st.fx_remove_ask)
        st.fx_sel = ('A-01', 0)
        press(st, 'screen_8')
        press(st, 'screen_8')                         # 2e appui : retire
        self.assertIsNone(st.fx['A-01'][0])
        self.assertEqual(snd.sent[-2][:4], ('/fuzzy/proto/fx/set', m.fx_chain_index('A-01'), 0, ''))
        press(st, 'screen_1')                         # BYPASS sur une case vide : nouveau message
        self.assertEqual(st.toast[0], 'No effect here: 5 ADD FX')

    def test_v6v1_list_blocks_other_controls(self):
        """Liste ouverte : BYPASS, pages et encodeurs des voies sans effet ; MIXER la ferme ;
        liste vide : message et LOAD sans effet."""
        st = self.fx_setup()
        press(st, 'screen_5')
        press(st, 'screen_1')
        press(st, 'nav_next')
        m.handle(st, ('knob', 1, 80))
        self.assertEqual((st.mixer_page, st.fx_sel), (0, ('A-01', 0)))
        self.assertIsNotNone(st.fxl)
        press(st, 'mixer')                            # le mixeur se ferme : la liste aussi
        self.assertIsNone(st.fxl)
        press(st, 'mixer')
        press(st, 'screen_2')
        m.PLUGINS_XML.unlink()
        press(st, 'screen_5')
        self.assertEqual(st.fxl['items'], [])
        self.assertIn('No effect found.', self.drawn_texts(m.draw_right, st))
        m.draw_right(st).save(OUT / 'v6v1_fx_list_empty.png')
        press(st, 'screen_6')
        self.assertIsNone(st.fx[st.fx_sel[0]][st.fx_sel[1]])

    def test_v6v1_master_page(self):
        st = self.fx_setup()
        press(st, 'nav_next')
        press(st, 'nav_next')                         # 3e page : le MASTER
        self.assertEqual((st.mixer_page, m.fx_channels(st)), (2, ['MASTER']))
        press(st, 'nav_next')
        self.assertEqual(st.mixer_page, 2)
        m.handle(st, ('knob', 2, 80))                 # pas de 2e voie sur cette page : rien
        m.handle(st, ('knob', 1, 40))
        self.assertEqual(st.fx_sel[0], 'MASTER')
        k = st.fx_sel[1]
        press(st, 'screen_5')
        press(st, 'screen_6')
        self.assertIsNotNone(st.fx['MASTER'][k])
        self.assertIn(('/fuzzy/proto/fx/set', 16, k, st.fx['MASTER'][k]['file']), m.SOUND.sent)
        self.assertIn('MASTER', self.drawn_texts(m.draw_left, st))
        m.draw_left(st).save(OUT / 'v6v1_fx_master_left.png')
        m.draw_right(st).save(OUT / 'v6v1_fx_master_right.png')
        press(st, 'nav_prev')
        self.assertEqual(st.mixer_page, 1)
        press(st, 'nav_next')
        press(st, 'screen_2')                         # hors de la vue FX : pages 1 / 2 seulement
        self.assertEqual(st.mixer_page, 1)

    def test_v6v1_edit_and_save_states(self):
        """6 EDIT ouvre la fenetre du plugin ; a l'enregistrement, le moteur ecrit ses reglages dans
        NOM.fuzzy/plugins/FX-<voie>-<n>.fzplugin et l'effet pointe dessus (sans rechargement)."""
        st = self.fx_setup()
        press(st, 'screen_5')
        press(st, 'screen_6')
        old = st.fx['A-01'][0]['file']
        press(st, 'screen_6')                         # EDIT
        self.assertIn(('/fuzzy/proto/fx/edit', m.fx_chain_index('A-01'), 0), m.SOUND.sent)
        self.assertEqual(st.fx_dirty, {old})
        st.project_name = 'FX1'
        st.saved_text = m.project_text(st)
        self.assertTrue(m.project_modified(st))      # reglages a enregistrer
        sent = m.SOUND.sent
        real_send = m.SOUND.send
        def engine_reply(address, *args):            # le moteur ecrit le fichier et repond
            real_send(address, *args)
            if address == '/fuzzy/proto/fx/save':
                Path(args[2]).write_text(Path(old).read_text().replace('isInstrument', 'state="ABC" isInstrument'))
                m.FX_SAVED[args[2]] = True
                m.FX_SAVED_EVENT.set()
        m.SOUND.send = engine_reply
        m.save_project(st)
        target = self.tmp / 'FX1.fuzzy' / 'plugins' / 'FX-A-01-1.fzplugin'
        self.assertIn(('/fuzzy/proto/fx/save', m.fx_chain_index('A-01'), 0, str(target)), sent)
        self.assertEqual(st.fx['A-01'][0]['file'], str(target))
        self.assertIn('state="ABC"', target.read_text())
        self.assertEqual((st.fx_dirty, m.project_modified(st)), (set(), False))
        n = m.SOUND.count('/fuzzy/proto/fx/set')
        m.sync_samples(st)                           # deja charge : pas de rechargement
        self.assertEqual(m.SOUND.count('/fuzzy/proto/fx/set'), n)
        data = json.loads((self.tmp / 'FX1.fuzzy' / 'project.json').read_text())
        self.assertIn('plugins/FX-A-01-1.fzplugin', json.dumps(data))
        st2 = m.State()
        m.load_project(st2, 'FX1')
        self.assertEqual(st2.fx['A-01'][0]['file'], str(target))
        m.SOUND.send = real_send                      # moteur muet : message, l'effet reste a enregistrer
        m.FX_SAVE_TIMEOUT = 0.1
        press(st, 'screen_6')
        m.save_project(st)
        self.assertEqual(st.toast[0], 'Settings of 1 effect(s) not saved')
        self.assertEqual(st.fx_dirty, {str(target)})

    # ---- V6x : MIXER > FX, Shift + pad : UNDO / REDO / COPY / PASTE des effets
    def fx_load(self, name, sel=None):
        """ADD FX / REPLACE dans la case choisie (ou `sel`) : l'effet `name` de la liste."""
        st = self.st
        if sel:
            st.fx_sel = sel
        press(st, 'screen_5')
        st.fxl['sel'] = self.fx_names().index(name)
        press(st, 'screen_6')
        return st.fx[st.fx_sel[0]][st.fx_sel[1]]

    def shift_pad(self, pad):
        st = self.st
        m.handle(st, ('button', 'shift', True))
        m.handle(st, ('pad_on', pad, 100))
        m.handle(st, ('pad_off', pad))
        m.handle(st, ('button', 'shift', False))

    def test_v6x_fx_undo_redo(self):
        """ADD, REPLACE, deplacement (Shift + encodeur) et REMOVE s'annulent et se refont (pile a part,
        20 etapes) ; BYPASS et chaine coupee n'y vont pas ; UNDO renvoie l'effet au moteur."""
        st = self.fx_setup()
        self.shift_pad(1)
        self.assertEqual(st.toast[0], 'Nothing to undo')
        a = self.fx_load('ValhallaRoom')                      # ADD (case 1)
        b = self.fx_load('Echo', ('A-01', 1))                 # ADD (case 2)
        c = self.fx_load('AUDelay', ('A-01', 1))              # REPLACE (case 2)
        self.assertEqual(st.fx['A-01'][:2], [a, c])
        press(st, 'screen_1')                                 # BYPASS : pas dans la pile
        self.assertTrue(st.fx['A-01'][1]['bypass'])
        m.handle(st, ('button', 'shift', True))
        m.handle(st, ('knob', 1, -40))                        # Shift + encodeur : case 2 -> case 1
        m.handle(st, ('button', 'shift', False))
        self.assertEqual([e['file'] for e in st.fx['A-01'][:2]], [c['file'], a['file']])
        self.assertEqual(len(st.fx_undo), 4)
        n_set = m.SOUND.count('/fuzzy/proto/fx/set')
        self.shift_pad(1)                                     # UNDO du deplacement : sans recharger
        self.assertEqual([e['file'] for e in st.fx['A-01'][:2]], [a['file'], c['file']])
        self.assertEqual(m.SOUND.count('/fuzzy/proto/fx/set'), n_set)
        self.assertEqual(m.SOUND.sent[-1], ('/fuzzy/proto/fx/move', m.fx_chain_index('A-01'), 0, 1))
        self.assertEqual(st.toast[0], 'UNDO: move FX (A-01)')
        self.shift_pad(3)                                     # UNDO du REPLACE : Echo revient
        self.assertEqual(st.fx['A-01'][1], b)
        self.assertIn(('/fuzzy/proto/fx/set', m.fx_chain_index('A-01'), 1, b['file']), m.SOUND.sent)
        self.assertEqual(st.fx_sel, ('A-01', 1))
        self.shift_pad(2)                                     # REDO : AUDelay (bypass garde)
        self.assertEqual(st.fx['A-01'][1]['file'], c['file'])
        self.assertTrue(st.fx['A-01'][1]['bypass'])
        self.shift_pad(4)                                     # REDO du deplacement
        self.assertEqual([e['file'] for e in st.fx['A-01'][:2]], [c['file'], a['file']])
        self.shift_pad(2)
        self.assertEqual(st.toast[0], 'Nothing to redo')
        st.fx_sel = ('A-01', 0)
        press(st, 'screen_8')
        press(st, 'screen_8')                                 # REMOVE
        self.assertIsNone(st.fx['A-01'][0])
        self.shift_pad(1)                                     # UNDO : l'effet revient
        self.assertEqual(st.fx['A-01'][0]['file'], c['file'])
        self.assertIn(('/fuzzy/proto/fx/set', m.fx_chain_index('A-01'), 0, c['file']), m.SOUND.sent[-2:])
        for _ in range(4):
            self.shift_pad(1)
        self.assertEqual(st.fx['A-01'], [None] * m.FX_SLOTS)  # tout annule
        st2, _data = self.save_and_load('FXU')                 # le projet suit
        self.assertEqual(st2.fx['A-01'], [None] * m.FX_SLOTS)
        st.fx_redo.clear()
        for k in range(25):                                    # 20 etapes au plus
            m.fx_undo_push(st, 'A-02', f'step {k}')
        self.assertEqual((len(st.fx_undo), st.fx_undo[0]['label']), (20, 'step 5'))

    def test_v6x_fx_copy_paste(self):
        """COPY : le moteur ecrit les reglages du moment (sinon le fichier tel quel) ; PASTE : un nouvel
        effet, bypass copie, remplace une case pleine (UNDO la remet), aussi sur le MASTER."""
        st = self.fx_setup()
        self.shift_pad(12)
        self.assertEqual(st.toast[0], 'Nothing copied: Shift + pad 11 first')
        self.shift_pad(11)
        self.assertEqual(st.toast[0], 'No effect to copy here')
        a = self.fx_load('ValhallaRoom')
        press(st, 'screen_1')                                 # bypass : copie avec
        real_send = m.SOUND.send
        def engine_reply(address, *args):
            real_send(address, *args)
            if address == '/fuzzy/proto/fx/save':
                Path(args[2]).write_text(Path(a['file']).read_text().replace('isInstrument', 'state="NOW" isInstrument'))
                m.FX_SAVED[args[2]] = True
                m.FX_SAVED_EVENT.set()
        m.SOUND.send = engine_reply
        self.shift_pad(11)                                    # COPY
        m.SOUND.send = real_send
        clip = st.fx_clip
        self.assertEqual(m.SOUND.sent[-1][:3], ('/fuzzy/proto/fx/save', m.fx_chain_index('A-01'), 0))
        self.assertTrue(Path(clip['file']).name.startswith('clipboard-'))
        self.assertEqual((clip['name'], clip['bypass']), ('ValhallaRoom', True))
        self.assertEqual(st.toast[0], 'COPY: ValhallaRoom')
        b = self.fx_load('Echo', ('A-02', 0))
        self.shift_pad(12)                                    # PASTE sur une case pleine : remplace
        e = st.fx['A-02'][0]
        self.assertNotIn(e['file'], (clip['file'], a['file'], b['file']))   # un effet a part
        self.assertIn('state="NOW"', Path(e['file']).read_text())
        self.assertTrue(e['bypass'])
        self.assertIn(('/fuzzy/proto/fx/set', m.fx_chain_index('A-02'), 0, e['file']), m.SOUND.sent)
        self.assertEqual(st.toast[0], 'ValhallaRoom pasted on A-02 (1)')
        self.shift_pad(1)                                     # UNDO : Echo revient
        self.assertEqual(st.fx['A-02'][0], b)
        press(st, 'nav_next')
        press(st, 'nav_next')                                 # page MASTER
        self.assertEqual(m.fx_channels(st), ['MASTER'])
        st.fx_sel = ('MASTER', 2)
        self.shift_pad(12)
        self.assertIn('state="NOW"', Path(st.fx['MASTER'][2]['file']).read_text())
        st2, _data = self.save_and_load('FXP')
        self.assertEqual(st2.fx['MASTER'][2]['file'], st.fx['MASTER'][2]['file'])
        m.FX_COPY_TIMEOUT = 0.1                               # moteur muet : le fichier tel quel
        self.addCleanup(setattr, m, 'FX_COPY_TIMEOUT', 3.0)
        st.fx_sel = ('A-02', 0)
        self.shift_pad(11)
        self.assertEqual(Path(st.fx_clip['file']).read_text(), Path(b['file']).read_text())
        self.assertEqual(st.fx_clip['name'], 'Echo')

    def test_v6x_shift_pads_in_fx_view(self):
        """Dans la vue FX, Shift + pad ne touche plus aux notes (avant : CLEAR, UNDO des patterns...) ;
        etiquettes et ligne d'aide quand Shift est tenu ; liste ouverte : Shift + pad sans effet."""
        st = self.fx_setup()
        st.grid[0][st.sound - 1] = (60, 100)
        before = json.dumps(st.grid)
        for pad in (5, 7, 9, 13, 16):
            self.shift_pad(pad)
        self.assertEqual(json.dumps(st.grid), before)
        self.assertEqual(m.shift_labels(st), {1: 'UNDO', 2: 'REDO', 3: 'UNDO', 4: 'REDO', 11: 'COPY', 12: 'PASTE'})
        self.fx_load('ValhallaRoom')
        m.handle(st, ('button', 'shift', True))
        self.assertIn('SHIFT + PAD:  1 UNDO   2 REDO   11 COPY   12 PASTE   ENC: MOVE', self.drawn_texts(m.draw_left, st))
        m.draw_left(st).save(OUT / 'v6x_fx_shift_left.png')
        m.handle(st, ('button', 'shift', False))
        self.assertNotIn('SHIFT + PAD:  1 UNDO   2 REDO   11 COPY   12 PASTE   ENC: MOVE', self.drawn_texts(m.draw_left, st))
        press(st, 'screen_5')                                 # liste ouverte
        self.assertEqual(m.shift_labels(st), {})
        self.shift_pad(1)
        self.assertIsNotNone(st.fx['A-01'][0])
        self.assertIsNotNone(st.fxl)

    # ---- V6v1b : titres du mixeur, encodeurs de la vue FX, bouton 7 GROUPS, titre KEYBOARD
    def header_title(self, draw):
        """Le titre du bandeau (1er texte dessine) et sa largeur."""
        texts = []
        real = m.ImageDraw.ImageDraw.text
        def spy(d, xy, text, *a, **k):
            texts.append((xy, text, d.textlength(text, font=k.get('font'))))
            return real(d, xy, text, *a, **k)
        m.ImageDraw.ImageDraw.text = spy
        try:
            draw(self.st)
        finally:
            m.ImageDraw.ImageDraw.text = real
        return [(t, w) for xy, t, w in texts if xy == (8, 4)][0]

    def test_v6v1b_mixer_titles_short(self):
        """Titre du mixeur avant la legende FX (x < 124) : MIXER A2, PAN A2, MIXER GRP, PAN GRP."""
        st = self.st
        st.group = 'A2'
        press(st, 'mixer')
        for pan, want in ((False, 'MIXER A2'), (True, 'PAN A2')):
            st.mix_pan = pan
            title, width = self.header_title(m.draw_left)
            self.assertEqual(title, want)
            self.assertLess(8 + width, 124)
        press(st, 'screen_7')                         # vue des groupes
        for pan, want in ((False, 'MIXER GRP'), (True, 'PAN GRP')):
            st.mix_pan = pan
            title, width = self.header_title(m.draw_left)
            self.assertEqual(title, want)
            self.assertLess(8 + width, 124)
        m.draw_left(st).save(OUT / 'v6v1b_mixer_title.png')

    def test_v6v1b_fx_knobs_one_notch_per_slot(self):
        st = self.st
        press(st, 'mixer')
        press(st, 'screen_2')
        st.fx_sel = ('A-01', 0)
        m.handle(st, ('knob', 1, 10))                 # petit mouvement : rien
        self.assertEqual(st.fx_sel, ('A-01', 0))
        m.handle(st, ('knob', 1, 30))                 # un cran (40) : une case
        self.assertEqual(st.fx_sel, ('A-01', 1))
        m.handle(st, ('knob', 1, 80))                 # deux crans : deux cases
        self.assertEqual(st.fx_sel, ('A-01', 3))
        st.fx['A-01'][3] = {'file': '/x/a.fzplugin', 'bypass': False}
        m.handle(st, ('button', 'shift', True))
        m.handle(st, ('knob', 1, -20))                # Shift : deplacer, meme sensibilite
        self.assertEqual(st.fx_sel, ('A-01', 3))
        m.handle(st, ('knob', 1, -20))
        m.handle(st, ('button', 'shift', False))
        self.assertEqual((st.fx_sel, st.fx['A-01'][2]['file']), (('A-01', 2), '/x/a.fzplugin'))
        press(st, 'screen_2')                         # volumes : vitesse inchangee
        m.handle(st, ('knob', 1, 40))
        self.assertEqual(st.sound_vol[('A', 1)], 110)

    def test_v6y5_mixer_button7_label(self):
        """V6y5 : le bouton 7 du mixeur affiche la vue ou il mene : GROUPS dans le mixeur des sons,
        SOUNDS dans celui des groupes (vues volumes et FX)."""
        st = self.st
        press(st, 'mixer')
        texts = self.drawn_texts(m.draw_right, st)
        self.assertIn('GROUPS', texts)
        self.assertNotIn('SOUNDS', texts)
        press(st, 'screen_7')                         # mixeur des groupes
        texts = self.drawn_texts(m.draw_right, st)
        self.assertIn('SOUNDS', texts)
        self.assertNotIn('GROUPS', texts)
        m.draw_right(st).save(OUT / 'v6y5_mixer_groups_right.png')
        press(st, 'screen_2')                         # vue FX des groupes
        self.assertIn('SOUNDS', self.drawn_texts(m.draw_right, st))
        press(st, 'screen_7')                         # vue FX des sons
        self.assertIn('GROUPS', self.drawn_texts(m.draw_right, st))

    def test_v6v1b_groups_button(self):
        """7 GROUPS dans les vues volumes, PAN et FX ; le mixeur se rouvre sur la derniere vue choisie,
        meme apres un changement de mode ; liste des effets ouverte : 7 = CANCEL."""
        st = self.st
        slot7 = 1 + m.BUTTON_SLOTS['screen_7']
        press(st, 'mixer')                            # Pad mode : les sons (comme avant)
        self.assertEqual(m.mixer_channels(st)[0][1], ('sound', 'A', 1))
        self.assertEqual(m.button_frame(st)[slot7], m.SCREEN_IDLE)
        self.assertIn('GROUPS', self.drawn_texts(m.draw_right, st))
        press(st, 'screen_7')
        self.assertEqual([c[1][1] for c in m.mixer_channels(st)][:2], ['A', 'B'])
        self.assertEqual(m.button_frame(st)[slot7], m.SCREEN_ACTIVE)
        m.handle(st, ('knob', 2, 40))                 # encodeur 2 = groupe B
        self.assertEqual(st.group_vol['B'], 110)
        m.draw_right(st).save(OUT / 'v6v1b_mixer_groups_right.png')
        press(st, 'mixer')
        press(st, 'mixer')                            # rouvert : derniere vue choisie (groupes)
        self.assertEqual(m.mixer_channels(st)[0][1][0], 'group')
        press(st, 'screen_2')                         # vue FX : 7 aussi, voies = groupes
        self.assertEqual(m.fx_channels(st)[:2], ['A', 'B'])
        self.assertIn('SOUNDS', self.drawn_texts(m.draw_right, st))   # V6y5 : 7 mene aux sons
        press(st, 'screen_7')
        self.assertEqual(m.fx_channels(st)[:2], ['A-01', 'A-02'])
        m.draw_right(st).save(OUT / 'v6v1b_fx_right.png')
        press(st, 'screen_5')                         # liste ouverte : 7 = CANCEL, la vue ne change pas
        self.assertIsNotNone(st.fxl)
        press(st, 'screen_7')
        self.assertIsNone(st.fxl)
        self.assertEqual(m.fx_channels(st)[0], 'A-01')
        press(st, 'mixer')
        press(st, 'keyboard')                         # Keyboard : la derniere vue choisie reste (sons)
        press(st, 'mixer')
        self.assertEqual(m.mixer_channels(st)[0][1][0], 'sound')
        st2 = m.State()                               # jamais choisi : comme le mode
        press(st2, 'keyboard')
        press(st2, 'mixer')
        self.assertEqual(m.mixer_channels(st2)[0][1][0], 'group')

    def test_v6v1b_keyboard_title_fits(self):
        """Ecran gauche en Keyboard : la gamme sans le mot KEYBOARD (deja a droite), jamais sous TRACKER."""
        st = self.st
        press(st, 'keyboard')
        st.trk_left = st.tracker16 = False
        longest = None
        for b, (_bank, types) in enumerate(m.BANKS):   # toutes les gammes, toutes les tonalites
            for k in range(len(types)):
                st.bank_idx, st.type_idx, st.root = b, k, 1
                title, width = self.header_title(m.draw_left)
                self.assertFalse(title.startswith('KEYBOARD'), title)
                self.assertLessEqual(8 + width, 244, title)
                if longest is None or len(types[k][0]) > longest[0]:
                    longest = (len(types[k][0]), b, k)
        st.bank_idx, st.type_idx = longest[1:]
        m.draw_left(st).save(OUT / 'v6v1b_keyboard_title.png')
        press(st, 'chords')                           # CHORDS : pareil
        title, width = self.header_title(m.draw_left)
        self.assertFalse(title.startswith('CHORDS'), title)
        self.assertLessEqual(8 + width, 244, title)

    # ---- V6v5 : titre sans FUZZY TURTLE, logo au demarrage, ABOUT, noms des groupes et des plugins
    def test_v6v5_left_title_group_name(self):
        st = self.st
        title, _w = self.header_title(m.draw_left)
        self.assertEqual(title, 'Group A')
        st.group_names['A'] = 'POLAWIND'
        title, _w = self.header_title(m.draw_left)
        self.assertEqual(title, 'A POLAWIND')
        self.assertFalse(any('FUZZY' in t for t in self.drawn_texts(m.draw_left, st)))
        m.draw_left(st).save(OUT / 'v6v5_left_title.png')

    def test_v6v5_splash_logo(self):
        """Logo sur l'ecran droit au demarrage : 3 s, ou jusqu'au 1er geste ; pas par-dessus SETTINGS."""
        st = self.st
        m.time = FakeTime()
        self.addCleanup(lambda: setattr(m, 'time', self._time))
        splash = m.draw_splash(st).tobytes()
        normal = m.draw_right(st).tobytes()
        self.assertNotEqual(splash, normal)
        self.assertIsNotNone(m.logo_image(m.H - 16))  # le logo de l'appli est trouve
        st.splash_until = m.time.monotonic() + m.SPLASH_SECONDS
        self.assertEqual(m.draw_right(st).tobytes(), splash)
        m.draw_right(st).save(OUT / 'v6v5_splash.png')
        self.assertEqual(m.SPLASH_SECONDS, 5.0)       # V6v6 : 5 s (avant : 3 s)
        m.time.t += m.SPLASH_SECONDS - 0.1
        self.assertFalse(m.splash_tick(st))
        m.time.t += 0.2                               # au bout du temps : le logo s'efface
        self.assertTrue(m.splash_tick(st))
        self.assertEqual(m.draw_right(st).tobytes(), normal)
        st.splash_until = m.time.monotonic() + m.SPLASH_SECONDS
        m.handle(st, ('knob', 3, 1))                  # 1er geste : efface tout de suite
        self.assertEqual(m.draw_right(st).tobytes(), normal)
        st.splash_until = m.time.monotonic() + m.SPLASH_SECONDS
        st.settings = True                            # SETTINGS ouvert (MIDI) : pas de logo dessus
        self.assertNotEqual(m.draw_right(st).tobytes(), splash)
        st.settings = False
        saved = m.LOGO_FILE                           # logo absent : le nom en texte
        m.LOGO_FILE = self.tmp / 'none.png'
        m._logo_cache.clear()
        try:
            self.assertIn('DAW Pulses', self.drawn_texts(m.draw_splash, st))
        finally:
            m.LOGO_FILE = saved
            m._logo_cache.clear()

    def test_v6v5_settings_about(self):
        st = self.st
        calls = []
        real = m.refresh_status
        m.refresh_status = lambda st_: calls.append(1)
        self.addCleanup(lambda: setattr(m, 'refresh_status', real))
        st.settings, st.set_tab = True, 'STATUS'
        press(st, 'screen_4')                         # 2e appui : ABOUT
        self.assertEqual(st.set_tab, 'ABOUT')
        self.assertEqual(m.button_frame(st)[1 + m.BUTTON_SLOTS['screen_4']], m.SCREEN_ACTIVE)
        self.assertIn('ABOUT', self.drawn_texts(m.draw_left, st))
        texts = self.drawn_texts(m.draw_right, st)
        for want in ('fuzzyturtlesoftware@gmail.com', 'github.com/harrytuttle21/fuzzy-turtle',
                     'Free software, GPLv3 license', f'Version {m.app_version()}  -  Maschine driver {m.DRIVER_VERSION}'):
            self.assertIn(want, texts)
        self.assertRegex(m.app_version(), r'^\d+\.\d+')
        m.draw_left(st).save(OUT / 'v6v5_about_left.png')
        m.draw_right(st).save(OUT / 'v6v5_about_right.png')
        target = st.set_target
        m.handle(st, ('knob', 1, 80))                 # ABOUT : les encodeurs ne reglent rien
        self.assertEqual(st.set_target, target)
        press(st, 'screen_4')                         # retour a STATUS (et verification)
        self.assertEqual((st.set_tab, len(calls)), ('STATUS', 1))
        press(st, 'screen_1')                         # autre onglet, puis 4 = STATUS
        press(st, 'screen_4')
        self.assertEqual(st.set_tab, 'STATUS')

    def test_v6v5_group_and_plugin_names(self):
        """Mixer : groupes « A POLAWIND » (coupes a la voie) ; son sans nom avec un plugin :
        numero + nom du plugin, partout ; un nom donne au son reste prioritaire."""
        st = self.st
        plug = self.tmp / 'A-01.fzplugin'
        plug.write_text('<?xml version="1.0" encoding="UTF-8"?><FUZZYPLUGIN name="ValhallaRoom">'
                        '<PLUGIN name="ValhallaRoom" format="VST3"/></FUZZYPLUGIN>')
        st.samples[('A', 1)] = str(plug)
        self.assertEqual(st.sound_name(1), 'ValhallaRoom')
        st.samples[('A', 2)] = str(self.tmp / 'missing.fzplugin')
        self.assertEqual(st.sound_name(2), 'Plugin')
        st.sound_names[('A', 2)] = 'MY PAD'
        self.assertEqual(st.sound_name(2), 'MY PAD')
        press(st, 'mixer')
        self.assertEqual(m.mixer_channels(st)[0][0], '01 ValhallaRoom')
        self.assertIn('01 ValhallaRoom', self.drawn_texts(m.draw_left, st))
        m.draw_left(st).save(OUT / 'v6v5_mixer_sounds.png')
        st.group_names.update({'A': 'POLAWIND', 'B': 'DRUMS LOOPS', 'C': 'EXTRAORDINARYLONG'})
        press(st, 'screen_7')                         # vue des groupes
        self.assertEqual([c[0] for c in m.mixer_channels(st)[:4]],
                         ['A POLAWIND', 'B DRUMS LOOPS', 'C EXTRAORDINARYLONG', 'Group D'])
        texts = self.drawn_texts(m.draw_left, st)
        self.assertIn('A POLAWIND', texts)
        self.assertIn('B DRUMS LOOPS', texts)        # police un peu plus petite : le nom tient
        self.assertTrue(any(t.startswith('C EXTRA') and t.endswith('.') for t in texts))   # trop long : coupe
        from PIL import Image, ImageDraw
        dd = ImageDraw.Draw(Image.new('RGB', (10, 10)))
        for name in ('B DRUMS LOOPS', 'C EXTRAORDINARYLONG'):
            text, f = m.fit_label(dd, name, 110)
            self.assertLessEqual(dd.textlength(text, font=f), 110)
        m.draw_left(st).save(OUT / 'v6v5_mixer_groups.png')
        press(st, 'screen_2')                         # vue FX : memes noms
        self.assertIn('A POLAWIND', self.drawn_texts(m.draw_left, st))

    # ---- V6v6 : Pitch et Volume du son appliques, reglages dans PLUG-IN
    def test_v6v6_pitch_applies_and_note_off_matches(self):
        """Le Pitch du son decale les notes (+-24 demi-tons, comme l'appli) ; la fin de note vise la
        note jouee, meme si le Pitch a change entre-temps (pas de note bloquee)."""
        st, snd = self.st, m.SOUND
        st.env[('A', 5)]['mode'] = 'ADSR'
        st.params[('A', 5)][2] = 67                   # +3 demi-tons
        m.play_note(st, 'A', 5, 100, 60, 0)
        hit = [h for h in snd.sent if h[0] == 'hit'][-1]
        self.assertEqual(hit[3], 63)
        st.params[('A', 5)][2] = 70                   # Pitch tourne pendant que la note tient
        m.release_notes(st, 'A', [(5, 60)])
        self.assertEqual(snd.sent[-1], ('/fuzzy/proto/off', 5, 63, 0))
        st.params[('A', 5)][2] = 0                    # au-dela de -24 : -24
        self.assertEqual(m.pitched(st, 'A', 5, 60), 36)
        st.params[('A', 5)][2] = 64                   # 64 = pas de decalage (comme avant)
        m.play_note(st, 'A', 5, 100, 60, 0.2)
        self.assertEqual([h for h in snd.sent if h[0] == 'hit'][-1][3], 60)

    def test_v6v6_volume_is_one_value(self):
        """Volume (Pad mode, encodeur 1) = volume du son du mixeur, comme soundVolume de l'appli."""
        st = self.st
        m.handle(st, ('knob', 1, 10))                 # Pad mode : encodeur 1 = Volume du son 1
        self.assertGreater(st.sound_vol[('A', 1)], 100)
        self.assertEqual(st.sound_vol[('A', 1)], st.params[('A', 1)][0])
        press(st, 'mixer')
        st.mix_knobs[0].steps(0)
        for _ in range(30):
            m.handle(st, ('knob', 1, -4))             # mixeur : meme valeur
        self.assertEqual(st.sound_vol[('A', 1)], st.params[('A', 1)][0])
        st.sound_vol[('A', 1)] = st.params[('A', 1)][0] = 100
        st2, data = self.save_and_load()
        self.assertEqual(data['groups']['A']['sounds']['1']['params'][0], 100)
        data['groups']['A']['sounds']['1']['volume'] = 80     # ancien projet : les deux valeurs differaient
        (self.tmp / 'T1.fuzzy' / 'project.json').write_text(json.dumps(data))
        st3 = m.State()
        m.load_project(st3, 'T1')
        self.assertEqual((st3.sound_vol[('A', 1)], st3.params[('A', 1)][0]), (80, 80))

    def test_v6v6_plugin_sound_settings(self):
        """PLUG-IN : 3 Poly, 5 Volume (liste fermee), 6 Pan, 7 Pitch, pour tous les sons choisis ;
        valeurs sous les encodeurs ; 4 : rien ; liste SYNTH ouverte : 5 choisit dans la liste."""
        st = self.st
        press(st, 'plug_in')
        m.handle(st, ('button', 'select', True))
        m.handle(st, ('pad_on', 2, 100))              # sons 1 et 2 choisis
        m.handle(st, ('pad_off', 2))
        m.handle(st, ('button', 'select', False))
        self.assertEqual(m.plugin_targets(st), [1, 2])
        m.handle(st, ('knob', 3, 40))                 # Poly 4 -> 5
        self.assertEqual((st.poly[('A', 1)], st.poly[('A', 2)]), (5, 5))
        for _ in range(20):
            m.handle(st, ('knob', 3, 40))
        self.assertEqual(st.poly[('A', 1)], 16)
        m.handle(st, ('knob', 5, 40))                 # Volume +5
        self.assertEqual((st.sound_vol[('A', 2)], st.params[('A', 2)][0]), (105, 105))
        m.handle(st, ('knob', 6, -50))                # Pan -5
        self.assertEqual(st.params[('A', 1)][1], 59)
        for _ in range(30):
            m.handle(st, ('knob', 7, 40))             # Pitch : +24 au plus
        self.assertEqual(st.params[('A', 2)][2], 88)
        before = (dict(st.poly), dict(st.sound_vol), {k: list(v) for k, v in st.params.items()})
        m.handle(st, ('knob', 4, 200))                # 4 : rien (Velocity laisse de cote)
        self.assertEqual(before, (dict(st.poly), dict(st.sound_vol), {k: list(v) for k, v in st.params.items()}))
        self.assertEqual(m.plugin_left_labels(st, [1, 2])[:3], ['Mode ONE-SHOT', 'Release 150 ms', 'Poly 16'])
        texts = self.drawn_texts(m.draw_right, st)
        self.assertTrue({'Volume', '105', 'Pan', 'L5', 'Pitch', '+24 st'} <= set(texts))
        m.draw_left(st).save(OUT / 'v6v6_plugin_left.png')
        m.draw_right(st).save(OUT / 'v6v6_plugin_right.png')
        st.poly[('A', 2)] = 8                         # sons differents : « mixed »
        self.assertEqual(m.plugin_left_labels(st, [1, 2])[2], 'Poly mixed')
        press(st, 'screen_8')                         # liste SYNTH ouverte : 5 = la liste
        self.assertEqual(st.browse, 'synth')
        vol, sel = st.sound_vol[('A', 1)], st.synth_sel
        m.handle(st, ('knob', 5, 40))
        self.assertEqual((st.sound_vol[('A', 1)], st.synth_sel), (vol, sel + 1))
        press(st, 'screen_7')
        m.play_note(st, 'A', 1, 100, 60, 0.2)         # les reglages partent avec la note
        hit = [h for h in m.SOUND.sent if h[0] == 'hit'][-1]
        self.assertEqual((hit[3], hit[9], hit[10]), (84, 59 + st.group_pan['A'] - 64, 16))

    # ---- V6v7 : supprimer / copier / coller / annuler des sons ; voyant ARRANGER
    def pad(self, pad, *held):
        st = self.st
        for b in held:
            m.handle(st, ('button', b, True))
        m.handle(st, ('pad_on', pad, 100))
        m.handle(st, ('pad_off', pad))
        for b in held:
            m.handle(st, ('button', b, False))

    def test_v6v7_erase_pad_with_confirmation(self):
        st = self.st
        m.time = FakeTime()
        self.addCleanup(lambda: setattr(m, 'time', self._time))
        st.samples[('A', 3)] = '/x/03 Clap.wav'
        st.sound_names[('A', 3)] = 'MY CLAP'
        st.fx['A-03'][0] = {'file': '/x/rev.fzplugin', 'bypass': False}
        m.sync_samples(st)                            # le moteur a ce sample
        self.pad(3, 'erase')                          # hors BROWSER / PLUG-IN : ERASE + pad ne supprime rien
        self.pad(3, 'erase')
        self.assertIn(('A', 3), st.samples)
        press(st, 'plug_in')
        m.handle(st, ('button', 'erase', True))
        self.assertEqual(m.sound_for(st, 3), [])      # ERASE tenu : le pad ne joue pas
        m.handle(st, ('button', 'erase', False))
        self.pad(3, 'erase')                          # 1er geste : question
        self.assertIn(('A', 3), st.samples)
        self.assertTrue(st.toast[0].startswith('DELETE 03 MY CLAP?'))
        m.time.t += 4                                 # trop tard : nouvelle question
        self.pad(3, 'erase')
        self.assertIn(('A', 3), st.samples)
        self.pad(4, 'erase')                          # autre pad : la question change de pad
        self.pad(3, 'erase')
        self.assertIn(('A', 3), st.samples)
        self.pad(3, 'erase')                          # confirme : le son devient vide
        self.assertNotIn(('A', 3), st.samples)
        self.assertEqual((st.synth[('A', 3)], st.sound_name(3), st.fx['A-03'][0]), (0, 'Empty', None))
        self.assertIn(('/fuzzy/proto/sample', 0, 3, '', m.default_note(3), 30), m.SOUND.sent)
        self.pad(1, 'shift')                          # UNDO : tout revient
        self.assertEqual((st.samples[('A', 3)], st.sound_names[('A', 3)], st.fx['A-03'][0]['file']),
                         ('/x/03 Clap.wav', 'MY CLAP', '/x/rev.fzplugin'))
        self.assertEqual(st.toast[0], 'UNDO: delete A 03')
        self.pad(2, 'shift')                          # REDO
        self.assertNotIn(('A', 3), st.samples)
        self.pad(3, 'shift')                          # pad 3 = UNDO aussi
        self.assertIn(('A', 3), st.samples)

    def test_v6v7_copy_paste(self):
        st = self.st
        st.samples[('A', 1)] = '/x/kick.wav'
        st.env[('A', 1)]['mode'] = 'ADSR'
        st.params[('A', 1)][2] = 70
        st.fx['A-06'][0] = {'file': '/x/dist.fzplugin', 'bypass': False}
        press(st, 'plug_in')
        self.pad(12, 'shift')                         # rien de copie
        self.assertEqual(st.toast[0], 'Nothing copied: Shift + pad 11 first')
        self.pad(1)                                   # son 1 choisi
        self.pad(11, 'shift')                         # COPY
        self.pad(6)
        self.pad(12, 'shift')                         # PASTE sur 6
        self.assertEqual((st.samples[('A', 6)], st.env[('A', 6)]['mode'], st.params[('A', 6)][2]),
                         ('/x/kick.wav', 'ADSR', 70))
        self.assertEqual(st.fx['A-06'][0]['file'], '/x/dist.fzplugin')   # effets de la cible gardes
        self.pad(7)
        m.handle(st, ('button', 'select', True))      # plusieurs sons choisis : collage sur tous
        self.pad(8)
        m.handle(st, ('button', 'select', False))
        self.pad(12, 'shift')
        self.assertEqual((st.samples[('A', 7)], st.samples[('A', 8)]), ('/x/kick.wav', '/x/kick.wav'))
        self.pad(1, 'shift')                          # UNDO : 7 et 8 d'un coup
        self.assertNotIn(('A', 7), st.samples)
        self.assertNotIn(('A', 8), st.samples)
        self.assertIn(('A', 6), st.samples)

    def test_v6v7_undo_load_kit_synth_duplicate(self):
        app = self.browser_at_snare()
        st = self.st
        st.samples[('A', 1)] = '/old/kick.wav'
        self.br_wait(0.3)                             # essai de la snare
        press(st, 'screen_6')                         # LOAD
        self.pad(1, 'shift')                          # UNDO : le son d'avant l'essai
        self.assertEqual(st.samples[('A', 1)], '/old/kick.wav')
        self.pad(2, 'shift')                          # REDO : la snare
        self.assertEqual(st.samples[('A', 1)], str(app / 'b_snare.wav'))
        press(st, 'browser')
        press(st, 'plug_in')
        press(st, 'screen_8')                         # SYNTH : None sur le son 1
        for _ in range(6):
            m.handle(st, ('jog', 1))
        press(st, 'screen_8')
        self.assertNotIn(('A', 1), st.samples)
        self.pad(1, 'shift')
        self.assertEqual(st.samples[('A', 1)], str(app / 'b_snare.wav'))
        press(st, 'screen_6')                         # KIT : le groupe entier, et le nom du kit
        press(st, 'screen_6')
        self.assertEqual(st.kit_names['A'], 'Kit1')
        self.pad(1, 'shift')
        self.assertEqual((st.kit_names['A'], st.samples[('A', 1)]), ('', str(app / 'b_snare.wav')))
        m.handle(st, ('button', 'duplicate', True))   # DUPLICATE 1 -> 9, puis UNDO
        self.pad(1)
        self.pad(9)
        m.handle(st, ('button', 'duplicate', False))
        self.assertEqual(st.samples[('A', 9)], str(app / 'b_snare.wav'))
        self.pad(1, 'shift')
        self.assertNotIn(('A', 9), st.samples)
        for k in range(25):                           # 20 etapes au plus
            m.sound_undo_push(st, [('A', 1)], f's{k}')
        self.assertEqual((len(st.sound_undo), st.sound_undo[0]['label']), (20, 's5'))

    def test_v6v7_shift_labels_erase_light_and_arranger_blink(self):
        st = self.st
        m.time = FakeTime(1000.0)
        self.addCleanup(lambda: setattr(m, 'time', self._time))
        erase = 1 + m.BUTTON_SLOTS['erase']
        press(st, 'plug_in')
        self.assertEqual(m.button_frame(st)[erase], m.BTN_DIM)
        m.handle(st, ('button', 'shift', True))
        self.assertTrue({'UNDO', 'REDO', 'COPY', 'PASTE'} <= set(self.drawn_texts(m.draw_left, st)))
        m.draw_left(st).save(OUT / 'v6v7_plugin_shift.png')
        m.handle(st, ('button', 'shift', False))
        self.assertNotIn('COPY', self.drawn_texts(m.draw_left, st))
        press(st, 'plug_in')
        press(st, 'browser')
        self.assertEqual(m.button_frame(st)[erase], m.BTN_DIM)
        m.handle(st, ('button', 'shift', True))
        self.assertIn('PASTE', self.drawn_texts(m.draw_left, st))
        m.handle(st, ('button', 'shift', False))
        press(st, 'browser')
        arr = 1 + m.BUTTON_SLOTS['arranger']          # ARRANGER : page fermee, SONG arrete : doux
        self.assertEqual(m.button_frame(st)[arr], m.BTN_DIM)
        st.arr_on = True                              # SONG en marche, page fermee : clignote lentement
        m.time.t = 1000.0
        on = m.button_frame(st)[arr]
        m.time.t = 1001.0                             # 1,25 periode plus tard : eteint (doux)
        off = m.button_frame(st)[arr]
        self.assertEqual({on, off}, {m.BTN_BRIGHT, m.BTN_DIM})
        press(st, 'arranger')                         # page ouverte : vif, sans clignoter
        self.assertEqual(m.button_frame(st)[arr], m.BTN_BRIGHT)
        m.time.t = 1000.0
        self.assertEqual(m.button_frame(st)[arr], m.BTN_BRIGHT)

    # ---- V6y : petits points du pilote
    def test_v6y_duplicate_group_plays_the_copy(self):
        """DUPLICATE A -> B : B joue et modifie la copie (avant : l'ancienne grille, vide, restait
        jouee, et ce qu'on y ajoutait n'etait pas enregistre)."""
        st = self.st
        st.grids['A'][0][0] = (60, 100)
        m.duplicate_group(st, 'A')
        m.duplicate_group(st, 'B')
        self.assertIs(st.grids['B'], st.patterns['B'][st.pat_index['B']]['grid'])
        self.assertEqual(tuple(st.grids['B'][0][0]), (60, 100))
        st.group = 'B'
        st.grid[4][2] = (64, 90)                          # ajout dans B : enregistre avec le projet
        st2, _data = self.save_and_load('DUP')
        self.assertEqual(tuple(st2.patterns['B'][0]['grid'][4][2]), (64, 90))
        self.assertEqual(tuple(st2.grids['B'][0][0]), (60, 100))
        self.assertIsNone(st.grids['A'][4][2])            # A n'a pas bouge

    def test_v6y_scene_state_line(self):
        """SCENE : l'etat (PLAYING / STOPPED / SWITCHING...) sur sa ligne (avant : sous NAME)."""
        st = self.st
        press(st, 'scene')
        texts = self.drawn_texts(m.draw_right, st)
        self.assertIn('STOPPED', texts)
        self.assertNotIn('stopped', texts)
        st.playing = True
        self.assertIn('> PLAYING', self.drawn_texts(m.draw_right, st))
        m.draw_right(st).save(OUT / 'v6y_scene_right.png')
        st.pat_queue['A'] = 1
        self.assertIn('SWITCHING...', self.drawn_texts(m.draw_right, st))

    def test_v6y_random_uses_app_settings(self):
        """RANDOM lit les reglages RANDOM de l'appli (lignes, reglages, pourcentage) ; message
        « ARP RANDOM n% » comme l'appli."""
        saved = (m.APP_PLIST_DIR, m.APP_CONF_FILE)
        self.addCleanup(lambda: (setattr(m, 'APP_PLIST_DIR', saved[0]), setattr(m, 'APP_CONF_FILE', saved[1])))
        m.APP_PLIST_DIR = self.tmp / 'Preferences'
        m.APP_CONF_FILE = self.tmp / 'DAW Pulses.conf'
        self.assertEqual(m.arp_random_settings(), (0b111111, 0, 100))   # sans reglage : comme avant
        st = self.st
        st.nr_menu, st.nr_page = True, 2
        before = m.arp_cfg(st, st.group, st.sound)
        m.APP_CONF_FILE.write_text('[arpRandom]\namount=0\n')
        m.nr_screen_button(st, 'screen_4')                # 0 % : rien ne change
        self.assertEqual(st.toast[0], 'ARP RANDOM 0%')
        self.assertEqual(m.arp_cfg(st, st.group, st.sound)['steps'], before['steps'])
        m.APP_CONF_FILE.write_text('[arpRandom]\nlane0=false\nlane2=false\nlane3=false\nlane4=false\n'
                                   'lane5=false\nparam0=true\namount=100\n')
        self.assertEqual(m.arp_random_settings(), (0b10, 1, 100))
        import random as rnd
        changed_rate = False
        for seed in range(20):                            # seulement la velocite et la vitesse
            cfg = m.arp_cfg(st, st.group, st.sound)
            m.arp_randomize(cfg, [2, 4], rnd.Random(seed), lanes=0b10, params=1, amount=100)
            self.assertEqual([x[0] for x in cfg['steps']], [x[0] for x in before['steps']])
            self.assertEqual([x[2:] for x in cfg['steps']], [x[2:] for x in before['steps']])
            self.assertNotEqual([x[1] for x in cfg['steps']], [x[1] for x in before['steps']])
            self.assertIn(cfg['rate'], (3, 4, 5, 6, 7))
            self.assertEqual((cfg['dir'], cfg['octaves'], cfg['count']), (0, 0, 16))
            changed_rate |= cfg['rate'] != 5
        self.assertTrue(changed_rate)

    def test_v6y_select_light(self):
        """SELECT : doux en ARRANGER (SELECT + pad y ajoute une scene ; avant : eteint) ; vif quand
        il est tenu, partout (comme l'appli)."""
        st = self.st
        sel = 1 + m.BUTTON_SLOTS['select']
        self.assertEqual(m.button_frame(st)[sel], m.BTN_DIM)
        m.handle(st, ('button', 'select', True))
        self.assertEqual(m.button_frame(st)[sel], m.BTN_BRIGHT)
        m.handle(st, ('button', 'select', False))
        press(st, 'arranger')
        self.assertEqual(m.button_frame(st)[sel], m.BTN_DIM)
        m.handle(st, ('button', 'select', True))
        self.assertEqual(m.button_frame(st)[sel], m.BTN_BRIGHT)
        m.handle(st, ('button', 'select', False))

    def test_v6y_keyboard_plugin_edit(self):
        """KEYBOARD : plus de gamme a droite du bandeau (elle passait sous LINK) ; 8 EDIT si le son porte
        un plugin instrument ; aussi en Chords, sauf USER (8 = EDIT des accords)."""
        st = self.st
        press(st, 'keyboard')
        self.assertEqual(st.right_view, 'keyboard')
        b8 = 1 + m.BUTTON_SLOTS['screen_8']
        texts = self.drawn_texts(m.draw_right, st)
        self.assertNotIn('EDIT', texts)
        self.assertFalse([t for t in texts if t.startswith('Oct ')])
        self.assertEqual(m.button_frame(st)[b8], 0)
        n = len(m.SOUND.sent)
        press(st, 'screen_8')                             # sans plugin : rien
        self.assertFalse([x for x in m.SOUND.sent[n:] if x[0] == '/fuzzy/proto/plugin/edit'])
        plug = self.tmp / 'Synth.fzplugin'
        plug.write_text('<?xml version="1.0" encoding="UTF-8"?><FUZZYPLUGIN name="Dexed">'
                        '<PLUGIN name="Dexed" format="VST3" category="Synth" manufacturer="D" '
                        'file="/L/dexed.vst3" isInstrument="1"/></FUZZYPLUGIN>')
        st.samples[(st.group, st.sound)] = str(plug)
        self.assertIn('EDIT', self.drawn_texts(m.draw_right, st))
        self.assertEqual(m.button_frame(st)[b8], m.SCREEN_IDLE)
        m.draw_right(st).save(OUT / 'v6y_keyboard_edit.png')
        press(st, 'screen_8')
        self.assertIn(('/fuzzy/proto/plugin/edit', m.GROUPS.index(st.group), st.sound), m.SOUND.sent)
        self.assertIn(str(plug), st.fx_dirty)
        self.assertEqual(st.toast[0], 'Dexed: window on the computer')
        st.right_view = 'chords'                          # Chords (Chord Set non USER) : EDIT aussi
        st.chord_mode = 'HARM'
        self.assertIn('EDIT', self.drawn_texts(m.draw_right, st))
        m.draw_right(st).save(OUT / 'v6y_chords_edit.png')
        st.chord_mode = 'USER'                            # USER : 8 = EDIT des accords
        m.SOUND.sent.clear()
        press(st, 'screen_8')
        self.assertTrue(st.user_edit)
        self.assertFalse([x for x in m.SOUND.sent if x[0] == '/fuzzy/proto/plugin/edit'])
        press(st, 'screen_8')
        st.right_view = 'keyboard'
        press(st, 'mixer')                                # mixeur ouvert : pas d'EDIT du plugin
        self.assertIsNone(m.kb_plugin_key(st))

    def test_v6y_events_pattern_length(self):
        """EVENTS : Shift + encodeur 8 = longueur du pattern (grand LENGTH) ; encodeur 8 seul : duree
        de la note, comme avant ; longueur dans le titre."""
        st = self.st
        press(st, 'events')
        self.assertTrue(st.events_mode)
        start = st.length
        st.cursor = 0
        st.grid[0][st.sound - 1] = (60, 100)
        m.handle(st, ('button', 'shift', True))
        m.handle(st, ('knob', 8, 25))                     # encodeur 8 de cette vue : 25 = un pas
        m.handle(st, ('knob', 8, 25))
        m.handle(st, ('button', 'shift', False))
        self.assertEqual(st.length, start + 2)
        self.assertEqual(st.grid[0][st.sound - 1], (60, 100))   # la note n'a pas change
        self.assertIn('LENGTH', ' '.join(self.drawn_texts(m.draw_left, st)).upper())
        self.assertIn(f'Len {start + 2}', ' '.join(self.drawn_texts(m.draw_left, st)))
        self.assertIn('(Shift + encoder 8)', ' '.join(self.drawn_texts(m.draw_left, st)))
        m.draw_left(st).save(OUT / 'v6y_events_length.png')
        m.handle(st, ('knob', 8, 25))                     # sans Shift : duree de la note
        self.assertEqual(st.length, start + 2)
        self.assertEqual(m.cell_len(st.grid[0][st.sound - 1]), 2)
        self.assertIn('Shift + encoder 5: fine timing.  Shift + 8: pattern length.', self.drawn_texts(m.draw_right, st))

    def test_v6y1_events_short_note_piece_no_crash(self):
        """EVENTS : une note decalee qui deborde d'un poil sur le bord de la vue (fin d'une note en
        retard au debut de la page, debut d'une note en retard au bord droit) ne fait plus planter le
        pilote (avant : ValueError « x1 must be greater than or equal to x0 »), a tous les zooms."""
        st = self.st
        press(st, 'events')
        st.length = 256
        t = st.sound - 1
        for zoom in m.PR_ZOOMS:
            st.pr_zoom = zoom
            for r, off in ((zoom - 1, 1), (zoom - 1, 3), (zoom - 1, 12), (2 * zoom - 1, 12), (zoom, -12)):
                if r >= st.length:
                    continue
                st.grid[r][t] = m.make_cell(60, 100, 1, off)
                for cursor in (0, min(zoom, st.length - 1)):
                    st.cursor = cursor
                    m.draw_left(st)                   # ne plante pas
                st.grid[r][t] = None
        st.pr_zoom, st.cursor = 32, 32                # le cas signale : derniere ligne de la 1re page
        st.grid[31][t] = m.make_cell(60, 100, 1, 3)
        m.draw_left(st).save(OUT / 'v6y1_events_short_piece.png')

    # ---- V6y4 : son choisi par groupe, nouveau projet sans lien, noms « #2 » des copies de patterns
    def test_v6y4_each_group_remembers_its_sound(self):
        """Chaque groupe retrouve son dernier son choisi (avant : le numero restait celui de l'autre
        groupe : pad 5 dans A -> pad 5, vide, dans B) ; jamais choisi : 1er pad qui porte un son."""
        st = self.st
        st.sound = 5                                       # groupe A : son 5
        for k in range(1, 17):                             # A2 (banque 2) : un seul son, pad 3
            st.synth[('A2', k)] = 0
        st.samples[('A2', 3)] = str(self.tmp / 'kick.wav')
        press(st, 'group_b')
        self.assertEqual((st.group, st.sound), ('B', 1))   # jamais choisi : 1er pad qui porte un son
        st.sound = 2
        m.handle(st, ('button', 'shift', True))            # Shift + groupe : autre banque (A2)
        press(st, 'group_a')
        m.handle(st, ('button', 'shift', False))
        self.assertEqual((st.group, st.sound), ('A2', 3))
        m.handle(st, ('button', 'shift', True))
        press(st, 'group_a')                               # A2 -> A (banque 1) : son 5 retrouve
        m.handle(st, ('button', 'shift', False))
        self.assertEqual((st.group, st.sound), ('A', 5))
        press(st, 'group_b')                               # B : son 2 retrouve
        self.assertEqual((st.group, st.sound), ('B', 2))
        press(st, 'group_b')                               # meme groupe : rien ne change
        self.assertEqual(st.sound, 2)
        m.new_project(st)                                  # nouveau projet : memoire effacee
        self.assertEqual(st.group_sound, {})

    def test_v6y4_new_project_groups_not_linked(self):
        """Nouveau projet : chaque groupe prend la tonalite du groupe choisi, sans lien (avant : les
        liens du projet d'avant restaient, souvent « tous les groupes »)."""
        st = self.st
        st.linked = set(m.GROUPS)
        st.keys[st.group] = dict(st.keys[st.group], root=5)
        m.new_project(st)
        self.assertEqual(st.linked, set())
        self.assertTrue(all(st.keys[g] == st.keys[st.group] for g in m.GROUPS))
        self.assertEqual(m.link_label(st), m.link_label(st))   # pas de plantage du texte LINK

    def test_v6y4_pattern_copy_names(self):
        """DUPLICATE + pad et Paste : nom « NOM #2 », puis « #3 »... (le premier libre du groupe) ;
        sans nom : « P1 #2 » ; 8 lettres au plus ; copier « NOM #2 » donne « NOM #3 »."""
        st = self.st
        press(st, 'pattern')
        g = st.group
        st.patterns[g][0]['name'] = 'INTRO'
        m.handle(st, ('button', 'duplicate', True))
        m.handle(st, ('pad_on', 2, 100))                   # DUPLICATE + pad 2
        m.handle(st, ('pad_off', 2))
        self.assertEqual(st.patterns[g][1]['name'], 'INTRO #2')
        self.assertEqual(st.pat_index[g], 1)               # la copie devient le pattern choisi
        m.handle(st, ('pad_on', 3, 100))                   # copie de « INTRO #2 » -> « INTRO #3 »
        m.handle(st, ('pad_off', 3))
        m.handle(st, ('button', 'duplicate', False))
        self.assertEqual(st.patterns[g][2]['name'], 'INTRO #3')
        self.assertEqual(m.pattern_copy_name(st, g, 'VERSE1', 0, 9), 'VERSE1 #2')
        self.assertEqual(m.pattern_copy_name(st, g, 'ABCDEFGHIJKLMN', 0, 9), 'ABCDEFGHIJKLMN#2')   # 16 lettres (RC4b2f) : sans espace
        self.assertEqual(m.pattern_copy_name(st, g, 'ABCDEFGHIJKLMNOP', 0, 9), 'ABCDEFGHIJKLMN#2')   # coupe le nom
        self.assertEqual(m.pattern_copy_name(st, g, '', 4, 9), 'P5 #2')            # sans nom
        st.patterns[g][3] = m.new_pattern(16)              # Shift + pad 11 / 12 : copier / coller
        st.pat_index[g] = 2
        m.handle(st, ('button', 'shift', True))
        m.handle(st, ('pad_on', 11, 100)); m.handle(st, ('pad_off', 11))
        m.handle(st, ('button', 'shift', False))
        st.pat_index[g] = 3
        st.grids[g] = st.patterns[g][3]['grid']
        m.handle(st, ('button', 'shift', True))
        m.handle(st, ('pad_on', 12, 100)); m.handle(st, ('pad_off', 12))
        m.handle(st, ('button', 'shift', False))
        self.assertEqual(st.patterns[g][3]['name'], 'INTRO #4')

    # ---- V6v8 : instruments sur un pad (.sfz, .sf2 / .sf3, .dspreset ; plugins instruments)
    def inst_files(self, folder):
        """GM.sf2 (Piano, Strings, kit Standard), One.sf2 (1 preset), Kit.sfz, Keys.sfz, Perc.dspreset."""
        folder.mkdir(parents=True, exist_ok=True)
        make_sf2(folder / 'GM.sf2', [('Piano', 0, 0, [(21, 108)]), ('Strings', 0, 48, [(28, 96)]),
                                     ('Standard', 128, 0, [(36, 36), (38, 38), (40, 40), (42, 42), (46, 46)])])
        make_sf2(folder / 'One.sf2', [('Bells', 0, 14, [(60, 84)])])
        (folder / 'common.sfz').write_text('<group> ampeg_release=0.8\n')
        (folder / 'Kit.sfz').write_text('// kit\n#define $KICK 36\n#include "common.sfz"\n'
                                         '<control> default_path=samples/\n'
                                         '<region> sample=kick.wav key=$KICK\n'
                                         '<region> sample=snare.wav key=d2 /* caisse */\n'
                                         '<region> sample=rel.wav key=40 trigger=release\n'
                                         '<region> sample=hat.wav key=42 end=-1\n'
                                         '<region> sample=*sine key=44\n'
                                         '<region> sample=hat2.wav key=f#2\n')
        (folder / 'Keys.sfz').write_text('<region> sample=a.wav lokey=48 hikey=59\n<region> sample=b.wav lokey=60 hikey=71\n')
        (folder / 'Perc.dspreset').write_text(
            '<?xml version="1.0"?>\n<DecentSampler><groups release="0.5"><group>'
            '<sample path="k.wav" loNote="36" hiNote="36"/><sample path="s.wav" loNote="38" hiNote="38"/></group>'
            '<group enabled="false"><sample path="x.wav" loNote="50" hiNote="50"/></group>'
            '<!-- <sample path="y.wav" loNote="51" hiNote="51"/> -->'
            '<group><sample path="r.wav" loNote="39" hiNote="39" trigger="release"/></group></groups></DecentSampler>\n')
        return folder

    def test_v6v8_instrument_files_read_like_app(self):
        """Notes, nom, relachement et presets lus comme fzinst (instrument_format.h de l'appli)."""
        d = self.inst_files(self.tmp / 'inst')
        info = m.instrument_info(d / 'Kit.sfz')
        self.assertEqual((info['name'], info['keys'], info['release'], info['error']), ('Kit', [36, 38, 42], 0.8, ''))
        self.assertEqual(m.instrument_info(d / 'Keys.sfz')['keys'], list(range(48, 72)))
        self.assertEqual(m.instrument_release_ms(m.instrument_info(d / 'Keys.sfz')), 300)   # non precise
        self.assertEqual(m.instrument_release_ms(info), 800)
        perc = m.instrument_info(d / 'Perc.dspreset')
        self.assertEqual((perc['keys'], perc['release']), ([36, 38], 0.5))
        self.assertEqual(m.soundfont_presets(d / 'GM.sf2'), [(0, 0, 'Piano'), (0, 48, 'Strings'), (128, 0, 'Standard')])
        kit = m.instrument_info(f"{d / 'GM.sf2'}#preset=128:0")
        self.assertEqual((kit['name'], kit['keys']), ('Standard', [36, 38, 40, 42, 46]))
        self.assertEqual(m.instrument_info(d / 'GM.sf2')['name'], 'Piano')     # sans preset : le premier
        self.assertEqual(m.instrument_info(f"{d / 'GM.sf2'}#preset=3:3")['error'], 'preset not found in this SoundFont')
        (d / 'bad.sf2').write_bytes(b'RIFF0000WAVE')
        self.assertEqual(m.soundfont_presets(d / 'bad.sf2'), [])
        self.assertEqual(m.instrument_info(d / 'nothing.sfz')['error'], 'cannot read the file')
        self.assertEqual((m.kit_first_note([27, 36, 38]), m.kit_first_note([40, 41])), (36, 40))
        self.assertEqual(m.app_note_name(36), 'C2')                # comme session::noteName
        self.assertEqual(m.instrument_label(f"{d / 'GM.sf2'}#preset=128:0#key=38"), 'D2 Standard')
        self.assertEqual(m.instrument_label(str(d / 'Keys.sfz')), 'Keys')

    def inst_browser(self):
        """Navigateur ouvert sur un dossier d'instruments (racine epinglee), pre-ecoute en marche."""
        self.browser_setup()
        st = self.st
        d = self.inst_files(self.tmp / 'roots' / 'Instruments')
        (d / 'z_loop.wav').write_bytes(b'RIFF')
        st.br_pins = [str(d)]
        press(st, 'browser')
        st.br_dir = d
        m.browser_list(st)
        return st, d

    def br_select(self, name):
        st = self.st
        st.br_sel = self.browser_names().index(name)
        m.browser_schedule(st)

    def test_v6v8_browser_lists_instruments_without_trial(self):
        st, d = self.inst_browser()
        self.assertEqual(self.browser_names(), ['common.sfz', 'GM.sf2', 'Keys.sfz', 'Kit.sfz', 'One.sf2',
                                                'Perc.dspreset', 'z_loop.wav'])
        self.br_select('Keys.sfz')
        self.assertIsNone(st.br_due)                  # pas d'essai d'un instrument (long a charger)
        self.br_wait(1.0)
        self.assertNotIn(('A', 1), st.br_trial)
        texts = self.drawn_texts(m.draw_right, st)
        self.assertIn('INST', texts)
        self.assertIn('Instrument: LOAD one sound, Shift + LOAD drum kit', texts)
        self.br_select('GM.sf2')
        self.assertIn('Instrument: LOAD lists its sounds (Shift: drum kit)', self.drawn_texts(m.draw_right, st))
        m.draw_right(st).save(OUT / 'v6v8_browser_instruments.png')
        self.br_select('z_loop.wav')                  # un sample : essai comme avant
        self.assertIsNotNone(st.br_due)

    def test_v6v8_browser_load_sfz_one_sound_and_kit(self):
        st, d = self.inst_browser()
        st.samples[('A', 5)] = '/x/old.wav'
        st.group, st.sound = 'A', 5
        st.br_target = ('A', 5)
        self.br_select('Keys.sfz')
        press(st, 'screen_6')                         # LOAD : un son melodique
        self.assertEqual(st.samples[('A', 5)], str(d / 'Keys.sfz'))
        self.assertEqual((st.env[('A', 5)]['mode'], st.env[('A', 5)]['release']), ('ADSR', 300))
        self.assertIn(('/fuzzy/proto/sample', 0, 5, str(d / 'Keys.sfz'), m.default_note(5), 30), m.SOUND.sent)
        self.assertEqual(st.toast[0], 'INSTRUMENT KEYS: PLAY IT WITH THE KEYBOARD')
        self.assertTrue(st.br_open)                   # le navigateur reste ouvert
        self.pad(1, 'shift')                          # Shift + pad 1 : UNDO
        self.assertEqual(st.samples[('A', 5)], '/x/old.wav')
        st.samples[('A', 2)] = '/x/keep.wav'
        self.br_select('Kit.sfz')
        m.handle(st, ('button', 'shift', True))
        press(st, 'screen_6')                         # Shift + LOAD : kit, une note par pad
        m.handle(st, ('button', 'shift', False))
        self.assertEqual({p: st.samples.get(('A', p)) for p in (1, 2, 3, 7)},
                         {1: f"{d / 'Kit.sfz'}#key=36", 2: '/x/keep.wav', 3: f"{d / 'Kit.sfz'}#key=38",
                          7: f"{d / 'Kit.sfz'}#key=42"})
        self.assertEqual(st.env[('A', 3)]['mode'], 'ONE-SHOT')
        self.assertEqual(st.sound_name(3), 'D2 Kit')
        self.assertEqual(st.toast[0], 'KIT KIT: 3 PADS (PAD 1 = C2)')
        self.pad(1, 'shift')                          # UNDO : les 16 pads comme avant
        self.assertEqual((st.samples.get(('A', 1)), st.samples[('A', 5)]), (None, '/x/old.wav'))
        (d / 'Broken.sfz').write_text('nothing here')
        m.browser_list(st)
        self.br_select('Broken.sfz')
        press(st, 'screen_6')
        self.assertEqual(st.toast[0], 'Broken.sfz: no playable sample in this file')
        self.assertEqual(st.samples[('A', 5)], '/x/old.wav')

    def test_v6v8_browser_soundfont_presets(self):
        st, d = self.inst_browser()
        st.br_target = ('A', 1)
        self.br_select('One.sf2')                     # un seul instrument : charge tout de suite
        press(st, 'screen_6')
        self.assertEqual(st.samples[('A', 1)], f"{d / 'One.sf2'}#preset=0:14")
        self.assertEqual(st.sound_name(1), 'Bells')
        self.br_select('GM.sf2')
        press(st, 'screen_6')                         # la liste des instruments du SoundFont
        self.assertEqual([it[2] for it in st.br_presets['items']], ['Piano', 'Strings', 'Standard'])
        self.assertEqual(m.available_buttons(st) & {'screen_5', 'screen_8'}, set())   # sans legende : eteints
        m.handle(st, ('jog', 1))
        self.assertEqual(st.br_presets['sel'], 1)
        m.handle(st, ('button', 'shift', True))
        m.handle(st, ('jog', 1))                      # Shift + 4D : banque suivante (128 = batteries)
        m.handle(st, ('button', 'shift', False))
        self.assertEqual(st.br_presets['sel'], 2)
        texts = self.drawn_texts(m.draw_right, st)
        for t in ('LOAD', 'CANCEL', 'Drums', '001  Standard', 'LOAD: one sound.  Shift + LOAD: drum kit on 16 pads'):
            self.assertIn(t, texts)
        self.assertNotIn('PREHEAR', texts)
        m.draw_right(st).save(OUT / 'v6v8_soundfont_presets.png')
        press(st, 'screen_7')                         # CANCEL : retour aux fichiers, navigateur ouvert
        self.assertIsNone(st.br_presets)
        self.assertTrue(st.br_open)
        press(st, 'screen_6')
        m.handle(st, ('jog', -5))
        self.assertEqual(st.br_presets['sel'], 0)
        m.handle(st, ('button', 'shift', True))
        m.handle(st, ('jog', 1))
        press(st, 'screen_6')                         # Shift + LOAD dans la liste : kit
        m.handle(st, ('button', 'shift', False))
        self.assertIsNone(st.br_presets)
        self.assertEqual([st.samples.get(('A', p), '').split('#', 1)[-1] for p in (1, 3, 5, 7, 11)],
                         ['preset=128:0#key=36', 'preset=128:0#key=38', 'preset=128:0#key=40',
                          'preset=128:0#key=42', 'preset=128:0#key=46'])
        self.assertEqual(st.sound_name(11), 'A#2 Standard')
        m.draw_left(st).save(OUT / 'v6v8_browser_kit_pads.png')
        press(st, 'screen_6')                         # Piano : un son melodique
        m.handle(st, ('jog', -2))
        st.br_presets['sel'] = 0
        press(st, 'screen_6')
        self.assertEqual(st.samples[('A', 1)], f"{d / 'GM.sf2'}#preset=0:0")
        press(st, 'screen_6')                         # liste ouverte puis BROWSER : tout se ferme
        press(st, 'browser')
        self.assertFalse(st.br_open)
        self.assertIsNone(st.br_presets)

    def test_v6v8_plugin_instrument_load_edit_save(self):
        """PLUG-IN : 5 PLUGIN (liste des plugins instruments filtres comme dans l'appli), 5 LOAD ;
        7 EDIT ouvre la fenetre ; a l'enregistrement, reglages dans NOM.fuzzy/plugins/A-01.fzplugin."""
        self.fx_setup()
        st = self.st
        press(st, 'mixer')
        press(st, 'plug_in')
        self.assertTrue(st.plugin_mode)
        texts = self.drawn_texts(m.draw_right, st)
        self.assertIn('PLUGIN', texts)
        self.assertNotIn('EDIT', texts)
        self.assertNotIn('screen_7', m.available_buttons(st))   # 7 EDIT : seulement avec un plugin
        m.PLUGINS_XML.write_text(self.PLUGINS.replace(
            '<BLACKLISTED', '<PLUGIN name="Surge XT" format="LV2" category="Synth" manufacturer="Surge" '
            'file="/L/surge.lv2" isInstrument="1"/>\n  <PLUGIN name="Analog" format="AudioUnit" category="Synth" '
            'manufacturer="A" file="AudioUnit:Synths/aumu,anlg,x" isInstrument="1"/>\n  <BLACKLISTED'))
        press(st, 'screen_5')
        self.assertEqual(st.browse, 'plugin')
        self.assertEqual([p['name'] for p in st.inst_items], ['Analog', 'Dexed'])   # LV2 coupe dans l'appli
        texts = self.drawn_texts(m.draw_right, st)
        for t in ('LOAD', 'CANCEL', 'Dexed', 'Digital Suburban VST3', '1 / 2 instrument plugins'):
            self.assertIn(t, texts)
        m.draw_right(st).save(OUT / 'v6v8_plugin_list.png')
        m.handle(st, ('jog', 1))
        press(st, 'screen_5')                         # LOAD
        path = st.samples[('A', 1)]
        self.assertTrue(path.startswith(str(m.PLUGIN_SOUNDS_DIR)) and path.endswith('.fzplugin'))
        self.assertEqual(Path(path).read_text(), m.fzplugin_text(st.inst_items[1]))
        self.assertIn('isInstrument="1"', Path(path).read_text())
        self.assertEqual(st.env[('A', 1)]['mode'], 'ADSR')
        self.assertIsNone(st.browse)
        self.assertEqual(st.toast[0], 'PLUGIN DEXED: PLAY IT WITH THE KEYBOARD')
        self.assertEqual(st.sound_name(1), 'Dexed')
        texts = self.drawn_texts(m.draw_right, st)
        self.assertIn('EDIT', texts)
        self.assertIn('Plugin: Dexed', texts)
        self.assertIn('screen_7', m.available_buttons(st))
        m.draw_right(st).save(OUT / 'v6v8_plugin_sound.png')
        press(st, 'screen_7')                         # EDIT
        self.assertIn(('/fuzzy/proto/plugin/edit', 0, 1), m.SOUND.sent)
        self.assertEqual(st.fx_dirty, {path})
        st.project_name = 'PL1'
        st.saved_text = m.project_text(st)
        self.assertTrue(m.project_modified(st))
        sent, real_send = m.SOUND.sent, m.SOUND.send
        def engine_reply(address, *args):            # le moteur ecrit le fichier et repond
            real_send(address, *args)
            if address == '/fuzzy/proto/plugin/save':
                Path(args[2]).write_text(Path(path).read_text().replace('isInstrument', 'state="XYZ" isInstrument'))
                m.FX_SAVED[args[2]] = True           # comme la reponse /fuzzy/proto/plugin/saved
                m.FX_SAVED_EVENT.set()
        m.SOUND.send = engine_reply
        m.save_project(st)
        target = self.tmp / 'PL1.fuzzy' / 'plugins' / 'A-01.fzplugin'
        self.assertIn(('/fuzzy/proto/plugin/save', 0, 1, str(target)), sent)
        self.assertEqual(st.samples[('A', 1)], str(target))
        self.assertIn('state="XYZ"', target.read_text())
        self.assertEqual((st.fx_dirty, m.project_modified(st)), (set(), False))
        n = m.SOUND.count('/fuzzy/proto/sample')
        m.sync_samples(st)                            # deja charge : pas de rechargement
        self.assertEqual(m.SOUND.count('/fuzzy/proto/sample'), n)
        st2 = m.State()
        m.load_project(st2, 'PL1')
        self.assertEqual(st2.samples[('A', 1)], str(target))
        m.SOUND.send = real_send
        self.pad(1, 'shift')                          # UNDO : le son d'avant le plugin
        self.assertNotIn(('A', 1), st.samples)
        m.PLUGINS_XML.write_text(self.PLUGINS.replace('isInstrument="1"', 'isInstrument="0"'))
        press(st, 'screen_5')                         # aucun plugin instrument : message
        self.assertIsNone(st.browse)
        self.assertEqual(st.toast[0], 'No instrument plugin: scan them in DAW Pulses (Settings > Plugins)')

    def test_v6v8_plugin_load_on_selected_sounds_and_cancel(self):
        self.fx_setup()
        st = self.st
        press(st, 'mixer')
        press(st, 'plug_in')
        m.handle(st, ('button', 'select', True))
        for p in (2, 3):
            m.handle(st, ('pad_on', p, 100))
            m.handle(st, ('pad_off', p))
        m.handle(st, ('button', 'select', False))
        self.assertEqual(m.plugin_targets(st), [1, 2, 3])   # le son choisi et les pads 2, 3
        press(st, 'screen_5')
        press(st, 'screen_7')                         # CANCEL : rien ne change
        self.assertIsNone(st.browse)
        self.assertEqual({k for k in st.samples if k[0] == 'A'}, set())
        press(st, 'screen_5')
        press(st, 'screen_5')                         # LOAD : une instance par son choisi
        files = {st.samples[('A', p)] for p in (1, 2, 3)}
        self.assertEqual(len(files), 3)
        self.assertEqual({m.plugin_label(f) for f in files}, {'Dexed'})
        press(st, 'screen_7')                         # EDIT : le 1er son choisi
        self.assertIn(('/fuzzy/proto/plugin/edit', 0, 1), m.SOUND.sent)

    def test_r1_renamed_kit(self):
        # 25/12 : « Fuzzy Test Kit » devenu « Fuzzy Base Kit » : un projet d'avant retrouve ses sons
        now = m.KIT_DIRS[0] / 'Fuzzy Base Kit' / '01 Kick.wav'
        self.assertTrue(now.exists())
        old = str(now).replace('Fuzzy Base Kit', 'Fuzzy Test Kit')
        self.assertEqual(m.abs_path(old, Path('/tmp')), str(now))
        self.assertEqual(m.abs_path('/ailleurs/Fuzzy Test Kit/01 Kick.wav', Path('/tmp')), '/ailleurs/Fuzzy Test Kit/01 Kick.wav')


if __name__ == '__main__':
    unittest.main(verbosity=2)
