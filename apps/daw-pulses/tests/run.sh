#!/bin/sh
# Fuzzy DAW Pulses — compile puis lance tous les tests (sans ecran, sans Maschine, sans moteur).
#   apps/daw-pulses/tests/run.sh            tous les tests
#   apps/daw-pulses/tests/run.sh arp        seulement ceux dont le nom contient « arp »
# Le moteur audio ne doit pas tourner (les tests prennent son port OSC 57390).
cd "$(dirname "$0")" || exit 1
cmake -S . -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo > build.log 2>&1 \
  && cmake --build build -j3 >> build.log 2>&1 \
  || { tail -30 build.log; echo "COMPILATION RATEE (voir tests/build.log)"; exit 1; }
export QT_QPA_PLATFORM=offscreen
# macOS n'a pas toujours « timeout » (coreutils : gtimeout)
TO=""; command -v timeout >/dev/null && TO="timeout 300"; [ -z "$TO" ] && command -v gtimeout >/dev/null && TO="gtimeout 300"
ok=0; bad=""
for t in build/*_test; do
    [ -x "$t" ] || continue
    name=$(basename "$t")
    case "$name" in *"$1"*) ;; *) continue ;; esac
    # lance depuis build/ : les images des tests y arrivent (dossier non suivi par git)
    if (cd build && $TO "./$name") > "build/$name.txt" 2>&1; then
        ok=$((ok + 1)); echo "OK     $name"
    else
        bad="$bad $name"; echo "ECHEC  $name (voir tests/build/$name.txt)"
        grep "ECHEC" "build/$name.txt" | head -10
    fi
done
echo
if [ -z "$bad" ]; then echo "Tous les tests OK ($ok)"; else echo "Tests en echec :$bad"; exit 1; fi
