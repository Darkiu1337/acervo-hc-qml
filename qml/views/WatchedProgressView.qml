import QtQuick
import QtQuick.Layouts
import "../theme"
import "../components"
import "../components/ui"

DialogShell {
    id: dlg
    title: "Progresso em Acompanhados"
    dialogWidth: 520

    RowLayout {
        Layout.fillWidth: true
        Text {
            text: "Galerias vistas: " + WatchedProgress.seenCount + "  ·  Marcadores: " + WatchedProgress.bookmarks.length
            color: Theme.fgLight; font.family: Theme.fontMono; font.pixelSize: 12
            Layout.fillWidth: true
            elide: Text.ElideRight
        }
        AppButton { compact: true; variant: "danger"; iconName: "trash"; text: "Limpar"; onClicked: WatchedProgress.clearAll() }
    }

    Rectangle {
        visible: Boolean(WatchedProgress.lastAnchor.gid)
        Layout.fillWidth: true
        Layout.preferredHeight: 58
        radius: Theme.rSm
        color: Theme.bgCard
        border.width: 1
        border.color: Theme.accentBorder

        RowLayout {
            anchors.fill: parent; anchors.margins: 10; spacing: 10
            ColumnLayout {
                Layout.fillWidth: true; spacing: 2
                Text { text: "ÚLTIMA POSIÇÃO"; color: Theme.accent; font.family: Theme.fontMono; font.pixelSize: 10; font.weight: Font.Bold }
                Text { text: WatchedProgress.lastAnchor.title || ""; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 12; elide: Text.ElideRight; Layout.fillWidth: true }
            }
            AppButton {
                compact: true; variant: "primary"; text: "Ir para posição"
                onClicked: { Browse.loadWatched(true, "", WatchedProgress.lastAnchor.gid); dlg.open = false }
            }
        }
    }

    Text { text: "MARCADORES SALVOS"; color: Theme.muted; font.family: Theme.fontMono; font.pixelSize: 10 }

    Repeater {
        model: WatchedProgress.bookmarks
        delegate: Rectangle {
            Layout.fillWidth: true; Layout.preferredHeight: 48; radius: Theme.rSm
            color: Theme.bgCard; border.width: 1; border.color: Theme.borderSubtle
            RowLayout {
                anchors.fill: parent; anchors.margins: 10; spacing: 8
                Text { text: modelData.title; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 12; elide: Text.ElideRight; Layout.fillWidth: true }
                AppButton { compact: true; variant: "secondary"; text: "Ir"; onClicked: { Browse.loadWatched(true, "", modelData.gid); dlg.open = false } }
                AppButton { compact: true; variant: "ghost"; iconName: "close"; onClicked: WatchedProgress.removeBookmark(modelData.gid) }
            }
        }
    }
}
