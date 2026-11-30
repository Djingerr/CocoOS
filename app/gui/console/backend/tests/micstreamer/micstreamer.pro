# Test autonome de MicStreamer : sans SDL ni reste de l'application (scripts/dev/test-mic.sh).
TEMPLATE = app
TARGET = tst_micstreamer
QT = core network websockets testlib
CONFIG += console testcase link_pkgconfig c++17
CONFIG -= app_bundle
PKGCONFIG += opus
INCLUDEPATH += ../..
SOURCES += tst_micstreamer.cpp ../../micstreamer.cpp ../../miccontroller.cpp ../../micsystem.cpp
HEADERS += ../../micstreamer.h ../../miccontroller.h ../../micsystem.h
