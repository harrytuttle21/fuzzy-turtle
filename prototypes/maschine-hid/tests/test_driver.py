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


if __name__ == '__main__':
    unittest.main(verbosity=2)
