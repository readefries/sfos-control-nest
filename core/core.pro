include(../common.pri)

TEMPLATE = lib
TARGET = nestcore
CONFIG += staticlib
QT = core network

HEADERS += \
    clientcert.h \
    nestclient.h \
    scheduleclient.h \
    service.h \
    settingspath.h

SOURCES += \
    clientcert.cpp \
    nestclient.cpp \
    scheduleclient.cpp \
    service.cpp
