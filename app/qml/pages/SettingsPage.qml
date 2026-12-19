import QtQuick 2.0
import Sailfish.Silica 1.0

Page {
    id: page
    allowedOrientations: Orientation.All

    RemorsePopup {
        id: remorse
    }

    SilicaFlickable {
        anchors.fill: parent
        contentHeight: column.height + Theme.paddingLarge

        Column {
            id: column
            width: parent.width

            PageHeader {
                title: qsTr("Settings")
            }

            SectionHeader {
                text: qsTr("Google")
            }
            DetailItem {
                label: qsTr("Project")
                value: nest.projectId
            }
            DetailItem {
                label: qsTr("Client")
                value: nest.clientId.split(".")[0]
            }
            DetailItem {
                label: qsTr("Thermostat")
                value: nest.loaded ? nest.name : "–"
            }
            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * x
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontSizeExtraSmall
                color: Theme.secondaryHighlightColor
                text: qsTr("Signing in again lets you pick other devices, or another client.")
            }
            ButtonLayout {
                Button {
                    text: qsTr("Sign in again")
                    onClicked: pageStack.push(Qt.resolvedUrl("SetupPage.qml"))
                }
                Button {
                    text: qsTr("Sign out")
                    onClicked: remorse.execute(qsTr("Signing out"), function() { nest.signOut() })
                }
            }

            SectionHeader {
                text: qsTr("About")
            }
            DetailItem {
                label: qsTr("Version")
                value: appVersion
            }
        }
    }
}
