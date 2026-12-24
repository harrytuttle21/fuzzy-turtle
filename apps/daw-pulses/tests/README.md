# Tests de Fuzzy DAW Pulses

Des petits programmes qui ouvrent la vraie fenêtre de l'appli, **sans écran**, **sans Maschine** et **sans moteur audio**.
Un faux moteur écoute le port 57390 et note ce que l'appli lui envoie.

## Lancer

**Quitter d'abord l'appli** : elle prend le même port. Ne jamais lancer deux fois `run.sh` en même temps.

```
apps/daw-pulses/tests/run.sh          # tous les tests
apps/daw-pulses/tests/run.sh drums    # seulement ceux dont le nom contient « drums »
```

Résultats : `tests/build/<nom>.txt` ; images de la fenêtre et des écrans de la Maschine : `tests/build/*.png`
(dossier non suivi par git).

Pilote Python : `python3 prototypes/maschine-hid/tests/test_driver.py`.
Moteur : configurer `prototypes/pad-sound` avec `-DFUZZY_ENGINE_TESTS=ON`.

## Écrire un test

Un fichier `quelquechose_test.cpp` dans ce dossier devient un programme ; rien à ajouter ailleurs. Son en-tête dit ce
qu'il vérifie. Le test d'une correction doit échouer sur l'ancien code.

Aides de `harness.h` :

| Besoin | Aide |
|---|---|
| Fenêtre, faux moteur | `makeWindow()`, `FakeEngine` (`only`, `hits`) |
| Maschine | `press()`, `button()`, `shift()`, `screens()` ; vrai pad : `w.maschinePad (…)` |
| Pad joué à l'écran | `pad()` |
| Menus et boîtes | `pickInNextMenu()`, `readMenuAndPick()`, `answerNextBox()`, `typeInNextNameBox()` |
| Résultat | `check()`, `section()`, `finish()` |

Pièges :

- une boîte de dialogue oubliée bloque le test (arrêt au bout de 5 min) ;
- `newProject()` pose une question si le projet est modifié : appeler `markSaved()` avant ;
- pour tourner les encodeurs, fermer d'abord Multi Audio : il les prend ;
- `minw_test` vérifie la largeur minimale de la fenêtre : à relancer après un changement de la barre du haut.
