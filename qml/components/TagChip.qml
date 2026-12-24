import QtQuick
import "../theme"

Rectangle {
    id: chip
    property string ns: ""
    property string label: ""
    property bool selected: false
    property bool clickable: true
    property int voteStatus: 0
    signal clicked()
    signal rightClicked(real gx, real gy)

    readonly property color tint: Theme.nsColor(ns)
    readonly property int extraChromeWidth: 12 + (chip.ns.length > 0 ? 9 : 0) + (chip.voteStatus !== 0 ? 12 : 0)
    implicitHeight: 22
    implicitWidth: Math.min(260, tagLbl.implicitWidth + extraChromeWidth)
    radius: Theme.rXs
    clip: true
    color: selected ? Theme.accentSubtle : (ma.containsMouse && clickable ? Theme.hoverFill : Qt.rgba(tint.r, tint.g, tint.b, Theme.isDark ? 0.13 : 0.10))
    border.width: 1
    border.color: selected ? Theme.accent : Qt.rgba(tint.r, tint.g, tint.b, ma.containsMouse ? 0.55 : 0.28)

    Row {
        id: row
        anchors.centerIn: parent
        spacing: 4

        Rectangle {
            visible: chip.ns.length > 0
            width: 5; height: 5; radius: 2.5
            color: chip.tint
            anchors.verticalCenter: parent.verticalCenter
        }

        Text {
            id: tagLbl
            width: Math.min(implicitWidth, Math.max(16, chip.width - chip.extraChromeWidth))
            text: chip.label
            color: chip.selected ? Theme.accent : Theme.fg
            font.family: Theme.fontSans
            font.pixelSize: 11
            elide: Text.ElideRight
            maximumLineCount: 1
        }

        Text {
            visible: chip.voteStatus !== 0
            text: chip.voteStatus > 0 ? "▲" : "▼"
            color: chip.voteStatus > 0 ? Theme.green : Theme.red
            font.pixelSize: 8
            anchors.verticalCenter: parent.verticalCenter
        }
    }

    MouseArea {
        id: ma
        anchors.fill: parent
        enabled: chip.clickable
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        cursorShape: chip.clickable ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: function(mouse) {
            if (mouse.button === Qt.RightButton) {
                var p = mapToItem(null, mouse.x, mouse.y)
                chip.rightClicked(p.x, p.y)
            } else {
                chip.clicked()
            }
        }
    }
}
