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


class DriverTest(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())
        self._dir, m.PROJECTS_DIR = m.PROJECTS_DIR, self.tmp
        self._sound, m.SOUND = m.SOUND, FakeSound()
        self.st = m.State()

    def tearDown(self):
        m.PROJECTS_DIR, m.SOUND = self._dir, self._sound
        shutil.rmtree(self.tmp, ignore_errors=True)

    def save_and_load(self, name='T1'):
        self.st.project_name = name
        m.save_project(self.st)
        st2 = m.State()
        m.load_project(st2, name)
        return st2, json.loads((self.tmp / f'{name}.fuzzy' / 'project.json').read_text())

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

    # ---- limites connues (V6s1) : ces tests decrivent ce qui manque encore.
    # Ils sont « attendus en echec » ; quand la V6s1 sera faite, ils passeront (et il faudra
    # retirer @unittest.expectedFailure).
    @unittest.expectedFailure
    def test_v6s1_arp_key_survives_resave(self):
        """Un projet de DAW Pulses avec l'Arp d'un son, ouvert puis reenregistre par le pilote :
        la cle « arp » du son doit rester."""
        arp = {'on': True, 'rate': '1/32', 'dir': 2, 'octaves': -1, 'count': 12, 'swing': 30,
               'steps': [[1, 100, 1, 0, 1, 100]] * 16}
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

    @unittest.expectedFailure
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

if __name__ == '__main__':
    unittest.main(verbosity=2)
