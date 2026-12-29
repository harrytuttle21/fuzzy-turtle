# Fuzzy Hub

The dashboard of the suite: opens the Fuzzy apps, shows the recent DAW Pulses projects and how busy the computer is. It contains no function of the other apps: without it, they all still work.

*Le tableau de bord de la suite : il ouvre les applis Fuzzy, montre les projets récents de DAW Pulses et la charge de l'ordinateur. Sans lui, toutes les applis marchent quand même.*

**Status / État:** first version, 0.1.0 (C++ / Qt 6, macOS and Linux).

## Build / Compiler

    cmake -S apps/hub -B apps/hub/build -DCMAKE_PREFIX_PATH="$(brew --prefix)"
    cmake --build apps/hub/build -j8 && open "apps/hub/build/Fuzzy Hub.app"

Needs Qt 6 (`qtbase`), like DAW Pulses. / *Il faut Qt 6 (`qtbase`), comme pour DAW Pulses.*

## Tests

    apps/hub/tests/run.sh

Nothing is really opened, and the real settings are not touched. / *Rien n'est vraiment ouvert, les vrais réglages ne sont pas touchés.*

## Good to know / À savoir

- The apps are looked for in the Applications folders; **Locate...** chooses another place. / *Les applis sont cherchées dans les dossiers Applications ; **Locate...** en choisit un autre.*
- The recent projects are read from the settings of DAW Pulses, never written. / *Les projets récents sont lus dans les réglages de DAW Pulses, jamais modifiés.*
- Next: open a project in its app, "Open in...". / *Ensuite : ouvrir un projet dans son appli, « Open in... ».*
