import QtQuick
import QtQuick.Layouts
import "../theme"
import "ui"

Rectangle {
    id: bar
    property string title: ""
    property string subtitle: ""
    property string pageKey: ""
    property bool showViewSwitcher: true
    property bool showFilterButton: false
    property bool filterActive: false
    property bool loading: false
    default property alias extraControls: extraRow.data

    signal refreshRequested()
    signal filterRequested()

    height: 52
    color: Theme.bgToolbar
    clip: true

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
        anchors.rightMargin: 14
        spacing: 12

        Row {
            spacing: 8
            Layout.alignment: Qt.AlignVCenter

            Text {
                text: bar.title
                color: Theme.fgBright
                font.family: Theme.fontSans
                font.pixelSize: 15
                font.weight: Font.Bold
                anchors.verticalCenter: parent.verticalCenter
            }

            Rectangle {
                visible: bar.subtitle.length > 0 && bar.width >= 680
                height: 20
                width: subLbl.implicitWidth + 12
                radius: Theme.rXs
                color: Theme.bgCard
                border.width: 1
                border.color: Theme.borderSubtle
                anchors.verticalCenter: parent.verticalCenter

                Text {
                    id: subLbl
                    anchors.centerIn: parent
                    text: bar.subtitle
                    color: Theme.fgMuted
                    font.family: Theme.fontMono
                    font.pixelSize: 10
                }
            }
        }

        RowLayout {
            id: extraRow
            spacing: 8
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            clip: true
        }

        // View mode segmented control (Compact Grid / Detailed Grid / List)
        Rectangle {
            visible: bar.showViewSwitcher
            Layout.preferredHeight: 30
            Layout.preferredWidth: vmRow.implicitWidth + 4
            radius: Theme.rSm
            color: Theme.bgInput
            border.width: 1
            border.color: Theme.borderSubtle

            Row {
                id: vmRow
                anchors.centerIn: parent
                spacing: 2

                Repeater {
                    model: [
                        { mode: "gridCompact", icon: "grid" },
                        { mode: "gridDetailed", icon: "grid-detail" },
                        { mode: "listDetailed", icon: "list" }
                    ]
                    delegate: Rectangle {
                        readonly property string curMode: (bar.pageKey && Settings.pageListModes[bar.pageKey])
                                                          ? Settings.pageListModes[bar.pageKey]
                                                          : Settings.listMode
                        readonly property bool isSel: curMode === modelData.mode
                        width: 28; height: 24; radius: Theme.rXs
                        color: isSel ? Theme.bgElevated : (vmMa.containsMouse ? Theme.hoverFill : "transparent")

                        AppIcon {
                            anchors.centerIn: parent
                            name: modelData.icon
                            size: 14
                            color: isSel ? Theme.accent : (vmMa.containsMouse ? Theme.fgBright : Theme.fgMuted)
                        }

                        MouseArea {
                            id: vmMa
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                if (bar.pageKey) Settings.setPageListMode(bar.pageKey, modelData.mode)
                                else Settings.listMode = modelData.mode
                            }
                        }
                    }
                }
            }
        }

        // Filter button
        AppButton {
            visible: bar.showFilterButton
            compact: true
            iconName: "filter"
            text: Theme.tr("action.filter")
            variant: bar.filterActive ? "accent-subtle" : "secondary"
            active: bar.filterActive
            onClicked: bar.filterRequested()
        }

        // Refresh button
        Rectangle {
            Layout.preferredWidth: 30
            Layout.preferredHeight: 30
            radius: Theme.rSm
            color: refMa.containsMouse ? Theme.bgElevated : Theme.bgCard
            border.width: 1
            border.color: refMa.containsMouse ? Theme.borderStrong : Theme.borderNormal

            AppIcon {
                anchors.centerIn: parent
                name: "refresh"
                size: 14
                color: bar.loading ? Theme.accent : (refMa.containsMouse ? Theme.fgBright : Theme.fg)
                RotationAnimation on rotation {
                    running: bar.loading
                    from: 0; to: 360; duration: 900; loops: Animation.Infinite
                }
            }

            MouseArea {
                id: refMa
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: bar.refreshRequested()
            }
        }
    }
}
