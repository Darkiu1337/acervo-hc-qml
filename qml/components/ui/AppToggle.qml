import QtQuick
import QtQuick.Layouts
import "../../theme"

// Tactile Rune-style pill toggle switch.
Item {
    id: root
    property string text: ""
    property string description: ""
    property bool checked: false
    property bool controlled: true
    signal toggled(bool checked)

    implicitWidth: row.implicitWidth
    implicitHeight: Math.max(26, row.implicitHeight)

    RowLayout {
        id: row
        anchors.fill: parent
        spacing: 12

        ColumnLayout {
            visible: root.text.length > 0
            Layout.fillWidth: true
            spacing: 2

            Text {
                text: root.text
                color: Theme.fgBright
                font.family: Theme.fontSans
                font.pixelSize: 13
                font.weight: Font.Medium
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
            Text {
                visible: root.description.length > 0
                text: root.description
                color: Theme.textMuted
                font.family: Theme.fontSans
                font.pixelSize: 11
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
        }

        // Centered 14x14 thumb (y: 3) inside 36x20 opaque track with hover border response
        Rectangle {
            Layout.preferredWidth: 36
            Layout.preferredHeight: 20
            Layout.alignment: Qt.AlignVCenter
            radius: 10
            color: root.checked ? Theme.accent : Theme.surfaceElevated
            border.width: 1
            border.color: {
                if (root.checked) return Theme.accent
                return toggleMa.containsMouse ? Theme.fg : Theme.borderStrong
            }

            Behavior on color { ColorAnimation { duration: 120 } }
            Behavior on border.color { ColorAnimation { duration: 100 } }

            Rectangle {
                width: 14
                height: 14
                radius: 7
                y: 3
                x: root.checked ? 19 : 3
                color: root.checked ? Theme.accentForeground : Theme.fg
                border.width: root.checked ? 0 : 1
                border.color: Qt.rgba(0, 0, 0, 0.18)

                Behavior on x { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
            }
        }
    }

    MouseArea {
        id: toggleMa
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: {
            var next = !root.checked
            if (!root.controlled) root.checked = next
            root.toggled(next)
        }
    }
}
