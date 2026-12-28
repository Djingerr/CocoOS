#!/usr/bin/env bash
# Paquets pour compiler et tester CocoOS sur Debian 13 (Raspberry Pi OS Lite 64 bits), x86_64 ou arm64.
# À lancer en root dans un conteneur debian:trixie. Liste commune à la CI (arm64.yml) et au poste local.
# Absents exprès : libva, libvdpau et libplacebo (app.pro les active dès qu'il les voit, le Pi n'en a pas besoin).
set -euo pipefail
apt-get update
apt-get install -y --no-install-recommends \
  g++ make pkgconf git ca-certificates openssl procps file \
  qt6-base-dev qt6-base-private-dev qt6-declarative-dev qt6-declarative-dev-tools qt6-websockets-dev qt6-svg-dev \
  libsdl2-dev libsdl2-ttf-dev libavcodec-dev libavutil-dev libswscale-dev libdrm-dev \
  libegl-dev libgles-dev libgl-dev libopus-dev libssl-dev libexpat1-dev libwayland-dev libx11-dev \
  qml6-module-qtquick qml6-module-qtquick-window qml6-module-qtquick-controls qml6-module-qtquick-templates \
  qml6-module-qtquick-layouts qml6-module-qtquick-shapes qml6-module-qtquick-effects qml6-module-qtcore \
  qml6-module-qtmultimedia qml6-module-qtqml-workerscript qml6-module-qttest \
  qt6-svg-plugins fonts-noto-core
# Debian range ces outils ailleurs et sans le suffixe de Fedora, que cherchent test.sh et check.sh.
ln -sf /usr/lib/qt6/bin/qmltestrunner /usr/local/bin/qmltestrunner-qt6
ln -sf /usr/lib/qt6/bin/qmllint /usr/local/bin/qmllint-qt6
