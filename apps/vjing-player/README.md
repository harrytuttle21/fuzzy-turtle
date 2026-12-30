# Fuzzy VJing Player

Mix videos live: 16 clips, two layers, a crossfader, a full-screen output on a second screen.

*Mélanger des vidéos en direct : 16 clips, deux couches, un crossfader, une sortie plein écran sur un second écran.*

**Status / État:** 0.3.1, VJ3a: projects and banks (C++ / Qt 6 / FFmpeg, macOS and Linux). / *Projets et banques.*

- Reads H.264, HEVC, ProRes, HAP, DXV, MJPEG, VP8, VP9, MPEG-2, MPEG-4, GIF, PNG, JPEG. Sound is not played. / *Le son n'est pas joué.*
- The first pictures of every clip wait in memory: a clip starts at once. / *Les premières images de chaque clip attendent en mémoire : le départ est immédiat.*
- The output has its own thread: an open menu does not freeze it. / *La sortie a son propre fil : un menu ouvert ne la fige pas.*
- Up to 16 banks of 16 clips. The bank you see is ready first; the others are prepared while there is memory left. / *Jusqu'à 16 banques de 16 clips. Celle qu'on voit est prête en premier ; les autres se préparent tant qu'il reste de la mémoire.*
- Projects: a folder `NAME.fuzzy` (the common format of the suite). The videos stay where they are; **Save with videos** copies them in, to take the show to another computer. Videos that moved are looked for near the project. / *Projets : un dossier `NOM.fuzzy`. Les vidéos restent à leur place ; **Save with videos** les copie dedans, pour emporter le spectacle.*
- Everything is kept as you go, saved or not: the app opens again where you left it, effects off. / *Tout est gardé au fur et à mesure, enregistré ou non : l'appli se rouvre où tu l'as laissée, effets éteints.*
- Six effects per layer: color, negative, black and white, grain, VHS, kaleidoscope; each can jump on the beat. All off at launch. / *Six effets par couche, chacun peut suivre le tempo. Tous éteints au lancement.*
- Five blend modes: mix, add, screen, multiply, difference. Tempo typed or tapped. / *Cinq modes de fusion. Tempo tapé au clavier ou au Tap.*
- Strobe on the beat, over the whole output. **Flashes can trigger seizures in photosensitive people: warn the audience.** The strobe and the "Beat" effects start at most 3 times per second, together; a clip that flashes by itself is not limited. / *Strobe en mesure sur toute la sortie. **Les flashs peuvent déclencher des crises chez les personnes photosensibles : prévenir le public.** Le strobe et les effets « Beat » partent ensemble, 3 fois par seconde au plus ; un clip qui clignote tout seul n'est pas limité.*
- Panic (`Esc`): black, or a picture of yours. / *Panic (`Échap`) : noir, ou une image à toi.*
- Projector unplugged: the app goes on, and the output comes back with the cable. / *Projecteur débranché : l'appli continue, et la sortie revient avec le câble.*
- Power: 720p at 30 fps next to DAW Pulses, 1080p at 30, or 1080p at 60.

Coming / *À venir* : HAP conversion, reverse, MIDI (VJ3); Maschine (VJ4); webcam, Ableton Link (VJ5).

## Build / Compiler

    cmake -S apps/vjing-player -B apps/vjing-player/build -DCMAKE_PREFIX_PATH="$(brew --prefix)"
    cmake --build apps/vjing-player/build -j8 && open "apps/vjing-player/build/Fuzzy VJing Player.app"

Needs Qt 6.7 or later (`qtbase`). The first time, a small FFmpeg is made inside the build folder: a few minutes, nothing is installed. / *Il faut Qt 6.7 ou plus récent (`qtbase`). La première fois, un petit FFmpeg est fabriqué dans le dossier de compilation : quelques minutes, rien n'est installé.*

The app is tied to the Qt it was built with: after a `brew upgrade` that changes Qt, build it again before using it. The ready-made app carries its own Qt. / *L'appli est liée au Qt de sa compilation : après un `brew upgrade` qui change Qt, la recompiler avant de s'en servir. L'appli prête à l'emploi contient son propre Qt.*

Ready-made app for Apple Silicon: GitHub > Actions > **Mac app (Apple Silicon)** > Run workflow. / *Appli prête à l'emploi pour Apple Silicon : même endroit.*

## Tests

    apps/vjing-player/tests/run.sh

## Keys / Touches

`1234 / AZER / QSDF / WXCV` play the 16 clips (QWERTY: Keyboard menu) · `↑` `↓` previous and next bank · `←` `→` crossfader · `T` tap the tempo · `Esc` panic, and back · Cmd+Return output on or off · Shift+Cmd+O output settings · Cmd+N, Cmd+O, Cmd+S project · Shift+Cmd+A add videos

## Licences

The app is GPLv3. FFmpeg 8.0.1 (LGPL 2.1 or later) is built by `cmake/get_ffmpeg.sh` from the official sources.
