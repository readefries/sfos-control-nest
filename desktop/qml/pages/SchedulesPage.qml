import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import "../components/format.js" as Format

// The schedules of the nest-schedules service, which also runs them; here they're only edited.
Kirigami.ScrollablePage {
    id: page

    title: qsTr("Schedules")

    readonly property var dayKeys: ["mon", "tue", "wed", "thu", "fri", "sat", "sun"]

    function whenText(entry) {
        var clock = /^(\d\d):(\d\d)$/.exec(entry.time)
        if (clock)
            return applicationWindow().clockTime(Number(clock[1]), Number(clock[2]))
        var sun = /^(sunrise|sunset)([+-]\d+)?$/.exec(entry.time)
        if (!sun)
            return entry.time
        var offset = Number(sun[2] || 0)
        var base = sun[1] === "sunrise" ? qsTr("Sunrise") : qsTr("Sunset")
        return offset === 0 ? base
             : offset > 0 ? qsTr("%1 + %2 min").arg(base).arg(offset)
                          : qsTr("%1 − %2 min").arg(base).arg(-offset)
    }

    function daysText(days) {
        if (days.length === 7)
            return qsTr("Every day")
        return page.dayKeys.filter(function(key) { return days.indexOf(key) >= 0 }).map(function(key) {
            return Qt.locale().dayName((page.dayKeys.indexOf(key) + 1) % 7, Locale.ShortFormat)
        }).join(", ")
    }

    function whatText(entry) {
        switch (entry.mode) {
        case "off": return qsTr("Off")
        case "eco": return qsTr("Eco")
        case "heat": return Format.temperature(entry.setpoint)
        case "cool": return qsTr("Cool to %1").arg(Format.temperature(entry.cool_setpoint))
        default: return Format.temperature(entry.setpoint) + " – " + Format.temperature(entry.cool_setpoint)
        }
    }

    function setEnabled(entry, enabled) {
        var changed = Object.assign({}, entry)
        changed.enabled = enabled
        sched.updateSchedule(entry.name, changed)
    }

    actions: [
        Kirigami.Action {
            text: qsTr("Add")
            icon.name: "list-add"
            shortcut: "Ctrl+N"
            onTriggered: applicationWindow().openForm(Qt.resolvedUrl("ScheduleDialog.qml"))
        }
    ]

    header: Kirigami.InlineMessage {
        type: Kirigami.MessageType.Error
        visible: sched.error !== ""
        text: sched.error
        position: Kirigami.InlineMessage.Position.Header
    }

    Component.onCompleted: sched.refresh()
    Connections {
        target: service
        function onChanged() { sched.refresh() }
    }

    ListView {
        id: list
        model: sched.schedules

        delegate: QQC2.ItemDelegate {
            id: item
            required property var modelData
            readonly property bool on: modelData.enabled !== false

            width: list.width
            onClicked: applicationWindow().openForm(Qt.resolvedUrl("ScheduleDialog.qml"), { entry: modelData })

            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    QQC2.Label {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        color: item.on ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
                        text: page.whenText(item.modelData) + "  ·  " + page.whatText(item.modelData)
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        font: Kirigami.Theme.smallFont
                        color: Kirigami.Theme.disabledTextColor
                        text: item.modelData.name + "  ·  " + page.daysText(item.modelData.days)
                    }
                }
                QQC2.Switch {
                    checked: item.on
                    enabled: !sched.busy
                    Accessible.name: qsTr("Enabled")
                    onToggled: {
                        page.setEnabled(item.modelData, checked)
                        checked = Qt.binding(function() { return item.on })
                    }
                }
            }
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: list.count === 0 && !sched.busy && sched.error === ""
            text: qsTr("No schedules yet")
            explanation: qsTr("Use Add to make one")
        }
    }
}
