import QtQuick
import QtQuick.Controls
import "../../theme"

ScrollBar {
    id: sb
    policy: ScrollBar.AsNeeded
    readonly property bool needed: size > 0.0 && size < 0.995
    visible: policy !== ScrollBar.AlwaysOff && needed
    implicitWidth: 8
    width: 10
    padding: 2
    background: Rectangle { color: "transparent" }
    contentItem: Rectangle {
        visible: sb.needed
        implicitWidth: 6
        implicitHeight: 28
        radius: 3
        color: sb.pressed || sb.hovered ? Theme.borderStrong : Theme.borderNormal
    }
}
