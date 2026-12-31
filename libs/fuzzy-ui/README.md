# fuzzy-ui

## In place / En place

`include/fuzzy/theme.h`: the colours shared by all the apps, and the common Qt style. Used by Fuzzy Hub first.

*Les couleurs communes à toutes les applis, et le style Qt commun. Le Hub est le premier à s'en servir.*

`include/fuzzy/look.h`: the themes (Dark, Light, High Contrast, System, Same as Fuzzy Hub), changed without a restart. Dark is the default: an app that does not call `apply()` keeps its colours. Used by Fuzzy Quick Audio Editor, Fuzzy Hub and Fuzzy VJing Player. The common theme is `theme.json`, a file any app can read: `{"format": "fuzzy-theme", "version": 1, "theme": "dark | light | contrast | system"}`.

*Les thèmes (Dark, Light, High Contrast, System, Same as Fuzzy Hub), changés sans relancer. Sombre par défaut : une appli qui n'appelle pas `apply()` garde ses couleurs. L'éditeur audio, le Hub et le VJing Player s'en servent. Le thème commun est `theme.json`, un fichier que toute appli peut lire.*

## Planned / Prévu

Shared shortcuts and widgets (timeline, meters, effect panel, CPU/RAM gauges).

*Raccourcis et composants communs.*
