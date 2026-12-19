import QtQuick 2.0
import Sailfish.Silica 1.0
import "../components"
import "../components/format.js" as Format

Page {
    id: page
    allowedOrientations: Orientation.All

    readonly property string status: {
        if (!nest.loaded)
            return ""
        if (!nest.online)
            return qsTr("Offline")
        if (!nest.heatingOn)
            return qsTr("Off")
        if (nest.hvac === "HEATING")
            return qsTr("Heating")
        if (nest.eco)
            return qsTr("Eco")
        return qsTr("Idle")
    }

    SilicaFlickable {
        anchors.fill: parent
        contentHeight: column.height + Theme.paddingLarge

        PullDownMenu {
            busy: nest.busy
            MenuItem {
                text: qsTr("Schedules")
                onClicked: pageStack.push(Qt.resolvedUrl("SchedulesPage.qml"))
            }
            MenuItem {
                text: qsTr("Settings")
                onClicked: pageStack.push(Qt.resolvedUrl("SettingsPage.qml"))
            }
            MenuItem {
                text: qsTr("Refresh")
                onClicked: nest.refresh()
            }
        }

        Column {
            id: column
            width: parent.width
            spacing: Theme.paddingMedium

            PageHeader {
                title: nest.loaded ? nest.name : qsTr("Nest Control")
                description: nest.room
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * x
                visible: nest.error !== ""
                wrapMode: Text.Wrap
                color: Theme.errorColor
                font.pixelSize: Theme.fontSizeSmall
                text: nest.error
            }

            ThermostatDial {
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(page.width, page.height) * 0.8
                height: width
                visible: nest.loaded
                minimum: nest.minSetpoint
                maximum: nest.maxSetpoint
                value: nest.setpoint
                ambient: nest.ambient
                active: nest.canChangeSetpoint
                heating: nest.hvac === "HEATING"
                status: page.status
                onMoved: nest.setSetpoint(value)
            }

            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: nest.loaded
                spacing: Theme.paddingLarge * 3
                IconButton {
                    icon.source: "image://theme/icon-m-remove"
                    enabled: nest.canChangeSetpoint && nest.setpoint > nest.minSetpoint
                    onClicked: nest.stepSetpoint(-0.5)
                }
                IconButton {
                    icon.source: "image://theme/icon-m-add"
                    enabled: nest.canChangeSetpoint && nest.setpoint < nest.maxSetpoint
                    onClicked: nest.stepSetpoint(0.5)
                }
            }

            TextSwitch {
                visible: nest.loaded
                text: qsTr("Heating")
                description: nest.heatingOn ? qsTr("Heats to the set temperature")
                                            : qsTr("Off, not even to protect against frost")
                automaticCheck: false
                checked: nest.heatingOn
                enabled: nest.online && nest.availableModes.indexOf("OFF") >= 0
                onClicked: nest.setHeatingOn(!checked)
            }

            TextSwitch {
                visible: nest.loaded && nest.ecoAvailable
                text: qsTr("Eco")
                description: qsTr("Saves energy: heats only below %1").arg(Format.temperature(nest.ecoHeat))
                automaticCheck: false
                checked: nest.eco
                enabled: nest.online && nest.heatingOn
                onClicked: nest.setEco(!checked)
            }

            SectionHeader {
                visible: nest.loaded
                text: qsTr("Room")
            }
            DetailItem {
                visible: nest.loaded
                label: qsTr("Temperature")
                value: Format.temperature(nest.ambient)
            }
            DetailItem {
                visible: nest.loaded && nest.humidity >= 0
                label: qsTr("Humidity")
                value: nest.humidity + " %"
            }
            DetailItem {
                visible: nest.loaded
                label: qsTr("Updated")
                value: Format.time(nest.lastUpdate)
            }
        }

        BusyLabel {
            running: !nest.loaded && nest.error === ""
            text: qsTr("Loading")
        }
    }
}
