import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../theme"
import "ui"

Popup {
    id: menu
    property var actions: []

    padding: 5
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    function openAt(px, py) {
        if (parent) {
            var estH = 10
            for (var i = 0; i < actions.length; ++i) {
                estH += (actions[i] && actions[i].separator ? 9 : 32) + (i > 0 ? 2 : 0)
            }
            var h = Math.max(estH, col.implicitHeight + 10)
            x = Math.max(8, Math.min(px, parent.width - width - 8))
            y = Math.max(8, Math.min(py, parent.height - h - 8))
        }
        open()
    }

    width: 224
    height: col.implicitHeight + 10

    background: Rectangle {
        color: Theme.bgElevated
        border.width: 1
        border.color: Theme.borderStrong
        radius: Theme.rMd
    }

    contentItem: Column {
        id: col
        spacing: 2

        Repeater {
            model: menu.actions
            delegate: Rectangle {
                width: col.width
                height: modelData.separator ? 9 : 32
                radius: Theme.rXs
                color: (!modelData.separator && itemMa.containsMouse) ? Theme.activeFill : "transparent"

                Rectangle {
                    visible: Boolean(modelData.separator)
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left; anchors.right: parent.right
                    anchors.leftMargin: 6; anchors.rightMargin: 6
                    height: 1; color: Theme.borderSubtle
                }

                RowLayout {
                    visible: !modelData.separator
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: 9

                    AppIcon {
                        visible: (modelData.icon || "").length > 0
                        name: modelData.icon || ""
                        size: 14
                        color: modelData.danger ? Theme.red : (itemMa.containsMouse ? Theme.accent : Theme.fgMuted)
                    }

                    Text {
                        text: modelData.label || ""
                        color: modelData.danger ? Theme.red : (itemMa.containsMouse ? Theme.fgBright : Theme.fg)
                        font.family: Theme.fontSans
                        font.pixelSize: 12
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                }

                MouseArea {
                    id: itemMa
                    enabled: !modelData.separator && (modelData.enabled !== false)
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        menu.close()
                        if (modelData.callback) modelData.callback()
                    }
                }
            }
        }
    }
}
