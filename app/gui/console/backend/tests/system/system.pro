TEMPLATE = app
TARGET = tst_system
QT = core gui network dbus testlib
CONFIG += console testcase link_pkgconfig c++17
CONFIG -= app_bundle
PKGCONFIG += sdl2
INCLUDEPATH += stub_inc ../.. ../../../../..
SOURCES += tst_system.cpp \
           ../../systemstatus.cpp \
           ../../wifisetup.cpp \
           ../../inputstatus.cpp \
           ../../ambientcolor.cpp \
           ../../qrcodegen/qrcodegen.cpp
HEADERS += stub_inc/backend/computermanager.h \
           ../../systemstatus.h \
           ../../wifisetup.h \
           ../../inputstatus.h \
           ../../ambientcolor.h \
           ../../qrcodegen/qrcodegen.hpp
