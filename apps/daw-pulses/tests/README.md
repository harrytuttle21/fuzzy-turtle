# Tests de Fuzzy DAW Pulses

Des petits programmes qui ouvrent la vraie fenêtre de l'appli **sans écran**, **sans Maschine** et
**sans moteur audio**. Un « faux moteur » écoute le port OSC du moteur (57390) et compte ce que
l'appli lui envoie (notes, panic, mute…).

## Lancer

Depuis la racine du dépôt (le moteur audio et l'appli doivent être **arrêtés**, ils prennent le port 57390) :

```
apps/daw-pulses/tests/run.sh          # compile puis lance tous les tests
apps/daw-pulses/tests/run.sh arp      # seulement ceux dont le nom contient « arp »
```

Le résultat de chaque test est dans `tests/build/<nom>.txt` ; les images (fenêtre, écrans de la
Maschine) dans `tests/build/*.png`. Le dossier `build/` n'est pas suivi par git.

Tests du pilote Maschine : `python3 prototypes/maschine-hid/tests/test_driver.py`.

## Les tests

| Fichier | Ce qu'il vérifie |
|---|---|
| `smoke_test.cpp` | la fenêtre s'ouvre, un pad joue une note, Shift + MUTE envoie panic |
| `arp_test.cpp` | Arp par son (V6s), Randomize et ordre des onglets (V6s2), vitesse 1/2 et vitesses par nom (V6s3), Shift + MUTE, copier / coller, Export / Import Group (V6s4) |
| `maschine_arp_test.cpp` | page ARP sur la Maschine : Shift + NOTE REPEAT, ARP ON, STEPS, RANDOM, HOLD (images des écrans) |
| `minw_test.cpp` | largeur minimale de la fenêtre (1 332 px au 05/12) + image de la fenêtre |

## Écrire un test

Un fichier `quelquechose_test.cpp` dans ce dossier devient un programme (rien à ajouter ailleurs).
Les aides communes sont dans `harness.h` : `makeWindow()`, `FakeEngine`, `pad()`, `press()`,
`shift()`, `screens()`, `pickInNextMenu()`, `answerNextBox()`, `typeInNextNameBox()`, `topTabs()`.
