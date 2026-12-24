TEMPLATE = app
TARGET = tst_supportreport
QT = core gui testlib
CONFIG += console testcase c++17
CONFIG -= app_bundle
INCLUDEPATH += $$PWD/../..
SOURCES += tst_supportreport.cpp ../../supportreport.cpp
HEADERS += ../../supportreport.h ../../consolelog.h ../../version.h
