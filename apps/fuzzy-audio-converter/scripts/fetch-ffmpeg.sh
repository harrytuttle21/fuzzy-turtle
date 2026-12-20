#!/usr/bin/env bash
# Télécharge un FFmpeg statique et le place là où Tauri l'attend :
#   src-tauri/binaries/ffmpeg-<triplet>[.exe]
# macOS : paquet npm ffmpeg-static (Intel et Apple Silicon).
# Linux : builds statiques de johnvansickle.com.
# Windows : voir .github/workflows/build.yml (téléchargement BtbN).
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p src-tauri/binaries
TRIPLE="$(rustc -vV | sed -n 's/^host: //p')"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

case "$(uname -s)" in
  Darwin)
    # evermeet.cx ne répond plus (HTTP 410) : on utilise le paquet npm « ffmpeg-static »
    # (FFmpeg statique, Intel et Apple Silicon), téléchargé depuis GitHub.
    ( cd "$TMP" && npm init -y >/dev/null && npm install ffmpeg-static --no-audit --no-fund >/dev/null )
    cp "$TMP/node_modules/ffmpeg-static/ffmpeg" "src-tauri/binaries/ffmpeg-$TRIPLE"
    ;;
  Linux)
    curl -L --fail -o "$TMP/ffmpeg.tar.xz" "https://johnvansickle.com/ffmpeg/releases/ffmpeg-release-amd64-static.tar.xz"
    tar -xJf "$TMP/ffmpeg.tar.xz" -C "$TMP" --strip-components=1 --wildcards '*/ffmpeg'
    mv "$TMP/ffmpeg" "src-tauri/binaries/ffmpeg-$TRIPLE"
    ;;
  *)
    echo "Système non géré par ce script : voir le README." >&2; exit 1 ;;
esac
chmod +x "src-tauri/binaries/ffmpeg-$TRIPLE"
echo "FFmpeg installé : src-tauri/binaries/ffmpeg-$TRIPLE"
"src-tauri/binaries/ffmpeg-$TRIPLE" -version | head -1
