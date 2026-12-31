# Fuzzy VJing Player

Mix videos live: 16 clips, two layers, a crossfader, a full-screen output on a second screen.

*Mélanger des vidéos en direct : 16 clips, deux couches, un crossfader, une sortie plein écran sur un second écran.*

**Status / État:** 0.11.0, VJ6c: text over the video (C++ / Qt 6 / FFmpeg, macOS and Linux). / *Du texte par-dessus la vidéo.*

- Reads H.264, HEVC, ProRes, HAP, DXV, MJPEG, VP8, VP9, MPEG-2, MPEG-4, GIF, PNG, JPEG. Sound is not played. / *Le son n'est pas joué.*
- The first pictures of every clip wait in memory: a clip starts at once. / *Les premières images de chaque clip attendent en mémoire : le départ est immédiat.*
- The output has its own thread: an open menu does not freeze it. / *La sortie a son propre fil : un menu ouvert ne la fige pas.*
- Up to 16 banks of 16 clips. The bank you see is ready first; the others are prepared while there is memory left. / *Jusqu'à 16 banques de 16 clips. Celle qu'on voit est prête en premier ; les autres se préparent tant qu'il reste de la mémoire.*
- Projects: a folder `NAME.fuzzy` (the common format of the suite). The videos stay where they are; **Save with videos** copies them in, to take the show to another computer. Videos that moved are looked for near the project. / *Projets : un dossier `NOM.fuzzy`. Les vidéos restent à leur place ; **Save with videos** les copie dedans, pour emporter le spectacle.*
- Everything is kept as you go, saved or not: the app opens again where you left it, effects off. / *Tout est gardé au fur et à mesure, enregistré ou non : l'appli se rouvre où tu l'as laissée, effets éteints.*
- **Optimize for live** (right-click a clip, or File menu for the whole bank): makes a HAP copy in the project folder, `NAME.fuzzy/optimized`. It costs almost nothing to play and it can play in **Reverse**, but it is big: about 1.9 GB per minute in 1080p at 30 fps, 0.8 GB in 720p. The original is never touched, and plays if the copy is lost. The work waits while the output is on. / *Clic droit sur un clip, ou menu File pour toute la banque : fait une copie HAP dans le dossier du projet. Elle ne coûte presque rien à lire et se lit à l'envers (**Reverse**), mais elle est grosse : environ 1,9 Go par minute en 1080p à 30 images par seconde, 0,8 Go en 720p. L'original n'est jamais touché, et prend la suite si la copie disparaît. Le travail attend quand la sortie est allumée.*
- Twelve effects per layer, on two pages: color, negative, black and white, grain, VHS, kaleidoscope; mirror, split, zoom, echo, pixels, posterize. Each can jump on the beat. An orange dot tells that an effect of the other page is on. All off at launch. / *Douze effets par couche, sur deux pages ; chacun peut suivre le tempo. Un point orange : un effet de l'autre page est allumé. Tous éteints au lancement.*
- **Shapes**: right-click an empty place, New shape. Circle, square, triangle, star, cross or bands; full or outline, colour, size, number, rotation, and it can grow on the beat. Press its key: it shows over both videos and their effects; press again: it goes. Backspace, or the yellow × on the output preview, removes it too. One shape at a time. / *Formes : clic droit sur une place vide, New shape. Un appui sur sa touche la montre par-dessus les vidéos et leurs effets, un autre l'enlève (Retour arrière aussi). Une seule à la fois.*
- **Text**: right-click an empty place, New text. Type it, then Enter: the audience never sees a text being typed, only the finished one. Font, colour, size, still, sideways or upwards, on the beat. Press its key to show it, in front of the shape: one shape and one text can be on together. While you type, the keyboard does not play clips; Enter gives it back. / *Texte : clic droit sur une place vide, New text. Le public ne voit le texte qu'après Entrée. Il s'affiche devant la forme : une forme et un texte peuvent être montrés ensemble. Pendant qu'on écrit, le clavier ne lance pas de clip ; Entrée le rend.*
- Five blend modes: mix, add, screen, multiply, difference. Tempo typed or tapped. / *Cinq modes de fusion. Tempo tapé au clavier ou au Tap.*
- Strobe on the beat, over the whole output. **Flashes can trigger seizures in photosensitive people: warn the audience.** The strobe and the "Beat" effects start at most 3 times per second, together; a clip that flashes by itself is not limited. / *Strobe en mesure sur toute la sortie. **Les flashs peuvent déclencher des crises chez les personnes photosensibles : prévenir le public.** Le strobe et les effets « Beat » partent ensemble, 3 fois par seconde au plus ; un clip qui clignote tout seul n'est pas limité.*
- **MIDI**: check your controller in MIDI > MIDI settings. The 16 clips are ready on 16 keys in a row (from C1, note 36; can be moved or turned off). **MIDI learn** (Cmd+L): click a control of the app, then touch the controller. A knob waits until it reaches the value on screen, so the picture never jumps. Effects, strobe and Panic: a short press switches, a long press lasts as long as you hold. The settings stay in the app, not in the project. / *Coche ton contrôleur dans MIDI > MIDI settings. Les 16 clips sont prêts sur 16 touches à la suite (à partir de C1, note 36). **MIDI learn** (Cmd+L) : clique une commande de l'appli, puis touche le contrôleur. Un potentiomètre attend de rejoindre la valeur affichée. Appui court : allume ou éteint ; appui long : tant qu'on tient.*
- **A DAW Pulses group plays the clips**, pads and patterns, while the other groups play the music. In DAW Pulses: Settings > MIDI, Output "Fuzzy (virtual)", the group on a MIDI channel with "Drums" checked. Here: MIDI settings, check "Fuzzy". / *Un groupe de DAW Pulses joue les clips, pads et patterns, pendant que les autres groupes jouent la musique. Dans DAW Pulses : Settings > MIDI, sortie « Fuzzy (virtual) », le groupe sur un canal MIDI avec « Drums » coché. Ici : MIDI settings, cocher « Fuzzy ».*
- **Clock**: the tempo follows DAW Pulses, or any device that sends a MIDI Clock. In DAW Pulses: Settings > MIDI, Output "Fuzzy (virtual)", Clock "Send". Here: MIDI settings, check "Fuzzy", then the **Clock** button. Play in DAW Pulses puts the beat in place; otherwise tap once on the beat. If the clock stops, the tempo stays the same. The tempo of the project is not changed. / *Le tempo suit DAW Pulses, ou tout appareil qui envoie une horloge MIDI. Dans DAW Pulses : Settings > MIDI, sortie « Fuzzy (virtual) », Clock « Send ». Ici : MIDI settings, cocher « Fuzzy », puis le bouton **Clock**. Play dans DAW Pulses place le temps ; sinon, un Tap sur le temps. Si l'horloge s'arrête, le tempo reste.*
- **Live mode** (Shift+Cmd+L): hides the settings, makes the clips and buttons bigger, and locks what could break a show (projects, moving or removing clips, banks, settings). Hold the output button for one second to turn the output off; quitting always asks. / *Cache les réglages, agrandit les clips et les boutons, et bloque ce qui pourrait gâcher un concert. Tenir le bouton de la sortie une seconde pour l'éteindre ; quitter demande toujours.*
- **Maschine**: menu Maschine, Connect. Only one app at a time can use a Maschine: if DAW Pulses has it, give it back there first (Settings > Hardware), or use an MK3 for one app and a Maschine+ for the other. Pads = the 16 clips, groups A-H = banks 1-8 (Shift: 9-16), screen buttons 1-6 = effects (Shift: Beat), 7 = layer, 8 = cut, knobs = amounts, speed, crossfader; big wheel = choose a clip, press = play it, left / right / up = next clip on A / B / Auto; arrows = banks; NOTE REPEAT = strobe, STOP = Panic, TAP or TEMPO + wheel = tempo, PLAY = play again (Shift: Reverse), RESTART = Loop / Once, SELECT + pad = choose without playing, MUTE = effects off, PLUG-IN = effects 1-6 or 7-12, Shift + MUTE = remove the shape and the text. It never turns the output on or off. / *Menu Maschine, Connect. Une seule appli à la fois par Maschine : si DAW Pulses l'a, la rendre d'abord (Settings > Hardware), ou une MK3 pour une appli et une Maschine+ pour l'autre.*
- **Themes** (View > Theme): Dark, Light, High Contrast, System, or Same as Fuzzy Hub. They change at once, even while playing; the output, the previews and the Maschine keep their colours. / *Thèmes : ils changent aussitôt, même pendant qu'on joue ; la sortie, les aperçus et la Maschine gardent leurs couleurs.*
- Panic (`Esc`): black, or a picture of yours (Output settings); the app keeps its own copy. / *Panic (`Échap`) : noir, ou une image à toi (Output settings) ; l'appli en garde une copie.*
- Projector unplugged: the app goes on, and the output comes back with the cable. / *Projecteur débranché : l'appli continue, et la sortie revient avec le câble.*
- Power: 720p at 30 fps next to DAW Pulses, 1080p at 30, or 1080p at 60.

Coming / *À venir* : webcam (VJ5b), Ableton Link (VJ5c).

## Build / Compiler

    cmake -S apps/vjing-player -B apps/vjing-player/build -DCMAKE_PREFIX_PATH="$(brew --prefix)"
    cmake --build apps/vjing-player/build -j8 && open "apps/vjing-player/build/Fuzzy VJing Player.app"

Needs Qt 6.7 or later (`qtbase`). The first time, a small FFmpeg is made inside the build folder: a few minutes, nothing is installed. On Linux, MIDI needs the ALSA headers (`libasound2-dev`). / *Il faut Qt 6.7 ou plus récent (`qtbase`). La première fois, un petit FFmpeg est fabriqué dans le dossier de compilation : quelques minutes, rien n'est installé.*

The app is tied to the Qt it was built with: after a `brew upgrade` that changes Qt, build it again before using it. The ready-made app carries its own Qt. / *L'appli est liée au Qt de sa compilation : après un `brew upgrade` qui change Qt, la recompiler avant de s'en servir. L'appli prête à l'emploi contient son propre Qt.*

Ready-made app for Apple Silicon: GitHub > Actions > **Mac app (Apple Silicon)** > Run workflow. / *Appli prête à l'emploi pour Apple Silicon : même endroit.*

## Tests

    apps/vjing-player/tests/run.sh

## Keys / Touches

`1234 / AZER / QSDF / WXCV` play the 16 clips (QWERTY: Keyboard menu) · `↑` `↓` previous and next bank · `←` `→` crossfader · `T` tap the tempo · `Backspace` remove the shape and the text · `Esc` panic, and back · Cmd+Return output on or off · Shift+Cmd+O output settings · Shift+Cmd+L Live mode · Cmd+N, Cmd+O, Cmd+S project · Shift+Cmd+A add videos · Cmd+L MIDI learn

## Licences

The app is GPLv3. FFmpeg 8.0.1 (LGPL 2.1 or later) is built by `cmake/get_ffmpeg.sh` from the official sources. HAP pictures are compressed with stb_dxt (public domain, `libs/third-party/stb`). MIDI uses RtMidi (`libs/third-party/rtmidi`).
