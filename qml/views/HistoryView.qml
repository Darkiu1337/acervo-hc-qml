import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../theme"
import "../components"

Item {
    id: view
    signal openDetail(var item)
    signal contextMenuRequested(var item, real x, real y)

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        TopBar {
            Layout.fillWidth: true
            title: Theme.tr("nav.history")
            subtitle: Browse.historyModel.count + " itens"
            pageKey: "history"
            onRefreshRequested: Browse.reloadHistory()
        }

        GalleryGridView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            model: Browse.historyModel
            pageKey: "history"
            onRefresh: Browse.reloadHistory()
            onOpenDetail: function(item) { view.openDetail(item) }
            onContextMenuRequested: function(item, x, y) { view.contextMenuRequested(item, x, y) }
        }
    }
}
