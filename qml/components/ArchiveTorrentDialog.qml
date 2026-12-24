import QtQuick
import QtQuick.Layouts
import "../theme"
import "ui"

DialogShell {
    id: dlg
    property string mode: "archive" // "archive" or "torrents"
    title: mode === "archive" ? "Arquivo & H@H" : "Torrents"
    dialogWidth: 560

    function openArchive() {
        mode = "archive"
        Detail.loadArchiveInfo()
        open = true
    }

    function openTorrents() {
        mode = "torrents"
        Detail.loadTorrents()
        open = true
    }

    // Archive Section
    ColumnLayout {
        visible: dlg.mode === "archive"
        Layout.fillWidth: true
        spacing: 12

        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            Rectangle {
                Layout.preferredHeight: 28
                Layout.preferredWidth: gpTxt.implicitWidth + 18
                radius: Theme.rSm
                color: Theme.bgInput
                border.width: 1
                border.color: Theme.borderSubtle
                Text {
                    id: gpTxt
                    anchors.centerIn: parent
                    text: "GP: " + (Detail.archiveInfo.gp || 0) + "  ·  Credits: " + (Detail.archiveInfo.credits || 0)
                    color: Theme.accent
                    font.family: Theme.fontMono
                    font.pixelSize: 12
                }
            }
            Item { Layout.fillWidth: true }
            AppToggle {
                id: useBotCheck
                text: "Usar Archive Bot"
                checked: Settings.preferBotSource
                onToggled: function(c) { Settings.preferBotSource = c }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 74
                radius: Theme.rMd
                color: origMa.containsMouse ? Theme.bgCardHover : Theme.bgInput
                border.width: 1
                border.color: origMa.containsMouse ? Theme.accent : Theme.borderNormal
                ColumnLayout {
                    anchors.centerIn: parent
                    spacing: 4
                    Row {
                        Layout.alignment: Qt.AlignHCenter
                        spacing: 6
                        AppIcon { name: "archive"; size: 15; color: Theme.accent; anchors.verticalCenter: parent.verticalCenter }
                        Text { text: "Original"; color: Theme.fgBright; font.family: Theme.fontSans; font.weight: Font.DemiBold; font.pixelSize: 13 }
                    }
                    Text {
                        text: (Detail.archiveInfo.originalSize || "—") + " · " + (Detail.archiveInfo.originalCost || "—")
                        color: Theme.fgMuted
                        font.family: Theme.fontMono
                        font.pixelSize: 11
                        Layout.alignment: Qt.AlignHCenter
                    }
                }
                MouseArea {
                    id: origMa
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: { Downloads.downloadArchive(Detail.detail, true, useBotCheck.checked); dlg.open = false }
                }
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 74
                radius: Theme.rMd
                color: resMa.containsMouse ? Theme.bgCardHover : Theme.bgInput
                border.width: 1
                border.color: resMa.containsMouse ? Theme.accent : Theme.borderNormal
                ColumnLayout {
                    anchors.centerIn: parent
                    spacing: 4
                    Row {
                        Layout.alignment: Qt.AlignHCenter
                        spacing: 6
                        AppIcon { name: "download"; size: 15; color: Theme.cyan; anchors.verticalCenter: parent.verticalCenter }
                        Text { text: "Resample"; color: Theme.fgBright; font.family: Theme.fontSans; font.weight: Font.DemiBold; font.pixelSize: 13 }
                    }
                    Text {
                        text: (Detail.archiveInfo.resampleSize || "—") + " · " + (Detail.archiveInfo.resampleCost || "—")
                        color: Theme.fgMuted
                        font.family: Theme.fontMono
                        font.pixelSize: 11
                        Layout.alignment: Qt.AlignHCenter
                    }
                }
                MouseArea {
                    id: resMa
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: { Downloads.downloadArchive(Detail.detail, false, useBotCheck.checked); dlg.open = false }
                }
            }
        }

        Text {
            visible: (Detail.archiveInfo.hathOptions || []).length > 0
            text: "Hentai@Home (H@H)"
            color: Theme.fgMuted
            font.family: Theme.fontSans
            font.pixelSize: 11
            font.weight: Font.DemiBold
        }
        Flow {
            Layout.fillWidth: true
            spacing: 6
            Repeater {
                model: Detail.archiveInfo.hathOptions || []
                delegate: AppButton {
                    text: modelData.description + " (" + modelData.size + ")"
                    compact: true
                    onClicked: { Detail.requestHath(modelData.resolution); dlg.open = false }
                }
            }
        }
    }

    // Torrents Section
    ColumnLayout {
        visible: dlg.mode === "torrents"
        Layout.fillWidth: true
        spacing: 8

        Text {
            visible: Detail.loadingTorrents
            text: "Carregando torrents..."
            color: Theme.fgMuted
            font.family: Theme.fontSans
            font.pixelSize: 13
        }

        Text {
            visible: !Detail.loadingTorrents && Detail.torrents.length === 0
            text: "Nenhum torrent disponível para esta galeria."
            color: Theme.fgMuted
            font.family: Theme.fontSans
            font.pixelSize: 13
        }

        Repeater {
            model: Detail.torrents
            delegate: Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: tCol.implicitHeight + 18
                radius: Theme.rMd
                color: Theme.bgInput
                border.width: 1
                border.color: modelData.outdated ? Theme.red : Theme.borderSubtle

                ColumnLayout {
                    id: tCol
                    anchors.fill: parent
                    anchors.margins: 10
                    spacing: 6
                    Text {
                        text: modelData.title
                        color: Theme.fgBright
                        font.family: Theme.fontSans
                        font.pixelSize: 12
                        font.weight: Font.Medium
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Text {
                            text: modelData.size + " · S:" + modelData.seeds + " P:" + modelData.peers + " D:" + modelData.downloads
                            color: Theme.fgMuted
                            font.family: Theme.fontMono
                            font.pixelSize: 11
                        }
                        Item { Layout.fillWidth: true }
                        AppButton { text: "Magnet"; iconName: "copy"; compact: true; onClicked: App.copyText(modelData.magnetUrl) }
                        AppButton { text: ".torrent"; iconName: "external"; compact: true; variant: "accent-subtle"; onClicked: App.openExternalUrl(modelData.href) }
                    }
                }
            }
        }
    }
}
