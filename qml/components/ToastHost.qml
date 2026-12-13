import QtQuick
import QtQuick.Layouts
import "../theme"
import "ui"

Item {
    id: host
    anchors.fill: parent
    z: 200

    ListModel { id: toastModel }

    function push(msg, kind) {
        var k = kind || "info"
        // Replace latest toast if rapid toggles occur (e.g., upscale ON/OFF) so toasts never pile up
        if (toastModel.count >= 2) {
            toastModel.remove(0, toastModel.count - 1)
        }
        if (toastModel.count > 0 && toastModel.get(toastModel.count - 1).message === msg) {
            gcTimer.restart()
            return
        }
        toastModel.append({ message: msg, kind: k, ts: Date.now() })
        gcTimer.restart()
    }

    Timer {
        id: gcTimer
        interval: 1500
        repeat: true
        onTriggered: {
            if (toastModel.count > 0) toastModel.remove(0)
            if (toastModel.count === 0) stop()
        }
    }

    Column {
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 18
        spacing: 6

        Repeater {
            model: toastModel
            delegate: Rectangle {
                id: toastItem
                width: Math.min(400, row.implicitWidth + 26)
                height: Math.max(36, row.implicitHeight + 14)
                radius: Theme.rMd
                color: Theme.bgElevated
                border.width: 1
                border.color: kind === "error" ? Theme.red : (kind === "warn" ? Theme.orange : Theme.accentBorder)
                opacity: 0
                scale: 0.96

                Component.onCompleted: {
                    opacity = 1
                    scale = 1.0
                }
                Behavior on opacity { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
                Behavior on scale { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }

                RowLayout {
                    id: row
                    anchors.centerIn: parent
                    width: Math.min(374, implicitWidth)
                    spacing: 9

                    Rectangle {
                        Layout.preferredWidth: 7
                        Layout.preferredHeight: 7
                        radius: 4
                        color: kind === "error" ? Theme.red : (kind === "warn" ? Theme.orange : Theme.accent)
                    }

                    Text {
                        text: message
                        color: Theme.fgBright
                        font.family: Theme.fontSans
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                        Layout.maximumWidth: 344
                    }
                }
            }
        }
    }
}
