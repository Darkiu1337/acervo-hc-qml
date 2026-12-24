import QtQuick
import QtQuick.Layouts
import "../../theme"

Rectangle {
    id: root
    property alias text: input.text
    property alias cursorPosition: input.cursorPosition
    property alias inputActiveFocus: input.activeFocus
    property string placeholderText: ""
    property string leadingIcon: ""
    property alias echoMode: input.echoMode
    property bool clearable: true
    property bool compact: false
    property string inlineHint: ""
    property bool inlineHintIsContinuation: true
    property string inlineHintBadge: ""
    property bool interceptNavKeys: false
    property bool interceptEnterKey: false
    signal accepted()
    signal edited()
    signal textEditedByUser()
    signal cursorMoved()
    signal tabPressed()
    signal rightAcceptPressed()
    signal upPressed()
    signal downPressed()
    signal escapePressed()
    signal enterPressed()

    function forceInputFocus() { input.forceActiveFocus() }
    function selectAll() { input.selectAll() }
    function moveCursorToEnd() { input.cursorPosition = input.text.length }
    function setTextAndCursor(newText, pos) {
        input.text = newText
        input.cursorPosition = Math.max(0, Math.min(pos, newText.length))
    }

    implicitWidth: 240
    implicitHeight: compact ? 30 : 34
    radius: Theme.controlRadius
    color: Theme.surfaceRecessed
    border.width: 1
    border.color: input.activeFocus ? Theme.accent : (hoverMa.containsMouse ? Theme.borderStrong : Theme.borderSubtle)

    Behavior on border.color { ColorAnimation { duration: 100; easing.type: Easing.OutCubic } }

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
            onTextEdited: root.textEditedByUser()
            onCursorPositionChanged: root.cursorMoved()

            Keys.onTabPressed: function(event) {
                if (root.interceptNavKeys) {
                    event.accepted = true
                    root.tabPressed()
                }
            }
            Keys.onRightPressed: function(event) {
                if (root.interceptNavKeys && input.cursorPosition === input.text.length && root.inlineHint.length > 0) {
                    event.accepted = true
                    root.rightAcceptPressed()
                }
            }
            Keys.onUpPressed: function(event) {
                if (root.interceptNavKeys) {
                    event.accepted = true
                    root.upPressed()
                }
            }
            Keys.onDownPressed: function(event) {
                if (root.interceptNavKeys) {
                    event.accepted = true
                    root.downPressed()
                }
            }
            Keys.onEscapePressed: function(event) {
                if (root.interceptNavKeys) {
                    event.accepted = true
                    root.escapePressed()
                }
            }
            Keys.onReturnPressed: function(event) {
                if (root.interceptEnterKey) {
                    event.accepted = true
                    root.enterPressed()
                }
            }
            Keys.onEnterPressed: function(event) {
                if (root.interceptEnterKey) {
                    event.accepted = true
                    root.enterPressed()
                }
            }

            Text {
                visible: !input.text
                text: root.placeholderText
                color: Theme.muted
                font: input.font
                elide: Text.ElideRight
                anchors.fill: parent
                verticalAlignment: Text.AlignVCenter
            }

            Text {
                id: ghostText
                visible: input.activeFocus
                         && input.text.length > 0
                         && input.cursorPosition === input.text.length
                         && root.inlineHint.length > 0
                x: Math.max(0, input.cursorRectangle.x + (root.inlineHintIsContinuation ? 1 : 8))
                width: Math.max(0, input.width - x)
                height: input.height
                text: root.inlineHint
                color: root.inlineHintIsContinuation ? Theme.muted : Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.72)
                opacity: root.inlineHintIsContinuation ? 0.78 : 0.92
                font: input.font
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
        }

        Rectangle {
            visible: ghostText.visible && root.inlineHintBadge.length > 0
            Layout.preferredHeight: root.compact ? 18 : 20
            Layout.preferredWidth: hintBadgeLbl.implicitWidth + 10
            radius: Theme.rXs
            color: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.14)
            border.width: 1
            border.color: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.35)

            Text {
                id: hintBadgeLbl
                anchors.centerIn: parent
                text: root.inlineHintBadge
                color: Theme.accent
                font.family: Theme.fontMono
                font.pixelSize: 10
                font.weight: Font.DemiBold
            }
        }

        Rectangle {
            visible: root.clearable && input.text.length > 0
            Layout.preferredWidth: 18
            Layout.preferredHeight: 18
            radius: Theme.rFull
            color: clrMa.containsMouse ? Theme.surfaceHover : Qt.rgba(Theme.fg.r, Theme.fg.g, Theme.fg.b, 0)

            AppIcon { anchors.centerIn: parent; name: "close"; size: 11; color: Theme.fgMuted }
            MouseArea {
                id: clrMa
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: { input.text = ""; root.textEditedByUser(); root.accepted() }
            }
        }
    }
}
