import QtQuick 2.0
import Sailfish.Silica 1.0

// Schedule list of the nest-schedules daemon on the router. The daemon executes
// the entries against the thermostat; here they are only edited over its REST API.
Page {
    id: page
    allowedOrientations: Orientation.All

    RemorsePopup {
        id: remorse
    }

    SilicaListView {
        id: list
        anchors.fill: parent
        model: sched.schedules
        header: Column {
            width: parent.width
            PageHeader {
                title: qsTr("Heating schedules")
            }
            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * x
                visible: sched.error !== ""
                wrapMode: Text.Wrap
                color: Theme.errorColor
                font.pixelSize: Theme.fontSizeSmall
                text: sched.error
            }
            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * x
                visible: sched.status.thermostat !== undefined && sched.status.thermostat !== null
                font.pixelSize: Theme.fontSizeSmall
                color: Theme.secondaryHighlightColor
                text: sched.status.thermostat
                      ? qsTr("Now: %1 °C, setpoint %2 °C, %3").arg(sched.status.thermostat.ambientCelsius)
                          .arg(sched.status.thermostat.heatCelsius).arg(sched.status.thermostat.mode)
                      : ""
            }
            SectionHeader {
                text: qsTr("Schedules")
            }
        }

        PullDownMenu {
            busy: sched.busy
            MenuItem {
                text: qsTr("Add schedule")
                onClicked: pageStack.push(Qt.resolvedUrl("ScheduleEditDialog.qml"), { entry: {} })
            }
            MenuItem {
                text: qsTr("Refresh")
                onClicked: sched.refresh()
            }
            MenuItem {
                text: qsTr("Service settings")
                onClicked: pageStack.push(Qt.resolvedUrl("ScheduleServicePage.qml"))
            }
        }

        delegate: ListItem {
            id: item
            contentHeight: Theme.itemSizeMedium
            menu: contextMenu

            function remove() {
                remorse.execute(qsTr("Deleting schedule"), function() { sched.removeSchedule(modelData.name) })
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * x - enabledSwitch.width
                truncationMode: TruncationMode.Fade
                text: modelData.name + " — " + modelData.time + " " + modelData.mode
                      + (modelData.setpoint !== undefined ? " " + modelData.setpoint + "°C" : "")
                color: modelData.enabled === false ? Theme.secondaryColor : Theme.primaryColor
            }
            Label {
                anchors.bottom: parent.bottom
                x: Theme.horizontalPageMargin
                font.pixelSize: Theme.fontSizeExtraSmall
                color: Theme.secondaryColor
                text: modelData.days.join(" ")
            }
            TextSwitch {
                id: enabledSwitch
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                checked: modelData.enabled !== false
                onClicked: {
                    var e = modelData
                    e.enabled = checked
                    sched.updateSchedule(modelData.name, e)
                }
            }
            onClicked: pageStack.push(Qt.resolvedUrl("ScheduleEditDialog.qml"), { entry: modelData })

            Component {
                id: contextMenu
                ContextMenu {
                    MenuItem {
                        text: qsTr("Delete")
                        onClicked: remove()
                    }
                }
            }
        }

        ViewPlaceholder {
            enabled: list.count === 0 && !sched.busy
            text: sched.configured ? qsTr("No schedules yet")
                                   : qsTr("Set the schedule service address in Service settings")
        }
    }

    Component.onCompleted: sched.refresh()
}
