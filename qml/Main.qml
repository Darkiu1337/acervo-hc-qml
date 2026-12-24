import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "theme"
import "components"
import "components/ui"
import "views"

ApplicationWindow {
    id: win
    visible: true
    width: 1360
    height: 840
    minimumWidth: 900
    minimumHeight: 580
    title: "Acervo H&C"
    color: Theme.bgCanvas
    font.family: Theme.fontSans

    // Full dark Fusion palette matching live Omarchy theme (eliminates any raw light widgets/flashes)
    palette {
        window: Theme.bgCanvas
        windowText: Theme.fgBright
        base: Theme.bgInput
        alternateBase: Theme.bgCard
        toolTipBase: Theme.bgElevated
        toolTipText: Theme.fgBright
        text: Theme.fgBright
        button: Theme.bgCard
        buttonText: Theme.fgBright
        brightText: Theme.fgBright
        highlight: Theme.accent
        highlightedText: Theme.accentFg
        placeholderText: Theme.muted
        mid: Theme.borderNormal
        dark: Theme.bgDeep
        light: Theme.bgElevated
    }

    Component.onCompleted: {
        if (Settings.windowWidth >= minimumWidth) win.width = Settings.windowWidth
        if (Settings.windowHeight >= minimumHeight) win.height = Settings.windowHeight
        if (Settings.launchInFullScreen) win.visibility = Window.FullScreen
        else if (Settings.windowMaximized) win.visibility = Window.Maximized
    }

    Timer {
        id: saveWinTimer
        interval: 350
        onTriggered: {
            if (win.visibility === Window.Windowed) {
                Settings.windowWidth = win.width
                Settings.windowHeight = win.height
                Settings.windowMaximized = false
            } else if (win.visibility === Window.Maximized) {
                Settings.windowMaximized = true
            }
        }
    }
    onWidthChanged: saveWinTimer.restart()
    onHeightChanged: saveWinTimer.restart()
    onVisibilityChanged: saveWinTimer.restart()

    // Global Desktop Shortcuts (gated on !Security.locked && !Security.blurred)
    Shortcut {
        sequence: "F11"
        enabled: !Security.locked && !Security.blurred && !Reader.active
        onActivated: win.visibility = (win.visibility === Window.FullScreen ? Window.Windowed : Window.FullScreen)
    }
    Shortcut {
        sequence: "F5"
        enabled: !Security.locked && !Security.blurred && !Reader.active
        onActivated: Browse.refreshCurrentFeed(App.currentTab)
    }
    Shortcut {
        sequence: "Ctrl+R"
        enabled: !Security.locked && !Security.blurred && !Reader.active
        onActivated: Browse.refreshCurrentFeed(App.currentTab)
    }
    Shortcut {
        sequence: "Ctrl+F"
        enabled: !Security.locked && !Security.blurred && !Reader.active
        onActivated: {
            App.currentTab = "search"
            searchView.focusSearchInput()
        }
    }
    Shortcut {
        sequence: "Ctrl+T"
        enabled: !Security.locked && !Security.blurred && !Reader.active && App.currentTab === "search"
        onActivated: Browse.newSearchTab()
    }
    Shortcut {
        sequence: "Ctrl+,"
        enabled: !Security.locked && !Security.blurred && !Reader.active
        onActivated: App.currentTab = "settings"
    }
    Shortcut {
        sequence: "Escape"
        enabled: !Security.locked && !Security.blurred && !Reader.active && Detail.open && !accountDlg.open && !filterDlg.open && !xlecxFilterDlg.open && !favDlg.open && !archiveDlg.open && !watchedDlg.open
        onActivated: Detail.closeDetail()
    }

    Connections {
        target: App
        function onToastTriggered(msg, kind) {
            if (!Security.locked && !Security.blurred) {
                toastHost.push(msg, kind)
            }
        }
    }

    // Shared gallery card context menu
    ContextMenuPopup {
        id: cardMenu
        parent: Overlay.overlay
    }

    function openCardContextMenu(item, gx, gy, fromWatched) {
        var actions = [
            { label: "Abrir detalhes", icon: "book-open", callback: function() { Detail.openGallery(item, fromWatched) } },
            { label: item.isAlreadyRead ? Theme.tr("action.markUnread") : Theme.tr("action.alreadyRead"), icon: "check-circle", callback: function() { Browse.toggleAlreadyRead(item) } }
        ]
        if (item.source !== "eh") {
            actions.push({ label: item.isFavorite ? Theme.tr("action.unfavorite") : "Favorito local", icon: "heart", callback: function() { Browse.toggleLocalFavorite(item) } })
            actions.push({ label: Theme.tr("action.searchEh"), icon: "search", callback: function() {
                var clean = (item.title || "").replace(/\[[^\]]*\]|\([^\)]*\)/g, "").trim()
                if (clean) Browse.newSearchTab(clean)
            } })
        }
        if (fromWatched) {
            actions.push({ label: Theme.tr("action.addBookmark"), icon: "bookmark", callback: function() { Browse.bookmarkWatched(item) } })
        }
        actions.push({ separator: true })
        actions.push({ label: Theme.tr("action.copyUrl"), icon: "link", callback: function() { App.copyText(item.galleryUrl || "") } })
        actions.push({ label: Theme.tr("action.openBrowser"), icon: "external", callback: function() { App.openExternalUrl(item.galleryUrl || "") } })
        cardMenu.actions = actions
        cardMenu.openAt(gx, gy)
    }

    // Explicit opaque root backdrop (prevents Hyprland/Wayland compositor bleed)
    Rectangle {
        anchors.fill: parent
        color: Theme.bgCanvas
    }

    // =========================================================================
    // MAIN WORKSPACE: Collapsible NavRail + Deterministic Master-Detail Canvas
    // =========================================================================
    RowLayout {
        anchors.fill: parent
        spacing: 0

        NavRail {
            id: navRail
            Layout.fillHeight: true
            onOpenAccountDialog: accountDlg.open = true
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // Clipboard gallery URL banner
            Rectangle {
                visible: App.clipboardUrlPrompt.length > 0
                Layout.fillWidth: true
                Layout.preferredHeight: 38
                color: Theme.accentSubtle
                Rectangle { anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.right: parent.right; height: 1; color: Theme.accentBorder }

                RowLayout {
                    anchors.fill: parent; anchors.leftMargin: 16; anchors.rightMargin: 12; spacing: 10
                    AppIcon { name: "link"; size: 14; color: Theme.accent }
                    Text {
                        text: "Link detectado: " + App.clipboardUrlPrompt
                        color: Theme.fgBright
                        font.family: Theme.fontMono
                        font.pixelSize: 11
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                    AppButton { compact: true; variant: "primary"; text: "Abrir"; onClicked: { App.openGalleryUrl(App.clipboardUrlPrompt); App.dismissClipboardPrompt() } }
                    AppButton { compact: true; variant: "ghost"; iconName: "close"; onClicked: App.dismissClipboardPrompt() }
                }
            }

            // Deterministic Master-Detail Container (NO broken SplitView!)
            Item {
                id: workspaceContainer
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true

                // LEFT / FULL-WIDTH MAIN CANVAS
                Item {
                    id: mainCanvas
                    anchors.left: parent.left
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    anchors.right: Detail.open ? splitterHandle.left : parent.right
                    clip: true

                    BrowseView {
                        anchors.fill: parent
                        visible: App.currentTab === "home"
                        feedKind: "home"
                        onOpenDetail: function(item, w) { Detail.openGallery(item, w) }
                        onContextMenuRequested: function(item, x, y, w) { win.openCardContextMenu(item, x, y, w) }
                        onOpenFilterDialog: function(mode, cfg) { filterDlg.targetFeed = "home"; filterDlg.openWith(mode, cfg) }
                    }

                    SearchView {
                        id: searchView
                        anchors.fill: parent
                        visible: App.currentTab === "search"
                        onOpenDetail: function(item) { Detail.openGallery(item, false) }
                        onContextMenuRequested: function(item, x, y) { win.openCardContextMenu(item, x, y, false) }
                        onOpenFilterDialog: function(cfg) { filterDlg.targetFeed = "search"; filterDlg.openWith("eh", cfg) }
                    }

                    BrowseView {
                        anchors.fill: parent
                        visible: App.currentTab === "popular"
                        feedKind: "popular"
                        onOpenDetail: function(item, w) { Detail.openGallery(item, w) }
                        onContextMenuRequested: function(item, x, y, w) { win.openCardContextMenu(item, x, y, w) }
                        onOpenFilterDialog: function(mode, cfg) { filterDlg.targetFeed = "popular"; filterDlg.openWith(mode, cfg) }
                    }

                    BrowseView {
                        anchors.fill: parent
                        visible: App.currentTab === "ranklist"
                        feedKind: "ranklist"
                        onOpenDetail: function(item, w) { Detail.openGallery(item, w) }
                        onContextMenuRequested: function(item, x, y, w) { win.openCardContextMenu(item, x, y, w) }
                        onOpenFilterDialog: function(mode, cfg) { filterDlg.targetFeed = "ranklist"; filterDlg.openWith(mode, cfg) }
                    }

                    BrowseView {
                        anchors.fill: parent
                        visible: App.currentTab === "favorites"
                        feedKind: "favorites"
                        onOpenDetail: function(item, w) { Detail.openGallery(item, w) }
                        onContextMenuRequested: function(item, x, y, w) { win.openCardContextMenu(item, x, y, w) }
                    }

                    BrowseView {
                        anchors.fill: parent
                        visible: App.currentTab === "watched"
                        feedKind: "watched"
                        onOpenDetail: function(item, w) { Detail.openGallery(item, w) }
                        onContextMenuRequested: function(item, x, y, w) { win.openCardContextMenu(item, x, y, w) }
                        onOpenWatchedProgress: watchedDlg.open = true
                    }

                    XlecxView {
                        anchors.fill: parent
                        visible: App.currentTab === "xlecx"
                        onOpenDetail: function(item) { Detail.openGallery(item, false) }
                        onContextMenuRequested: function(item, x, y) { win.openCardContextMenu(item, x, y, false) }
                        onOpenXlecxFilter: xlecxFilterDlg.openWith(Browse.xlecxFilter)
                        onOpenAccount: { accountDlg.tabIndex = 1; accountDlg.open = true }
                    }

                    NHentaiView {
                        anchors.fill: parent
                        visible: App.currentTab === "nhentai"
                        onOpenDetail: function(item) { Detail.openGallery(item, false) }
                        onContextMenuRequested: function(item, x, y) { win.openCardContextMenu(item, x, y, false) }
                    }

                    Loader {
                        id: downloadLoader
                        anchors.fill: parent
                        property bool visited: false
                        visible: App.currentTab === "downloads"
                        onVisibleChanged: if (visible) visited = true
                        active: visited || visible
                        sourceComponent: DownloadView {}
                    }

                    Loader {
                        id: historyLoader
                        anchors.fill: parent
                        property bool visited: false
                        visible: App.currentTab === "history"
                        onVisibleChanged: if (visible) visited = true
                        active: visited || visible
                        sourceComponent: HistoryView {
                            onOpenDetail: function(item) { Detail.openGallery(item, false) }
                            onContextMenuRequested: function(item, x, y) { win.openCardContextMenu(item, x, y, false) }
                        }
                    }

                    Loader {
                        id: alreadyReadLoader
                        anchors.fill: parent
                        property bool visited: false
                        visible: App.currentTab === "alreadyRead"
                        onVisibleChanged: if (visible) visited = true
                        active: visited || visible
                        sourceComponent: AlreadyReadView {
                            onOpenDetail: function(item) { Detail.openGallery(item, false) }
                            onContextMenuRequested: function(item, x, y) { win.openCardContextMenu(item, x, y, false) }
                        }
                    }

                    Loader {
                        id: settingsLoader
                        anchors.fill: parent
                        property bool visited: false
                        visible: App.currentTab === "settings"
                        onVisibleChanged: if (visible) visited = true
                        active: visited || visible
                        sourceComponent: SettingsView {
                            objectName: "settingsView"
                            onOpenAccountDialog: accountDlg.open = true
                        }
                    }
                }

                // Crisp interactive resize handle
                Rectangle {
                    id: splitterHandle
                    visible: Detail.open
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    anchors.right: detailPanel.left
                    width: 5
                    color: splitMa.containsMouse || splitMa.pressed ? Theme.accent : Theme.bgRail
                    z: 6

                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        width: 1
                        color: splitMa.containsMouse || splitMa.pressed ? Theme.accent : Theme.borderSubtle
                    }

                    MouseArea {
                        id: splitMa
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.SplitHCursor
                        property real startX: 0
                        property real startRatio: 0.42
                        onPressed: function(m) {
                            startX = mapToItem(workspaceContainer, m.x, 0).x
                            startRatio = Settings.detailSplitRatio
                        }
                        onPositionChanged: function(m) {
                            if (!pressed || workspaceContainer.width <= 0) return
                            var curX = mapToItem(workspaceContainer, m.x, 0).x
                            var deltaRatio = (startX - curX) / workspaceContainer.width
                            Settings.detailSplitRatio = Math.max(0.28, Math.min(0.60, startRatio + deltaRatio))
                        }
                    }
                }

                // RIGHT DETAIL INSPECTOR PANEL
                DetailPanel {
                    id: detailPanel
                    visible: Detail.open
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    anchors.right: parent.right
                    width: Math.max(400, Math.min(workspaceContainer.width - 360, Math.round(workspaceContainer.width * Settings.detailSplitRatio)))
                    onOpenFavoriteDialog: favDlg.openPicker()
                    onOpenArchiveDialog: archiveDlg.openArchive()
                    onOpenTorrentsDialog: archiveDlg.openTorrents()
                }
            }
        }
    }

    // Modal Dialogs
    SearchFilterDialog {
        id: filterDlg
        objectName: "filterDlg"
        property string targetFeed: "home"
        onApplied: function(cfg) {
            if (targetFeed === "popular") Browse.setPopularClientFilter(cfg)
            else if (targetFeed === "ranklist") Browse.setRanklistClientFilter(cfg)
            else if (targetFeed === "search") Browse.runSearch(cfg.keyword || "", cfg, true)
            else Browse.setHomeSearchConfig(cfg)
        }
    }

    XlecxFilterDialog { id: xlecxFilterDlg }
    FavoriteDialog { id: favDlg }
    ArchiveTorrentDialog { id: archiveDlg }
    AccountDialog { id: accountDlg; objectName: "accountDlg" }
    WatchedProgressView { id: watchedDlg }

    // Full-screen Hardware-Accelerated Reader (lazy-loaded on first open)
    Loader {
        id: readerLoader
        anchors.fill: parent
        z: 120
        property bool openedOnce: false
        visible: Reader.active
        active: openedOnce || Reader.active
        onActiveChanged: if (active) openedOnce = true
        sourceComponent: ReaderView {
            id: readerView
            objectName: "readerView"
            isFullscreen: win.visibility === Window.FullScreen
            onToggleFullscreenRequested: win.visibility = (win.visibility === Window.FullScreen ? Window.Windowed : Window.FullScreen)
        }
    }

    // Security / Privacy Lock Overlay
    LockOverlay { id: lockOverlay }

    // Toast Notifications
    ToastHost { id: toastHost }
}
