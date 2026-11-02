#!/usr/bin/env bash
# Porte 2 : écart du panneau aux maquettes G1–G7, fond ajusté sur chacune, tuile Micro en focus.
#   measure_panel.sh <shot> <dossier de sortie>
# <shot> : docs/ui/ambiant/harness/streammenu-shot.cpp compilé (voir son en-tête).
set -u
here="$(cd "$(dirname "$0")" && pwd)"
shot="$(realpath "$1")"; out="$(realpath "$2")"
ref="$here/../reference/png"; compare="$here/compare_panel.py"
cd "$here/../../../ui/ambiant/harness" || exit 1

one() {
    name="$1"; shift
    [ -f "$out/fond_$name.png" ] || python3 "$compare" fond "$ref/$name.png" "$out/fond_$name.png" 340,40,600,640 430,740,420,50
    QT_QPA_PLATFORM=offscreen "$shot" "$out/$name.png" panel=1 footer=1 focus=3 layout=xbox "rawBackdrop=$out/fond_$name.png" "$@"
    printf '%s ' "$name"
    python3 "$compare" ecart "$ref/$name.png" "$out/$name.png" 360,56,560,601 "$out/${name}_diff.png"
}

one G1_panneau_bon listen=1
one G2_panneau_fort listen=1 db=-6
one G3_panneau_trop_fort listen=1 db=-1.5
one G4_panneau_trop_faible listen=1 db=-34
one G5_panneau_sans_casque listen=1 casque=0
one G6_panneau_micro_coupe muted=1
one G7_panneau_ecoute_off_pastille_off listen=0 badge=0
