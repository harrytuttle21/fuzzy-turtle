# Créer un kit de batterie Fuzzy à la main

*How to make a Fuzzy drum kit by hand; the English version is in the app: Help > How To.*

Un kit est un simple dossier rangé dans `Musique/Fuzzy Kits` (`~/Music/Fuzzy Kits` ; un autre dossier :
**Settings > General > Kits Folder**). Le nom du dossier est le nom du
kit. Seuls les sons sont obligatoires.

```
~/Music/Fuzzy Kits/
  Mon Kit/
    01 Kick.wav
    02 Snare.wav
    03 Closed HH.wav
    04 Open HH.wav
    ...
    roles.txt      (facultatif)
    kit.json       (facultatif)
```

Le plus simple pour commencer : dans l'appli, **File > Export Drum Kit...**, puis modifier les fichiers obtenus.

## 1. Les sons

- 16 sons au plus ; formats : `wav`, `aif`, `aiff`, `flac`, `ogg`, `mp3`, `m4a`.
- **Numérotés** : chaque nom commence par le numéro du pad, de `01` à `16`. Un numéro absent laisse son pad vide.
- **Pas numérotés** (ou un numéro en double) : les sons remplissent les pads dans l'ordre alphabétique.
- Le pilote Python suit toujours l'ordre alphabétique : un kit avec des numéros manquants y est resserré.

## 2. roles.txt

Fichier texte simple (UTF-8). Une ligne par pad : le numéro, puis le nom (16 lettres au plus). `#` : commentaire.

```
# Mon Kit
01 Kick
02 Snare
03 Closed HH
04 Open HH
13 Shaker
```

- Ces noms s'affichent dans l'onglet Drums et sur la Maschine.
- Les styles (Drums Pattern) écrivent sur le pad qui porte le rôle. Noms reconnus : Kick (BD), Snare (SD),
  Closed HH (CH, closed hat), Open HH (OH, open hat), Clap, Rim, Low Tom, Mid Tom, High Tom, Crash, Ride, Cowbell,
  Tambourine (ou Shaker), Conga Hi (ou Conga, Bongo), Conga Lo, Perc.
- Sans ce fichier : les rôles sont ceux de cette liste, dans l'ordre, du pad 1 au pad 16.
- Dans l'appli, le bouton **Edit Roles** crée ou ouvre ce fichier, et le relit quand il est enregistré.

## 3. kit.json

Les réglages des pads. N'écrire que ce qui est utile : le reste du pad ne change pas.

```json
{
  "format": "fuzzy-kit",
  "version": 1,
  "sounds": {
    "1": { "volume": 110, "pitch": 62 },
    "3": { "cuts": [4] }
  }
}
```

Ici, le pad 1 est plus fort et 2 demi-tons plus bas ; le pad 3 (charleston fermée) coupe le pad 4 (ouverte).
`"format": "fuzzy-kit"` est obligatoire.

| Clé | Valeurs | Effet |
|---|---|---|
| `volume` | 0 à 127 (100 : normal) | volume du son |
| `pan` | 0 à 127 (64 : centre) | gauche / droite |
| `pitch` | 40 à 88 (64 : d'origine) | hauteur, 1 = un demi-ton |
| `cutoff` | 0 à 127 | filtre |
| `release` | 5 à 5000 | fin du son, en millisecondes |
| `polyphony` | 1 à 16 | voix en même temps |
| `reverse` | `true` / `false` | à l'envers |
| `mode` | 0 One-shot, 1 Gate, 2 Loop, 3 Loop SP, 4 Audio, 5 Audio SP | façon de jouer |
| `loop` | `{ "start": 0.0, "end": 1.0 }` | partie du fichier jouée (0 = début, 1 = fin) |
| `cuts` | liste de pads, `[4]` | pads que ce pad coupe |
| `links` | liste de pads, `[2, 5]` | pads joués en même temps |
| `label` | texte (16 lettres) | nom du son |
| `color` | `"#ff8800"` | couleur du pad |

### Ranger les pads autrement : `pads`

À côté de `sounds`, `pads` donne les 16 noms de fichiers dans l'ordre des pads (`""` : pad vide). Il passe avant les
numéros des fichiers. Sans `roles.txt`, les rôles sont alors les noms des fichiers sans leur numéro.

```json
"pads": ["01 Kick.wav", "02 Snare.wav", "03 Closed HH.wav", "04 Open HH.wav", "06 Rim.wav", "05 Clap.wav", "", ...]
```

Les kits Fuzzy s'en servent depuis la Drums 3 (ordre de la MC-101, Kick en pad 1) : 1 Kick, 2 Snare, 3 Closed HH,
4 Open HH, 5 Rim, 6 Clap, 7 Low Tom, 8 Mid Tom, 9 High Tom, 10 Crash, 11 Ride, 12 Tambourine, 13 Cowbell, 14 Perc,
15 Conga Hi, 16 Conga Lo. Les fichiers n'ont pas changé de nom : les anciens projets retrouvent leurs sons. Le pilote
Python ne lit pas `pads` : il garde l'ordre des numéros.

Une faute dans le fichier (une virgule en trop, par exemple) : le kit se charge sans ses réglages, et la ligne du bas
de la fenêtre indique où est la faute.

## 4. Essayer, supprimer

- Le kit apparaît dans la liste **Kit** de l'onglet Drums ; sur la Maschine : **PLUG-IN**, **6 KIT**, la 4D, puis
  **LOAD**.
- Après une modification de `kit.json` ou des sons, recharger le kit.
- **File > Delete Drum Kit...** met un kit de `Fuzzy Kits` à la corbeille. Les projets qui l'utilisent perdent ses sons.
