#!/usr/bin/env bash
# Capture une vue du harnais avec le vrai rendu GPU (OpenGL), sans rien afficher
# à l'écran : un compositeur mutter « headless » tourne le temps de la capture.
#
#   QT_FORCE_STDERR_LOGGING=1 ./shot.sh /tmp/a.png view=HomeDemo focus=0 drift=0
# Ce préfixe affiche les journaux Qt sur stderr lorsqu’ils partent dans journald.
#
# Sans mutter, utiliser le rendu logiciel (moins fidèle sur les détails fins) :
#   QT_QPA_PLATFORM=offscreen qml-qt6 Harness.qml -- view=HomeDemo out=/tmp/a.png
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
out="$1"; shift
sock="cocoos-harness-$$"

# Moniteur virtuel plus grand que la fenêtre, pour qu'elle ne soit pas réduite
# (size=1920x1080, l'écran de la console, demande un moniteur plus grand).
mon=1600x1000
for a in "$@"; do case "$a" in size=*) s="${a#size=}"; mon="$(( ${s%x*} + 320 ))x$(( ${s#*x} + 200 ))";; esac; done
# Sur un bus de session privé : sur celui du bureau, mutter se déclare l'écran de toute la
# session (WAYLAND_DISPLAY de systemd --user) ; tout service relancé ensuite visait ce
# moniteur disparu (KDE Connect a planté ainsi le 2026-12-22).
dbus-run-session -- mutter --headless --wayland --no-x11 --virtual-monitor "$mon" \
       --wayland-display "$sock" >/dev/null 2>&1 &
mutter_pid=$!
trap 'pkill -P "$mutter_pid" 2>/dev/null; kill "$mutter_pid" 2>/dev/null || true' EXIT
for _ in $(seq 50); do
    [ -S "$XDG_RUNTIME_DIR/$sock" ] && break
    sleep 0.1
done

# Configuration utilisateur vierge : rendu des polices neutre (pas de sous-pixel
# hérité du bureau) et aucun réglage écrit dans ~/.config.
cfg="$(mktemp -d)"
trap 'pkill -P "$mutter_pid" 2>/dev/null; kill "$mutter_pid" 2>/dev/null || true; rm -rf "$cfg"' EXIT

# lang=en : l'interface en anglais (traduction compilée de la console).
tr=()
for a in "$@"; do [ "$a" = lang=en ] && tr=(--translation "$here/../../../../app/gui/console/languages/qml_en.qm"); done

WAYLAND_DISPLAY="$sock" QT_QPA_PLATFORM=wayland XDG_CONFIG_HOME="$cfg" \
    timeout -k 3 "${SHOT_TIMEOUT:-30}" qml-qt6 "${tr[@]}" -I "$here/stubs" "$here/Harness.qml" -- out="$out" "$@"
