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


if __name__ == '__main__':
    unittest.main(verbosity=2)
