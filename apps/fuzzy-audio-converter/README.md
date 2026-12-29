# Fuzzy Audio Converter

Convertisseur audio par **Fuzzy Turtle Software** — Tauri 2 (Rust + interface HTML) et FFmpeg.
Version actuelle : 0.1.2 (macOS d'abord ; Windows et Linux : même code). Licence : GPL v3, comme le reste du dépôt.

> Le binaire FFmpeg (~75 Mo) n'est pas versionné : `npm run ffmpeg` le télécharge dans `src-tauri/binaries/`
> avant la compilation.

## Fonctions

- Ajout par **glisser-déposer** ou « Ajouter des fichiers… » ; conversion par lot.
- **Maximum de formats** : une soixantaine d'extensions en entrée (audio + extraction de pistes audio de vidéos),
  22 formats en sortie (WAV 16/24/32f, AIFF 16/24, CAF, AU, W64, FLAC, ALAC, WavPack, TTA, MP3, AAC M4A/ADTS,
  Ogg Vorbis, Opus, WMA, AC-3, MP2, Speex, AMR, GSM). Un format dont l'encodeur n'existe pas dans le FFmpeg
  embarqué est masqué automatiquement.
- **« Convertir dès l'ajout » décochée par défaut.** Quand elle est décochée, un bouton **« Enregistrer tout »**
  apparaît (il disparaît quand la case est cochée). Chaque ligne a aussi son bouton « Enregistrer ».
- Dossier de sortie par défaut au choix (sinon : dossier du fichier source). Un fichier existant n'est jamais
  écrasé : « (1) », « (2) »… est ajouté.
- Débit, fréquence d'échantillonnage et canaux réglables.
- **3 apparences** : Système (suit macOS), Sombre, Clair.
- **Code couleur des formats** : bleu = peu compressé (PCM), orange = moyennement (sans perte : FLAC, ALAC…),
  rouge = très compressé (avec perte : MP3, AAC…). Modifiable format par format (champ `cls` dans `src/formats.js`).
- **6 langues** : français, anglais, espagnol, portugais, allemand, italien (`src/i18n.js`).
- Menu **« À propos »** (menu de l'appli + bouton) avec le numéro de version et l'éditeur.

## Compiler sur votre Mac (Intel, macOS Sonoma)

Prérequis (une seule fois) :

```bash
xcode-select --install                                   # outils de compilation Apple
curl --proto '=https' --tlsv1.2 -sSf https://sh.rustup.rs | sh   # Rust (relancer le Terminal ensuite)
# Node.js 20+ : https://nodejs.org (ou : brew install node)
```

Puis, dans le dossier du projet (`apps/fuzzy-audio-converter` dans le dépôt fuzzy-turtle) :

```bash
npm install            # installe la CLI Tauri
npm run ffmpeg         # télécharge FFmpeg statique -> src-tauri/binaries/
npm run dev            # lance l'appli en mode développement
npm run build          # produit l'appli .app et le .dmg (dans src-tauri/target/release/bundle/)
```

La première compilation Rust prend plusieurs minutes.

## Icône et logo

- `app-icon.png` : icône de l'appli (la tortue Fuzzy, en jaune, 1024×1024, coins transparents). Elle est dessinée et
  rangée ici par `assets/icons/make_icons.py` (racine du dépôt), avec une version sans texte pour les petites tailles.
  `npm run icons` refait tout `src-tauri/icons/` à partir de ce seul fichier, donc avec le texte partout.
- `src/assets/publisher-logo.png` : logo Fuzzy Turtle Software (fond transparent), affiché dans « À propos »
  et au-dessus de la zone de dépôt.
- L'icône n'apparaît dans le **Dock** et le **Finder** que pour l'appli compilée (`npm run build`, résultat dans
  `src-tauri/target/release/bundle/macos/`). Avec `npm run dev`, macOS affiche une icône générique : c'est normal.

## Tester les formats

`npm test` convertit un son de test vers chaque format avec le FFmpeg du système (`ffmpeg` dans le PATH,
ou variable `FFMPEG=/chemin/ffmpeg`).

## Plus tard : Windows et Linux

Le code est identique. Tauri ne compile pas « en croisé » : on compile sur chaque système.
Le plus simple est **GitHub Actions** (macOS Intel + Apple Silicon, Windows, Linux). Dans ce dépôt
regroupant plusieurs applications, le workflow doit se trouver à la racine (`.github/workflows/`) et
travailler dans `apps/fuzzy-audio-converter` (`working-directory`) — il reste à ajouter.
Seul le binaire FFmpeg change par plateforme (`src-tauri/binaries/ffmpeg-<triplet>`).

Android et iOS : Tauri 2 les prend en charge (le projet est déjà préparé), mais FFmpeg y demande une
intégration native différente — à traiter dans une seconde étape.

## Points d'attention

- **Licence FFmpeg** : les builds statiques utilisés (ffmpeg-static sur macOS, johnvansickle sur Linux, BtbN sur Windows) sont en GPL. Si vous
  diffusez l'appli, respectez la GPL (mention et accès au code source de FFmpeg) ou utilisez un build LGPL.
- **Signature macOS** : pour distribuer l'appli à d'autres personnes sans avertissement Gatekeeper, il faut un
  compte Apple Developer (signature + notarisation). Pour votre usage personnel, ce n'est pas nécessaire.
- Si vous annulez une conversion en cours, le fichier partiel déjà écrit n'est pas supprimé.

## Structure

```
src/                interface (index.html, style.css, main.js, core.js, formats.js, i18n.js)
src-tauri/          partie Rust (lib.rs), tauri.conf.json, capabilities/default.json, icons/
scripts/            fetch-ffmpeg.sh, test-formats.mjs
```
