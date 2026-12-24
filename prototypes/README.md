# prototypes

Three folders are used every day by [Fuzzy DAW Pulses](../apps/daw-pulses). They keep their old place for now.
/ *Trois dossiers utilisés tous les jours par Fuzzy DAW Pulses ; ils gardent leur ancienne place pour l'instant.*

- `pad-sound/` — the DAW Pulses **audio engine** (C++, JUCE), built with the app. / *Le moteur audio, compilé avec l'appli.*
- `maschine-hid/` — the Python **Maschine driver** (`mk3_live.py`), playable without a computer screen. Fixes only: new features go into the app. / *Le pilote Python de la Maschine : corrections seulement.*
- `kits/` — the **Fuzzy drum kits** and the scripts that make them. / *Les kits de batterie et leurs scripts.*

`start.sh` starts the Python driver and the engine. / *Lance le pilote et le moteur.*
