import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../theme"
import "ui"

Item {
    id: shell
    property string title: ""
    property int dialogWidth: 540
    property int maxDialogHeight: 640
    property bool open: false
    property bool interceptEscape: false
    default property alias content: bodyCol.data
    signal closed()

    anchors.fill: parent
    opacity: open ? 1.0 : 0.0
    visible: opacity > 0.01
    z: 90

    Behavior on opacity { NumberAnimation { duration: 130; easing.type: Easing.OutCubic } }

    Shortcut {
        sequence: "Escape"
        enabled: shell.open && !shell.interceptEscape && !Security.locked
        onActivated: { shell.open = false; shell.closed() }
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.scrim
        MouseArea {
            anchors.fill: parent
            enabled: shell.open
            hoverEnabled: true
            acceptedButtons: Qt.AllButtons
            onWheel: function(w) { w.accepted = true }
            onClicked: function(m) {
                if (m.button === Qt.LeftButton) {
                    shell.open = false
                    shell.closed()
                }
            }
        }
    }

    Rectangle {
        id: card
        anchors.centerIn: parent
        width: Math.min(parent.width - 48, shell.dialogWidth)
        height: Math.min(parent.height - 64, Math.max(190, Math.min(shell.maxDialogHeight, bodyCol.implicitHeight + 84)))
        radius: Theme.panelRadius
        color: Theme.bg
        clip: true
        scale: shell.open ? 1.0 : 0.965

        Behavior on scale { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }

        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.AllButtons
            onWheel: function(w) { w.accepted = true }
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 1
            spacing: 0

            // Header inset inside border so the outer frame wraps seamlessly around all 4 sides
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 48
                color: Theme.bgRail
                topLeftRadius: Theme.panelRadius - 1
                topRightRadius: Theme.panelRadius - 1

                Rectangle {
                    anchors.bottom: parent.bottom
                    anchors.left: parent.left
                    anchors.right: parent.right
                    height: 1
                    color: Theme.borderSubtle
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 18
                    anchors.rightMargin: 12

                    Text {
                        text: shell.title
                        color: Theme.fgBright
                        font.family: Theme.fontSans
                        font.pixelSize: 14
                        font.weight: Font.Bold
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                    }

                    AppButton {
                        iconName: "close"
                        variant: "ghost"
                        compact: true
                        onClicked: { shell.open = false; shell.closed() }
                    }
                }
            }

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                Flickable {
                    id: dlgFlick
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    anchors.left: parent.left
                    anchors.right: dlgScroll.left
                    contentWidth: width
                    contentHeight: bodyCol.implicitHeight + 32
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: dlgScroll

                    ColumnLayout {
                        id: bodyCol
                        width: parent.width - 24
                        x: 18
                        y: 16
                        spacing: 12
                    }
                }

                AppScrollBar {
                    id: dlgScroll
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    anchors.right: parent.right
                    anchors.rightMargin: 2
                }
            }
        }

        // Crisp continuous outer border drawn ON TOP of header + body (never clipped/interrupted)
        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            color: "transparent"
            border.width: 1
            border.color: Theme.borderStrong
            z: 10
        }
    }
}
