import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../theme"
import "../components"
import "../components/ui"

Rectangle {
    id: dlView
    color: Theme.bgCanvas
    property int subTab: 0 // 0=Galleries, 1=Archives, 2=Local

    readonly property var activeModel: subTab === 0 ? Downloads.galleryModel : (subTab === 1 ? Downloads.archiveModel : Downloads.localModel)

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        TopBar {
            id: dlTopBar
            Layout.fillWidth: true
            title: Theme.tr("nav.downloads")
            showViewSwitcher: false
            onRefreshRequested: {
                if (dlView.subTab === 2) Downloads.scanLocalGalleries()
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                spacing: dlTopBar.width < 780 ? 4 : 6
                clip: true

                Row {
                    spacing: dlTopBar.width < 780 ? 3 : 5
                    Repeater {
                        model: [
                            { label: dlTopBar.width < 780 ? ("Gal. (" + Downloads.galleryModel.count + ")") : ("Galerias (" + Downloads.galleryModel.count + ")") },
                            { label: dlTopBar.width < 780 ? ("Arq. (" + Downloads.archiveModel.count + ")") : ("Arquivos (" + Downloads.archiveModel.count + ")") },
                            { label: "Local (" + Downloads.localModel.count + ")" }
                        ]
                        delegate: AppChip {
                            compact: true
                            text: modelData.label
                            active: dlView.subTab === index
                            onClicked: dlView.subTab = index
                        }
                    }
                }

                AppInput {
                    id: filterInput
                    compact: true
                    Layout.fillWidth: true
                    Layout.maximumWidth: 210
                    Layout.minimumWidth: 72
                    leadingIcon: "search"
                    placeholderText: "Filtrar..."
                    text: Downloads.searchQuery
                    onTextChanged: filterDebounce.restart()
                }

                Timer {
                    id: filterDebounce
                    interval: 180
                    onTriggered: Downloads.searchQuery = filterInput.text
                }

                AppButton {
                    visible: dlView.subTab === 0
                    compact: true
                    iconName: "pause"
                    text: dlTopBar.width < 780 ? "" : "Pausar"
                    tooltip: "Pausar todos"
                    onClicked: Downloads.pauseAllGalleries()
                }
                AppButton {
                    visible: dlView.subTab === 0
                    compact: true
                    iconName: "play"
                    text: dlTopBar.width < 780 ? "" : "Retomar"
                    tooltip: "Retomar todos"
                    onClicked: Downloads.resumeAllGalleries()
                }
                AppButton {
                    visible: dlView.subTab === 2
                    compact: true
                    iconName: "folder"
                    text: dlTopBar.width < 780 ? "" : "Escanear"
                    tooltip: "Escanear galerias locais"
                    onClicked: Downloads.scanLocalGalleries()
                }
            }
        }

        // Group filter strip
        Rectangle {
            visible: dlView.subTab === 0 && Downloads.galleryGroups.length > 1
            Layout.fillWidth: true
            Layout.preferredHeight: 38
            color: Theme.bgCanvas
            Rectangle { anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.right: parent.right; height: 1; color: Theme.borderSubtle }

            Flickable {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                contentWidth: dlGrpRow.implicitWidth
                clip: true
                boundsBehavior: Flickable.StopAtBounds

                Row {
                    id: dlGrpRow
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 6
                    Repeater {
                        model: ["All"].concat(Downloads.galleryGroups)
                        delegate: AppChip {
                            compact: true
                            text: modelData === "All" ? "Todos" : modelData
                            active: (Downloads.selectedGroup || "All") === modelData
                            onClicked: Downloads.selectedGroup = modelData
                        }
                    }
                }
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            ListView {
                id: dlList
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                anchors.right: dlScroll.left
                model: dlView.activeModel
                clip: true
                pixelAligned: true
                spacing: 6
                topMargin: 12
                bottomMargin: 16
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: dlScroll

                delegate: Rectangle {
                    width: dlList.width - 16
                    x: 14
                    height: 98
                    radius: Theme.rMd
                    color: itemMa.containsMouse ? Theme.bgCardHover : Theme.bgCard
                    border.width: 1
                    border.color: itemMa.containsMouse ? Theme.accentBorder : Theme.borderSubtle
                    clip: true

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 14

                        Rectangle {
                            Layout.preferredWidth: 60; Layout.fillHeight: true
                            radius: Theme.rSm; color: Theme.bgDeep; clip: true
                            Image {
                                anchors.fill: parent
                                source: model.coverPath ? (model.coverPath.startsWith("http") ? App.netImageUrl(model.coverPath, "eh") : App.fileImageUrl(model.coverPath)) : ""
                                fillMode: Image.PreserveAspectCrop
                                sourceSize.width: 120
                                sourceSize.height: 180
                                asynchronous: true
                                mipmap: true
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            spacing: 5
                            Text {
                                text: model.title
                                color: Theme.fgBright
                                font.family: Theme.fontSans
                                font.pixelSize: 13
                                font.weight: Font.Medium
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                            RowLayout {
                                spacing: 10
                                Text {
                                    text: model.statusLabel
                                    color: model.statusCode === 2 || model.statusCode >= 90 ? Theme.green : Theme.accent
                                    font.family: Theme.fontMono; font.pixelSize: 11; font.weight: Font.DemiBold
                                }
                                Text {
                                    text: model.downloadedCount + " / " + Math.max(model.pageCount, model.downloadedCount) + " págs"
                                    color: Theme.fgMuted; font.family: Theme.fontMono; font.pixelSize: 11
                                }
                                Text {
                                    visible: model.groupName.length > 0
                                    text: "[" + model.groupName + "]"
                                    color: Theme.muted; font.family: Theme.fontMono; font.pixelSize: 10
                                    elide: Text.ElideRight
                                    Layout.maximumWidth: 120
                                }
                                Item { Layout.fillWidth: true }
                            }
                            Rectangle {
                                Layout.fillWidth: true; Layout.preferredHeight: 4; radius: 2; color: Theme.bgInput
                                Rectangle {
                                    anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; radius: 2
                                    color: model.statusCode === 2 || model.statusCode >= 90 ? Theme.green : Theme.accent
                                    width: parent.width * (model.pageCount > 0 ? Math.min(1.0, model.downloadedCount / model.pageCount)
                                                                               : (model.statusCode === 2 || model.statusCode >= 90 ? 1.0 : 0.0))
                                }
                            }
                        }

                        Row {
                            spacing: 6
                            AppButton {
                                compact: true; variant: "primary"; iconName: "play"
                                text: model.readProgress > 0 ? ("P" + (model.readProgress + 1)) : "Ler"
                                onClicked: {
                                    if (model.kind === "archive") Detail.openArchivePreview(model.gid)
                                    else if (model.kind === "local" || (model.kind === "gallery" && model.statusCode === 2 && model.localDir.length > 0))
                                        Detail.openLocalPreview(model.localDir, model.title)
                                    else Detail.openByUrl(model.galleryUrl)
                                }
                            }
                            AppButton {
                                visible: model.kind === "gallery" && model.statusCode !== 2
                                compact: true; variant: "secondary"
                                iconName: model.statusCode === 1 ? "pause" : "play"
                                onClicked: model.statusCode === 1 ? Downloads.pauseGallery(model.gid) : Downloads.resumeGallery(model.gid)
                            }
                            AppButton { compact: true; variant: "secondary"; iconName: "folder"; tooltip: "Abrir pasta"; onClicked: App.openInFileManager(model.localDir) }
                            AppButton {
                                compact: true; variant: "danger"; iconName: "trash"; tooltip: "Remover"
                                onClicked: {
                                    if (model.kind === "gallery") Downloads.deleteGallery(model.gid, true)
                                    else if (model.kind === "archive") Downloads.deleteArchive(model.gid, true)
                                    else Downloads.deleteLocalGallery(model.localDir)
                                }
                            }
                        }
                    }

                    MouseArea {
                        id: itemMa
                        anchors.fill: parent; hoverEnabled: true; z: -1; cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (model.kind === "archive") Detail.openArchivePreview(model.gid)
                            else if (model.kind === "local") Detail.openLocalPreview(model.localDir, model.title)
                            else if (model.galleryUrl) Detail.openByUrl(model.galleryUrl)
                        }
                    }
                }

                // Clean empty state when no downloads/archives/local galleries exist
                Column {
                    visible: dlView.activeModel && dlView.activeModel.count === 0
                    anchors.centerIn: parent
                    spacing: 8
                    AppIcon { anchors.horizontalCenter: parent.horizontalCenter; name: "download"; size: 32; color: Theme.muted }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: dlView.subTab === 0 ? "Nenhuma galeria baixada"
                            : (dlView.subTab === 1 ? "Nenhum arquivo baixado" : "Nenhuma galeria local encontrada")
                        color: Theme.fgMuted
                        font.family: Theme.fontSans
                        font.pixelSize: 13
                    }
                }
            }

            AppScrollBar {
                id: dlScroll
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.right: parent.right
                anchors.rightMargin: 2
            }
        }
    }
}
