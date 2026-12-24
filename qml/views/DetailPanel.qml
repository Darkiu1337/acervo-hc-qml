import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../theme"
import "../components"
import "../components/ui"

Rectangle {
    id: panel
    signal openFavoriteDialog()
    signal openArchiveDialog()
    signal openTorrentsDialog()

    color: Theme.bgRail
    clip: true

    readonly property var d: Detail.detail
    readonly property string src: d.source || "eh"

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Inspector Top Header
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 52
            color: Theme.bgToolbar
            Rectangle { anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.right: parent.right; height: 1; color: Theme.borderSubtle }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                spacing: 8

                AppButton {
                    compact: true
                    variant: "ghost"
                    iconName: "close"
                    onClicked: Detail.closeDetail()
                }

                Text {
                    text: d.title || ""
                    color: Theme.fgBright
                    font.family: Theme.fontSans
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }

                AppChip {
                    visible: panel.src === "nhentai"
                    compact: true
                    active: true
                    text: "#" + (d.externalId || "")
                    onClicked: App.copyText("#" + d.externalId)
                }

                AppButton {
                    compact: true
                    variant: "ghost"
                    iconName: "refresh"
                    onClicked: Detail.refresh()
                }
            }
        }

        // Loading / Error Banner
        Rectangle {
            visible: Detail.loading || Detail.error.length > 0
            Layout.fillWidth: true
            Layout.preferredHeight: 34
            color: Detail.error.length > 0 ? Qt.rgba(Theme.red.r, Theme.red.g, Theme.red.b, 0.16) : Theme.accentSubtle
            Text {
                anchors.centerIn: parent
                text: Detail.error.length > 0 ? Detail.error : "Carregando metadados..."
                color: Detail.error.length > 0 ? Theme.red : Theme.accent
                font.family: Theme.fontSans
                font.pixelSize: 12
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            Flickable {
                id: flick
                property bool showAllCommentsExpanded: false
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                anchors.right: detailScroll.left
                contentWidth: width
                contentHeight: contentCol.implicitHeight + 28
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: detailScroll

                Connections {
                    target: Detail
                    function onDetailChanged() {
                        if (flick.lastGid !== (Detail.detail.gid || 0)) {
                            flick.lastGid = Detail.detail.gid || 0
                            flick.contentY = 0
                            flick.showAllCommentsExpanded = false
                        }
                    }
                }
                property var lastGid: 0

                ColumnLayout {
                    id: contentCol
                    width: flick.width - 20
                    x: 16
                    y: 16
                    spacing: 16

                    // Hero: Cover + Titles + Metadata
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 16

                        Rectangle {
                            Layout.preferredWidth: 132
                            Layout.preferredHeight: 188
                            Layout.alignment: Qt.AlignTop
                            radius: Theme.rMd
                            color: Theme.bgDeep
                            border.width: 1
                            border.color: Theme.borderNormal
                            clip: true

                            Image {
                                anchors.fill: parent
                                source: d.coverUrl ? (d.coverUrl.startsWith("/") ? App.fileImageUrl(d.coverUrl) : App.netImageUrl(d.coverUrl, panel.src)) : ""
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                                smooth: true
                                mipmap: true
                                sourceSize: Qt.size(360, 520)
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignTop
                            spacing: 7

                            TextEdit {
                                text: d.title || ""
                                readOnly: true
                                selectByMouse: true
                                wrapMode: TextEdit.Wrap
                                color: Theme.fgBright
                                font.family: Theme.fontSans
                                font.pixelSize: 15
                                font.weight: Font.Bold
                                Layout.fillWidth: true
                            }

                            TextEdit {
                                visible: (d.altTitle || "").length > 0
                                text: d.altTitle || ""
                                readOnly: true
                                selectByMouse: true
                                wrapMode: TextEdit.Wrap
                                color: Theme.fgMuted
                                font.family: Theme.fontSans
                                font.pixelSize: 12
                                Layout.fillWidth: true
                            }

                            Text {
                                visible: (d.uploader || "").length > 0
                                text: "Por " + (d.uploader || "")
                                color: Theme.accent
                                font.family: Theme.fontSans
                                font.pixelSize: 12
                                font.weight: Font.Medium
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: Detail.searchUploader() }
                            }

                            Flow {
                                Layout.fillWidth: true
                                spacing: 8
                                Rectangle {
                                    visible: (d.category || "").length > 0
                                    readonly property color catTint: Theme.catColor(d.category)
                                    height: 22; width: cTxt.implicitWidth + 14; radius: Theme.rXs
                                    color: Qt.rgba(catTint.r, catTint.g, catTint.b, 0.18)
                                    border.width: 1; border.color: Qt.rgba(catTint.r, catTint.g, catTint.b, 0.5)
                                    Text { id: cTxt; anchors.centerIn: parent; text: d.category || ""; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 11; font.weight: Font.DemiBold }
                                }
                            Text { visible: (d.language || "").length > 0; text: d.language; color: Theme.fgLight; font.family: Theme.fontMono; font.pixelSize: 11; height: 22; verticalAlignment: Text.AlignVCenter }
                            Text { visible: (d.pageCount || 0) > 0; text: d.pageCount + " págs"; color: Theme.fgLight; font.family: Theme.fontMono; font.pixelSize: 11; height: 22; verticalAlignment: Text.AlignVCenter }
                            Text { visible: (d.size || "").length > 0; text: d.size; color: Theme.fgMuted; font.family: Theme.fontMono; font.pixelSize: 11; height: 22; verticalAlignment: Text.AlignVCenter }
                            Row {
                                visible: (d.favoriteCount || 0) > 0
                                height: 22
                                spacing: 4
                                AppIcon { name: "heart"; size: 12; color: Theme.fgMuted; anchors.verticalCenter: parent.verticalCenter }
                                Text { text: String(d.favoriteCount || 0); color: Theme.fgMuted; font.family: Theme.fontMono; font.pixelSize: 11; anchors.verticalCenter: parent.verticalCenter }
                            }
                        }

                        Text {
                            visible: (d.publishTime || "").length > 0
                            text: d.publishTime || ""
                            color: Theme.muted
                            font.family: Theme.fontMono
                            font.pixelSize: 10
                        }

                        RowLayout {
                            visible: panel.src === "eh"
                            spacing: 8
                            RatingStars {
                                rating: d.rating || 0
                                userRated: Boolean(d.hasRated)
                                starSize: 16
                                interactive: Cookies.ehLoggedIn
                                onRated: function(half) { Detail.rateGallery(half) }
                            }
                            Text {
                                text: (d.rating || 0).toFixed(2) + " (" + (d.ratingCount || 0) + ")"
                                color: Theme.fgMuted
                                font.family: Theme.fontMono
                                font.pixelSize: 11
                            }
                        }
                    }
                }

                // Newer versions banner (EH)
                ColumnLayout {
                    visible: (d.newerVersions || []).length > 0
                    Layout.fillWidth: true
                    spacing: 4
                    Repeater {
                        model: d.newerVersions || []
                        delegate: AppButton {
                            Layout.fillWidth: true
                            compact: true
                            variant: "accent-subtle"
                            iconName: "arrow-up"
                            text: "Nova versão: " + modelData.label
                            onClicked: Detail.openByUrl(modelData.url)
                        }
                    }
                }

                // Action Bar (cleanly wrapped, zero clipping)
                Flow {
                    Layout.fillWidth: true
                    spacing: 7

                    AppButton {
                        variant: "primary"
                        iconName: "play"
                        text: Detail.readProgress > 0 ? ("Continuar P" + (Detail.readProgress + 1)) : "Ler agora"
                        onClicked: Detail.startReading(-1)
                    }
                    AppButton {
                        compact: true
                        variant: Detail.isDownloaded ? "accent-subtle" : "secondary"
                        iconName: "download"
                        text: Detail.isDownloaded ? "Baixado" : "Baixar"
                        onClicked: Detail.downloadCurrent()
                    }
                    AppButton {
                        compact: true
                        variant: Detail.isFavorite ? "accent-subtle" : "secondary"
                        iconName: Detail.isFavorite ? "heart-filled" : "heart"
                        text: Detail.isFavorite ? "Favorito" : "Favoritar"
                        onClicked: {
                            if (panel.src === "eh") panel.openFavoriteDialog()
                            else Detail.toggleFavoriteQuick()
                        }
                    }
                    AppButton {
                        compact: true
                        variant: Detail.isAlreadyRead ? "accent-subtle" : "secondary"
                        iconName: "check-circle"
                        text: Detail.isAlreadyRead ? "Já lido" : "Marcar lido"
                        onClicked: Detail.toggleAlreadyRead()
                    }
                    AppButton {
                        visible: panel.src === "eh" && (d.archiveUrl || "").length > 0
                        compact: true
                        iconName: "archive"
                        text: "Arquivo"
                        onClicked: panel.openArchiveDialog()
                    }
                    AppButton {
                        visible: panel.src === "eh" && (d.torrentCount || 0) > 0
                        compact: true
                        iconName: "download"
                        text: "Torrents (" + (d.torrentCount || 0) + ")"
                        onClicked: panel.openTorrentsDialog()
                    }
                    AppButton { compact: true; iconName: "search"; text: "Similares"; onClicked: Detail.searchSimilarOnEh() }
                    AppButton { compact: true; iconName: "external"; text: "Ext. Viewer"; onClicked: Detail.openInExternalViewer() }
                    AppButton { visible: (d.galleryUrl || "").length > 0; compact: true; iconName: "link"; text: "Link"; onClicked: App.copyText(d.galleryUrl) }
                    AppButton { visible: (d.galleryUrl || "").length > 0; compact: true; iconName: "globe"; text: "Web"; onClicked: App.openExternalUrl(d.galleryUrl) }
                    AppButton { visible: Detail.readProgress > 0; compact: true; variant: "ghost"; iconName: "refresh"; text: "Zerar P"; onClicked: Detail.resetReadProgress() }
                }

                Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.borderSubtle }

                // Tags Section with Multi-Select
                ColumnLayout {
                    visible: Detail.tagGroups.length > 0
                    Layout.fillWidth: true
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true
                        Text { text: "TAGS"; color: Theme.muted; font.family: Theme.fontMono; font.pixelSize: 10; font.letterSpacing: 1.0; Layout.fillWidth: true }
                        AppButton {
                            compact: true
                            variant: Detail.multiSelectTags ? "accent-subtle" : "ghost"
                            iconName: "tag"
                            text: Detail.multiSelectTags ? ("Selecionando (" + Detail.selectedTags.length + ")") : "Selecionar"
                            onClicked: Detail.multiSelectTags = !Detail.multiSelectTags
                        }
                        AppButton {
                            visible: Detail.selectedTags.length > 0
                            compact: true; variant: "primary"; iconName: "search"
                            text: "Buscar (" + Detail.selectedTags.length + ")"
                            onClicked: Detail.searchSelectedTags()
                        }
                        AppButton {
                            visible: Detail.selectedTags.length > 0
                            compact: true; variant: "secondary"; iconName: "copy"
                            onClicked: App.copyText(Detail.selectedTags.join(" "))
                        }
                    }

                    Repeater {
                        model: Detail.tagGroups
                        delegate: RowLayout {
                            Layout.fillWidth: true
                            spacing: 10
                            Text {
                                text: modelData.ns
                                color: Theme.nsColor(modelData.ns)
                                font.family: Theme.fontMono
                                font.pixelSize: 10
                                font.weight: Font.DemiBold
                                Layout.preferredWidth: 74
                                Layout.alignment: Qt.AlignTop
                                Layout.topMargin: 4
                                elide: Text.ElideRight
                            }
                            Flow {
                                Layout.fillWidth: true
                                spacing: 5
                                Repeater {
                                    model: modelData.tags
                                    delegate: TagChip {
                                        ns: modelData.ns
                                        label: modelData.translatedKey || modelData.key
                                        voteStatus: modelData.voteStatus || 0
                                        selected: Detail.selectedTags.indexOf(modelData.searchToken) >= 0
                                        onClicked: {
                                            if (Detail.multiSelectTags) Detail.toggleTagSelection(modelData.searchToken)
                                            else Detail.searchTag(modelData.ns, modelData.key)
                                        }
                                        onRightClicked: {
                                            if (panel.src === "eh") Detail.voteTag(modelData.raw, 1)
                                            else App.copyText(modelData.raw)
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // Comments Section (EH)
                ColumnLayout {
                    visible: panel.src === "eh" && Settings.showComments
                    Layout.fillWidth: true
                    spacing: 8

                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.borderSubtle }
                    Text { text: "COMENTÁRIOS (" + Detail.comments.length + ")"; color: Theme.muted; font.family: Theme.fontMono; font.pixelSize: 10; font.letterSpacing: 1.0 }

                    RowLayout {
                        visible: Cookies.ehLoggedIn
                        Layout.fillWidth: true
                        spacing: 8
                        AppInput {
                            id: newCommentField
                            compact: true
                            Layout.fillWidth: true
                            placeholderText: "Escrever comentário..."
                        }
                        AppButton {
                            compact: true; variant: "primary"; text: "Enviar"
                            enabled: newCommentField.text.trim().length > 0
                            onClicked: { Detail.postComment(newCommentField.text); newCommentField.text = "" }
                        }
                    }

                    Repeater {
                        model: (Settings.showAllComments || flick.showAllCommentsExpanded) ? Detail.comments : Detail.comments.slice(0, 12)
                        delegate: Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: cCol.implicitHeight + 16
                            radius: Theme.rSm
                            color: Theme.bgCard
                            border.width: 1
                            border.color: Theme.borderSubtle

                            ColumnLayout {
                                id: cCol
                                anchors.fill: parent; anchors.margins: 8; spacing: 4
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8
                                    Text { text: modelData.username || "Anônimo"; color: Theme.accent; font.family: Theme.fontSans; font.pixelSize: 11; font.weight: Font.DemiBold; elide: Text.ElideRight; Layout.maximumWidth: 180 }
                                    Text { text: modelData.time || ""; color: Theme.muted; font.family: Theme.fontMono; font.pixelSize: 10; elide: Text.ElideRight; Layout.fillWidth: true }
                                    Text { text: modelData.score || ""; color: Theme.fgMuted; font.family: Theme.fontMono; font.pixelSize: 10 }
                                    AppIcon {
                                        visible: Cookies.ehLoggedIn
                                        name: "thumb-up"; size: 12; color: modelData.votedUp ? Theme.green : Theme.muted
                                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: Detail.voteComment(modelData.id, 1) }
                                    }
                                    AppIcon {
                                        visible: Cookies.ehLoggedIn
                                        name: "thumb-down"; size: 12; color: modelData.votedDown ? Theme.red : Theme.muted
                                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: Detail.voteComment(modelData.id, -1) }
                                    }
                                }
                                Text {
                                    text: modelData.contentText || ""
                                    color: Theme.fgLight
                                    font.family: Theme.fontSans
                                    font.pixelSize: 12
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }
                            }
                        }
                    }

                    AppButton {
                        visible: !Settings.showAllComments && !flick.showAllCommentsExpanded && Detail.comments.length > 12
                        Layout.fillWidth: true
                        variant: "secondary"
                        compact: true
                        text: "Mostrar todos os " + Detail.comments.length + " comentários"
                        onClicked: flick.showAllCommentsExpanded = true
                    }
                }

                // Related Galleries (nhentai)
                ColumnLayout {
                    visible: (d.relatedGalleries || []).length > 0
                    Layout.fillWidth: true
                    spacing: 8
                    Text { text: "RELACIONADOS"; color: Theme.muted; font.family: Theme.fontMono; font.pixelSize: 10; font.letterSpacing: 1.0 }
                    Flickable {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 162
                        contentWidth: relRow.implicitWidth
                        clip: true
                        Row {
                            id: relRow
                            spacing: 8
                            Repeater {
                                model: d.relatedGalleries || []
                                delegate: Rectangle {
                                    width: 106; height: 158; radius: Theme.rSm; color: Theme.bgCard; border.width: 1; border.color: Theme.borderSubtle; clip: true
                                    ColumnLayout {
                                        anchors.fill: parent; spacing: 0
                                        Image {
                                            Layout.fillWidth: true; Layout.fillHeight: true
                                            source: App.netImageUrl(modelData.coverUrl, "nhentai")
                                            fillMode: Image.PreserveAspectCrop; asynchronous: true; smooth: true; mipmap: true
                                            sourceSize: Qt.size(220, 320)
                                        }
                                        Text {
                                            text: modelData.title; color: Theme.fgLight; font.family: Theme.fontSans; font.pixelSize: 10; elide: Text.ElideRight; maximumLineCount: 2; wrapMode: Text.Wrap
                                            Layout.fillWidth: true; Layout.margins: 5
                                        }
                                    }
                                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: Detail.openGallery(modelData, false) }
                                }
                            }
                        }
                    }
                }

                // Thumbnails Preview Grid
                ColumnLayout {
                    visible: Detail.thumbnails.length > 0
                    Layout.fillWidth: true
                    spacing: 8

                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.borderSubtle }
                    Text { text: "MINIATURAS (" + Detail.thumbnails.length + " / " + (d.pageCount || Detail.thumbnails.length) + ")"; color: Theme.muted; font.family: Theme.fontMono; font.pixelSize: 10; font.letterSpacing: 1.0 }

                    Grid {
                        id: thumbGrid
                        Layout.fillWidth: true
                        readonly property int colCount: Math.max(3, Math.floor(contentCol.width / 108))
                        readonly property real cellWidth: Math.max(80, Math.floor((contentCol.width - (colCount - 1) * 7) / colCount))
                        columns: colCount
                        columnSpacing: 7
                        rowSpacing: 7

                        Repeater {
                            model: Detail.thumbnails
                            delegate: Rectangle {
                                readonly property bool isCur: modelData.pageIndex === Detail.readProgress && Detail.readProgress > 0
                                width: thumbGrid.cellWidth
                                height: 142
                                radius: Theme.rSm
                                color: Theme.bgDeep
                                border.width: isCur ? 2 : 1
                                border.color: isCur ? Theme.accent : (thMa.containsMouse ? Theme.borderStrong : Theme.borderSubtle)
                                clip: true

                                Image {
                                    anchors.fill: parent
                                    source: modelData.providerUrl
                                    fillMode: Image.PreserveAspectCrop
                                    asynchronous: true
                                    mipmap: true
                                    sourceSize.width: 190
                                }

                                Rectangle {
                                    anchors.right: parent.right
                                    anchors.bottom: parent.bottom
                                    anchors.margins: 5
                                    height: 18; width: pNo.implicitWidth + 10; radius: Theme.rXs
                                    color: isCur ? Theme.accent : Qt.rgba(0.05, 0.05, 0.05, 0.85)
                                    Text { id: pNo; anchors.centerIn: parent; text: String(modelData.pageIndex + 1); color: isCur ? Theme.accentFg : "#f5f2ec"; font.family: Theme.fontMono; font.pixelSize: 10; font.weight: Font.Bold }
                                }

                                MouseArea {
                                    id: thMa
                                    anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                                    onClicked: Detail.startReading(modelData.pageIndex)
                                }
                            }
                        }
                    }

                    AppButton {
                        visible: Detail.canLoadMoreThumbs
                        Layout.alignment: Qt.AlignHCenter
                        variant: "secondary"
                        text: Theme.tr("action.loadMore")
                        onClicked: Detail.loadMoreThumbnails()
                    }
                }
            }
        }

            AppScrollBar {
                id: detailScroll
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.right: parent.right
                anchors.rightMargin: 2
            }
        }
    }
}
