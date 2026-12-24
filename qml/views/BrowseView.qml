import QtQuick
import QtQuick.Layouts
import "../theme"
import "../components"
import "../components/ui"

Item {
    id: view
    property string feedKind: "home" // home, popular, ranklist, favorites, watched
    signal openDetail(var item, bool fromWatched)
    signal contextMenuRequested(var item, real x, real y, bool fromWatched)
    signal openFilterDialog(string mode, var cfg)
    signal openWatchedProgress()

    readonly property var feedModel: {
        if (feedKind === "popular") return Browse.popularModel
        if (feedKind === "ranklist") return Browse.ranklistModel
        if (feedKind === "favorites") return Browse.favoritesModel
        if (feedKind === "watched") return Browse.watchedModel
        return Browse.homeModel
    }
    readonly property bool isLoading: {
        if (feedKind === "popular") return Browse.popularLoading
        if (feedKind === "ranklist") return Browse.ranklistLoading
        if (feedKind === "favorites") return Browse.favoritesLoading
        if (feedKind === "watched") return Browse.watchedLoading
        return Browse.homeLoading
    }
    readonly property string errorStr: {
        if (feedKind === "popular") return Browse.popularError
        if (feedKind === "ranklist") return Browse.ranklistError
        if (feedKind === "favorites") return Browse.favoritesError
        if (feedKind === "watched") return Browse.watchedError
        return Browse.homeError
    }
    readonly property string titleText: {
        if (feedKind === "popular") return Theme.tr("nav.popular")
        if (feedKind === "ranklist") return Theme.tr("nav.ranklist")
        if (feedKind === "favorites") return Theme.tr("nav.favorites")
        if (feedKind === "watched") return Theme.tr("nav.watched")
        return Settings.ehSite === "EX" ? "ExHentai" : "E-Hentai"
    }

    function refresh() {
        if (feedKind === "popular") Browse.loadPopular()
        else if (feedKind === "ranklist") Browse.loadRanklist(true)
        else if (feedKind === "favorites") Browse.loadFavorites(true)
        else if (feedKind === "watched") Browse.loadWatched(true)
        else Browse.loadHome(true)
    }

    function loadMore() {
        if (feedKind === "ranklist") Browse.loadRanklist(false)
        else if (feedKind === "favorites" && Browse.favoriteMode === "eh") Browse.loadFavorites(false)
        else if (feedKind === "watched") Browse.loadWatched(false)
        else if (feedKind === "home") Browse.loadHome(false)
    }

    property bool favSortToggle: false

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        TopBar {
            id: browseTopBar
            Layout.fillWidth: true
            title: view.titleText
            pageKey: view.feedKind
            loading: view.isLoading
            showFilterButton: view.feedKind === "home" || view.feedKind === "popular" || view.feedKind === "ranklist"
            onRefreshRequested: view.refresh()
            onFilterRequested: {
                if (view.feedKind === "popular") view.openFilterDialog("client", Browse.popularClientFilter)
                else if (view.feedKind === "ranklist") view.openFilterDialog("client", Browse.ranklistClientFilter)
                else view.openFilterDialog("eh", Browse.homeSearchConfig)
            }

            // Ranklist period switcher
            RowLayout {
                visible: view.feedKind === "ranklist"
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                spacing: browseTopBar.width < 740 ? 4 : 5
                clip: true
                Repeater {
                    model: [
                        { tl: 15, label: "Hoje" },
                        { tl: 13, label: "Mês" },
                        { tl: 12, label: "Ano" },
                        { tl: 11, label: "Geral" }
                    ]
                    delegate: AppChip {
                        compact: true
                        text: modelData.label
                        active: Browse.ranklistTl === modelData.tl
                        onClicked: Browse.ranklistTl = modelData.tl
                    }
                }
                Item { Layout.fillWidth: true; Layout.minimumWidth: 0 }
            }

            // Favorites mode + slot switcher (RowLayout so AppSelect shrinks cleanly on narrow/50%-tiling)
            RowLayout {
                visible: view.feedKind === "favorites"
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                spacing: browseTopBar.width < 760 ? 4 : 6
                clip: true

                Repeater {
                    model: [
                        { id: "eh", label: "E-Hentai" },
                        { id: "local", label: "Locais" }
                    ]
                    delegate: AppChip {
                        compact: true
                        text: modelData.label
                        active: Browse.favoriteMode === modelData.id
                        onClicked: Browse.favoriteMode = modelData.id
                    }
                }

                AppSelect {
                    visible: Browse.favoriteMode === "eh"
                    compact: true
                    Layout.fillWidth: true
                    Layout.preferredWidth: 164
                    Layout.minimumWidth: 88
                    Layout.maximumWidth: 180
                    model: ["Todos os slots"].concat(Settings.favoriteNames)
                    currentIndex: Browse.favoriteSlot + 1
                    onActivated: function(idx) { Browse.favoriteSlot = idx - 1 }
                }

                AppButton {
                    visible: Browse.favoriteMode === "eh"
                    compact: true
                    iconName: "sort"
                    text: browseTopBar.width < 760 ? "" : "Ordem"
                    tooltip: "Alternar ordenação dos favoritos"
                    onClicked: {
                        view.favSortToggle = !view.favSortToggle
                        Browse.setFavoriteSortOrder(view.favSortToggle ? "fs_p" : "fs_f")
                    }
                }

                Item { Layout.fillWidth: true; Layout.minimumWidth: 0 }
            }

            // Watched progress quick button
            AppChip {
                visible: view.feedKind === "watched"
                compact: true
                iconName: "bookmark"
                Layout.maximumWidth: Math.max(120, browseTopBar.width - 340)
                text: browseTopBar.width < 740
                      ? (WatchedProgress.seenCount + " · " + WatchedProgress.bookmarks.length)
                      : (WatchedProgress.seenCount + " vistos · " + WatchedProgress.bookmarks.length + " marcadores")
                onClicked: view.openWatchedProgress()
            }
        }

        GalleryGridView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            model: view.feedModel
            pageKey: view.feedKind
            loading: view.isLoading
            errorText: view.errorStr
            fromWatched: view.feedKind === "watched"
            onRefresh: view.refresh()
            onLoadMore: view.loadMore()
            onOpenDetail: function(item) { view.openDetail(item, view.feedKind === "watched") }
            onContextMenuRequested: function(item, x, y) { view.contextMenuRequested(item, x, y, view.feedKind === "watched") }
        }
    }
}
