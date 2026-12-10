# Test autonome du suivi des téléchargements : messages lus, WebSocket mort détecté (scripts/dev/test-download.sh).
TEMPLATE = app
TARGET = tst_downloadprotocol
QT = core network websockets testlib
CONFIG += console testcase c++17
CONFIG -= app_bundle
INCLUDEPATH += ../..
SOURCES += tst_downloadprotocol.cpp
HEADERS += ../../downloadprotocol.h ../../wskeepalive.h
