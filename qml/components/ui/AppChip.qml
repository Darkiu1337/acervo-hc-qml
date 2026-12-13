import QtQuick
import "../../theme"

Rectangle {
    id: chip
    property string text: ""
    property string iconName: ""
    property color dotColor: "transparent"
    property bool active: false
    property bool compact: false
    signal clicked()

    implicitHeight: compact ? 24 : 28
    implicitWidth: row.implicitWidth + (compact ? 14 : 18)
    radius: Theme.rSm
    color: active ? Theme.accentSubtle : (ma.containsMouse ? Theme.hoverFill : Theme.bgCard)
    border.width: 1
    border.color: active ? Theme.accentBorder : (ma.containsMouse ? Theme.borderStrong : Theme.borderSubtle)

    Behavior on color { ColorAnimation { duration: 90; easing.type: Easing.OutCubic } }
    Behavior on border.color { ColorAnimation { duration: 90; easing.type: Easing.OutCubic } }

    Row {
        id: row
        anchors.centerIn: parent
        spacing: 5

        Rectangle {
            visible: chip.dotColor.a > 0
            width: 6; height: 6; radius: 3
            color: chip.dotColor
            anchors.verticalCenter: parent.verticalCenter
        }

        AppIcon {
            visible: chip.iconName.length > 0
            name: chip.iconName
            size: 12
            color: chip.active ? Theme.accent : Theme.fgMuted
            anchors.verticalCenter: parent.verticalCenter
        }

        Text {
            text: chip.text
            color: chip.active ? Theme.accent : (ma.containsMouse ? Theme.fgBright : Theme.fgLight)
            font.family: Theme.fontSans
            font.pixelSize: chip.compact ? 11 : 12
            font.weight: chip.active ? Font.DemiBold : Font.Normal
            anchors.verticalCenter: parent.verticalCenter
        }
    }

    MouseArea {
        id: ma
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: chip.clicked()
    }
}
