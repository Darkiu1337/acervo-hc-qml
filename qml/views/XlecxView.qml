import QtQuick
import QtQuick.Layouts
import "../theme"
import "../components"
import "../components/ui"

Item {
    id: view
    signal openDetail(var item)
    signal contextMenuRequested(var item, real x, real y)
    signal openXlecxFilter()
    signal openAccount()

    readonly property bool hasActiveFilter: (Browse.xlecxFilter.categoryId || 0) > 0
                                            || (Browse.xlecxFilter.artist || "").length > 0
                                            || (Browse.xlecxFilter.parody || "").length > 0
                                            || (Browse.xlecxFilter.group || "").length > 0
                                            || (Browse.xlecxFilter.includeTags || []).length > 0
                                            || (Browse.xlecxFilter.excludeTags || []).length > 0

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        TopBar {
            Layout.fillWidth: true
            title: "Xlecx"
            subtitle: "xlecx.one"
            pageKey: "xlecx"
            loading: Browse.xlecxLoading
            showFilterButton: true
            filterActive: view.hasActiveFilter
            onRefreshRequested: Browse.loadXlecx(true)
            onFilterRequested: view.openXlecxFilter()

            AppInput {
                id: xSearch
                compact: true
                Layout.fillWidth: true
                Layout.maximumWidth: 260
                Layout.minimumWidth: 90
                leadingIcon: "search"
                placeholderText: "Buscar no xlecx.one..."
                onAccepted: Browse.searchXlecx(text)
            }

            AppChip {
                compact: true
                iconName: "user"
                dotColor: Cookies.xlecxLoggedIn ? Theme.green : Theme.muted
                text: Cookies.xlecxLoggedIn ? (Cookies.xlecxUserName || "Conectado") : "Conta"
                active: Cookies.xlecxLoggedIn
                onClicked: view.openAccount()
            }
        }

        // 5 Listing sort chips
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 42
            color: Theme.bgCanvas
            Rectangle { anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.right: parent.right; height: 1; color: Theme.borderSubtle }

            Flickable {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                contentWidth: xSortRow.implicitWidth
                clip: true
                boundsBehavior: Flickable.StopAtBounds

                Row {
                    id: xSortRow
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 6

                    Repeater {
                        model: [
                            { key: "date", label: "Recentes" },
                            { key: "editdate", label: "Atualizados" },
                            { key: "rating", label: "Melhor avaliados" },
                            { key: "news_read", label: "Mais vistos" },
                            { key: "comm_num", label: "Mais comentados" }
                        ]
                        delegate: AppChip {
                            compact: true
                            text: modelData.label
                            active: (Browse.xlecxFilter.sort || "date") === modelData.key && (Browse.xlecxFilter.keyword || "") === ""
                            onClicked: { xSearch.text = ""; Browse.setXlecxSort(modelData.key) }
                        }
                    }
                }
            }
        }

        GalleryGridView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            model: Browse.xlecxModel
            pageKey: "xlecx"
            loading: Browse.xlecxLoading
            errorText: Browse.xlecxError
            onRefresh: Browse.loadXlecx(true)
            onLoadMore: Browse.loadXlecx(false)
            onOpenDetail: function(item) { view.openDetail(item) }
            onContextMenuRequested: function(item, x, y) { view.contextMenuRequested(item, x, y) }
        }
    }
}
