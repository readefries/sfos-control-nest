include(../common.pri)

TEMPLATE = lib
TARGET = nestcore
CONFIG += staticlib
QT = core network

HEADERS += \
    nestauth.h \
    nestclient.h \
    nesthttp.h

SOURCES += \
    nestauth.cpp \
    nestclient.cpp \
    nesthttp.cpp
