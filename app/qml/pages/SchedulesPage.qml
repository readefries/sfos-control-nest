import QtQuick 2.0
import Sailfish.Silica 1.0
import "../components/format.js" as Format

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
                visible: nest.loaded
                font.pixelSize: Theme.fontSizeSmall
                color: Theme.secondaryHighlightColor
                text: nest.eco ? qsTr("Now: %1, eco").arg(Format.temperature(nest.ambient))
                    : !nest.heatingOn ? qsTr("Now: %1, off").arg(Format.temperature(nest.ambient))
                    : qsTr("Now: %1, set to %2").arg(Format.temperature(nest.ambient))
                          .arg(Format.temperature(nest.setpoint))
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
        }

        delegate: ListItem {
            id: item
            contentHeight: Theme.itemSizeMedium
            menu: contextMenu

            function remove() {
                remorse.execute(qsTr("Deleting schedule"), function() { sched.removeSchedule(modelData.name) })
            }

            // The whole row opens the editor; enable/disable lives there, so no
            // switch overlaps the text and blocks the tap.
            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * x
                anchors.verticalCenter: parent.verticalCenter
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
                text: (modelData.enabled === false ? qsTr("disabled · ") : "") + modelData.days.join(" ")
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
            enabled: list.count === 0 && !sched.busy && sched.error === ""
            text: qsTr("No schedules yet")
        }
    }

    Component.onCompleted: sched.refresh()
}
