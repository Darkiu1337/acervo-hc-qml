import QtQuick
import QtQuick.Layouts
import "../theme"
import "../components"
import "../components/ui"

Item {
    id: view
    signal openDetail(var item)
    signal contextMenuRequested(var item, real x, real y)

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        TopBar {
            Layout.fillWidth: true
            title: Theme.tr("nav.alreadyRead")
            subtitle: AlreadyRead.count + " obras · dedup 3-vias"
            pageKey: "alreadyRead"
            onRefreshRequested: Browse.reloadAlreadyRead()

            AppButton {
                visible: AlreadyRead.count > 0
                compact: true
                variant: "danger"
                iconName: "trash"
                text: "Limpar lista"
                onClicked: AlreadyRead.clearAll()
            }
        }

        GalleryGridView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            model: Browse.alreadyReadModel
            pageKey: "alreadyRead"
            onRefresh: Browse.reloadAlreadyRead()
            onOpenDetail: function(item) { view.openDetail(item) }
            onContextMenuRequested: function(item, x, y) { view.contextMenuRequested(item, x, y) }
        }
    }
}
