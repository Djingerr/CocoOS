# Test autonome d'AudioMixerClient (faux PC en TLS local) : sans SDL ni reste de l'application.
TEMPLATE = app
TARGET = tst_audiomixerclient
QT = core network testlib
CONFIG += console testcase c++17
CONFIG -= app_bundle
INCLUDEPATH += ../..
SOURCES += tst_audiomixerclient.cpp ../../audiomixerclient.cpp
HEADERS += ../../audiomixerclient.h ../fakepc.h
