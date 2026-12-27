import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import "../components"
import "../components/format.js" as Format

Kirigami.ScrollablePage {
    id: page

    title: !nest.loaded ? "Nest Control" : nest.room !== "" ? nest.room : nest.name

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

    actions: [
        Kirigami.Action {
            text: qsTr("Refresh")
            icon.name: "view-refresh"
            shortcut: "F5"
            enabled: !nest.busy
            onTriggered: {
                nest.refresh()
                sched.refresh()
            }
        },
        Kirigami.Action {
            text: qsTr("Settings")
            icon.name: "configure"
            onTriggered: applicationWindow().openForm(Qt.resolvedUrl("SettingsPage.qml"))
        }
    ]

    header: Kirigami.InlineMessage {
        type: Kirigami.MessageType.Error
        visible: nest.error !== ""
        text: nest.error
        position: Kirigami.InlineMessage.Position.Header
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        QQC2.BusyIndicator {
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: Kirigami.Units.gridUnit * 6
            visible: !nest.loaded && nest.error === ""
            running: visible
        }

        ThermostatDial {
            Layout.alignment: Qt.AlignHCenter
            visible: nest.loaded
            minimum: nest.minSetpoint
            maximum: nest.maxSetpoint
            value: nest.setpoint
            ambient: nest.ambient
            active: nest.canChangeSetpoint
            heating: nest.hvac === "HEATING"
            status: page.status
            onMoved: function(value) { nest.setSetpoint(value) }
            onStepped: function(delta) { nest.stepSetpoint(delta) }
        }

        RowLayout {
            Layout.alignment: Qt.AlignHCenter
            visible: nest.loaded
            spacing: Kirigami.Units.gridUnit * 2
            QQC2.RoundButton {
                implicitWidth: implicitHeight
                text: "−"
                font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.6
                enabled: nest.canChangeSetpoint && nest.setpoint > nest.minSetpoint
                Accessible.name: qsTr("Cooler")
                onClicked: nest.stepSetpoint(-0.5)
            }
            QQC2.RoundButton {
                implicitWidth: implicitHeight
                text: "+"
                font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.6
                enabled: nest.canChangeSetpoint && nest.setpoint < nest.maxSetpoint
                Accessible.name: qsTr("Warmer")
                onClicked: nest.stepSetpoint(0.5)
            }
        }

        Kirigami.FormLayout {
            visible: nest.loaded

            QQC2.Switch {
                Kirigami.FormData.label: qsTr("Heating")
                text: nest.heatingOn ? qsTr("Heats to the set temperature")
                                     : qsTr("Off, not even to protect against frost")
                checked: nest.heatingOn
                enabled: nest.online && nest.availableModes.indexOf("OFF") >= 0
                onToggled: {
                    nest.setHeatingOn(checked)
                    checked = Qt.binding(function() { return nest.heatingOn })
                }
            }
            QQC2.Switch {
                Kirigami.FormData.label: qsTr("Eco")
                visible: nest.ecoAvailable
                text: qsTr("Heats only below %1").arg(Format.temperature(nest.ecoHeat))
                checked: nest.eco
                enabled: nest.online && nest.heatingOn
                onToggled: {
                    nest.setEco(checked)
                    checked = Qt.binding(function() { return nest.eco })
                }
            }
            QQC2.Label {
                Kirigami.FormData.label: qsTr("Humidity")
                visible: nest.humidity >= 0
                text: nest.humidity + " %"
            }
            QQC2.Label {
                Kirigami.FormData.label: qsTr("Updated")
                visible: !isNaN(nest.lastUpdate.getTime())
                text: applicationWindow().clockTime(nest.lastUpdate.getHours(), nest.lastUpdate.getMinutes())
            }
        }
    }
}
