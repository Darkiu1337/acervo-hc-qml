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
            title: "nhentai"
            subtitle: "API v2"
            pageKey: "nhentai"
            loading: Browse.nhentaiLoading
            onRefreshRequested: Browse.loadNHentai(true)

            AppInput {
                id: nhSearch
                compact: true
                Layout.fillWidth: true
                Layout.maximumWidth: 310
                Layout.minimumWidth: 90
                leadingIcon: "search"
                text: Browse.nhentaiQuery
                placeholderText: "Buscar tags, título ou #código (ex: #699178)..."
                onAccepted: Browse.submitNHentaiSearch(text)
            }
        }

        // Sort + Language filter strip
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 42
            color: Theme.bgCanvas
            Rectangle { anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.right: parent.right; height: 1; color: Theme.borderSubtle }

            Flickable {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                contentWidth: nhStripRow.implicitWidth
                clip: true
                boundsBehavior: Flickable.StopAtBounds

                Row {
                    id: nhStripRow
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 10

                    Row {
                        spacing: 5
                        Repeater {
                            model: [
                                { id: "date", label: "Recentes" },
                                { id: "popular-today", label: "Popular Hoje" },
                                { id: "popular-week", label: "Semana" },
                                { id: "popular", label: "Geral" }
                            ]
                            delegate: AppChip {
                                compact: true
                                text: modelData.label
                                active: Browse.nhentaiSort === modelData.id
                                onClicked: Browse.nhentaiSort = modelData.id
                            }
                        }
                    }

                    Rectangle { width: 1; height: 18; color: Theme.borderNormal; anchors.verticalCenter: parent.verticalCenter }

                    Row {
                        spacing: 5
                        Repeater {
                            model: [
                                { id: "all", label: "Todos" },
                                { id: "english", label: "EN" },
                                { id: "japanese", label: "JP" },
                                { id: "chinese", label: "ZH" }
                            ]
                            delegate: AppChip {
                                compact: true
                                text: modelData.label
                                active: Browse.nhentaiLanguage === modelData.id
                                onClicked: Browse.nhentaiLanguage = modelData.id
                            }
                        }
                    }
                }
            }
        }

        GalleryGridView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            model: Browse.nhentaiModel
            pageKey: "nhentai"
            loading: Browse.nhentaiLoading
            errorText: Browse.nhentaiError
            onRefresh: Browse.loadNHentai(true)
            onLoadMore: Browse.loadNHentai(false)
            onOpenDetail: function(item) { view.openDetail(item) }
            onContextMenuRequested: function(item, x, y) { view.contextMenuRequested(item, x, y) }
        }
    }
}
