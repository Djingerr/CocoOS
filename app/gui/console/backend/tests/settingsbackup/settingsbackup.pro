TEMPLATE = app
TARGET = tst_settingsbackup
QT = core testlib
CONFIG += console testcase c++17
CONFIG -= app_bundle
INCLUDEPATH += $$PWD/../..
SOURCES += tst_settingsbackup.cpp
HEADERS += ../../settingsbackup.h
