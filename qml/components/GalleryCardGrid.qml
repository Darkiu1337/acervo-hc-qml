import QtQuick
import QtQuick.Layouts
import "../theme"
import "ui"

Item {
    id: card
    property string titleText: ""
    property string coverUrl: ""
    property string sourceName: "eh"
    property string categoryText: ""
    property string languageText: ""
    property string uploaderText: ""
    property int pageCount: 0
    property real ratingValue: 0
    property bool hasRated: false
    property bool isFavorite: false
    property int favoriteTagIndex: -1
    property bool isDownloaded: false
    property bool isExpunged: false
    property bool isWatchedSeen: false
    property int readProgress: 0
    property int nhentaiFavorites: 0
    property var tagsList: []
    property bool detailed: false
    property bool fromWatched: false
    signal openDetail()
    signal contextMenuRequested(real x, real y)
    signal toggleAlreadyReadRequested()

    readonly property bool isSeen: isWatchedSeen
    readonly property int pages: pageCount
    readonly property int progress: readProgress
    readonly property real progressRatio: (pages > 0 && progress > 0) ? Math.min(1.0, (progress + 1) / pages) : 0
    readonly property color categoryTint: Theme.catColor(categoryText)
    readonly property bool hovered: cardMa.containsMouse || readPillMa.containsMouse || checkBtnMa.containsMouse

    opacity: isSeen ? 0.54 : 1.0

    Rectangle {
        id: frame
        anchors.fill: parent
        anchors.margins: 6
        radius: Theme.rMd
        color: card.hovered ? Theme.bgCardHover : Theme.bgCard
        border.width: 1
        border.color: card.hovered ? Theme.accentBorder : Theme.borderSubtle
        clip: true

        Behavior on color { ColorAnimation { duration: 110 } }
        Behavior on border.color { ColorAnimation { duration: 110 } }

        // Background click/hover target sits UNDER the ColumnLayout so cover quick-action buttons receive events
        MouseArea {
            id: cardMa
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            cursorShape: Qt.PointingHandCursor
            z: 0
            onClicked: function(mouse) {
                if (mouse.button === Qt.RightButton) {
                    var p = mapToItem(null, mouse.x, mouse.y)
                    card.contextMenuRequested(p.x, p.y)
                } else {
                    card.openDetail()
                }
            }
        }

        ColumnLayout {
            anchors.fill: parent
            spacing: 0
            clip: true
            z: 1

            // Poster Cover Area (strict 2:3 proportion fills all height above fixed footer)
            Item {
                id: coverBox
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true

                Rectangle {
                    anchors.fill: parent
                    color: Theme.bgDeep
                }

                Image {
                    id: coverImg
                    anchors.fill: parent
                    source: card.coverUrl ? App.netImageUrl(card.coverUrl, card.sourceName || "eh") : ""
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    cache: true
                    mipmap: true
                    sourceSize.width: 340
                    sourceSize.height: 490
                    scale: card.hovered ? 1.025 : 1.0
                    Behavior on scale { NumberAnimation { duration: 135; easing.type: Easing.OutCubic } }
                }

                // Soft top vignette so badges always have crystal-clear contrast
                Rectangle {
                    anchors.top: parent.top
                    anchors.left: parent.left
                    anchors.right: parent.right
                    height: 44
                    gradient: Gradient {
                        GradientStop { position: 0.0; color: Qt.rgba(0.03, 0.03, 0.03, 0.72) }
                        GradientStop { position: 1.0; color: "transparent" }
                    }
                }

                // Soft bottom vignette on hover for quick actions
                Rectangle {
                    anchors.bottom: parent.bottom
                    anchors.left: parent.left
                    anchors.right: parent.right
                    height: card.hovered ? 56 : 16
                    opacity: card.hovered ? 1.0 : 0.45
                    Behavior on opacity { NumberAnimation { duration: 140 } }
                    gradient: Gradient {
                        GradientStop { position: 0.0; color: "transparent" }
                        GradientStop { position: 1.0; color: Qt.rgba(0.03, 0.03, 0.03, 0.88) }
                    }
                }

                // Unified non-colliding top badge bar (Category + Favorite | Language + Downloaded + Pages)
                RowLayout {
                    anchors.top: parent.top
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.margins: 7
                    spacing: 4
                    clip: true

                    Rectangle {
                        visible: card.categoryText.length > 0
                        Layout.preferredHeight: 20
                        Layout.minimumWidth: 28
                        Layout.preferredWidth: Math.min(Math.ceil(catLbl.implicitWidth) + 22, Math.max(28, coverBox.width - 14 - rightBadges.implicitWidth - (card.isFavorite ? 24 : 0) - 8))
                        Layout.maximumWidth: Math.max(28, coverBox.width - 14 - rightBadges.implicitWidth - (card.isFavorite ? 24 : 0) - 8)
                        radius: Theme.rXs
                        color: Qt.rgba(0.05, 0.05, 0.05, 0.84)
                        border.width: 1
                        border.color: Qt.rgba(card.categoryTint.r, card.categoryTint.g, card.categoryTint.b, 0.55)
                        clip: true

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 5
                            anchors.rightMargin: 5
                            spacing: 4

                            Rectangle {
                                id: catDot
                                Layout.preferredWidth: 6
                                Layout.preferredHeight: 6
                                radius: 3
                                color: card.categoryTint
                                Layout.alignment: Qt.AlignVCenter
                            }
                            Text {
                                id: catLbl
                                text: card.categoryText
                                color: "#f5f2ec"
                                font.family: Theme.fontSans
                                font.pixelSize: 10
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                            }
                        }
                    }

                    Rectangle {
                        visible: card.isFavorite
                        Layout.preferredWidth: 20
                        Layout.minimumWidth: 20
                        Layout.maximumWidth: 20
                        Layout.preferredHeight: 20
                        radius: Theme.rXs
                        color: Qt.rgba(0.05, 0.05, 0.05, 0.84)
                        AppIcon {
                            anchors.centerIn: parent
                            name: "heart-filled"
                            size: 11
                            color: card.favoriteTagIndex >= 0 ? Theme.favColor(card.favoriteTagIndex) : Theme.red
                        }
                    }

                    Item { Layout.fillWidth: true; Layout.minimumWidth: 0 }

                    Row {
                        id: rightBadges
                        spacing: 4
                        Layout.alignment: Qt.AlignVCenter
                        Layout.minimumWidth: implicitWidth
                        Layout.preferredWidth: implicitWidth

                        Rectangle {
                            visible: card.languageText.length > 0
                            height: 20
                            width: langLbl.implicitWidth + 10
                            radius: Theme.rXs
                            color: Qt.rgba(0.05, 0.05, 0.05, 0.84)
                            border.width: 1
                            border.color: Qt.rgba(1, 1, 1, 0.14)
                            Text {
                                id: langLbl
                                anchors.centerIn: parent
                                text: card.languageText.substring(0, 2).toUpperCase()
                                color: Theme.accent
                                font.family: Theme.fontMono
                                font.pixelSize: 10
                                font.weight: Font.Bold
                            }
                        }

                        Rectangle {
                            visible: card.isDownloaded
                            width: 20; height: 20; radius: Theme.rXs
                            color: Qt.rgba(0.05, 0.05, 0.05, 0.84)
                            AppIcon { anchors.centerIn: parent; name: "download"; size: 11; color: Theme.green }
                        }

                        Rectangle {
                            visible: card.pages > 0
                            height: 20
                            width: pgLbl.implicitWidth + 10
                            radius: Theme.rXs
                            color: Qt.rgba(0.05, 0.05, 0.05, 0.84)
                            border.width: 1
                            border.color: Qt.rgba(1, 1, 1, 0.14)
                            Text {
                                id: pgLbl
                                anchors.centerIn: parent
                                text: card.pages + "p"
                                color: "#f5f2ec"
                                font.family: Theme.fontMono
                                font.pixelSize: 10
                            }
                        }
                    }
                }

                // Hover Quick Action Row (smooth fade-in, zero abrupt pop)
                Row {
                    id: quickActionsRow
                    readonly property bool compactActions: coverBox.width < 155
                    opacity: card.hovered ? 1.0 : 0.0
                    visible: opacity > 0.01
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    anchors.leftMargin: 6
                    anchors.rightMargin: 6
                    anchors.bottomMargin: 8
                    spacing: compactActions ? 4 : 6
                    z: 4
                    Behavior on opacity { NumberAnimation { duration: 110; easing.type: Easing.OutCubic } }

                    Rectangle {
                        height: 26
                        width: quickActionsRow.compactActions ? 26 : (readPillRow.implicitWidth + 14)
                        radius: Theme.rSm
                        color: readPillMa.containsMouse ? Theme.accentHover : Theme.accent
                        Row {
                            id: readPillRow
                            anchors.centerIn: parent
                            spacing: quickActionsRow.compactActions ? 0 : 4
                            AppIcon { name: "play"; size: 11; color: Theme.accentFg; anchors.verticalCenter: parent.verticalCenter }
                            Text {
                                visible: !quickActionsRow.compactActions
                                text: card.progress > 0 ? ("P" + (card.progress + 1)) : "Abrir"
                                color: Theme.accentFg
                                font.family: Theme.fontSans
                                font.pixelSize: 11
                                font.weight: Font.Bold
                                anchors.verticalCenter: parent.verticalCenter
                            }
                        }
                        MouseArea {
                            id: readPillMa
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: card.openDetail()
                        }
                    }

                    Rectangle {
                        width: 26; height: 26; radius: Theme.rSm
                        color: checkBtnMa.containsMouse ? Theme.bgElevated : Qt.rgba(0.08, 0.08, 0.08, 0.90)
                        border.width: 1
                        border.color: checkBtnMa.containsMouse ? Theme.accent : Qt.rgba(1, 1, 1, 0.18)
                        AppIcon { anchors.centerIn: parent; name: "check"; size: 13; color: checkBtnMa.containsMouse ? Theme.accent : "#f5f2ec" }
                        MouseArea {
                            id: checkBtnMa
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: card.toggleAlreadyReadRequested()
                        }
                    }
                }

                // Reading progress hairline across cover bottom
                Rectangle {
                    visible: card.progressRatio > 0
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 3
                    color: Qt.rgba(0, 0, 0, 0.6)
                    Rectangle {
                        anchors.left: parent.left
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        width: parent.width * card.progressRatio
                        color: Theme.accent
                    }
                }
            }

            // Fixed-height Metadata Footer (mathematically exact — ZERO vertical clipping!)
            ColumnLayout {
                Layout.fillWidth: true
                Layout.preferredHeight: card.detailed ? 96 : 68
                Layout.margins: 10
                Layout.topMargin: 8
                Layout.bottomMargin: 9
                spacing: 6
                clip: true

                Text {
                    text: card.titleText
                    color: Theme.fgBright
                    font.family: Theme.fontSans
                    font.pixelSize: 12
                    font.weight: Font.Medium
                    font.strikeout: card.isExpunged
                    maximumLineCount: 2
                    elide: Text.ElideRight
                    wrapMode: Text.Wrap
                    lineHeight: 1.25
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.preferredHeight: 32
                    verticalAlignment: Text.AlignTop
                }

                // Rating + Uploader / Favorites
                RowLayout {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.preferredHeight: 16
                    spacing: 6
                    clip: true

                    RatingStars {
                        visible: card.ratingValue > 0
                        rating: card.ratingValue
                        userRated: card.hasRated
                        starSize: 11
                    }

                    Text {
                        visible: card.ratingValue > 0
                        text: card.ratingValue.toFixed(1)
                        color: Theme.fgMuted
                        font.family: Theme.fontMono
                        font.pixelSize: 10
                    }

                    Text {
                        visible: card.nhentaiFavorites > 0 && card.ratingValue <= 0
                        text: "♥ " + card.nhentaiFavorites
                        color: Theme.fgMuted
                        font.family: Theme.fontMono
                        font.pixelSize: 10
                    }

                    Text {
                        visible: card.uploaderText.length > 0
                        text: card.uploaderText
                        color: Theme.muted
                        font.family: Theme.fontSans
                        font.pixelSize: 10
                        elide: Text.ElideRight
                        horizontalAlignment: Text.AlignRight
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                    }
                }

                // Detailed Grid Mode: SINGLE clean non-wrapping tag strip (NEVER clipped!)
                Row {
                    visible: card.detailed
                    Layout.fillWidth: true
                    Layout.preferredHeight: 20
                    spacing: 4
                    clip: true

                    Repeater {
                        model: card.detailed ? (card.tagsList || []).slice(0, 3) : []
                        delegate: Rectangle {
                            readonly property color nsTint: Theme.nsColor(modelData.ns)
                            height: 20
                            width: Math.min(82, tLbl.implicitWidth + 10)
                            radius: Theme.rXs
                            color: Qt.rgba(nsTint.r, nsTint.g, nsTint.b, 0.14)
                            border.width: 1
                            border.color: Qt.rgba(nsTint.r, nsTint.g, nsTint.b, 0.25)
                            Text {
                                id: tLbl
                                anchors.centerIn: parent
                                width: Math.min(72, implicitWidth)
                                text: modelData.translatedKey || modelData.key || ""
                                color: Theme.fgLight
                                font.family: Theme.fontSans
                                font.pixelSize: 10
                                elide: Text.ElideRight
                            }
                        }
                    }

                    Rectangle {
                        visible: card.detailed && (card.tagsList || []).length > 3
                        height: 20
                        width: moreLbl.implicitWidth + 8
                        radius: Theme.rXs
                        color: Theme.bgInput
                        Text {
                            id: moreLbl
                            anchors.centerIn: parent
                            text: "+" + ((card.tagsList || []).length - 3)
                            color: Theme.fgMuted
                            font.family: Theme.fontMono
                            font.pixelSize: 10
                        }
                    }
                }
            }
        }
    }
}
