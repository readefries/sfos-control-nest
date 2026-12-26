include(../../common.pri)
include(../../core/core.pri)

TEMPLATE = app
TARGET = tst_nestcontrol
CONFIG += testcase no_testcase_installs console
CONFIG -= app_bundle
QT = core network testlib

DEFINES += FIXTURE_DIR=\\\"$$PWD/../common\\\"
INCLUDEPATH += ../common
HEADERS += ../common/fakeservice.h ../common/fakemtls.h
SOURCES += tst_nestcontrol.cpp
