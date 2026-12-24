import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../theme"
import "ui"

Rectangle {
    id: popup
    property var suggestions: []
    property int selectedIndex: 0
    property int maxHeight: 320
    property bool showFooter: true
    signal itemAccepted(var item)
    signal itemHovered(int index)

    readonly property int footerHeight: showFooter ? 24 : 0
    implicitHeight: Math.min(maxHeight, sugList.contentHeight + 10 + footerHeight)

    function formatCount(n) {
        if (!n || n <= 0) return ""
        if (n >= 1000000) return (n / 1000000).toFixed(1) + "M"
        if (n >= 1000) return (n / 1000).toFixed(n >= 10000 ? 0 : 1) + "k"
        return String(n)
    }
    height: implicitHeight
    radius: Theme.panelRadius
    color: Theme.surfaceElevated
    border.width: 1
    border.color: Theme.accentBorder
    clip: true

    onSelectedIndexChanged: {
        if (selectedIndex >= 0 && selectedIndex < suggestions.length) {
            sugList.positionViewAtIndex(selectedIndex, ListView.Contain)
        }
    }

    onSuggestionsChanged: {
        if (sugList.count > 0) {
            sugList.positionViewAtBeginning()
        }
    }

    // Swallow clicks on popup background so parent dismiss handlers don't fire
    MouseArea { anchors.fill: parent }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: 5

            ListView {
                id: sugList
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                anchors.right: sugScroll.left
                model: popup.suggestions
                clip: true
                pixelAligned: true
                spacing: 2
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: sugScroll

                delegate: Rectangle {
                    readonly property bool isNs: Boolean(modelData.isNamespace)
                    readonly property bool isHint: Boolean(modelData.isHint)
                    readonly property bool isSelected: index === popup.selectedIndex
                    readonly property color nsTint: Theme.nsColor(modelData.ns)
                    width: sugList.width
                    height: 30
                    radius: Theme.rXs
                    color: isSelected
                           ? Theme.ghostPressed
                           : (sMa.containsMouse ? Theme.surfaceHover : Qt.rgba(Theme.fg.r, Theme.fg.g, Theme.fg.b, 0))

                    // Active selection indicator bar
                    Rectangle {
                        visible: isSelected
                        anchors.left: parent.left
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        anchors.topMargin: 5
                        anchors.bottomMargin: 5
                        width: 2
                        radius: 1
                        color: nsTint
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 8
                        spacing: 8

                        Rectangle {
                            Layout.preferredWidth: 6
                            Layout.preferredHeight: 6
                            radius: 3
                            color: nsTint
                        }

                        Text {
                            text: isNs
                                  ? (modelData.key ? (modelData.ns + ":" + modelData.key) : (modelData.ns + ":"))
                                  : (modelData.ns + ":" + modelData.key)
                            color: isNs ? nsTint : Theme.fgBright
                            font.family: Theme.fontMono
                            font.pixelSize: 12
                            font.weight: (isNs || isSelected) ? Font.DemiBold : Font.Normal
                        }

                        Rectangle {
                            visible: isNs && !isHint && (modelData.alias || "").length > 0
                            Layout.preferredHeight: 16
                            Layout.preferredWidth: aliasLbl.implicitWidth + 8
                            radius: Theme.rXs
                            color: Qt.rgba(nsTint.r, nsTint.g, nsTint.b, 0.14)
                            border.width: 1
                            border.color: Qt.rgba(nsTint.r, nsTint.g, nsTint.b, 0.28)
                            Text {
                                id: aliasLbl
                                anchors.centerIn: parent
                                text: modelData.alias + ":"
                                color: nsTint
                                font.family: Theme.fontMono
                                font.pixelSize: 9
                            }
                        }

                        Text {
                            visible: (modelData.translatedKey || "").length > 0
                            text: modelData.translatedKey
                            color: isSelected ? Theme.fgLight : Theme.fgMuted
                            font.family: Theme.fontSans
                            font.pixelSize: 11
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                        }

                        Item {
                            visible: (modelData.translatedKey || "").length === 0
                            Layout.fillWidth: true
                        }

                        Text {
                            visible: (modelData.count || 0) > 0
                            text: popup.formatCount(modelData.count)
                            color: Theme.muted
                            font.family: Theme.fontMono
                            font.pixelSize: 10
                        }

                        Rectangle {
                            visible: isSelected
                            Layout.preferredHeight: 17
                            Layout.preferredWidth: keyLbl.implicitWidth + 8
                            radius: Theme.rXs
                            color: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.15)
                            border.width: 1
                            border.color: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.35)
                            Text {
                                id: keyLbl
                                anchors.centerIn: parent
                                text: "Tab"
                                color: Theme.accent
                                font.family: Theme.fontMono
                                font.pixelSize: 9
                                font.weight: Font.DemiBold
                            }
                        }
                    }

                    MouseArea {
                        id: sMa
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onEntered: popup.itemHovered(index)
                        onClicked: popup.itemAccepted(modelData)
                    }
                }
            }

            AppScrollBar {
                id: sugScroll
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.right: parent.right
            }
        }

        Rectangle {
            id: footerBar
            visible: popup.showFooter
            Layout.fillWidth: true
            Layout.preferredHeight: 24
            color: Theme.bgDeep

            Rectangle {
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                height: 1
                color: Theme.borderSubtle
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                spacing: 8

                Text {
                    text: "Tab / → aceitar · ↑↓ escolher · Esc fechar"
                    color: Theme.muted
                    font.family: Theme.fontMono
                    font.pixelSize: 9
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                }

                Text {
                    visible: TagTranslation.downloading || (TagTranslation.tagCount === 0 && TagTranslation.tagCountIndex === 0)
                    text: TagTranslation.downloading
                          ? "baixando índice de tags E-Hentai..."
                          : "baixe o índice de tags p/ categorizar"
                    color: TagTranslation.downloading ? Theme.accent : Theme.muted
                    font.family: Theme.fontMono
                    font.pixelSize: 9
                }
            }
        }
    }
}
