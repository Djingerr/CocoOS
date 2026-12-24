TEMPLATE = app
TARGET = tst_companionclient
QT = core gui network websockets testlib
CONFIG += console testcase link_pkgconfig c++17
CONFIG -= app_bundle
PKGCONFIG += opus openssl expat
ROOT = $$clean_path($$PWD/../../../../../..)
INCLUDEPATH += $$PWD/../.. $$ROOT/app $$ROOT/qmdnsengine/qmdnsengine/src/include $$ROOT/qmdnsengine $$ROOT/moonlight-common-c/moonlight-common-c/src
# (identitymanager.cpp crée les clés de la console avec moonlight-common-c)
LIBS += -L$$ROOT/qmdnsengine -lqmdnsengine -L$$ROOT/moonlight-common-c -lmoonlight-common-c
SOURCES += tst_companionclient.cpp ../../companionclient.cpp ../../audiomixerclient.cpp ../../micstreamer.cpp ../../miccontroller.cpp ../../micsystem.cpp ../../supportreport.cpp $$ROOT/app/backend/identitymanager.cpp
HEADERS += ../../companionclient.h ../../audiomixerclient.h ../../micstreamer.h ../../miccontroller.h ../../micsystem.h
