# Fuzzy Hub

The dashboard of the suite: opens the Fuzzy apps and the recent DAW Pulses projects, shows how busy the computer is. It contains no function of the other apps: without it, they all still work.

*Le tableau de bord de la suite : il ouvre les applis Fuzzy et les projets récents de DAW Pulses, et montre la charge de l'ordinateur. Sans lui, toutes les applis marchent quand même.*

**Status / État:** 0.3.0 (C++ / Qt 6, macOS and Linux).

## Build / Compiler

    cmake -S apps/hub -B apps/hub/build -DCMAKE_PREFIX_PATH="$(brew --prefix)"
    cmake --build apps/hub/build -j8 && open "apps/hub/build/Fuzzy Hub.app"

Needs Qt 6 (`qtbase`), like DAW Pulses. / *Il faut Qt 6 (`qtbase`), comme pour DAW Pulses.*

Ready-made app for Apple Silicon, nothing to install: GitHub > Actions > **Mac app (Apple Silicon)** > Run workflow (it makes DAW Pulses, the Hub, the Quick Audio Editor and the VJing Player).

*Appli prête à l'emploi pour Apple Silicon, rien à installer : GitHub > Actions > **Mac app (Apple Silicon)** > Run workflow (DAW Pulses, le Hub, le Quick Audio Editor et le VJing Player).*

## Tests

    apps/hub/tests/run.sh

Nothing is really opened, and the real settings are not touched. / *Rien n'est vraiment ouvert, les vrais réglages ne sont pas touchés.*

## Good to know / À savoir

- The apps are looked for in the Applications folders; **Locate...** chooses another place. / *Les applis sont cherchées dans les dossiers Applications ; **Locate...** en choisit un autre.*
- The recent projects are read from the settings of DAW Pulses, never written. / *Les projets récents sont lus dans les réglages de DAW Pulses, jamais modifiés.*
- A project opens in DAW Pulses 0.9.34 or later: given at launch, or sent by OSC (`/fuzzy/open`, port 57306, this computer only) when it is already open. / *Un projet s'ouvre dans DAW Pulses 0.9.34 ou plus : donné au lancement, ou envoyé par OSC (`/fuzzy/open`, port 57306, sur cet ordinateur seulement) si elle est déjà ouverte.*
- Settings > Theme: Dark, Light, High Contrast or System for the Hub, and one for the apps set to "Same as Fuzzy Hub" (the same as the Hub, or another). It is kept in `Fuzzy Turtle Software/theme.json`, read by the apps: the Hub can be closed. / *Settings > Theme : Dark, Light, High Contrast ou System pour le Hub, et un autre réglage pour les applis réglées sur « Same as Fuzzy Hub » (le même que le Hub, ou un autre). Il est gardé dans `Fuzzy Turtle Software/theme.json`, lu par les applis : le Hub peut être fermé.*
- Next: "Open in...", to pass a file from one app to another. / *Ensuite : « Open in... », pour passer un fichier d'une appli à l'autre.*
