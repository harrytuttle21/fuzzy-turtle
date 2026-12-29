#!/bin/sh
# Fuzzy Hub — compile puis lance ses tests (sans ecran, rien n'est vraiment ouvert) : apps/hub/tests/run.sh
cd "$(dirname "$0")/.." || exit 1
cmake -S . -B build/tests -DFUZZY_HUB_TESTS=ON > /dev/null && cmake --build build/tests --target hub_test -j4 || exit 1
QT_QPA_PLATFORM=offscreen build/tests/hub_test
