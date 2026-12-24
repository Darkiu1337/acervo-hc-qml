import QtQuick
import "../../theme"

Item {
    id: slider
    property real from: 0
    property real to: 100
    property real value: 0
    property real stepSize: 0
    signal moved(real newValue)

    implicitWidth: 180
    implicitHeight: 24

    readonly property real norm: {
        var span = to - from
        if (span <= 0) return 0
        return Math.max(0, Math.min(1, (value - from) / span))
    }

    function updateFromX(mx) {
        var usable = Math.max(1, width - 14)
        var t = Math.max(0, Math.min(1, (mx - 7) / usable))
        var raw = from + t * (to - from)
        if (stepSize > 0) {
            raw = from + Math.round((raw - from) / stepSize) * stepSize
            raw = Math.max(from, Math.min(to, raw))
        }
        if (Math.abs(raw - value) > 1e-6) {
            // Emit moved without imperatively assigning `value = raw`, preserving external QML bindings (e.g. Reader.currentPage)
            moved(raw)
        }
    }

    // Track background
    Rectangle {
        id: track
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: 7
        anchors.rightMargin: 7
        anchors.verticalCenter: parent.verticalCenter
        height: 4
        radius: 2
        color: Theme.surfaceRecessed
        border.width: 1
        border.color: Theme.borderSubtle

        // Active fill
        Rectangle {
            width: parent.width * slider.norm
            height: parent.height
            radius: 2
            color: Theme.accent
        }
    }

    // Handle thumb
    Rectangle {
        width: ma.pressed ? 16 : (ma.containsMouse ? 15 : 14)
        height: width
        radius: width / 2
        anchors.verticalCenter: parent.verticalCenter
        x: 7 + slider.norm * Math.max(0, slider.width - 14) - width / 2
        color: ma.pressed ? Theme.accentHover : Theme.fgBright
        border.width: 2
        border.color: Theme.accent

        Behavior on width { NumberAnimation { duration: 90 } }
    }

    MouseArea {
        id: ma
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onPressed: function(m) { slider.updateFromX(m.x) }
        onPositionChanged: function(m) { if (pressed) slider.updateFromX(m.x) }
    }
}
