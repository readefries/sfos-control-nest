include(../common.pri)

TEMPLATE = lib
TARGET = nestcore
CONFIG += staticlib
QT = core network

HEADERS += \
    clientcert.h \
    nestauth.h \
    nestclient.h \
    nesthttp.h \
    scheduleclient.h \
    settingspath.h

SOURCES += \
    clientcert.cpp \
    nestauth.cpp \
    nestclient.cpp \
    nesthttp.cpp \
    scheduleclient.cpp
