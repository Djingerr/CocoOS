# Test autonome du bouton micro en jeu (scripts/dev/test-mic.sh) : vrai StreamMenu, flux factice,
# manettes virtuelles de SDL ; ni PC, ni son, ni micro réel (MicSystem n'est pas là).
TEMPLATE = app
TARGET = tst_streammenu
QT = core gui network quick svg testlib
CONFIG += console testcase link_pkgconfig c++17
CONFIG -= app_bundle
PKGCONFIG += sdl2 libavcodec libavutil libswscale
DEFINES += CONSOLE_UI
root = ../../../../../..
INCLUDEPATH += stub_inc ../.. $$root/app $$root/moonlight-common-c/moonlight-common-c/src
SOURCES += tst_streammenu.cpp ../../streammenu.cpp ../../streampainter.cpp ../../haptics.cpp \
           ../../miccontroller.cpp ../../audiomixerclient.cpp
HEADERS += ../../miccontroller.h ../../audiomixerclient.h ../fakepc.h
