#!/usr/bin/env bash
# Compile les shaders de l'écran de veille en .qsb (à relancer après toute modification
# d'un .frag ; les .qsb sont versionnés et embarqués par qml.qrc). Mêmes cibles que
# ../../shaders/build-shaders.sh.
set -euo pipefail
cd "$(dirname "$0")"
QSB="${QSB:-$(command -v qsb-qt6 || command -v qsb || echo /usr/lib64/qt6/bin/qsb)}"
for f in blur glowsource backdrop card textgradient; do
    "$QSB" --qt6 -o "$f.frag.qsb" "$f.frag"
done
