import QtQuick
import QtQuick.Layouts
import "../../theme"

Rectangle {
    id: root
    property alias text: input.text
    property string placeholderText: ""
    property string leadingIcon: ""
    property alias echoMode: input.echoMode
    property bool clearable: true
    property bool compact: false
    signal accepted()
    signal edited()

    function forceInputFocus() { input.forceActiveFocus() }
    function selectAll() { input.selectAll() }
    function moveCursorToEnd() { input.cursorPosition = input.text.length }

    implicitWidth: 240
    implicitHeight: compact ? 30 : 34
    radius: Theme.rSm
    color: Theme.bgInput
    border.width: 1
    border.color: input.activeFocus ? Theme.accent : (hoverMa.containsMouse ? Theme.borderStrong : Theme.borderNormal)

    MouseArea {
        id: hoverMa
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.NoButton
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 10
        anchors.rightMargin: 8
        spacing: 7

        AppIcon {
            visible: root.leadingIcon.length > 0
            name: root.leadingIcon
            size: 14
            color: input.activeFocus ? Theme.accent : Theme.fgMuted
        }

        TextInput {
            id: input
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            color: Theme.fgBright
            selectionColor: Theme.accent
            selectedTextColor: Theme.accentFg
            font.family: Theme.fontSans
            font.pixelSize: root.compact ? 12 : 13
            clip: true
            selectByMouse: true
            onAccepted: root.accepted()
            onEditingFinished: root.edited()

            Text {
                visible: !input.text && !input.activeFocus || !input.text
                text: root.placeholderText
                color: Theme.muted
                font: input.font
                elide: Text.ElideRight
                anchors.fill: parent
                verticalAlignment: Text.AlignVCenter
            }
        }

        Rectangle {
            visible: root.clearable && input.text.length > 0
            Layout.preferredWidth: 18
            Layout.preferredHeight: 18
            radius: Theme.rFull
            color: clrMa.containsMouse ? Theme.hoverFill : "transparent"

            AppIcon { anchors.centerIn: parent; name: "close"; size: 11; color: Theme.fgMuted }
            MouseArea {
                id: clrMa
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: { input.text = ""; root.accepted() }
            }
        }
    }
}
