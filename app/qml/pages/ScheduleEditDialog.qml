import QtQuick 2.0
import Sailfish.Silica 1.0

// Add or edit one schedule entry. `entry` is {} for a new one, the existing
// entry when editing. Saved through sched.addSchedule / sched.updateSchedule.
Dialog {
    id: dialog
    property variant entry: ({})
    readonly property bool editing: entry.name !== undefined && entry.name !== ""

    canAccept: nameField.text.length > 0 && timeField.text.length > 0 && modeBox.currentIndex >= 0

    SilicaFlickable {
        anchors.fill: parent
        contentHeight: column.height + Theme.paddingLarge

        Column {
            id: column
            width: parent.width
            spacing: Theme.paddingMedium

            DialogHeader {
                title: dialog.editing ? qsTr("Edit schedule") : qsTr("Add schedule")
                acceptText: dialog.editing ? qsTr("Save") : qsTr("Add")
            }

            TextField {
                id: nameField
                width: parent.width
                label: qsTr("Name")
                text: dialog.entry.name !== undefined ? dialog.entry.name : ""
                placeholderText: qsTr("e.g. morning")
                EnterKey.iconSource: "image://theme/icon-m-enter-next"
                EnterKey.onClicked: timeField.focus = true
            }

            TextField {
                id: timeField
                width: parent.width
                label: qsTr("Time")
                text: dialog.entry.time !== undefined ? dialog.entry.time : ""
                placeholderText: qsTr("HH:MM, sunrise+30, sunset-15")
                inputMethodHints: Qt.ImhNoPredictiveText
                EnterKey.iconSource: "image://theme/icon-m-enter-next"
                EnterKey.onClicked: setpointField.focus = true
            }

            ComboBox {
                id: modeBox
                width: parent.width
                label: qsTr("Mode")
                currentIndex: {
                    var m = dialog.entry.mode !== undefined ? dialog.entry.mode : "heat"
                    return ["heat", "cool", "heatcool", "eco", "off"].indexOf(m)
                }
                menu: ContextMenu {
                    Repeater {
                        model: ["heat", "cool", "heatcool", "eco", "off"]
                        MenuItem { text: modelData }
                    }
                }
            }

            TextField {
                id: setpointField
                width: parent.width
                label: qsTr("Setpoint (°C)")
                visible: ["heat", "cool", "heatcool"].indexOf(modeBox.value) >= 0
                text: dialog.entry.setpoint !== undefined ? String(dialog.entry.setpoint) : ""
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                validator: DoubleValidator { bottom: 9; top: 32 }
            }

            TextSwitch {
                id: enabledSwitch
                width: parent.width
                text: qsTr("Enabled")
                checked: dialog.entry.enabled !== false
            }

            TextSwitch {
                id: awaySwitch
                width: parent.width
                text: qsTr("Pause when nobody is home")
                checked: dialog.entry.ignore_when_away !== false
            }

            SectionHeader {
                text: qsTr("Days")
            }
            Flow {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * x
                spacing: Theme.paddingSmall
                Repeater {
                    model: [
                        { d: "mon", l: qsTr("Mo") }, { d: "tue", l: qsTr("Tu") },
                        { d: "wed", l: qsTr("We") }, { d: "thu", l: qsTr("Th") },
                        { d: "fri", l: qsTr("Fr") }, { d: "sat", l: qsTr("Sa") },
                        { d: "sun", l: qsTr("Su") }
                    ]
                    delegate: Button {
                        property bool on: dialog.entry.days === undefined
                                         || dialog.entry.days.indexOf(modelData.d) >= 0
                        text: modelData.l
                        highlighted: on
                        onClicked: on = !on
                        onOnChanged: {
                            var days = dialog.entry.days === undefined ? [] : dialog.entry.days.slice()
                            var i = days.indexOf(modelData.d)
                            if (on && i < 0) days.push(modelData.d)
                            if (!on && i >= 0) days.splice(i, 1)
                            dialog.entry.days = days
                        }
                    }
                }
            }
        }
    }

    onAccepted: {
        var e = {
            name: nameField.text.trim(),
            time: timeField.text.trim(),
            mode: modeBox.value,
            days: dialog.entry.days !== undefined ? dialog.entry.days : ["mon"],
            ignore_when_away: awaySwitch.checked,
            enabled: enabledSwitch.checked
        }
        if (setpointField.visible && setpointField.text !== "")
            e.setpoint = parseFloat(setpointField.text)
        if (dialog.editing)
            sched.updateSchedule(dialog.entry.name, e)
        else
            sched.addSchedule(e)
    }
}
