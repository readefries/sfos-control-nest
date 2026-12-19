import QtQuick 2.0
import Sailfish.Silica 1.0

ApplicationWindow {
    initialPage: nest.signedIn ? Qt.resolvedUrl("pages/ThermostatPage.qml")
                               : Qt.resolvedUrl("pages/SetupPage.qml")
    cover: Qt.resolvedUrl("cover/CoverPage.qml")
    allowedOrientations: defaultAllowedOrientations

    Connections {
        target: nest
        onLoggedIn: pageStack.replaceAbove(null, Qt.resolvedUrl("pages/ThermostatPage.qml"))
        onSignedInChanged: {
            if (!nest.signedIn && !nest.loginPending)
                pageStack.replaceAbove(null, Qt.resolvedUrl("pages/SetupPage.qml"))
        }
    }
}
