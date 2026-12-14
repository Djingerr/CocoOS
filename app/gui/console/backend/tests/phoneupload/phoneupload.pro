TEMPLATE = app
TARGET = tst_phoneupload
QT = core network testlib
CONFIG += console testcase c++17
CONFIG -= app_bundle
INCLUDEPATH += $$PWD/../..
SOURCES += tst_phoneupload.cpp ../../phoneupload.cpp
HEADERS += ../../phoneupload.h
