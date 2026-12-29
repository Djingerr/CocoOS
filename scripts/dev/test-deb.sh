#!/usr/bin/env bash
# Essai réel du paquet, en root dans un debian:trixie NEUF et jetable : installation sans les Recommends, modules QML,
# démarrage hors écran et hors réseau (smoke.sh), purge. Refuse de tourner hors d'un conteneur.
#   podman run --rm --security-opt label=disable -v "$PWD:/src" -w /src debian:trixie scripts/dev/test-deb.sh
set -euo pipefail
[ -e /run/.containerenv ] || [ -e /.dockerenv ] || { echo 'test-deb.sh : réservé à un conteneur jetable' >&2; exit 2; }
cd "$(dirname "$(realpath "$0")")/../.."
debs=(build/deb/cocoos-*-linux-"$(uname -m)".deb)
[ "${#debs[@]}" -eq 1 ] && [ -f "${debs[0]}" ] || { echo "un seul paquet attendu : ${debs[*]}" >&2; exit 2; }
fail() { echo "PAQUET FAILED : $*" >&2; exit 1; }

export DEBIAN_FRONTEND=noninteractive
apt-get update -qq
apt-get install -y -qq --no-install-recommends "./${debs[0]}" >/tmp/apt.log 2>&1 || { tail -20 /tmp/apt.log; fail 'installation'; }
dpkg -s cocoos | grep -E '^(Status|Version|Architecture|Installed-Size):'

# Tout module importé par l'interface, même dans un écran que le démarrage n'ouvre pas.
lib=$(echo /usr/lib/*-linux-gnu/qt6)
for m in $(grep -rhoE --include='*.qml' --exclude-dir=tests '^\s*import Qt[A-Za-z.]*' app/gui | awk '{ print $2 }' | sort -u); do
  [ -f "$lib/qml/${m//./\/}/qmldir" ] || fail "module QML absent : $m"
done
for f in platforms/libqeglfs.so egldeviceintegrations/libqeglfs-kms-integration.so imageformats/libqsvg.so; do
  [ -f "$lib/plugins/$f" ] || fail "greffon Qt absent : $f"
done
for c in wpctl pactl pw-record pw-cat; do command -v "$c" >/dev/null || fail "commande absente : $c"; done
[ -z "$(ls -d /etc/systemd/system/*.wants/cocoos@* 2>/dev/null)" ] || fail 'service activé par l'\''installation'

HOME=$(mktemp -d) COCOOS_BIN=/usr/bin/cocoos scripts/dev/smoke.sh 10

mapfile -t files < <(dpkg -L cocoos)
apt-get purge -y -qq cocoos >/dev/null 2>&1 || fail 'purge'
for f in "${files[@]}"; do [ -d "$f" ] || [ ! -e "$f" ] || fail "reste après purge : $f"; done
left=$(find /etc /usr /var /opt -iname '*cocoos*' -print)
[ -z "$left" ] || fail "reste après purge : $left"
echo 'PAQUET OK : installé, démarré, purgé sans reste'
