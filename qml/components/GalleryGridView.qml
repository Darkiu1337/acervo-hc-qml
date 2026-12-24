import QtQuick
import QtQuick.Controls
import "../theme"
import "ui"

Rectangle {
    id: root
    property var model: null
    property string pageKey: ""
    property bool loading: false
    property string errorText: ""
    property bool fromWatched: false
    signal loadMore()
    signal refresh()
    signal openDetail(var item)
    signal contextMenuRequested(var item, real x, real y)

    color: Theme.bgCanvas
    clip: true

    readonly property string listMode: (pageKey && Settings.pageListModes[pageKey])
                                       ? Settings.pageListModes[pageKey]
                                       : Settings.listMode
    readonly property bool isList: listMode === "listDetailed" || listMode === "listCompact"
    readonly property bool isDetailedGrid: listMode === "gridDetailed"
    readonly property int itemCount: model ? model.count : 0

    function scrollToTop() {
        if (isList) listView.contentY = 0
        else gridView.contentY = 0
    }

    function checkLoadMore() {
        if (root.loading || root.itemCount <= 0 || root.errorText.length > 0) return
        if (root.isList) {
            if (listView.contentHeight > 0 && (listView.contentY + listView.height) >= (listView.contentHeight - 500)) {
                root.loadMore()
            }
        } else {
            if (gridView.contentHeight > 0 && (gridView.contentY + gridView.height) >= (gridView.contentHeight - gridView.cellHeight * 2.2)) {
                root.loadMore()
            }
        }
    }

    onLoadingChanged: {
        if (!root.loading) loadMoreDebounce.restart()
    }

    Timer {
        id: loadMoreDebounce
        interval: 120
        onTriggered: root.checkLoadMore()
    }

    // Responsive Poster GridView with dedicated non-overlapping scrollbar gutter
    GridView {
        id: gridView
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: gridScroll.left
        anchors.leftMargin: 12
        anchors.rightMargin: 0
        topMargin: 10
        bottomMargin: 20
        visible: !root.isList
        model: root.isList ? null : root.model
        clip: true
        pixelAligned: true
        cacheBuffer: 1000
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: gridScroll

        readonly property int targetColWidth: root.isDetailedGrid ? 216 : 192
        readonly property int maxFittingCols: Math.max(1, Math.floor(Math.max(164, width) / 164))
        readonly property int cols: Settings.gridColumnCount > 0
                                    ? Math.min(Settings.gridColumnCount, maxFittingCols)
                                    : Math.max(1, Math.floor(Math.max(164, width) / targetColWidth))
        cellWidth: Math.floor(width / cols)
        // Strict 2:3 cover height + exact footer height + margins
        cellHeight: Math.floor((cellWidth - 12) * 1.42) + (root.isDetailedGrid ? 116 : 88)

        delegate: GalleryCardGrid {
            width: gridView.cellWidth
            height: gridView.cellHeight
            titleText: model.title || ""
            coverUrl: model.coverUrl || ""
            sourceName: model.source || "eh"
            categoryText: model.category || ""
            languageText: model.language || ""
            uploaderText: model.uploader || ""
            pageCount: model.pageCount || 0
            ratingValue: model.rating || 0
            hasRated: Boolean(model.hasRated)
            isFavorite: Boolean(model.isFavorite)
            favoriteTagIndex: model.favoriteTagIndex !== undefined ? model.favoriteTagIndex : -1
            isDownloaded: Boolean(model.isDownloaded)
            isExpunged: Boolean(model.isExpunged)
            isWatchedSeen: Boolean(model.isWatchedSeen)
            readProgress: model.readProgress || 0
            nhentaiFavorites: model.nhentaiFavorites || 0
            tagsList: root.isDetailedGrid ? (model.tags || []) : []
            detailed: root.isDetailedGrid
            fromWatched: root.fromWatched
            onOpenDetail: root.openDetail(model.rawMap)
            onContextMenuRequested: function(x, y) { root.contextMenuRequested(model.rawMap, x, y) }
            onToggleAlreadyReadRequested: Browse.toggleAlreadyRead(model.rawMap)
        }

        onContentYChanged: {
            if (!root.loading && contentHeight > 0 && (contentY + height) > (contentHeight - cellHeight * 2.2)) {
                root.loadMore()
            }
            if (root.fromWatched) watchedDebounce.restart()
        }
        onContentHeightChanged: loadMoreDebounce.restart()
        onHeightChanged: loadMoreDebounce.restart()
    }

    AppScrollBar {
        id: gridScroll
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        anchors.rightMargin: 2
        policy: root.isList ? ScrollBar.AlwaysOff : ScrollBar.AsNeeded
    }

    // Dense ListView with dedicated non-overlapping scrollbar gutter
    ListView {
        id: listView
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: listScroll.left
        topMargin: 8
        bottomMargin: 20
        visible: root.isList
        model: root.isList ? root.model : null
        clip: true
        pixelAligned: true
        cacheBuffer: 900
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: listScroll

        delegate: GalleryCardList {
            width: listView.width
            titleText: model.title || ""
            coverUrl: model.coverUrl || ""
            sourceName: model.source || "eh"
            categoryText: model.category || ""
            languageText: model.language || ""
            uploaderText: model.uploader || ""
            publishTimeText: model.publishTime || ""
            pageCount: model.pageCount || 0
            ratingValue: model.rating || 0
            hasRated: Boolean(model.hasRated)
            isFavorite: Boolean(model.isFavorite)
            favoriteTagIndex: model.favoriteTagIndex !== undefined ? model.favoriteTagIndex : -1
            isDownloaded: Boolean(model.isDownloaded)
            isExpunged: Boolean(model.isExpunged)
            isWatchedSeen: Boolean(model.isWatchedSeen)
            readProgress: model.readProgress || 0
            tagsList: model.tags || []
            fromWatched: root.fromWatched
            onOpenDetail: root.openDetail(model.rawMap)
            onContextMenuRequested: function(x, y) { root.contextMenuRequested(model.rawMap, x, y) }
        }

        onContentYChanged: {
            if (!root.loading && contentHeight > 0 && (contentY + height) > (contentHeight - 500)) {
                root.loadMore()
            }
            if (root.fromWatched) watchedDebounce.restart()
        }
        onContentHeightChanged: loadMoreDebounce.restart()
        onHeightChanged: loadMoreDebounce.restart()
    }

    AppScrollBar {
        id: listScroll
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        anchors.rightMargin: 2
        policy: root.isList ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff
    }

    Timer {
        id: watchedDebounce
        interval: 650
        onTriggered: {
            if (!root.fromWatched || !root.model) return
            var firstVisible = root.isList
                               ? listView.indexAt(10, listView.contentY + 20)
                               : gridView.indexAt(20, gridView.contentY + 20)
            if (firstVisible > 0) {
                var passed = []
                for (var i = 0; i < firstVisible && i < root.model.count; ++i) {
                    var idx = root.model.index(i, 0)
                    passed.push(root.model.data(idx, Qt.UserRole + 1))
                }
                if (passed.length > 0) Browse.markWatchedVisibleSeen(passed)
            }
        }
    }

    // Subtle return-to-top button
    AppButton {
        visible: (root.isList ? listView.contentY : gridView.contentY) > 650
        anchors.right: root.isList ? listScroll.left : gridScroll.left
        anchors.bottom: parent.bottom
        anchors.margins: 16
        iconName: "arrow-up"
        tooltip: "Voltar ao topo"
        variant: "secondary"
        onClicked: root.scrollToTop()
    }

    // Loading / Error / Empty states
    Column {
        anchors.centerIn: parent
        spacing: 12
        visible: root.itemCount === 0

        AppIcon {
            anchors.horizontalCenter: parent.horizontalCenter
            name: root.loading ? "refresh" : (root.errorText.length > 0 ? "close" : "book-open")
            size: 28
            color: root.loading ? Theme.accent : (root.errorText.length > 0 ? Theme.red : Theme.muted)
            RotationAnimation on rotation {
                running: root.loading
                from: 0; to: 360; duration: 1000; loops: Animation.Infinite
            }
        }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: root.loading
                  ? Theme.tr("status.loading")
                  : (root.errorText.length > 0 ? root.errorText : Theme.tr("empty.noResults"))
            color: root.errorText.length > 0 ? Theme.red : Theme.fgMuted
            font.family: Theme.fontSans
            font.pixelSize: 13
            wrapMode: Text.WordWrap
            width: Math.min(440, root.width - 48)
            horizontalAlignment: Text.AlignHCenter
        }

        AppButton {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: !root.loading && root.errorText.length > 0
            text: Theme.tr("action.refresh")
            iconName: "refresh"
            variant: "accent-subtle"
            onClicked: root.refresh()
        }
    }
}
