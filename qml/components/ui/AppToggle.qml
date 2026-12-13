import QtQuick
import QtQuick.Layouts
import "../../theme"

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
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
            Text {
                visible: root.description.length > 0
                text: root.description
                color: Theme.fgMuted
                font.family: Theme.fontSans
                font.pixelSize: 11
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
        }

        // Smooth pill switch
        Rectangle {
            Layout.preferredWidth: 38
            Layout.preferredHeight: 20
            Layout.alignment: Qt.AlignVCenter
            radius: 10
            color: root.checked ? Theme.accent : Theme.bgInput
            border.width: 1
            border.color: root.checked ? Theme.accent : Theme.borderStrong

            Behavior on color { ColorAnimation { duration: 120 } }

            Rectangle {
                width: 14
                height: 14
                radius: 7
                y: 2
                x: root.checked ? parent.width - width - 3 : 3
                color: root.checked ? Theme.accentFg : Theme.fgMuted

                Behavior on x { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
            }
        }
    }

    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        onClicked: {
            var next = !root.checked
            if (!root.controlled) root.checked = next
            root.toggled(next)
        }
    }
}
