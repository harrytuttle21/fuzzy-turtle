#!/bin/sh
# Traduit les shaders pour Metal (Mac) et OpenGL (Linux, Raspberry Pi). A relancer seulement si un .vert ou un .frag change :
# les .qsb sont dans le depot, donc compiler l'appli ne demande pas cet outil.   make_shaders.sh [CHEMIN_DE_QSB]
cd "$(dirname "$0")" || exit 1
for f in *.vert *.frag; do "${1:-qsb}" --glsl "300 es,330" --msl 12 -o "$f.qsb" "$f" || exit 1; done
