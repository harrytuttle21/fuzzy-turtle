# Fuzzy Quick Audio Editor

Open a sound, cut it, export it, in a few gestures. The original file is never changed: every edit is a list of pieces, and Undo has no limit.

*Ouvrir un son, le couper, l'exporter, en quelques gestes. Le fichier d'origine n'est jamais modifié : le montage est une liste de morceaux, et on annule sans limite.*

**Status / État:** 0.15.0, AE6b (C++ / Qt 6 / JUCE, macOS and Linux).

- Open and export WAV, AIFF, FLAC, MP3, OGG; optional title, artist and album. / *Ouvre et exporte WAV, AIFF, FLAC, MP3, OGG ; titre, artiste et album facultatifs.*
- Cut, Copy, Paste, Delete, Trim, Split, Duplicate, Silence, Reverse, Fade In, Fade Out, Volume and pan, Normalize (peak or LUFS), mono / stereo.
- Drop a sound on the wave: it goes in there, as a named part. / *Déposer un son sur l'onde : il entre là, comme une partie à son nom.*
- Drop several sounds, even with nothing open: one new track each, all starting where they are dropped, one Undo. With Option (Alt): one after the other on one track. / *Déposer plusieurs sons, même sans rien d'ouvert : une piste neuve chacun, tous au même endroit, un seul Undo. Avec Option (Alt) : bout à bout sur une piste.*
- Named parts (Split, `S`), one file per part on export; named markers (`M`). / *Parties nommées (Split, `S`), un fichier par partie à l'export ; repères nommés (`M`).*
- `.fuzzy` project: the edits and the path of the sound, not a copy of it. / *Projet `.fuzzy` : le montage et le chemin du son, pas une copie.*
- A few milliseconds of crossfade at every cut, so no click. / *Quelques millisecondes de fondu à chaque coupe : pas de clic.*
- Record (`R`) from any input, at the cursor: “Take 1”, “Take 2”… written to disk as they come, in the project or in Music/Fuzzy Recordings. / *Enregistrer (`R`) depuis une entrée au choix, au curseur : « Take 1 », « Take 2 »… écrites au fur et à mesure, dans le projet ou dans Musique/Fuzzy Recordings.*
- Audio Settings: output and input devices, and their channels; the rate of a card is never changed. / *Réglages audio : sortie, entrée et leurs canaux ; la fréquence d'une carte n'est jamais changée.*
- Tracks (up to 16): volume, pan, Mute, Solo and a Master with peak and LUFS; export the mix, or one file per track. Tools act on the chosen track, or on All Tracks. / *Pistes (16 au plus) : volume, pan, Mute, Solo, et un Master avec crête et LUFS ; export du mix, ou un fichier par piste. Les outils agissent sur la piste choisie, ou sur toutes (All Tracks).*
- Mixer (`X`): one strip per track, with effects, pan, volume and level, next to the Master; in place of the waves, or in its own window (Detach). / *Mixer (`X`) : une voie par piste, avec effets, pan, volume et vumètre, à côté du Master ; à la place des ondes, ou dans sa fenêtre (Detach).*
- Four buses, with their own effects; four sends per track. Export: one file per track, and one per bus. / *Quatre bus, avec leurs effets ; quatre envois par piste. Export : un fichier par piste, et un par bus.*
- Outputs 1-2, 3-4… for the Master, each track, each bus and the click (Out, at the bottom of a strip). / *Sorties 1-2, 3-4… pour le Master, chaque piste, chaque bus et le métronome (Out, en bas d'une voie).*
- Backspace deletes the tracks whose name was clicked last (it asks if they have sounds); after a click in the waves, the selection. File > Open Recent. / *Backspace supprime les pistes dont on vient de cliquer le nom (question s'il y a du son) ; après un clic dans les ondes, la sélection. File > Open Recent.*
- Record while the other tracks play; the take falls in place, and Alignment (measured with a cable) corrects the rest. Drag a sound by its name to move it. / *Enregistrer pendant que les autres pistes jouent ; la prise tombe en place, et Alignment (mesuré avec un câble) corrige le reste. Glisser un son par son nom pour le déplacer.*
- Fuzzy effects (`F`): four per track and on the Master, heard at once, written only on export; side-chain on the Compressor. / *Effets Fuzzy (`F`) : quatre par piste et sur le Master, entendus tout de suite, écrits seulement à l'export ; side-chain sur le Compressor.*
- VST3 and AU effects in the same slots: the plugin list of DAW Pulses, or its own search (Play > Plugin Settings); each plugin in its own process, so one that crashes does not close the app. Instruments are not hosted. / *Effets VST3 et AU dans les mêmes cases : la liste de plugins de DAW Pulses, ou sa propre recherche (Play > Plugin Settings) ; chaque plugin dans son processus : s'il plante, l'appli reste ouverte. Pas d'instruments.*
- Undo also for the settings of a plugin; a plugin in another folder is found again, and its other format (VST3, AU) is offered. / *Undo aussi pour les réglages d'un plugin ; un plugin rangé ailleurs est retrouvé, et son autre format (VST3, AU) est proposé.*
- Tempo, metronome (`K`) and count-in; the click is never recorded nor exported. / *Tempo, métronome (`K`) et décompte ; le clic n'est ni enregistré ni exporté.*
- Several tracks at once: Cmd + click or Shift + click their names, then any tool acts on each of them (a fade goes at the end of each one), one Undo; Copy Effects to Selected Tracks. / *Plusieurs pistes à la fois : Cmd + clic ou Shift + clic sur leurs noms, puis chaque outil agit sur chacune (un fondu va à la fin de chacune), un seul Undo ; Copy Effects to Selected Tracks.*
- Open takes several sounds: one track each. Right-click in the empty part of a track: Open Sound Here. / *Open accepte plusieurs sons : une piste chacun. Clic droit dans le vide d'une piste : Open Sound Here.*
- Two mouse modes: Move (`V`), drag a sound or the view; Select (`A`), drag to choose a part. Shift + drag chooses a part in both. Wheel: the tracks; Shift + wheel: time; Cmd + wheel: width; Option + wheel: height. / *Deux modes de souris : Move (`V`), glisser un son ou la vue ; Select (`A`), glisser pour choisir une partie. Shift + glisser la choisit dans les deux. Molette : les pistes ; Shift + molette : le temps ; Cmd + molette : la largeur ; Option + molette : la hauteur.*
- Themes (View > Theme): Dark, Light, High Contrast, System, which follows the computer, or Same as Fuzzy Hub; changed at once, even while playing. / *Thèmes (View > Theme) : Dark, Light, High Contrast, System, qui suit l'ordinateur, ou Same as Fuzzy Hub ; changés tout de suite, même pendant la lecture.*
- A rescue copy is offered after a crash. / *Une copie de secours est proposée après un plantage.*

## Build / Compiler

    cmake -S apps/audio-editor -B apps/audio-editor/build -DCMAKE_PREFIX_PATH="$(brew --prefix)"
    cmake --build apps/audio-editor/build -j8 && open "apps/audio-editor/build/Fuzzy Quick Audio Editor.app"

Needs Qt 6 (`qtbase`), and on Linux the headers of X11, Xext, ALSA, FreeType and Fontconfig; JUCE is downloaded the first time; LAME (MP3) is in `libs/third-party/lame`. / *Il faut Qt 6 (`qtbase`), et sous Linux les en-têtes de X11, Xext, ALSA, FreeType et Fontconfig ; JUCE est téléchargé la première fois ; LAME (MP3) est dans `libs/third-party/lame`.*

Ready-made app for Apple Silicon: GitHub > Actions > **Mac app (Apple Silicon)** > Run workflow. / *Appli prête à l'emploi pour Apple Silicon : même endroit.*

## Tests

    apps/audio-editor/tests/run.sh

No sound card needed, the real settings are not touched. / *Sans carte son, les vrais réglages ne sont pas touchés.*

## Shortcuts / Raccourcis

Space play or stop · R record · F effects · K click · Cmd+, audio settings · Shift+Cmd+T add a track · Shift+Cmd+A all tracks · S split · M marker · V move mode · A select mode · X mixer · Cmd+S save project · Cmd+X / C / V · Backspace delete · Cmd+T trim · Cmd+D duplicate · Cmd+R reverse · L loop · Home start · Cmd+Z / Shift+Cmd+Z · Cmd+E export · Cmd+0 show all · Cmd+2 zoom to selection · Esc cancel · Return apply
