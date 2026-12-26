import QtQuick 2.0
import Sailfish.Silica 1.0
import "../components/format.js" as Format

CoverBackground {
    id: cover

    readonly property bool heating: nest.hvac === "HEATING"

    CoverPlaceholder {
        visible: !nest.loaded
        text: service.configured ? (nest.error !== "" ? qsTr("No connection") : qsTr("Loading"))
                            : qsTr("Not set up")
        icon.source: "/usr/share/icons/hicolor/86x86/apps/harbour-nestcontrol.png"
    }

    Column {
        visible: nest.loaded
        anchors {
            top: parent.top
            topMargin: Theme.paddingLarge
            left: parent.left
            right: parent.right
            margins: Theme.paddingLarge
        }
        spacing: Theme.paddingSmall

        Label {
            width: parent.width
            text: nest.room !== "" ? nest.room : nest.name
            truncationMode: TruncationMode.Fade
            color: Theme.secondaryColor
            font.pixelSize: Theme.fontSizeSmall
        }
        Label {
            text: Format.temperature(nest.ambient)
            font.pixelSize: Theme.fontSizeHuge
            font.family: Theme.fontFamilyHeading
        }
        Row {
            spacing: Theme.paddingSmall
            Image {
                anchors.verticalCenter: parent.verticalCenter
                visible: cover.heating || nest.eco
                source: cover.heating ? "../icons/flame.svg" : "../icons/leaf.svg"
                sourceSize.width: Theme.iconSizeSmall
                sourceSize.height: Theme.iconSizeSmall
            }
            Label {
                anchors.verticalCenter: parent.verticalCenter
                text: !nest.online ? qsTr("Offline")
                    : !nest.heatingOn ? qsTr("Off")
                    : nest.eco ? qsTr("Eco")
                    : "→ " + Format.temperature(nest.setpoint)
                color: cover.heating ? "#ff7a1a" : Theme.highlightColor
                font.pixelSize: Theme.fontSizeLarge
            }
        }
    }

    CoverActionList {
        enabled: nest.canChangeSetpoint
        CoverAction {
            iconSource: "../icons/cover-minus.svg"
            onTriggered: nest.stepSetpoint(-0.5)
        }
        CoverAction {
            iconSource: "../icons/cover-plus.svg"
            onTriggered: nest.stepSetpoint(0.5)
        }
    }

    CoverActionList {
        enabled: !nest.canChangeSetpoint && service.configured
        CoverAction {
            iconSource: "image://theme/icon-cover-refresh"
            onTriggered: nest.refresh()
        }
    }
}
