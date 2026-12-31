# fuzzy-ui

## In place / En place

`include/fuzzy/theme.h`: the colours shared by all the apps, and the common Qt style. Used by Fuzzy Hub first.

*Les couleurs communes à toutes les applis, et le style Qt commun. Le Hub est le premier à s'en servir.*

`include/fuzzy/look.h`: the themes (Dark, Light, High Contrast, System), changed without a restart. Dark is the default: an app that does not call `apply()` keeps its colours. Used by Fuzzy Quick Audio Editor first.

*Les thèmes (Dark, Light, High Contrast, System), changés sans relancer. Sombre par défaut : une appli qui n'appelle pas `apply()` garde ses couleurs. L'éditeur audio est le premier à s'en servir.*

## Planned / Prévu

Shared shortcuts and widgets (timeline, meters, effect panel, CPU/RAM gauges).

*Raccourcis et composants communs.*
