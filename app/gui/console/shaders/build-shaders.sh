#!/usr/bin/env bash
# Compile les shaders de la console en .qsb (à relancer après toute
# modification d'un .frag ; les .qsb sont versionnés et embarqués par qml.qrc).
# --qt6 : le jeu de Qt lui-même. OpenGL ES (consoles), OpenGL de bureau, Direct3D (Windows), Metal, Vulkan.
# Jamais « 300 es » : le shader de sommets de Qt n'existe qu'en 100 es, et OpenGL ES refuse de lier deux
# versions. En ES 3 (Raspberry Pi 4 et 5, Rockchip), les jaquettes disparaissaient (2026-12-29).
set -euo pipefail
cd "$(dirname "$0")"
QSB="${QSB:-$(command -v qsb-qt6 || command -v qsb || echo /usr/lib64/qt6/bin/qsb)}"
for f in ConicMask EllipseMask Backdrop Cover CoverLite; do
    "$QSB" --qt6 -o "$f.frag.qsb" "$f.frag"
    # Un nom réservé en GLSL (« noise »…) est renommé « _noise » : Qt ne branche alors plus rien dessus,
    # et le shader lit au hasard (des logos en tuiles sur le fond, 2026-12-11).
    if "$QSB" -d "$f.frag.qsb" | grep -qE '^uniform .* _[A-Za-z]'; then
        echo "ERREUR : $f.frag utilise un nom réservé en GLSL" >&2
        exit 1
    fi
done
