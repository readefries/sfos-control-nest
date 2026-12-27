import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import "format.js" as Format

// A ring from the lowest to the highest setpoint, filled up to the setpoint, with a tick for the
// room temperature. Dragging along the ring, the mouse wheel and the arrow keys move the setpoint.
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
    signal stepped(real delta)

    readonly property real startAngle: 135      // degrees, clockwise from three o'clock
    readonly property real sweep: 270
    readonly property real lineWidth: Kirigami.Units.gridUnit * 0.9
    readonly property color heatColor: "#ff7a1a"
    readonly property color fillColor: !active ? Kirigami.Theme.disabledTextColor
                                     : heating ? heatColor : Kirigami.Theme.highlightColor
    readonly property color textColor: Kirigami.Theme.textColor

    implicitWidth: Kirigami.Units.gridUnit * 17
    implicitHeight: implicitWidth
    activeFocusOnTab: active

    Accessible.role: Accessible.Dial
    Accessible.name: qsTr("Setpoint")
    Accessible.description: Format.temperature(value)

    Keys.onUpPressed: if (active) stepped(0.5)
    Keys.onRightPressed: if (active) stepped(0.5)
    Keys.onDownPressed: if (active) stepped(-0.5)
    Keys.onLeftPressed: if (active) stepped(-0.5)

    function fraction(v) {
        return Math.max(0, Math.min(1, (v - minimum) / (maximum - minimum)))
    }

    onValueChanged: canvas.requestPaint()
    onAmbientChanged: canvas.requestPaint()
    onFillColorChanged: canvas.requestPaint()
    onTextColorChanged: canvas.requestPaint()
    onActiveFocusChanged: canvas.requestPaint()

    Canvas {
        id: canvas
        anchors.fill: parent
        onPaint: {
            var ctx = getContext("2d")
            ctx.reset()
            var lw = dial.lineWidth
            var r = Math.min(width, height) / 2 - lw
            var cx = width / 2, cy = height / 2
            var rad = function(deg) { return deg * Math.PI / 180 }
            ctx.lineCap = "round"
            ctx.lineWidth = lw

            ctx.strokeStyle = Qt.alpha(dial.textColor, dial.activeFocus ? 0.25 : 0.13)
            ctx.beginPath()
            ctx.arc(cx, cy, r, rad(dial.startAngle), rad(dial.startAngle + dial.sweep), false)
            ctx.stroke()

            if (!isNaN(dial.value)) {
                ctx.strokeStyle = dial.fillColor
                ctx.beginPath()
                ctx.arc(cx, cy, r, rad(dial.startAngle),
                        rad(dial.startAngle + dial.sweep * dial.fraction(dial.value)), false)
                ctx.stroke()
            }
            if (!isNaN(dial.ambient)) {
                var a = rad(dial.startAngle + dial.sweep * dial.fraction(dial.ambient))
                ctx.strokeStyle = dial.textColor
                ctx.lineWidth = 2
                ctx.beginPath()
                ctx.moveTo(cx + (r - lw) * Math.cos(a), cy + (r - lw) * Math.sin(a))
                ctx.lineTo(cx + (r + lw) * Math.cos(a), cy + (r + lw) * Math.sin(a))
                ctx.stroke()
            }
        }
    }

    Column {
        anchors.centerIn: parent
        QQC2.Label {
            anchors.horizontalCenter: parent.horizontalCenter
            text: dial.status
            color: dial.heating ? dial.heatColor : Kirigami.Theme.disabledTextColor
        }
        QQC2.Label {
            anchors.horizontalCenter: parent.horizontalCenter
            text: Format.temperature(dial.value)
            color: dial.active ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
            font.pointSize: Kirigami.Theme.defaultFont.pointSize * 3.5
            font.weight: Font.Light
        }
        QQC2.Label {
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("Inside %1").arg(Format.temperature(dial.ambient))
            color: Kirigami.Theme.disabledTextColor
        }
    }

    MouseArea {
        anchors.fill: parent
        enabled: dial.active
        preventStealing: true
        hoverEnabled: true
        cursorShape: overRing(mouseX, mouseY) ? Qt.PointingHandCursor : Qt.ArrowCursor
        property bool onRing: false
        property real wheelAngle: 0

        function overRing(x, y) {
            var dx = x - width / 2, dy = y - height / 2
            var d = Math.sqrt(dx * dx + dy * dy)
            return Math.abs(d - (Math.min(width, height) / 2 - dial.lineWidth)) < dial.lineWidth * 1.5
        }
        function valueAt(x, y) {
            var deg = Math.atan2(y - height / 2, x - width / 2) * 180 / Math.PI
            var offset = (deg - dial.startAngle + 720) % 360
            if (offset > dial.sweep)        // in the gap at the bottom: the nearest end
                offset = offset > dial.sweep + (360 - dial.sweep) / 2 ? 0 : dial.sweep
            return dial.minimum + (dial.maximum - dial.minimum) * offset / dial.sweep
        }
        onPressed: function(mouse) {
            onRing = overRing(mouse.x, mouse.y)
            mouse.accepted = onRing
            if (onRing) {
                dial.forceActiveFocus()
                dial.moved(valueAt(mouse.x, mouse.y))
            }
        }
        onPositionChanged: function(mouse) {
            if (pressed && onRing)
                dial.moved(valueAt(mouse.x, mouse.y))
        }
        onReleased: onRing = false
        onWheel: function(wheel) {
            // Only over the ring, so the page still scrolls. Touchpads send many small steps.
            if (!overRing(wheel.x, wheel.y)) {
                wheel.accepted = false
                return
            }
            wheelAngle += wheel.angleDelta.y
            var steps = wheelAngle > 0 ? Math.floor(wheelAngle / 120) : Math.ceil(wheelAngle / 120)
            wheelAngle -= steps * 120
            if (steps !== 0)
                dial.stepped(steps * 0.5)
        }
    }
}
