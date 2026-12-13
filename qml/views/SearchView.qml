import QtQuick
import QtQuick.Layouts
import "../theme"
import "../components"
import "../components/ui"

Item {
    id: searchView
    signal openDetail(var item)
    signal contextMenuRequested(var item, real x, real y)
    signal openFilterDialog(var cfg)

    property var suggestions: []
    property bool showSuggestions: false

    function focusSearchInput() {
        searchField.forceInputFocus()
        searchField.selectAll()
    }

    function submitCurrent() {
        showSuggestions = false
        var tab = Browse.searchTabs[Browse.activeSearchTab]
        var cfg = tab ? tab.config : {}
        Browse.runSearch(searchField.text, cfg, true)
    }

    Connections {
        target: Browse
        function onSearchTabsChanged() {
            var tab = Browse.searchTabs[Browse.activeSearchTab]
            if (tab && searchField.text !== tab.keyword) {
                searchField.text = tab.keyword || ""
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Multi-tab desktop strip
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 38
            color: Theme.bgDeep
            Rectangle { anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.right: parent.right; height: 1; color: Theme.borderSubtle }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                spacing: 6

                Flickable {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    contentWidth: tabRow.implicitWidth
                    clip: true

                    Row {
                        id: tabRow
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 5

                        Repeater {
                            model: Browse.searchTabs
                            delegate: Rectangle {
                                readonly property bool active: index === Browse.activeSearchTab
                                height: 28
                                width: Math.min(210, Math.max(106, tLbl.implicitWidth + 42))
                                radius: Theme.rSm
                                color: active ? Theme.bgToolbar : (tMa.containsMouse ? Theme.hoverFill : "transparent")
                                border.width: 1
                                border.color: active ? Theme.accentBorder : Theme.borderSubtle

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 10
                                    anchors.rightMargin: 6
                                    spacing: 6

                                    AppIcon { name: "search"; size: 12; color: active ? Theme.accent : Theme.fgMuted }

                                    Text {
                                        id: tLbl
                                        text: modelData.title || "Busca"
                                        color: active ? Theme.fgBright : Theme.fgMuted
                                        font.pixelSize: 12
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }

                                    Rectangle {
                                        visible: Browse.searchTabs.length > 1
                                        width: 18; height: 18; radius: Theme.rXs
                                        color: xMa.containsMouse ? Theme.hoverFill : "transparent"
                                        AppIcon { anchors.centerIn: parent; name: "close"; size: 10; color: Theme.muted }
                                        MouseArea {
                                            id: xMa
                                            anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                                            onClicked: Browse.closeSearchTab(index)
                                        }
                                    }
                                }

                                MouseArea {
                                    id: tMa
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    z: -1
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        Browse.activeSearchTab = index
                                        searchField.text = modelData.keyword || ""
                                    }
                                }
                            }
                        }
                    }
                }

                AppButton {
                    compact: true
                    variant: "ghost"
                    iconName: "plus"
                    onClicked: { Browse.newSearchTab(); searchField.text = ""; searchField.forceInputFocus() }
                }
            }
        }

        // Search input bar
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 52
            color: Theme.bgToolbar
            Rectangle { anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.right: parent.right; height: 1; color: Theme.borderSubtle }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 14
                anchors.rightMargin: 14
                spacing: 8

                AppInput {
                    id: searchField
                    Layout.fillWidth: true
                    leadingIcon: "search"
                    placeholderText: "Buscar no E-Hentai/ExHentai por tags, título ou colar URL de galeria..."
                    onTextChanged: {
                        if (text.trim().length >= 2) {
                            searchView.suggestions = TagTranslation.autocomplete(text, 12)
                            searchView.showSuggestions = searchView.suggestions.length > 0
                        } else {
                            searchView.suggestions = []
                            searchView.showSuggestions = false
                        }
                    }
                    onAccepted: searchView.submitCurrent()
                }

                AppButton {
                    variant: "primary"
                    text: "Buscar"
                    onClicked: searchView.submitCurrent()
                }

                AppButton {
                    variant: "secondary"
                    iconName: "filter"
                    text: Theme.tr("action.filter")
                    onClicked: {
                        var tab = Browse.searchTabs[Browse.activeSearchTab]
                        searchView.openFilterDialog(tab ? tab.config : {})
                    }
                }

                Text {
                    visible: Browse.searchTotalText.length > 0
                    text: Browse.searchTotalText
                    color: Theme.fgMuted
                    font.family: Theme.fontMono
                    font.pixelSize: 11
                }
            }
        }

        // Quick Search & History (when results empty)
        Rectangle {
            visible: Browse.searchModel.count === 0 && (QuickSearch.quickSearches.length > 0 || QuickSearch.searchHistory.length > 0)
            Layout.fillWidth: true
            Layout.preferredHeight: qCol.implicitHeight + 28
            color: Theme.bgCanvas

            ColumnLayout {
                id: qCol
                anchors.fill: parent
                anchors.margins: 16
                spacing: 14

                ColumnLayout {
                    visible: QuickSearch.quickSearches.length > 0
                    Layout.fillWidth: true
                    spacing: 8
                    Text { text: "BUSCAS RÁPIDAS"; color: Theme.muted; font.family: Theme.fontMono; font.pixelSize: 10; font.letterSpacing: 1.0 }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 6
                        Repeater {
                            model: QuickSearch.quickSearches
                            delegate: AppChip {
                                compact: true
                                iconName: "bookmark"
                                text: modelData.name
                                onClicked: {
                                    searchField.text = modelData.config.keyword || ""
                                    Browse.runSearch(searchField.text, modelData.config, true)
                                }
                            }
                        }
                    }
                }

                ColumnLayout {
                    visible: QuickSearch.searchHistory.length > 0
                    Layout.fillWidth: true
                    spacing: 8
                    RowLayout {
                        Layout.fillWidth: true
                        Text { text: "HISTÓRICO DE BUSCA"; color: Theme.muted; font.family: Theme.fontMono; font.pixelSize: 10; font.letterSpacing: 1.0; Layout.fillWidth: true }
                        AppButton { compact: true; variant: "ghost"; text: "Limpar"; onClicked: QuickSearch.clearSearchHistory() }
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 6
                        Repeater {
                            model: QuickSearch.searchHistory.slice(0, 20)
                            delegate: AppChip {
                                compact: true
                                text: modelData
                                onClicked: { searchField.text = modelData; searchView.submitCurrent() }
                            }
                        }
                    }
                }
            }
        }

        GalleryGridView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            model: Browse.searchModel
            pageKey: "search"
            loading: Browse.searchLoading
            errorText: Browse.searchError
            onRefresh: searchView.submitCurrent()
            onLoadMore: Browse.loadMoreSearch()
            onOpenDetail: function(item) { searchView.openDetail(item) }
            onContextMenuRequested: function(item, x, y) { searchView.contextMenuRequested(item, x, y) }
        }
    }

    // Tag Autocomplete Popover
    Rectangle {
        visible: searchView.showSuggestions && searchView.suggestions.length > 0
        x: 14
        y: 88
        width: Math.min(540, parent.width - 28)
        height: Math.min(300, sugList.contentHeight + 10)
        z: 50
        radius: Theme.rMd
        color: Theme.bgElevated
        border.width: 1
        border.color: Theme.accentBorder

        ListView {
            id: sugList
            anchors.fill: parent
            anchors.margins: 5
            model: searchView.suggestions
            clip: true
            spacing: 2
            delegate: Rectangle {
                width: sugList.width
                height: 30
                radius: Theme.rXs
                color: sMa.containsMouse ? Theme.activeFill : "transparent"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10; anchors.rightMargin: 10
                    spacing: 8
                    Text { text: modelData.ns + ":" + modelData.key; color: Theme.fgBright; font.family: Theme.fontMono; font.pixelSize: 12 }
                    Text { visible: (modelData.translatedKey || "").length > 0; text: modelData.translatedKey; color: Theme.fgMuted; font.pixelSize: 11; Layout.fillWidth: true; elide: Text.ElideRight }
                    Text { visible: modelData.count > 0; text: String(modelData.count); color: Theme.muted; font.family: Theme.fontMono; font.pixelSize: 10 }
                }

                MouseArea {
                    id: sMa
                    anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        var parts = searchField.text.trim().split(/\s+/)
                        parts.pop()
                        parts.push(modelData.token)
                        searchField.text = parts.join(" ") + " "
                        searchView.showSuggestions = false
                        searchField.forceInputFocus()
                    }
                }
            }
        }
    }
}
