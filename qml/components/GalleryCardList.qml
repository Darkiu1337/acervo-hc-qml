import QtQuick
import QtQuick.Layouts
import "../theme"
import "ui"

Item {
    id: rowCard
    property var galleryData: ({})
    property bool fromWatched: false
    signal openDetail(var item)
    signal contextMenuRequested(var item, real x, real y)

    readonly property int pages: galleryData.pageCount || 0
    readonly property int progress: galleryData.readProgress || 0
    readonly property color categoryTint: Theme.catColor(galleryData.category)

    height: 146
    opacity: Boolean(galleryData.isWatchedSeen) ? 0.54 : 1.0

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
                    source: galleryData.coverUrl ? App.netImageUrl(galleryData.coverUrl, galleryData.source || "eh") : ""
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
                        text: galleryData.title || ""
                        color: Theme.fgBright
                        font.family: Theme.fontSans
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                        font.strikeout: Boolean(galleryData.isExpunged)
                        elide: Text.ElideRight
                        maximumLineCount: 2
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                    }

                    Rectangle {
                        visible: (galleryData.category || "").length > 0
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
                            Text { text: galleryData.category || ""; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 11; font.weight: Font.Medium }
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    Text {
                        visible: (galleryData.uploader || "").length > 0
                        text: galleryData.uploader || ""
                        color: Theme.fgMuted
                        font.family: Theme.fontSans
                        font.pixelSize: 11
                        elide: Text.ElideRight
                        Layout.maximumWidth: 160
                    }

                    RatingStars {
                        visible: (galleryData.rating || 0) > 0
                        rating: galleryData.rating || 0
                        userRated: Boolean(galleryData.hasRated)
                        starSize: 12
                    }

                    Text {
                        visible: (galleryData.language || "").length > 0
                        text: (galleryData.language || "").toUpperCase()
                        color: Theme.accent
                        font.family: Theme.fontMono
                        font.pixelSize: 10
                        font.weight: Font.Bold
                    }

                    Text {
                        visible: rowCard.pages > 0
                        text: rowCard.pages + "p"
                        color: Theme.fgLight
                        font.family: Theme.fontMono
                        font.pixelSize: 11
                    }

                    AppIcon {
                        visible: Boolean(galleryData.isFavorite)
                        name: "heart-filled"
                        size: 12
                        color: galleryData.favoriteTagIndex >= 0 ? Theme.favColor(galleryData.favoriteTagIndex) : Theme.red
                    }

                    AppIcon {
                        visible: Boolean(galleryData.isDownloaded)
                        name: "download"
                        size: 12
                        color: Theme.green
                    }

                    Item { Layout.fillWidth: true }

                    Text {
                        text: galleryData.publishTime || ""
                        color: Theme.muted
                        font.family: Theme.fontMono
                        font.pixelSize: 10
                    }
                }

                // Cleanly bounded 2-row tags (exact height 48 = 22 + 4 + 22)
                Flow {
                    Layout.fillWidth: true
                    Layout.maximumHeight: 48
                    clip: true
                    spacing: 4

                    Repeater {
                        model: (galleryData.tags || []).slice(0, 10)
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
                    rowCard.contextMenuRequested(rowCard.galleryData, p.x, p.y)
                } else {
                    rowCard.openDetail(rowCard.galleryData)
                }
            }
        }
    }
}
