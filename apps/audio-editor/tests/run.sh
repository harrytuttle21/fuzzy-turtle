#!/bin/sh
# Fuzzy Quick Audio Editor — compile puis lance ses tests (sans ecran ni carte son) : apps/audio-editor/tests/run.sh [options de cmake]
cd "$(dirname "$0")/.." || exit 1
cmake -S . -B build/tests -DFUZZY_EDITOR_TESTS=ON "$@" > /dev/null && cmake --build build/tests --target editor_test -j4 || exit 1
QT_QPA_PLATFORM=offscreen build/tests/editor_test
