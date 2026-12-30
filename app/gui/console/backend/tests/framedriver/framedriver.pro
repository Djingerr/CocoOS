TEMPLATE = app
TARGET = tst_framedriver
QT = core gui quick testlib
CONFIG += console testcase c++17
CONFIG -= app_bundle
INCLUDEPATH += $$PWD/../..
SOURCES += tst_framedriver.cpp
HEADERS += ../../framedriver.h
