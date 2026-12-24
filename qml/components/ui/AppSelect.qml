import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../../theme"

Item {
    id: sel
    property var model: []
    property int currentIndex: 0
    property bool compact: false
    property bool controlled: true
    signal activated(int index)

    readonly property string currentText: (model && currentIndex >= 0 && currentIndex < model.length)
                                          ? String(model[currentIndex]) : ""

    implicitWidth: Math.max(120, boxRow.implicitWidth + 24)
    implicitHeight: compact ? 28 : 34

    Rectangle {
        id: trigger
        anchors.fill: parent
        radius: Theme.controlRadius
        color: ma.pressed ? Theme.surfaceElevatedPressed : (ma.containsMouse ? Theme.surfaceElevatedHover : Theme.surfaceElevated)
        border.width: 1
        border.color: pop.opened ? Theme.accent : (ma.containsMouse ? Theme.borderStrong : Theme.borderSubtle)

        Behavior on color { ColorAnimation { duration: 100; easing.type: Easing.OutCubic } }
        Behavior on border.color { ColorAnimation { duration: 100; easing.type: Easing.OutCubic } }

        RowLayout {
            id: boxRow
            anchors.fill: parent
            anchors.leftMargin: 10
            anchors.rightMargin: 8
            spacing: 6

            Text {
                text: sel.currentText
                color: Theme.fgBright
                font.family: Theme.fontSans
                font.pixelSize: sel.compact ? 12 : 13
                elide: Text.ElideRight
                Layout.fillWidth: true
                Layout.minimumWidth: 0
            }

            AppIcon {
                name: "chevron-down"
                size: 13
                color: Theme.textSecondary
            }
        }

        MouseArea {
            id: ma
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: {
                if (pop.opened) {
                    pop.close()
                } else {
                    var win = sel.Window.window
                    var globalBottom = trigger.mapToItem(null, 0, trigger.height).y
                    var popH = Math.min(296, (sel.model ? sel.model.length * 32 - 2 : 0) + 10)
                    if (win && (globalBottom + popH + 12 > win.height)) {
                        pop.y = -popH - 4
                    } else {
                        pop.y = trigger.height + 4
                    }
                    pop.open()
                }
            }
        }
    }

    Popup {
        id: pop
        y: trigger.height + 4
        width: Math.max(trigger.width, 170)
        height: Math.min(296, (sel.model ? sel.model.length * 32 - 2 : 0) + 10)
        padding: 4
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
        enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 100; easing.type: Easing.OutCubic } }
        exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 80; easing.type: Easing.OutCubic } }
        onOpened: list.positionViewAtIndex(sel.currentIndex, ListView.Contain)

        background: Rectangle {
            color: Theme.surfaceElevated
            border.width: 1
            border.color: Theme.borderStrong
            radius: Theme.panelRadius
        }

        contentItem: Item {
            ListView {
                id: list
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                anchors.right: selScroll.left
                clip: true
                pixelAligned: true
                model: sel.model
                spacing: 2
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: selScroll

                delegate: Rectangle {
                    readonly property bool isCur: index === sel.currentIndex
                    width: list.width
                    height: 30
                    radius: Theme.controlRadius
                    color: isCur
                           ? Theme.accentSubtle
                           : (optMa.containsMouse ? Theme.surfaceHover : Qt.rgba(Theme.fg.r, Theme.fg.g, Theme.fg.b, 0))

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        spacing: 6

                        Text {
                            text: String(modelData)
                            color: isCur ? Theme.accent : Theme.fgBright
                            font.family: Theme.fontSans
                            font.pixelSize: 12
                            font.weight: isCur ? Font.DemiBold : Font.Normal
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                        }
                        AppIcon { visible: isCur; name: "check"; size: 13; color: Theme.accent }
                    }

                    MouseArea {
                        id: optMa
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (!sel.controlled) sel.currentIndex = index
                            sel.activated(index)
                            pop.close()
                        }
                    }
                }
            }

            AppScrollBar {
                id: selScroll
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.right: parent.right
            }
        }
    }
}
