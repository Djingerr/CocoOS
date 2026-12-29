#!/usr/bin/env bash
# Paquet Debian de CocoOS, x86_64 ou arm64, à partir d'un app/moonlight déjà compilé (build.sh embedded) dans
# un conteneur debian:trixie (debian-deps.sh) : les dépendances sont celles des bibliothèques de ce conteneur.
#   scripts/dev/package-deb.sh    → build/deb/cocoos-<version>-linux-<x86_64|aarch64>.deb
# Essai du résultat : scripts/dev/test-deb.sh.
set -euo pipefail
umask 022
cd "$(dirname "$(realpath "$0")")/../.."
src=app/gui/console/deploy/linux
grep -qsF '[console-ui]' app/moonlight || { echo "app/moonlight absent ou sans CocoOS : scripts/dev/build.sh embedded d'abord" >&2; exit 2; }
version=$(sed -nE 's/^#define COCOOS_VERSION "([0-9][0-9.]*)"$/\1/p' app/gui/console/backend/version.h)
[ -n "$version" ] || { echo 'COCOOS_VERSION introuvable dans version.h' >&2; exit 2; }
# La date du commit suit la version : sans elle, apt garde l'ancien programme quand 0.2.0 est refabriqué.
build=$(TZ=UTC git log -1 --format=%cd --date=format-local:%Y%m%d%H%M)

tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
pkg=$tmp/pkg
install -Ds app/moonlight "$pkg/usr/bin/cocoos"
install -Dm644 "$src/CocoOS.desktop" -t "$pkg/usr/share/applications"
install -Dm644 "$src/cocoos.svg" -t "$pkg/usr/share/icons/hicolor/scalable/apps"
install -Dm644 "$src/io.github.djingerr.CocoOS.metainfo.xml" -t "$pkg/usr/share/metainfo"
install -Dm644 "$src/cocoos@.service" -t "$pkg/usr/lib/systemd/system"
install -Dm644 "$src/60-cocoos.rules" -t "$pkg/usr/lib/udev/rules.d"
install -d "$pkg/usr/share/doc/cocoos" "$pkg/DEBIAN" "$tmp/debian"
for f in "$src/copyright" moonlight-common-c/moonlight-common-c/{enet,nanors}/LICENSE qmdnsengine/qmdnsengine/LICENSE.txt \
         app/SDL_GameControllerDB/LICENSE app/gui/console/fonts/OFL-*.txt; do
  [ "$f" = "$src/copyright" ] || printf '\n---- %s\n' "$f"
  cat "$f"
done > "$pkg/usr/share/doc/cocoos/copyright"

# dpkg-shlibdeps ne voit que les bibliothèques liées. Le reste, à la main :
# - modules QML importés par app/gui, greffon SVG, OpenGL et ses pilotes : sans eux, rien ne s'affiche. eglfs et son
#   intégration KMS sont dans libqt6opengl6, déjà lié ;
# - son : sans PipeWire, console muette. wpctl (wireplumber) règle le volume, pactl suit le micro, pw-record et
#   pw-cat (pipewire-bin) l'enregistrent. SDL et Qt passent par PulseAudio : pipewire-alsa ne sert pas, et il
#   ferait retirer pulseaudio d'un PC ;
# - polkitd et libpam-systemd : éteindre et redémarrer depuis la console.
# En Recommends, la fenêtre Wayland native d'un PC avec bureau. En Suggests, donc jamais installé d'office, le Wi-Fi :
# NetworkManager prendrait la main sur le réseau d'une machine câblée (Raspberry Pi OS l'a déjà).
depends="qml6-module-qtquick, qml6-module-qtquick-window, qml6-module-qtquick-controls, qml6-module-qtquick-templates,
 qml6-module-qtquick-layouts, qml6-module-qtquick-shapes, qml6-module-qtquick-effects, qml6-module-qtcore,
 qml6-module-qtmultimedia, qml6-module-qtqml-workerscript, qt6-svg-plugins, libgles2, libgl1-mesa-dri,
 pipewire-bin, pipewire-pulse, wireplumber, pulseaudio-utils, polkitd, libpam-systemd"
printf 'Source: cocoos\n\nPackage: cocoos\nArchitecture: any\n' > "$tmp/debian/control"
# FFmpeg : Debian y exige sa dernière correction de sécurité (7:7.1.6), alors que tout 7.1 convient (même ABI).
libs=$(cd "$tmp" && dpkg-shlibdeps -O pkg/usr/bin/cocoos |
  sed -nE 's/\(>= (7:7\.[0-9]+)\.[0-9]+\)/(>= \1)/g; s/^shlibs:Depends=//p')
[ -n "$libs" ] || { echo 'dpkg-shlibdeps : aucune bibliothèque trouvée' >&2; exit 1; }

cat > "$pkg/DEBIAN/control" <<CONTROL
Package: cocoos
Version: $version+$build
Architecture: $(dpkg --print-architecture)
Maintainer: CocoOS <98893689+Djingerr@users.noreply.github.com>
Installed-Size: $(du -sk "$pkg/usr" | cut -f1)
Section: games
Priority: optional
Homepage: https://github.com/Djingerr/CocoOS
Depends: $libs, $depends
Recommends: qt6-wayland
Suggests: network-manager
Description: jouer aux jeux de son PC, à la manette
 Interface plein écran qui affiche les jeux d'un PC (Apollo ou Sunshine), fondée sur Moonlight. S'ouvre comme une
 application, ou sans bureau par le service cocoos@UTILISATEUR, livré mais jamais activé par le paquet.
CONTROL
cat > "$pkg/DEBIAN/prerm" <<'PRERM'
#!/bin/sh
set -e
if [ "$1" = remove ]; then
  if [ -d /run/systemd/system ] && systemctl is-active -q 'cocoos@*.service'; then
    systemctl stop 'cocoos@*.service' && systemctl start getty@tty1.service || true
  fi
  rm -f /etc/systemd/system/*.wants/cocoos@*.service
fi
PRERM
cat > "$pkg/DEBIAN/postinst" <<'POSTINST'
#!/bin/sh
set -e
if [ "$1" = configure ] && [ -d /run/systemd/system ]; then systemctl daemon-reload || true; fi
POSTINST
chmod 755 "$pkg/DEBIAN/prerm" "$pkg/DEBIAN/postinst"

mkdir -p build/deb
deb=build/deb/cocoos-$version-linux-$(uname -m).deb
dpkg-deb --root-owner-group --build "$pkg" "$deb"
ls -lh "$deb"
