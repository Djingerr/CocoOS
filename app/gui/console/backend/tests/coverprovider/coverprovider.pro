TEMPLATE = app
TARGET = tst_coverprovider
QT = core gui qml quick testlib
CONFIG += console testcase c++17
CONFIG -= app_bundle
INCLUDEPATH += $$PWD/../..
SOURCES += tst_coverprovider.cpp
HEADERS += ../../coverprovider.h
