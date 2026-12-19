import QtQuick 2.0
import Sailfish.Silica 1.0
import "format.js" as Format

// A ring from the lowest to the highest setpoint, filled up to the setpoint, with a tick for the
// room temperature. Dragging along the ring moves the setpoint.
Item {
    id: dial

    property real minimum: 9
    property real maximum: 32
    property real value: NaN        // setpoint
    property real ambient: NaN
    property bool active: true      // can the setpoint change
    property bool heating: false
    property string status

    signal moved(real value)

    readonly property real startAngle: 135      // degrees, clockwise from three o'clock
    readonly property real sweep: 270
    readonly property color heatColor: "#ff7a1a"
    readonly property color fillColor: heating ? heatColor : Theme.highlightColor

    implicitWidth: Screen.width * 0.75
    implicitHeight: implicitWidth

    function fraction(v) {
        return Math.max(0, Math.min(1, (v - minimum) / (maximum - minimum)))
    }

    onValueChanged: canvas.requestPaint()
    onAmbientChanged: canvas.requestPaint()
    onActiveChanged: canvas.requestPaint()
    onFillColorChanged: canvas.requestPaint()

    Canvas {
        id: canvas
        anchors.fill: parent
        onPaint: {
            var ctx = getContext("2d")
            ctx.reset()
            var lw = Theme.paddingLarge
            var r = Math.min(width, height) / 2 - lw
            var cx = width / 2, cy = height / 2
            var rad = function(deg) { return deg * Math.PI / 180 }
            ctx.lineCap = "round"
            ctx.lineWidth = lw

            ctx.strokeStyle = Theme.rgba(Theme.primaryColor, 0.15)
            ctx.beginPath()
            ctx.arc(cx, cy, r, rad(dial.startAngle), rad(dial.startAngle + dial.sweep), false)
            ctx.stroke()

            if (!isNaN(dial.value)) {
                ctx.strokeStyle = dial.active ? dial.fillColor : Theme.rgba(Theme.secondaryColor, 0.5)
                ctx.beginPath()
                ctx.arc(cx, cy, r, rad(dial.startAngle),
                        rad(dial.startAngle + dial.sweep * dial.fraction(dial.value)), false)
                ctx.stroke()
            }
            if (!isNaN(dial.ambient)) {
                var a = rad(dial.startAngle + dial.sweep * dial.fraction(dial.ambient))
                ctx.strokeStyle = Theme.primaryColor
                ctx.lineWidth = Theme.paddingSmall / 2
                ctx.beginPath()
                ctx.moveTo(cx + (r - lw) * Math.cos(a), cy + (r - lw) * Math.sin(a))
                ctx.lineTo(cx + (r + lw) * Math.cos(a), cy + (r + lw) * Math.sin(a))
                ctx.stroke()
            }
        }
    }

    Column {
        anchors.centerIn: parent
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            text: dial.status
            color: dial.heating ? dial.heatColor : Theme.secondaryHighlightColor
            font.pixelSize: Theme.fontSizeSmall
        }
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            text: Format.temperature(dial.value)
            color: dial.active ? Theme.highlightColor : Theme.secondaryColor
            font.pixelSize: Theme.fontSizeHuge * 1.4
            font.family: Theme.fontFamilyHeading
        }
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("Inside %1").arg(Format.temperature(dial.ambient))
            color: Theme.secondaryColor
            font.pixelSize: Theme.fontSizeSmall
        }
    }

    MouseArea {
        anchors.fill: parent
        enabled: dial.active
        preventStealing: true
        property bool onRing: false

        function valueAt(x, y) {
            var deg = Math.atan2(y - height / 2, x - width / 2) * 180 / Math.PI
            var offset = (deg - dial.startAngle + 720) % 360
            if (offset > dial.sweep)        // in the gap at the bottom: the nearest end
                offset = offset > dial.sweep + (360 - dial.sweep) / 2 ? 0 : dial.sweep
            return dial.minimum + (dial.maximum - dial.minimum) * offset / dial.sweep
        }
        onPressed: {
            // Only the ring itself, so the middle can still scroll the page.
            var dx = mouse.x - width / 2, dy = mouse.y - height / 2
            var d = Math.sqrt(dx * dx + dy * dy)
            onRing = d > width / 2 - Theme.itemSizeMedium
            mouse.accepted = onRing
            if (onRing)
                dial.moved(valueAt(mouse.x, mouse.y))
        }
        onPositionChanged: if (onRing) dial.moved(valueAt(mouse.x, mouse.y))
    }
}
