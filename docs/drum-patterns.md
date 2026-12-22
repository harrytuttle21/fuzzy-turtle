# Les rythmes Fuzzy : fichiers `.fzdrum` et MIDI

*Fuzzy drum patterns (`.fzdrum`) and MIDI drums; a short English version is in the app: Help > How To.*

## 1. Le dossier

`Musique/Fuzzy Drums` (`~/Music/Fuzzy Drums` ; un autre dossier : **Settings > General > Drum Patterns Folder**).
Chaque fichier `.fzdrum` de ce dossier est dans la liste **Drums Pattern**, après les styles de l'appli, et sur la
Maschine (**8 STYLE**, marqué MY DRUMS). Le nom du fichier est le nom du rythme (11 lettres au plus dans la liste). Un
nom déjà pris par un style devient « Funk 2 ».

- **File > Export Drum Pattern...** : le rythme affiché (ses parties A, B et Fill, ou le pattern seul).
- **File > Import Drum Pattern...** : copie un fichier dans le dossier et le charge.

## 2. Le format `.fzdrum`

Un fichier texte (JSON), par **rôle** et non par pad : le rythme va sur n'importe quel kit.

```json
{
  "format": "fuzzy-drums",
  "version": 1,
  "bpm": 100,
  "signature": "4/4",
  "patterns": {
    "A": {
      "length": 16,
      "lines": {
        "Kick": [[1, 127], [9, 100]],
        "Snare": [[5, 127], [13, 127, 2]],
        "Closed HH": [1, 3, 5, 7, 9, 11, 13, 15]
      }
    },
    "B": { "length": 16, "lines": { "Kick": [1, 5, 9, 13] } },
    "Fill": { "length": 16, "lines": { "Snare": [1, 2, 3, 4] } }
  }
}
```

- `bpm` : tempo conseillé (celui du projet ne change pas).
- `signature` : 2/4, 3/4, 4/4, 5/4, 5/8, 6/8, 7/8, 9/8 ou 12/8. Une partie peut avoir la sienne.
- `A` est obligatoire ; `B` et `Fill` sont facultatifs.
- `length` : nombre de pas (1 à 256). Un pas = une double croche.
- `lines` : le rôle (les noms de [drum-kits.md](drum-kits.md)), puis ses notes. Une note est le numéro du pas, à partir
  de 1, ou `[pas, force, décalage, durée, demi-tons]`, dont seul le pas est obligatoire :
  - force : 1 à 127 (100) ;
  - décalage : -12 à 12, en 1/24 de pas (0) ;
  - durée : en pas (1) ;
  - demi-tons : -48 à 48 (0).
- Un rôle absent du kit est laissé de côté ; la ligne du bas de la fenêtre le dit.

## 3. MIDI

- **File > Export Drums as MIDI...** : un fichier par pattern (ou A, B et Fill, 3 fichiers), canal 10, avec le tempo, la
  signature, les accents, les décalages et le Shuffle du projet.
- **File > Import MIDI...**, choix **Drums** : un nouveau pattern ; chaque note va sur le pad qui a son rôle.

| Rôle | Note | Rôle | Note |
|---|---|---|---|
| Kick | 36 | High Tom | 48 |
| Snare | 38 | Crash | 49 |
| Closed HH | 42 | Ride | 51 |
| Open HH | 46 | Tambourine | 54 |
| Rim | 37 | Cowbell | 56 |
| Clap | 39 | Perc | 62 |
| Low Tom | 41 | Conga Hi | 63 |
| Mid Tom | 45 | Conga Lo | 64 |

Ce sont les notes des pads de la MC-101. Un groupe envoyé en MIDI avec **Drums** coché (Settings > MIDI) les utilise
aussi ; en réception : **Play the drums**.

**MC-101 / MC-707** : ranger le fichier `.mid` dans `ROLAND/GROOVEBOX/MIDI` sur la carte SD, puis choisir un clip vide,
LOAD MIDI. Tout le fichier va dans un seul clip, de 128 pas au plus.
