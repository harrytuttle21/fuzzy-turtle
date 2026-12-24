# Fuzzy DAW Pulses

Boîte à rythmes et station de musique à pads et à patterns, dans l'esprit de Maschine. Elle se joue à l'ordinateur ou
avec une **Maschine MK3 / Maschine+**. Licence : GPLv3.

*Pad- and pattern-based music app (C++ / Qt 6), driven by the computer or by a Maschine MK3 / Maschine+.*

État : en développement, utilisable. macOS (Intel et Apple Silicon) et Linux. L'interface est en anglais ; l'aide est
dans l'appli : **Help > How To**.

## Ce qu'elle fait

- **16 groupes de 16 sons** : samples, instruments (SFZ, SoundFont, Decent Sampler), plugins, sons de synthèse.
- **Patterns** : Piano Roll, Steps, Tracker, onglet Drums ; accords, arpège par son, Note Repeat, Humanize, Quantize.
- **Scènes et Song**, avec lancement en direct.
- **Batterie** : styles prêts (A / B / Fill), kits Fuzzy, signatures, fichiers `.fzdrum` et MIDI
  ([kits](../../docs/drum-kits.md), [rythmes](../../docs/drum-patterns.md)).
- **Mixer** : groupes et sons, effets par son, par groupe et sur le master, sorties séparées de la carte son.
- **Multi Audio** : pistes audio à côté des patterns ; export du mix et des pistes.
- **Plugins** VST3 et AU (pas VST2 ni CLAP) : ils suivent le tempo ; chacun peut tourner dans son propre processus.
- **Maschine** : pads, lumières et les deux écrans (patterns, scènes, mixer, navigateur, plugins, batterie, réglages…).
- **MIDI** : plusieurs entrées, une sortie, horloge envoyée ou reçue.

## Compiler et lancer (Mac)

Une seule fois :

```
brew install qtbase libusb hidapi pkgconf cmake
cd ~/Developer/fuzzy-turtle
cmake -S apps/daw-pulses -B apps/daw-pulses/build -DCMAKE_PREFIX_PATH="$(brew --prefix)"
```

Puis à chaque version :

```
cmake --build apps/daw-pulses/build -j8
open "apps/daw-pulses/build/Fuzzy DAW Pulses.app"
```

- Le moteur audio est compilé en même temps et rangé dans l'appli. La première fois, JUCE est téléchargé.
- Avec MacPorts : installer Qt 6, libusb et hidapi par `port`, sans l'option `CMAKE_PREFIX_PATH`.
- Appli pour Apple Silicon sans rien installer : GitHub > Actions > **Mac app (Apple Silicon)**.
- L'appli et le pilote Python (`prototypes/maschine-hid`) ne tournent pas en même temps : même Maschine, mêmes ports.

## Options

| Au lancement | Effet |
| --- | --- |
| `--no-maschine` | ne pas ouvrir la Maschine |
| `--no-engine` | ne pas démarrer le moteur audio |
| `--screenshot FICHIER` | enregistre une image de la fenêtre, puis quitte |

| Variable | Effet |
| --- | --- |
| `FUZZY_ENGINE` | chemin d'un autre moteur audio |
| `FUZZY_PLUGIN_CLOSE_DELAY` | âge minimum d'un plugin avant de le fermer, en secondes (2 à 120 ; 20 au départ) |
| `FUZZY_SCREEN_TIMING=1` | mesure des envois aux écrans de la Maschine |
| `FUZZY_CPU_LOG=1` | CPU de l'appli, toutes les 5 s |
| `FUZZY_KNOB_COUNT=1` | compte les crans de l'encodeur 1 |

Compilation sans le moteur : `-DFUZZY_BUNDLE_ENGINE=OFF`.

## Organisation du code

- `src/main_window.*` : la fenêtre. Ses fonctions sont rangées **par thème** dans `src/mw_*.cpp`
  (`mw_sounds.cpp`, `mw_drums.cpp`, `mw_project.cpp`…) ; `src/mw_maschine_*.cpp` : un fichier par mode de la Maschine.
- `src/sequencer.*`, `src/transport.*` : patterns, scènes, morceau ; lecture et tempo.
- `src/session.h` : l'état partagé (groupes, sons, couleurs).
- `src/engine_link.*`, `src/osc.*` : messages au moteur (OSC, ports 57390 et 57391).
- [`prototypes/pad-sound`](../../prototypes/pad-sound) : le moteur audio (JUCE), programme à part.
- [`libs/fuzzy-control`](../../libs/fuzzy-control) : la Maschine (pads, lumières, écrans).
- [`tests`](tests) : les tests.
