include(../common.pri)

TARGET = harbour-nestcontrol
CONFIG += sailfishapp

include(../core/core.pri)

SOURCES += src/main.cpp

SAILFISHAPP_ICONS = 86x86 108x108 128x128 172x172

DISTFILES += \
    harbour-nestcontrol.desktop \
    qml/harbour-nestcontrol.qml \
    qml/components/ThermostatDial.qml \
    qml/components/format.js \
    qml/cover/CoverPage.qml \
    qml/icons/cover-minus.svg \
    qml/icons/cover-plus.svg \
    qml/icons/flame.svg \
    qml/icons/leaf.svg \
    qml/pages/ScheduleEditDialog.qml \
    qml/pages/SchedulesPage.qml \
    qml/pages/SettingsPage.qml \
    qml/pages/ThermostatPage.qml
