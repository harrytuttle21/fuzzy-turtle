# Fuzzy Commander — v1.0.4

**Éditeur : Fuzzy Turtle Software**

Gestionnaire de fichiers à double panneau (Orthodox File Manager), multiplateforme (macOS, Windows, Linux),
dans l'esprit de Total Commander, muCommander et Commander One.

Technologie : **Python 3 + Qt 6 (PySide6)**. Licence : GPL v3 (comme le reste du dépôt). Aucune dépendance à Node.js.

---

## 1. Lancer l'application (depuis les sources)

### macOS (Intel ou Apple Silicon, macOS 12 ou plus récent)
1. Installez Python 3.12 depuis <https://www.python.org/downloads/macos/> (installeur `.pkg` officiel).
2. Dans le Terminal :
   ```bash
   cd chemin/vers/fuzzy-turtle/apps/fuzzy-commander
   bash run_macos.command
   ```
   Le premier lancement crée un environnement isolé (`.venv`) et installe les dépendances (quelques minutes).
   Les lancements suivants sont immédiats. Vous pouvez aussi double-cliquer sur `run_macos.command`.

### Windows
Installez Python 3.12 (python.org, cocher « Add to PATH »), puis double-cliquez sur `run_windows.bat`.

### Linux
```bash
bash run_linux.sh
```
(paquets `python3` et `python3-venv` requis.)

## 2. Construire une application autonome

| OS | Commande | Résultat |
|---|---|---|
| macOS | `bash build_macos.sh` | `dist/Fuzzy Commander.app` + `dist/FuzzyCommander-1.0.4-macOS.dmg` |
| Windows | `build_windows.bat` | `dist\Fuzzy Commander\Fuzzy Commander.exe` |
| Linux | `bash build_linux.sh` | `dist/Fuzzy Commander/` + archive `.tar.gz` |

L'application est construite pour l'OS sur lequel on lance le script (PyInstaller ne fait pas de
compilation croisée). Sur macOS, l'app est signée « ad hoc » : au premier lancement, faites
clic droit > Ouvrir si Gatekeeper affiche un avertissement.

### Icône
L'icône de la famille Fuzzy (la tortue, en vert) est dans `fuzzycommander/assets/icon_source.png` ; sans texte pour les
petites tailles : `icon_source_small.png`. Pour la changer, remplacez ces fichiers, puis lancez `python tools/make_icons.py`
(c'est fait automatiquement par les scripts de build). Le script génère `icon.png`, `icon.ico`
et, sur macOS, `icon.icns`. Les icônes de toutes les applis sont dessinées par `assets/icons/make_icons.py` (racine du dépôt).

---

## 3. Fonctionnalités

Légende : ✅ fait dans cette version · ◐ partiel · ⏳ prévu

### Identité, apparence, langue
- ✅ Nom, éditeur, icône déclinée (.png / .ico / .icns)
- ✅ Menu **À propos** : version, build, licence, crédits, bouton **Copier les infos système / diagnostic**
- ✅ 3 thèmes : **Système** (suit macOS en direct), **Sombre**, **Clair** (surlignage contrasté dans les deux)
- ✅ Langues : français et anglais (architecture prête pour d'autres langues : `fuzzycommander/translations.py`)

### Navigation et affichage
- ✅ Deux panneaux redimensionnables, bascule **vue simple panneau**, **inversion** des panneaux
- ✅ Barre de chemin éditable (chemins locaux et URL `sftp://`, `ftp://`, `webdav://`), `..`, précédent / suivant, rafraîchissement manuel **et automatique** (dossiers locaux)
- ✅ **Onglets multiples** par panneau : ouverture, fermeture, duplication, **épinglage** (un onglet épinglé ouvre un nouvel onglet quand on navigue)
- ✅ **Restauration de session** : onglets, chemins, modes d'affichage, tris, panneau actif, taille de fenêtre (les onglets distants se reconnectent à leur première activation)
- ✅ Vues : liste détaillée, petites icônes, icônes moyennes
- ✅ Tri par nom (tri naturel), extension, taille, date ; option dossiers en tête
- ✅ Listes virtualisées et chargement asynchrone (dizaines de milliers de fichiers sans gel)
- ✅ Sélecteur de disques / volumes réseau montés avec détection montage / démontage, espace libre

### Clavier, sélection, glisser-déposer
- ✅ **Recherche rapide** (tapez directement un nom) et **filtre rapide** (Cmd/Ctrl+F)
- ✅ **Palette de commandes** (Cmd/Ctrl+Maj+P) : commandes, réglages, favoris, sites — recherche floue
- ✅ Sélection : barre d'espace (passage au suivant et calcul de la taille du dossier, configurables), Inser, Cmd/Ctrl+clic, Maj+clic, tout sélectionner, clic droit sélectionnant (option)
- ✅ Sélection intelligente : par motif (`*.jpg;rapport_*.pdf`), désélection par motif, inversion, **fichiers plus récents que le panneau opposé**
- ✅ Glisser-déposer entre panneaux, dans un même panneau (vers un sous-dossier) et avec le Finder / l'Explorateur (entrant et sortant pour les fichiers locaux). Copie par défaut, **Maj (ou Cmd sur Mac) = déplacer**
- ✅ **Copier / Couper / Coller compatibles Finder** (clic droit ou Cmd+C / Cmd+X / Cmd+V) : collez dans le dossier courant ou, par clic droit sur un dossier, **dans ce dossier** ; **Maj = déplacer** (ou Cmd+Maj+V / Cmd+Alt+V comme dans le Finder) ; coller au même endroit duplique (« nom (1).ext »)
- ✅ Barre d'outils personnalisable (ajout, retrait, ordre, séparateurs)
- ✅ Barre **F1–F10** configurable : commande interne **ou** programme externe/script avec variables `%P` (dossier actif), `%O` (dossier opposé), `%F` (fichiers sélectionnés)

### Opérations sur les fichiers
- ✅ Copier, déplacer, supprimer (**corbeille** ou définitif, configurable), renommer, nouveau dossier, nouveau fichier
- ✅ **Renommage par lot** avec aperçu avant/après en temps réel : masques `[N]` `[N1-3]` `[E]` `[C]` `[D]`, rechercher/remplacer (texte ou regex), préfixe, suffixe, compteur, casse, suppression de plage, **détection des collisions**, permutations gérées (a↔b)
- ✅ Compression et décompression vers le **panneau opposé par défaut** (réglable : Préférences > Général)
- ✅ Compression **.zip, .7z, .tar.gz, .tar.xz, .tar.bz2, .tar** (niveau, destination, mot de passe 7z)
- ✅ Décompression .zip, .7z, .tar.* (et .rar si `rarfile` + `unrar` installés), **test d'intégrité**, protection contre les chemins dangereux
- ✅ **Navigation dans les archives sans extraction** (Entrée sur une archive), copie depuis l'archive
- ✅ **Synchronisation / miroir** gauche↔droite : comparaison date / taille / contenu (CRC32 ou SHA-256), filtres par type d'écart, mode bidirectionnel ou miroir, actions modifiables ligne par ligne, prévisualisation avant exécution
- ✅ **Recherche avancée** : nom (jokers ou regex), contenu texte, plages de dates et de tailles, fichiers cachés, **intérieur des archives**, profondeur ; résultats affichables **dans un panneau** pour y appliquer des opérations
- ✅ **Comparaison de fichiers (diff)** côte à côte, surlignage ajouts/suppressions/modifications, navigation d'écart en écart (F7 / Maj+F7)

### Gestionnaire de transferts
- ✅ File d'attente (actifs, en attente, en pause, terminés), N transferts simultanés
- ✅ Progression globale et par fichier, débit instantané, temps restant, fichier en cours
- ✅ Pause / reprise / annulation, **arrière-plan**, priorités haute/normale/basse + réordonnancement
- ✅ **Limite de vitesse en direct** (par transfert et globale)
- ✅ Conflits : Écraser, Ignorer, Renommer, Écraser si plus récent, **Appliquer à tous**
- ✅ Journal des erreurs : Réessayer (avec **reprise** du fichier partiel), Ignorer, Ignorer tout, export
- ✅ Un déplacement ne supprime jamais une source qui n'a pas été copiée (ignorée ou en erreur)

### Aperçus intégrés (F3)
- ✅ Images (.jpg .png .webp .gif .bmp .tiff…) : zoom, ajustement, dimensions, poids
- ✅ Texte (.txt .log .md .json .xml .csv + code) : **détection d'encodage** (UTF-8, UTF-16, Windows-1252, Latin-1), choix manuel, retour à la ligne, rendu Markdown, formatage JSON, vue hexadécimale
- ✅ PDF : rendu page par page, navigation, zoom
- ✅ DOCX : aperçu texte / mise en page simplifiée ; ◐ .doc : extraction du texte brut ou message clair
- ✅ Audio .mp3 / .wav (et .m4a, .flac, .ogg…) : lecture, pause, arrêt, barre de position, volume, métadonnées ID3 / WAV ; vidéo .mp4 / .mov en bonus
- ✅ Fichiers binaires : vue hexadécimale
- ✅ F4 : édition avec l'éditeur configuré ; pour un fichier **distant**, renvoi automatique proposé à chaque enregistrement

### Stockages
- ✅ Disques locaux et partages réseau montés (SMB / NFS / AFP…), délai réseau configurable
- ✅ **SFTP** (mot de passe, clé privée + phrase de passe, agent SSH, vérification `known_hosts` avec confirmation des clés inconnues, reconnexion automatique, keep-alive)
- ✅ **FTP / FTPS** (passif/actif, MLSD ou LIST Unix/Windows, encodage, reprise)
- ✅ **WebDAV** générique → **kDrive (Infomaniak)**, Nextcloud, ownCloud, Synology… (jalon V2 avancé)
- ✅ Gestionnaire de sites + connexion rapide par URL ; terminal SSH ouvert sur le site (F9)
- ✅ Mots de passe : **coffre local chiffré** (scrypt + AES/Fernet) protégé par un **mot de passe maître** demandé une fois par session, ou trousseau du système (au choix dans les Préférences)
- ⏳ Google Drive, OneDrive (OAuth2) — V2
- ◐ iCloud Drive : accessible sur macOS via `~/Library/Mobile Documents/com~apple~CloudDocs` (ajoutez-le en favori)

---

## 4. Raccourcis principaux

| Touche | Action |
|---|---|
| Tab | Changer de panneau |
| Entrée | Ouvrir dossier / archive / fichier |
| Retour arrière | Dossier parent |
| Espace / Inser | Sélectionner et passer au suivant |
| Lettres | Recherche rapide |
| Cmd/Ctrl+F | Filtre rapide |
| F2 / Maj+F6 | Renommer |
| F3 / F4 | Voir / Éditer |
| F5 / F6 | Copier / Déplacer |
| F7 / F8 | Nouveau dossier / Supprimer (Maj+F8 : définitivement) |
| F9 / F10 | Terminal / Quitter |
| Cmd/Ctrl+M | Renommer par lot |
| Alt+F5 / Alt+F9 | Compresser / Décompresser |
| Alt+F7 ou Cmd/Ctrl+Maj+F | Recherche avancée |
| Cmd/Ctrl+Maj+Y | Synchroniser les dossiers |
| Cmd/Ctrl+Maj+D | Comparer deux fichiers |
| Cmd/Ctrl+T / W | Nouvel onglet / fermer l'onglet |
| Cmd/Ctrl+1 / 2 / 3 | Liste / petites icônes / icônes moyennes |
| Cmd/Ctrl+Maj+P | Palette de commandes |
| Cmd/Ctrl+K | Gestionnaire de sites |
| Cmd/Ctrl+B | Favoris |
| Cmd/Ctrl+C / X / V | Copier / couper / coller (presse-papiers, compatible Finder) |
| Cmd/Ctrl+Maj+V | Coller en déplaçant |
| Cmd/Ctrl+U | Inverser les panneaux gauche ↔ droite |
| Cmd/Ctrl+Maj+O | Même dossier dans l'autre panneau |
| + / − | Sélectionner / désélectionner par motif |

Sur Mac, les touches F1–F12 sont souvent des touches multimédia : utilisez **fn+F5**, ou activez
« Utiliser les touches F1, F2, etc. comme des touches de fonction standard » dans Réglages Système > Clavier.
La barre de boutons F1–F10 en bas de la fenêtre reste toujours cliquable.

---

## 5. Architecture

Découpage strict en trois couches :

```
fuzzycommander/
  vfs/        FileSystemProvider : local, SFTP, FTP/FTPS, WebDAV, archives, résultats de recherche
  core/       logique métier : transferts, renommage par lot, archives, synchro, recherche
  ui/         interface Qt : panneaux, dialogues, visionneuse, diff, palette, préférences
  settings.py réglages JSON      secrets.py coffre des mots de passe
  i18n.py + translations.py      traductions          theme.py  thèmes
tests/        tests automatiques (logique, connecteurs distants contre serveurs locaux, interface)
```

Réglages, sites, favoris et session : `~/Library/Application Support/FuzzyCommander/` (macOS),
`%APPDATA%\FuzzyCommander\` (Windows), `~/.config/FuzzyCommander/` (Linux).

Ajouter un emplacement (ex. Google Drive) = écrire une classe `FileSystemProvider` : favoris,
sélection, recherche, synchronisation et gestionnaire de transferts fonctionnent alors automatiquement.

## 6. Tests

```bash
python tests/test_core.py      # transferts, conflits, pause, limite, renommage, archives, synchro, recherche
python tests/test_remote.py    # SFTP, FTP et WebDAV (nécessite: pip install pyftpdlib wsgidav cheroot)
python tests/test_ui.py        # interface complète en mode hors écran + captures
```

## 7. Limites connues de la v1.0
- Compression / décompression : sur fichiers locaux uniquement (copiez d'abord les fichiers distants).
- Glisser un fichier **distant** vers le Finder n'est pas pris en charge (utilisez Copier vers un panneau local).
- Les archives s'ouvrent en lecture seule (pas d'ajout direct dans une archive existante).
- Le changement de langue s'applique au redémarrage.

## Historique
- **1.0.4** : nouvelle icône, de la même famille que les autres applis Fuzzy.
- **1.0.3** : les fenêtres de transfert, conflit, erreur, extraction, recherche et synchronisation ne s'élargissent plus avec les chemins longs (texte raccourci avec « … », chemin complet en info-bulle).
- **1.0.2** : compression et décompression vers le panneau opposé par défaut, réglable dans les Préférences.
- **1.0.1** : indicateur de transferts à largeur fixe dans la barre d'état ; copier / couper / coller avec le Finder (clic droit, raccourcis, Maj = déplacer, coller dans un dossier).
- **1.0.0** : première version.
