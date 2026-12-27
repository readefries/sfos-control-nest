import QtQuick
import org.kde.kirigami as Kirigami

// The thermostat on the left and its schedules next to it, or one at a time in a narrow window.
// Forms and settings open as layers over both.
Kirigami.ApplicationWindow {
    id: window

    title: "Nest Control"
    width: Kirigami.Units.gridUnit * 48
    height: Kirigami.Units.gridUnit * 36
    minimumWidth: Kirigami.Units.gridUnit * 20
    minimumHeight: Kirigami.Units.gridUnit * 20

    pageStack.defaultColumnWidth: Kirigami.Units.gridUnit * 23
    pageStack.globalToolBar.style: Kirigami.ApplicationHeaderStyle.ToolBar
    pageStack.globalToolBar.showNavigationButtons: Kirigami.ApplicationHeaderStyle.ShowBackButton

    function start() {
        pageStack.layers.clear()
        pageStack.clear()
        if (service.configured) {
            pageStack.push(Qt.resolvedUrl("pages/ThermostatPage.qml"))
            pageStack.push(Qt.resolvedUrl("pages/SchedulesPage.qml"))
            pageStack.currentIndex = 0
        } else {
            pageStack.push(Qt.resolvedUrl("pages/SettingsPage.qml"), { first: true })
        }
    }

    function openForm(url, properties) {
        return pageStack.layers.push(url, properties || {})
    }

    function closeForm() {
        pageStack.layers.pop()
    }

    // "07:00", as the service writes times, the way this desktop shows them.
    function clockTime(hour, minute) {
        var time = new Date(2000, 0, 1, hour, minute)
        if (desktop.clockFormat === "24h")
            return time.toLocaleTimeString(Qt.locale(), "HH:mm")
        if (desktop.clockFormat === "12h")
            return time.toLocaleTimeString(Qt.locale(), "h:mm AP")
        return time.toLocaleTimeString(Qt.locale(), Locale.ShortFormat)
    }

    Component.onCompleted: start()
}
