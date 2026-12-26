import QtQuick 2.0
import Sailfish.Silica 1.0

ApplicationWindow {
    initialPage: service.configured ? Qt.resolvedUrl("pages/ThermostatPage.qml")
                                    : Qt.resolvedUrl("pages/SettingsPage.qml")
    cover: Qt.resolvedUrl("cover/CoverPage.qml")
    allowedOrientations: defaultAllowedOrientations
}
