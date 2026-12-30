#!/bin/sh
# Fuzzy VJing Player — compile puis lance ses tests : apps/vjing-player/tests/run.sh [options de cmake]
# L'image est vraiment dessinee (OpenGL sous Linux, avec xvfb-run s'il n'y a pas d'ecran).
cd "$(dirname "$0")/.." || exit 1
cmake -S . -B build/tests -DFUZZY_VJING_TESTS=ON "$@" > build-tests.log 2>&1 || { cat build-tests.log; rm -f build-tests.log; exit 1; }
rm -f build-tests.log
cmake --build build/tests --target vj_test -j4 || exit 1
if [ "$(uname)" = Linux ] && [ -z "$DISPLAY" ]; then exec xvfb-run -a -s "-screen 0 2880x1000x24" build/tests/vj_test; fi
exec build/tests/vj_test
