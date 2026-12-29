# Fuzzy Deck Connect

Gestionnaire de connexions macOS (SwiftUI) : SSH, SFTP, FTP, VNC, RDP.
Connexions, comptes et mots de passe sont dans un seul fichier chiffré (voir « Coffre chiffré ») ; le Trousseau
macOS n'est plus utilisé.

## Compiler
    ./build_app.sh && open "Fuzzy Deck Connect.app"
Prérequis : macOS 14+, Xcode ou Command Line Tools complets (dépendance SwiftTerm téléchargée au premier build, accès réseau requis).
Ou : ouvrir le dossier dans Xcode (File > Open) et lancer le scheme ConnectDeck.

## Fonctionnement par protocole
- SSH / SFTP : terminal intégré (SwiftTerm) avec onglets ; mot de passe transmis via SSH_ASKPASS. Hôtes inconnus : `StrictHostKeyChecking=accept-new`. Option « Ouvrir dans Terminal.app » dans le menu contextuel.
  Raccourcis : ⌘⇧] / ⌘⇧[ changer d'onglet, ⌘⌥W fermer l'onglet, ⌘0 liste des connexions.
- VNC : Partage d'écran (`vnc://`).
- RDP : fichier .rdp ouvert dans Windows App / Microsoft Remote Desktop (mot de passe copié 45 s dans le presse-papiers).
- Fichiers SFTP et FTP : client à double panneau intégré (détail dans « Version 1.5 »).

## Comptes, groupes, clés d'hôte
- Bouton « Comptes » (barre d'outils) : crée des comptes réutilisables (utilisateur + mot de passe) et choisissez-les dans une connexion.
- Le formulaire propose les groupes existants ou « Nouveau groupe… ».
- Si ssh signale « REMOTE HOST IDENTIFICATION HAS CHANGED », l'onglet propose de supprimer l'ancienne clé (équivalent de `ssh-keygen -R hôte`) et de se reconnecter.

## Coffre chiffré
- Toutes les données (connexions, comptes, mots de passe) sont dans un fichier `ConnectDeck.vault` chiffré en AES-256-GCM, clé dérivée du mot de passe maître (PBKDF2-SHA256, 600 000 itérations). Aucun mot de passe n'est stocké en clair ni dans le Trousseau.
- Emplacement au choix à la création ; déplaçable ensuite (menu « Coffre » de la barre d'outils). Un coffre existant (autre dossier, clé USB, iCloud Drive…) peut être ouvert depuis l'écran de déverrouillage.
- ⌘⇧L verrouille le coffre. Mot de passe maître oublié = données irrécupérables.
- Au premier lancement, les anciennes données (connections.json + Trousseau) peuvent être importées une fois.
- Pour SSH/SFTP, le mot de passe est transmis via SSH_ASKPASS à partir d'un fichier temporaire (0600) supprimé après 30 s.

## Dossier distant par défaut
Champ « Dossier distant par défaut » (SSH, SFTP, FTP). Si le dossier n'existe pas, la session reste dans le dossier par défaut du serveur.

## Nouveautés par version

### Version 1.4
- Connexion par défaut « Local terminal » (127.0.0.1:22, SSH) créée une fois ; nécessite « Session à distance » activée dans Réglages Système > Général > Partage.
- Souris dans les onglets : copie automatique de la sélection, clic du milieu = coller, clic droit = menu Copier / Coller / Tout sélectionner (réglages dans Réglages ⌘,).
- Glisser-déposer d'une connexion sur un groupe de la liste (ou menu contextuel « Déplacer vers »).
- Thèmes Système / Clair / Sombre (Réglages ⌘,), appliqués aussi aux terminaux.
- Couleurs par protocole : SSH vert, SFTP jaune foncé, FTP jaune clair, VNC bleu clair, RDP bleu foncé (nuances adaptées au thème).
- Menu « À propos » avec numéro de version (variable `AppInfo.fallbackVersion` + `build_app.sh`).
- Langues : anglais, allemand, espagnol, français, italien, portugais (Réglages ⌘, > Langue ; automatique par défaut).

### Version 1.5 — Fuzzy Turtle Software
- **Client FTP/SFTP à double panneau** (onglet « Fichiers », ouvert par double-clic sur une connexion SFTP/FTP ; pour une connexion SSH : menu contextuel « Gestionnaire de fichiers (SFTP) »).
  - Local à gauche, distant à droite ; chaque panneau peut être local ou n'importe quelle connexion (deux distants possibles).
  - F5 copier, F6 déplacer, F7 dossier, F8 supprimer, F2 renommer, Tab changer de panneau, Entrée ouvrir, Retour arrière dossier parent ; boutons F-keys en bas (utiles sans touche Fn).
  - Glisser-déposer entre panneaux et depuis le Finder ; file d'attente de transferts avec progression et annulation.
  - Le « Dossier distant par défaut » de la connexion est le dossier de départ du panneau distant ; s'il n'existe pas, le dossier par défaut du serveur est conservé.
  - SFTP : OpenSSH (connexion partagée ControlMaster). FTP : curl (identifiants par stdin). FTP en clair uniquement (pas de FTPS). Les chemins FTP sont relatifs à la racine de connexion.
- **Modèles de couleurs de console** : IBM, Amstrad, CRT, Amiga, B&W, W&B + Personnalisé (texte, fond, curseur, sélection). Choix global (Réglages), par connexion (formulaire) ou par onglet (icône palette de la barre d'onglets). Appliqués aux terminaux SSH et aux panneaux de fichiers.
- Éditeur « Fuzzy Turtle Software » (À propos, copyright, identifiant de bundle com.fuzzyturtle.connectdeck).
- Icône : `build_app.sh` génère AppIcon.icns (sips/iconutil, sinon Resources/AppIcon.icns) et rafraîchit le cache du Finder.

### Version 1.7.1
- Nouvelle icône, de la même famille que les autres applis Fuzzy (la tortue, en bleu).

### Version 1.7
- Application renommée **Fuzzy Deck Connect** (nom affiché, À propos, textes, bundle « Fuzzy Deck Connect.app »). Identifiant technique et fichier du coffre inchangés (`com.fuzzyturtle.connectdeck`, `ConnectDeck.vault`) : vos données et réglages sont conservés.
- Roue crantée (barre d'outils et barre d'onglets) : ouvre les Réglages (⌘,).
- Nouvelle icône « Fuzzy DC ».
