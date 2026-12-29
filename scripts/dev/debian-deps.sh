#!/usr/bin/env bash
# Paquets pour compiler et tester CocoOS sur Debian 13 (Raspberry Pi OS Lite 64 bits), x86_64 ou arm64.
# À lancer en root dans un conteneur debian:trixie. Liste commune à la CI (arm64.yml) et au poste local.
# Absents exprès : libva, libvdpau et libplacebo (app.pro les active dès qu'il les voit, le Pi n'en a pas besoin).
set -euo pipefail
apt-get update
apt-get install -y --no-install-recommends \
  g++ make pkgconf dpkg-dev git ca-certificates openssl procps file \
  qt6-base-dev qt6-base-private-dev qt6-declarative-dev qt6-declarative-dev-tools qt6-websockets-dev qt6-svg-dev \
  libsdl2-dev libsdl2-ttf-dev libavcodec-dev libavutil-dev libswscale-dev libdrm-dev \
  libegl-dev libgles-dev libgl-dev libopus-dev libssl-dev libexpat1-dev libwayland-dev libx11-dev \
  qml6-module-qtquick qml6-module-qtquick-window qml6-module-qtquick-controls qml6-module-qtquick-templates \
  qml6-module-qtquick-layouts qml6-module-qtquick-shapes qml6-module-qtquick-effects qml6-module-qtcore \
  qml6-module-qtmultimedia qml6-module-qtqml-workerscript qml6-module-qttest \
  qt6-svg-plugins fonts-noto-core
# Debian range ces outils ailleurs et sans le suffixe de Fedora, que cherchent test.sh et check.sh.
ln -sf /usr/lib/qt6/bin/qmllint /usr/local/bin/qmllint-qt6
# L'outil de test de Qt 6.8 s'arrête net sur Key_Hangup (bouton Y), touche absente de sa table
# (qasciikey.cpp:470). Qt 6.10 rend 0 avec un avertissement : même correction ici, pour l'outil seul.
g++ -shared -fPIC -o /usr/local/lib/qtest-hangup.so -x c++ - $(pkg-config --cflags Qt6Core) <<'CPP'
#include <dlfcn.h>
#include <qnamespace.h>
namespace QTest {
__attribute__((visibility("default"))) char keyToAscii(Qt::Key key)
{
    if (key == Qt::Key_Hangup) return 0;
    static const auto real = reinterpret_cast<char (*)(Qt::Key)>(dlsym(RTLD_NEXT, "_ZN5QTest10keyToAsciiEN2Qt3KeyE"));
    return real(key);
}
}
CPP
cat > /usr/local/bin/qmltestrunner-qt6 <<'SH'
#!/bin/sh
LD_PRELOAD=/usr/local/lib/qtest-hangup.so exec /usr/lib/qt6/bin/qmltestrunner "$@"
SH
chmod +x /usr/local/bin/qmltestrunner-qt6
