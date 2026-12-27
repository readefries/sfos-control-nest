import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// Adds a schedule, or changes `entry`. Stays open when the service refuses it, with the reason.
Kirigami.ScrollablePage {
    id: form

    property var entry: ({})
    readonly property bool editing: entry.name !== undefined
    property bool saving: false

    readonly property var dayKeys: ["mon", "tue", "wed", "thu", "fri", "sat", "sun"]
    property var chosenDays: editing ? entry.days.slice() : dayKeys.slice()

    // Cooling only when the schedule already does: this app is for heating.
    readonly property var modes: {
        var all = [{ key: "heat", name: qsTr("Heat") }, { key: "eco", name: qsTr("Eco") },
                   { key: "off", name: qsTr("Off") }]
        if (entry.mode === "cool")
            all.push({ key: "cool", name: qsTr("Cool") })
        else if (entry.mode === "heatcool")
            all.push({ key: "heatcool", name: qsTr("Heat and cool") })
        return all
    }
    readonly property string mode: modes[modeBox.currentIndex].key

    readonly property var parsed: {
        var clock = /^(\d\d):(\d\d)$/.exec(entry.time || "07:00")
        if (clock)
            return { type: 0, hour: Number(clock[1]), minute: Number(clock[2]), offset: 0 }
        var sun = /^(sunrise|sunset)([+-]\d+)?$/.exec(entry.time)
        return { type: sun && sun[1] === "sunset" ? 2 : 1, hour: 7, minute: 0,
                 offset: sun ? Number(sun[2] || 0) : 0 }
    }

    function pad(number) {
        return (number < 10 ? "0" : "") + number
    }

    function timeValue() {
        if (typeBox.currentIndex === 0)
            return pad(hourBox.value) + ":" + pad(minuteBox.value)
        var base = typeBox.currentIndex === 1 ? "sunrise" : "sunset"
        return base + (offsetBox.value > 0 ? "+" : "") + (offsetBox.value !== 0 ? offsetBox.value : "")
    }

    function save() {
        // A SpinBox takes over what was typed only when it loses the focus.
        elsewhere.forceActiveFocus()
        if (!canSave)
            return
        // From the old one: it may have things this form doesn't show.
        var changed = Object.assign({}, entry)
        changed.name = nameField.text
        changed.time = timeValue()
        changed.mode = mode
        changed.days = dayKeys.filter(function(key) { return chosenDays.indexOf(key) >= 0 })
        changed.enabled = enabledBox.checked
        changed.ignore_when_away = awayBox.checked
        if (mode === "heat" || mode === "heatcool")
            changed.setpoint = setpointBox.value / 10
        else
            delete changed.setpoint
        if (mode !== "cool" && mode !== "heatcool")
            delete changed.cool_setpoint
        saving = true
        if (editing)
            sched.updateSchedule(entry.name, changed)
        else
            sched.addSchedule(changed)
    }

    readonly property bool canSave: !saving && !sched.busy && nameField.acceptableInput && chosenDays.length > 0

    title: editing ? entry.name : qsTr("New schedule")

    actions: [
        Kirigami.Action {
            text: qsTr("Save")
            icon.name: "dialog-ok-apply"
            enabled: form.canSave
            shortcut: "Ctrl+Return"
            onTriggered: form.save()
        },
        Kirigami.Action {
            text: qsTr("Delete")
            icon.name: "edit-delete"
            visible: form.editing
            enabled: !sched.busy
            onTriggered: confirm.open()
        },
        Kirigami.Action {
            text: qsTr("Cancel")
            icon.name: "dialog-cancel"
            shortcut: "Escape"
            onTriggered: applicationWindow().closeForm()
        }
    ]

    header: Kirigami.InlineMessage {
        id: problem
        type: Kirigami.MessageType.Error
        position: Kirigami.InlineMessage.Position.Header
    }

    Connections {
        target: sched
        function onBusyChanged() {
            if (sched.busy || !form.saving)
                return
            form.saving = false
            if (sched.error === "") {
                applicationWindow().closeForm()
            } else {
                problem.text = sched.error
                problem.visible = true
            }
        }
    }

    Kirigami.PromptDialog {
        id: confirm
        title: qsTr("Delete schedule")
        subtitle: form.entry.name || ""
        standardButtons: QQC2.Dialog.Ok | QQC2.Dialog.Cancel
        onAccepted: {
            form.saving = true
            sched.removeSchedule(form.entry.name)
        }
    }

    Item {
        id: elsewhere
    }

    Kirigami.FormLayout {
        QQC2.TextField {
            id: nameField
            Kirigami.FormData.label: qsTr("Name")
            text: form.entry.name || ""
            placeholderText: qsTr("e.g. morning")
            focus: true
            // What the service accepts.
            validator: RegularExpressionValidator { regularExpression: /^[A-Za-z0-9_-]{1,40}$/ }
        }

        QQC2.ComboBox {
            id: typeBox
            Kirigami.FormData.label: qsTr("At")
            model: [qsTr("A time"), qsTr("Sunrise"), qsTr("Sunset")]
            currentIndex: form.parsed.type
        }
        RowLayout {
            Kirigami.FormData.label: qsTr("Time")
            visible: typeBox.currentIndex === 0
            QQC2.SpinBox {
                id: hourBox
                from: 0
                to: 23
                value: form.parsed.hour
                editable: true
                wrap: true
                textFromValue: function(value) { return form.pad(value) }
                valueFromText: function(text) { return parseInt(text, 10) || 0 }
            }
            QQC2.Label { text: ":" }
            QQC2.SpinBox {
                id: minuteBox
                from: 0
                to: 59
                stepSize: 5
                value: form.parsed.minute
                editable: true
                wrap: true
                textFromValue: function(value) { return form.pad(value) }
                valueFromText: function(text) { return parseInt(text, 10) || 0 }
            }
        }
        RowLayout {
            Kirigami.FormData.label: qsTr("Minutes after")
            visible: typeBox.currentIndex !== 0
            QQC2.SpinBox {
                id: offsetBox
                from: -180
                to: 180
                stepSize: 5
                value: form.parsed.offset
                editable: true
            }
            QQC2.Label {
                color: Kirigami.Theme.disabledTextColor
                text: qsTr("(negative: before)")
            }
        }

        QQC2.ComboBox {
            id: modeBox
            Kirigami.FormData.label: qsTr("Set to")
            model: form.modes.map(function(m) { return m.name })
            currentIndex: Math.max(0, form.modes.findIndex(function(m) { return m.key === form.entry.mode }))
        }
        QQC2.SpinBox {
            id: setpointBox
            Kirigami.FormData.label: qsTr("Temperature")
            visible: form.mode === "heat" || form.mode === "heatcool"
            // In tenths, as a SpinBox only counts whole numbers.
            from: 90
            to: 320
            stepSize: 5
            value: Math.round((form.entry.setpoint !== undefined ? form.entry.setpoint : 19) * 10)
            editable: true
            inputMethodHints: Qt.ImhFormattedNumbersOnly
            validator: DoubleValidator { bottom: 9; top: 32; decimals: 1; locale: setpointBox.locale.name }
            textFromValue: function(value, locale) { return Number(value / 10).toLocaleString(locale, "f", 1) }
            valueFromText: function(text, locale) { return Math.round(Number.fromLocaleString(locale, text) * 10) }
        }

        Repeater {
            model: form.dayKeys
            delegate: QQC2.CheckBox {
                required property int index
                required property string modelData
                Kirigami.FormData.label: index === 0 ? qsTr("Days") : ""
                text: Qt.locale().dayName((index + 1) % 7, Locale.LongFormat)
                checked: form.chosenDays.indexOf(modelData) >= 0
                onToggled: {
                    form.chosenDays = checked
                            ? form.chosenDays.concat([modelData])
                            : form.chosenDays.filter(function(key) { return key !== modelData })
                }
            }
        }

        QQC2.CheckBox {
            id: enabledBox
            Kirigami.FormData.label: qsTr("Options")
            text: qsTr("Enabled")
            checked: form.entry.enabled !== false
        }
        QQC2.CheckBox {
            id: awayBox
            text: qsTr("Pause when nobody is home")
            checked: form.entry.ignore_when_away !== false
        }
    }
}
