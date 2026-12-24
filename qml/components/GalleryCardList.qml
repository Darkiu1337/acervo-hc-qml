import QtQuick
import QtQuick.Layouts
import "../theme"
import "ui"

Item {
    id: rowCard
    property string titleText: ""
    property string coverUrl: ""
    property string sourceName: "eh"
    property string categoryText: ""
    property string languageText: ""
    property string uploaderText: ""
    property string publishTimeText: ""
    property int pageCount: 0
    property real ratingValue: 0
    property bool hasRated: false
    property bool isFavorite: false
    property int favoriteTagIndex: -1
    property bool isDownloaded: false
    property bool isExpunged: false
    property bool isWatchedSeen: false
    property int readProgress: 0
    property var tagsList: []
    property bool fromWatched: false
    signal openDetail()
    signal contextMenuRequested(real x, real y)

    readonly property int pages: pageCount
    readonly property int progress: readProgress
    readonly property color categoryTint: Theme.catColor(categoryText)

    height: 146
    opacity: isWatchedSeen ? 0.54 : 1.0

    Rectangle {
        anchors.fill: parent
        anchors.leftMargin: 14
        anchors.rightMargin: 14
        anchors.topMargin: 4
        anchors.bottomMargin: 4
        radius: Theme.rMd
        color: ma.containsMouse ? Theme.bgCardHover : Theme.bgCard
        border.width: 1
        border.color: ma.containsMouse ? Theme.accentBorder : Theme.borderSubtle
        clip: true
        Behavior on color { ColorAnimation { duration: 100; easing.type: Easing.OutCubic } }
        Behavior on border.color { ColorAnimation { duration: 100; easing.type: Easing.OutCubic } }

        RowLayout {
            anchors.fill: parent
            anchors.margins: 10
            spacing: 14

            // Poster cover
            Rectangle {
                Layout.preferredWidth: 86
                Layout.fillHeight: true
                radius: Theme.rSm
                color: Theme.bgDeep
                clip: true

                Image {
                    anchors.fill: parent
                    source: rowCard.coverUrl ? App.netImageUrl(rowCard.coverUrl, rowCard.sourceName || "eh") : ""
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    mipmap: true
                    sourceSize.width: 180
                    sourceSize.height: 260
                }

                Rectangle {
                    visible: rowCard.pages > 0 && rowCard.progress > 0
                    anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
                    height: 3; color: Qt.rgba(0, 0, 0, 0.6)
                    Rectangle {
                        anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom
                        width: parent.width * Math.min(1.0, (rowCard.progress + 1) / Math.max(1, rowCard.pages))
                        color: Theme.accent
                    }
                }
            }

            // Metadata + Clean bounded tag flow
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 6

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    Text {
                        text: rowCard.titleText
                        color: Theme.fgBright
                        font.family: Theme.fontSans
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                        font.strikeout: rowCard.isExpunged
                        elide: Text.ElideRight
                        maximumLineCount: 2
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                    }

                    Rectangle {
                        visible: rowCard.categoryText.length > 0
                        Layout.preferredHeight: 22
                        Layout.preferredWidth: cRow.implicitWidth + 14
                        Layout.alignment: Qt.AlignTop
                        radius: Theme.rXs
                        color: Qt.rgba(rowCard.categoryTint.r, rowCard.categoryTint.g, rowCard.categoryTint.b, 0.16)
                        border.width: 1
                        border.color: Qt.rgba(rowCard.categoryTint.r, rowCard.categoryTint.g, rowCard.categoryTint.b, 0.45)
                        Row {
                            id: cRow
                            anchors.centerIn: parent
                            spacing: 5
                            Rectangle { width: 6; height: 6; radius: 3; color: rowCard.categoryTint; anchors.verticalCenter: parent.verticalCenter }
                            Text { text: rowCard.categoryText; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 11; font.weight: Font.Medium }
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    spacing: 10
                    clip: true

                    Text {
                        visible: rowCard.uploaderText.length > 0
                        text: rowCard.uploaderText
                        color: Theme.fgMuted
                        font.family: Theme.fontSans
                        font.pixelSize: 11
                        elide: Text.ElideRight
                        Layout.maximumWidth: 150
                        Layout.minimumWidth: 0
                        Layout.fillWidth: true
                    }

                    RatingStars {
                        visible: rowCard.ratingValue > 0
                        rating: rowCard.ratingValue
                        userRated: rowCard.hasRated
                        starSize: 12
                    }

                    Text {
                        visible: rowCard.languageText.length > 0
                        text: rowCard.languageText.toUpperCase()
                        color: Theme.accent
                        font.family: Theme.fontMono
                        font.pixelSize: 10
                        font.weight: Font.Bold
                        elide: Text.ElideRight
                        Layout.maximumWidth: 80
                    }

                    Text {
                        visible: rowCard.pages > 0
                        text: rowCard.pages + "p"
                        color: Theme.fgLight
                        font.family: Theme.fontMono
                        font.pixelSize: 11
                    }

                    AppIcon {
                        visible: rowCard.isFavorite
                        name: "heart-filled"
                        size: 12
                        color: rowCard.favoriteTagIndex >= 0 ? Theme.favColor(rowCard.favoriteTagIndex) : Theme.red
                    }

                    AppIcon {
                        visible: rowCard.isDownloaded
                        name: "download"
                        size: 12
                        color: Theme.green
                    }

                    Item { Layout.fillWidth: true; Layout.minimumWidth: 0 }

                    Text {
                        visible: rowCard.publishTimeText.length > 0
                        text: rowCard.publishTimeText
                        color: Theme.muted
                        font.family: Theme.fontMono
                        font.pixelSize: 10
                        elide: Text.ElideRight
                        Layout.minimumWidth: 0
                    }
                }

                // Cleanly bounded 2-row tags (exact height 48 = 22 + 4 + 22)
                Flow {
                    Layout.fillWidth: true
                    Layout.maximumHeight: 48
                    clip: true
                    spacing: 4

                    Repeater {
                        model: (rowCard.tagsList || []).slice(0, 10)
                        delegate: TagChip {
                            ns: modelData.ns || ""
                            label: modelData.translatedKey || modelData.key || ""
                            clickable: false
                        }
                    }
                }

                Item { Layout.fillHeight: true }
            }
        }

        MouseArea {
            id: ma
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            cursorShape: Qt.PointingHandCursor
            onClicked: function(mouse) {
                if (mouse.button === Qt.RightButton) {
                    var p = mapToItem(null, mouse.x, mouse.y)
                    rowCard.contextMenuRequested(p.x, p.y)
                } else {
                    rowCard.openDetail()
                }
            }
        }
    }
}
