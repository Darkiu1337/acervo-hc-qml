import QtQuick
import QtQuick.Layouts
import "../../theme"

Rectangle {
    id: spin
    property int from: 0
    property int to: 100
    property int value: 0
    property int stepSize: 1
    property string suffix: ""
    property bool controlled: true
    signal valueModified(int newValue)

    implicitWidth: 108
    implicitHeight: 30
    radius: Theme.controlRadius
    color: Theme.surfaceRecessed
    border.width: 1
    border.color: Theme.borderSubtle

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.preferredWidth: 28
            Layout.fillHeight: true
            radius: Theme.controlRadius
            color: decMa.containsMouse && spin.value > spin.from ? Theme.surfaceHover : Qt.rgba(Theme.fg.r, Theme.fg.g, Theme.fg.b, 0)
            AppIcon { anchors.centerIn: parent; name: "minus"; size: 12; color: spin.value > spin.from ? Theme.fg : Theme.muted }
            MouseArea {
                id: decMa
                anchors.fill: parent; hoverEnabled: true
                cursorShape: spin.value > spin.from ? Qt.PointingHandCursor : Qt.ArrowCursor
                onClicked: {
                    if (spin.value > spin.from) {
                        var nv = Math.max(spin.from, spin.value - spin.stepSize)
                        if (!spin.controlled) spin.value = nv
                        spin.valueModified(nv)
                    }
                }
            }
        }

        Rectangle { Layout.preferredWidth: 1; Layout.fillHeight: true; color: Theme.borderSubtle }

        Text {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            text: spin.value + spin.suffix
            color: Theme.fgBright
            font.family: Theme.fontMono
            font.pixelSize: 12
        }

        Rectangle { Layout.preferredWidth: 1; Layout.fillHeight: true; color: Theme.borderSubtle }

        Rectangle {
            Layout.preferredWidth: 28
            Layout.fillHeight: true
            radius: Theme.controlRadius
            color: incMa.containsMouse && spin.value < spin.to ? Theme.surfaceHover : Qt.rgba(Theme.fg.r, Theme.fg.g, Theme.fg.b, 0)
            AppIcon { anchors.centerIn: parent; name: "plus"; size: 12; color: spin.value < spin.to ? Theme.fg : Theme.muted }
            MouseArea {
                id: incMa
                anchors.fill: parent; hoverEnabled: true
                cursorShape: spin.value < spin.to ? Qt.PointingHandCursor : Qt.ArrowCursor
                onClicked: {
                    if (spin.value < spin.to) {
                        var nv = Math.min(spin.to, spin.value + spin.stepSize)
                        if (!spin.controlled) spin.value = nv
                        spin.valueModified(nv)
                    }
                }
            }
        }
    }
}
