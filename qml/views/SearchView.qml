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
    property int selectedIndex: 0
    property bool userNavigated: false
    property bool applyingSuggestion: false
    property bool showSyntaxGuide: false

    readonly property var activeSuggestion: (showSuggestions && selectedIndex >= 0 && selectedIndex < suggestions.length)
                                            ? suggestions[selectedIndex]
                                            : null

    function clearSuggestions() {
        acDebounceTimer.stop()
        suggestions = []
        showSuggestions = false
        selectedIndex = 0
        userNavigated = false
    }

    function refreshSuggestions(immediate) {
        if (applyingSuggestion) return
        var txt = searchField.text || ""
        var pos = searchField.cursorPosition
        if (txt.length >= 1 && pos >= 1) {
            if (TagTranslation.tagCount === 0 || TagTranslation.tagCountIndex === 0) {
                TagTranslation.autoEnsureDatabase()
            }
            if (immediate) {
                acDebounceTimer.stop()
                TagTranslation.requestAutocomplete(txt, 12, pos, "search")
            } else {
                acDebounceTimer.restart()
            }
        } else {
            clearSuggestions()
        }
    }

    Timer {
        id: acDebounceTimer
        interval: 120
        onTriggered: {
            if (searchView.applyingSuggestion) return
            var txt = searchField.text || ""
            var pos = searchField.cursorPosition
            if (txt.length >= 1 && pos >= 1) {
                TagTranslation.requestAutocomplete(txt, 12, pos, "search")
            }
        }
    }

    Connections {
        target: TagTranslation
        function onAutocompleteReady(tag, query, cursorPos, list) {
            if (tag !== "search" || searchView.applyingSuggestion) return
            if (query !== (searchField.text || "") || cursorPos !== searchField.cursorPosition) return
            searchView.suggestions = list
            searchView.selectedIndex = 0
            searchView.userNavigated = false
            searchView.showSuggestions = list.length > 0
            if (searchView.showSuggestions) searchView.showSyntaxGuide = false
        }
        function onStatusChanged() {
            if (searchField.inputActiveFocus && (searchField.text || "").length >= 1 && !searchView.applyingSuggestion) {
                searchView.refreshSuggestions(false)
            }
        }
    }

    function applySuggestion(item) {
        if (!item) return
        blurTimer.stop()
        applyingSuggestion = true
        var txt = searchField.text || ""
        var startIdx = (item.replaceStart !== undefined && item.replaceStart >= 0) ? item.replaceStart : txt.length
        var endIdx = (item.replaceEnd !== undefined && item.replaceEnd >= startIdx) ? item.replaceEnd : txt.length
        var before = txt.slice(0, startIdx)
        var after = txt.slice(endIdx)
        var isNs = Boolean(item.isNamespace)
        var suffix = (!isNs && (after.length === 0 || after[0] !== " ")) ? " " : ""
        var newText = before + item.token + suffix + after
        var newCursor = before.length + item.token.length + suffix.length
        searchField.setTextAndCursor(newText, newCursor)
        searchField.forceInputFocus()
        applyingSuggestion = false
        if (isNs) {
            refreshSuggestions(true)
        } else {
            clearSuggestions()
        }
    }

    Timer {
        id: blurTimer
        interval: 140
        onTriggered: {
            if (!searchField.inputActiveFocus) {
                searchView.clearSuggestions()
            }
        }
    }

    readonly property var ehNamespaces: [
        { ns: "female",    alias: "f",   label: "Feminino",    example: 'female:"sole female$"' },
        { ns: "male",      alias: "m",   label: "Masculino",   example: 'male:"sole male$"' },
        { ns: "mixed",     alias: "x",   label: "Misto",       example: 'mixed:"group$"' },
        { ns: "artist",    alias: "a",   label: "Artista",     example: 'artist:"nome$"' },
        { ns: "group",     alias: "g",   label: "Grupo",       example: 'group:"circulo$"' },
        { ns: "parody",    alias: "p",   label: "Paródia",     example: 'parody:"obra$"' },
        { ns: "character", alias: "c",   label: "Personagem",  example: 'character:"nome$"' },
        { ns: "language",  alias: "l",   label: "Idioma",      example: "language:portuguese" },
        { ns: "other",     alias: "o",   label: "Outros",      example: 'other:"full color$"' },
        { ns: "cosplayer", alias: "cos", label: "Cosplayer",   example: 'cosplayer:"nome$"' },
        { ns: "reclass",   alias: "r",   label: "Recategoria", example: 'reclass:"manga$"' },
        { ns: "uploader",  alias: "",    label: "Uploader",    example: 'uploader:"nome"' }
    ]

    function insertNamespacePrefix(ns, exclude) {
        var cur = searchField.text || ""
        var sep = (cur.length > 0 && !cur.endsWith(" ")) ? " " : ""
        searchField.setTextAndCursor(cur + sep + (exclude ? "-" : "") + ns + ":", (cur + sep + (exclude ? "-" : "") + ns + ":").length)
        searchView.showSyntaxGuide = false
        searchField.forceInputFocus()
        searchView.refreshSuggestions(true)
    }

    function insertRawSnippet(snippet) {
        var cur = searchField.text || ""
        var sep = (cur.length > 0 && !cur.endsWith(" ")) ? " " : ""
        searchField.text = cur + sep + snippet + " "
        searchView.showSyntaxGuide = false
        searchField.forceInputFocus()
        searchField.moveCursorToEnd()
    }

    function focusSearchInput() {
        searchField.forceInputFocus()
        searchField.selectAll()
    }

    function submitCurrent() {
        clearSuggestions()
        showSyntaxGuide = false
        var tab = Browse.searchTabs[Browse.activeSearchTab]
        var cfg = tab ? tab.config : {}
        Browse.runSearch(searchField.text, cfg, true)
    }

    Connections {
        target: Browse
        function onSearchTabsChanged() {
            var tab = Browse.searchTabs[Browse.activeSearchTab]
            if (tab && searchField.text !== tab.keyword) {
                searchView.clearSuggestions()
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
                                        Layout.preferredWidth: 18
                                        Layout.preferredHeight: 18
                                        radius: Theme.rXs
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
                                        searchView.clearSuggestions()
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
                    placeholderText: 'Ex: female:"sole female$" artist:nome -l:chinese · ou cole URL de galeria...'
                    inlineHint: searchView.activeSuggestion ? (searchView.activeSuggestion.ghostSuffix || "") : ""
                    inlineHintIsContinuation: searchView.activeSuggestion ? Boolean(searchView.activeSuggestion.ghostIsContinuation) : true
                    inlineHintBadge: searchView.activeSuggestion ? "Tab" : ""
                    interceptNavKeys: searchView.showSuggestions && searchView.suggestions.length > 0
                    interceptEnterKey: searchView.showSuggestions && searchView.userNavigated && searchView.suggestions.length > 0
                    onTextEditedByUser: searchView.refreshSuggestions()
                    onCursorMoved: {
                        if (searchView.showSuggestions && !searchView.applyingSuggestion) {
                            searchView.refreshSuggestions()
                        }
                    }
                    onInputActiveFocusChanged: {
                        if (!inputActiveFocus) blurTimer.restart()
                        else blurTimer.stop()
                    }
                    onTabPressed: searchView.applySuggestion(searchView.activeSuggestion)
                    onRightAcceptPressed: searchView.applySuggestion(searchView.activeSuggestion)
                    onUpPressed: {
                        if (searchView.suggestions.length === 0) return
                        searchView.userNavigated = true
                        searchView.selectedIndex = (searchView.selectedIndex - 1 + searchView.suggestions.length) % searchView.suggestions.length
                    }
                    onDownPressed: {
                        if (searchView.suggestions.length === 0) return
                        searchView.userNavigated = true
                        searchView.selectedIndex = (searchView.selectedIndex + 1) % searchView.suggestions.length
                    }
                    onEscapePressed: searchView.clearSuggestions()
                    onEnterPressed: searchView.applySuggestion(searchView.activeSuggestion)
                    onAccepted: searchView.submitCurrent()
                }

                AppButton {
                    variant: "primary"
                    text: "Buscar"
                    onClicked: searchView.submitCurrent()
                }

                AppButton {
                    variant: searchView.showSyntaxGuide ? "accent-subtle" : "ghost"
                    iconName: "tag"
                    text: "Sintaxe"
                    onClicked: {
                        searchView.showSuggestions = false
                        searchView.showSyntaxGuide = !searchView.showSyntaxGuide
                    }
                }

                AppButton {
                    variant: "secondary"
                    iconName: "filter"
                    text: Theme.tr("action.filter")
                    onClicked: {
                        searchView.showSyntaxGuide = false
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
                    elide: Text.ElideRight
                    Layout.maximumWidth: 140
                }
            }
        }

        // Interactive E-Hentai/ExHentai tag category prefix strip (click = prefix, right-click = exclude -)
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 34
            color: Theme.bgCanvas
            Rectangle { anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.right: parent.right; height: 1; color: Theme.borderSubtle }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 14
                anchors.rightMargin: 14
                spacing: 8

                Text {
                    text: "TAGS:"
                    color: Theme.muted
                    font.family: Theme.fontMono
                    font.pixelSize: 10
                    font.letterSpacing: 0.8
                }

                Flickable {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    contentWidth: nsStrip.implicitWidth
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds

                    Row {
                        id: nsStrip
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 5

                        Repeater {
                            model: searchView.ehNamespaces
                            delegate: Rectangle {
                                readonly property color tint: Theme.nsColor(modelData.ns)
                                height: 22
                                width: nsChipRow.implicitWidth + 12
                                radius: Theme.rXs
                                color: nsMa.containsMouse
                                       ? Qt.rgba(tint.r, tint.g, tint.b, 0.24)
                                       : Qt.rgba(tint.r, tint.g, tint.b, 0.12)
                                border.width: 1
                                border.color: nsMa.containsMouse
                                              ? Qt.rgba(tint.r, tint.g, tint.b, 0.55)
                                              : Qt.rgba(tint.r, tint.g, tint.b, 0.26)

                                Row {
                                    id: nsChipRow
                                    anchors.centerIn: parent
                                    spacing: 4
                                    Rectangle {
                                        width: 5; height: 5; radius: 3
                                        color: tint
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                    Text {
                                        text: modelData.ns + ":"
                                        color: Theme.fgLight
                                        font.family: Theme.fontMono
                                        font.pixelSize: 11
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                }

                                MouseArea {
                                    id: nsMa
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: function(mouse) {
                                        searchView.insertNamespacePrefix(modelData.ns, mouse.button === Qt.RightButton)
                                    }
                                }
                            }
                        }
                    }
                }

                Text {
                    visible: searchView.width > 980
                    text: 'categoria:"tag$" · -excluir · ~ou · botão dir = -'
                    color: Theme.muted
                    font.family: Theme.fontMono
                    font.pixelSize: 10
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
    TagAutocompletePopup {
        visible: searchView.showSuggestions && searchView.suggestions.length > 0
        x: 14
        y: 88
        width: Math.min(640, parent.width - 28)
        maxHeight: 344
        z: 50
        suggestions: searchView.suggestions
        selectedIndex: searchView.selectedIndex
        onItemHovered: function(idx) {
            searchView.selectedIndex = idx
        }
        onItemAccepted: function(item) {
            searchView.applySuggestion(item)
        }
    }

    // Subtle status pill while auto-downloading the E-Hentai tag index on first launch
    Rectangle {
        visible: TagTranslation.downloading && !searchView.showSuggestions && searchField.inputActiveFocus && (searchField.text || "").length > 0
        x: 14
        y: 88
        height: 28
        width: dlHintLbl.implicitWidth + 24
        z: 50
        radius: Theme.rSm
        color: Theme.bgElevated
        border.width: 1
        border.color: Theme.accentBorder
        Text {
            id: dlHintLbl
            anchors.centerIn: parent
            text: "Baixando índice de tags E-Hentai/ExHentai..."
            color: Theme.fgLight
            font.family: Theme.fontMono
            font.pixelSize: 10
        }
    }

    // E-Hentai / ExHentai Tag Syntax Cheat-Sheet Popover
    Rectangle {
        visible: searchView.showSyntaxGuide
        anchors.right: parent.right
        anchors.rightMargin: 14
        y: 92
        width: Math.min(540, parent.width - 28)
        height: Math.min(parent.height - 110, guideCol.implicitHeight + 28)
        z: 55
        radius: Theme.rMd
        color: Theme.bgElevated
        border.width: 1
        border.color: Theme.accentBorder

        MouseArea { anchors.fill: parent } // keep clicks inside from passing through

        Flickable {
            anchors.fill: parent
            anchors.margins: 14
            contentWidth: width
            contentHeight: guideCol.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            ColumnLayout {
                id: guideCol
                width: parent.width
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    AppIcon { name: "tag"; size: 14; color: Theme.accent }
                    Text {
                        text: "Como buscar tags no E-Hentai / ExHentai"
                        color: Theme.fgBright
                        font.family: Theme.fontSans
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                    }
                    AppButton {
                        compact: true
                        variant: "ghost"
                        iconName: "close"
                        onClicked: searchView.showSyntaxGuide = false
                    }
                }

                // Core syntax rules
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: rulesCol.implicitHeight + 16
                    radius: Theme.rSm
                    color: Theme.bgCard
                    border.width: 1
                    border.color: Theme.borderSubtle

                    ColumnLayout {
                        id: rulesCol
                        anchors.fill: parent
                        anchors.margins: 8
                        spacing: 5

                        Repeater {
                            model: [
                                { code: 'categoria:"tag$"', desc: "Forma exata: use aspas se tiver espaço e $ no final (ex: female:\"sole female$\")" },
                                { code: "-categoria:tag",   desc: "Excluir tag dos resultados (ex: -male:\"yaoi$\" ou -l:chinese)" },
                                { code: "~tag1 ~tag2",      desc: "Operador OU: retorna galerias com qualquer uma das tags" },
                                { code: "artist:nome*",     desc: "Curinga (*): encontra qualquer tag que comece com o prefixo" }
                            ]
                            delegate: RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                Rectangle {
                                    Layout.preferredWidth: 132
                                    Layout.preferredHeight: 20
                                    radius: Theme.rXs
                                    color: Theme.bgDeep
                                    Text {
                                        anchors.centerIn: parent
                                        text: modelData.code
                                        color: Theme.accent
                                        font.family: Theme.fontMono
                                        font.pixelSize: 10
                                    }
                                }
                                Text {
                                    text: modelData.desc
                                    color: Theme.fgLight
                                    font.family: Theme.fontSans
                                    font.pixelSize: 11
                                    wrapMode: Text.Wrap
                                    Layout.fillWidth: true
                                }
                            }
                        }
                    }
                }

                Text {
                    text: "CATEGORIAS (CLIQUE PARA INSERIR · BOTÃO DIREITO PARA EXCLUIR)"
                    color: Theme.muted
                    font.family: Theme.fontMono
                    font.pixelSize: 10
                    font.letterSpacing: 0.6
                }

                GridLayout {
                    Layout.fillWidth: true
                    columns: 2
                    columnSpacing: 6
                    rowSpacing: 5

                    Repeater {
                        model: searchView.ehNamespaces
                        delegate: Rectangle {
                            readonly property color tint: Theme.nsColor(modelData.ns)
                            Layout.fillWidth: true
                            Layout.preferredHeight: 34
                            radius: Theme.rSm
                            color: gNsMa.containsMouse ? Theme.hoverFill : Theme.bgCard
                            border.width: 1
                            border.color: gNsMa.containsMouse ? Qt.rgba(tint.r, tint.g, tint.b, 0.55) : Theme.borderSubtle

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 8; anchors.rightMargin: 8
                                spacing: 6

                                Rectangle { Layout.preferredWidth: 6; Layout.preferredHeight: 6; radius: 3; color: tint }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 1
                                    Row {
                                        spacing: 5
                                        Text {
                                            text: modelData.ns + ":"
                                            color: Theme.fgBright
                                            font.family: Theme.fontMono
                                            font.pixelSize: 11
                                            font.weight: Font.DemiBold
                                        }
                                        Text {
                                            visible: modelData.alias.length > 0
                                            text: "(" + modelData.alias + ":)"
                                            color: Theme.muted
                                            font.family: Theme.fontMono
                                            font.pixelSize: 10
                                        }
                                        Text {
                                            text: modelData.label
                                            color: Theme.fgMuted
                                            font.family: Theme.fontSans
                                            font.pixelSize: 10
                                        }
                                    }
                                    Text {
                                        text: modelData.example
                                        color: Theme.muted
                                        font.family: Theme.fontMono
                                        font.pixelSize: 9
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                }
                            }

                            MouseArea {
                                id: gNsMa
                                anchors.fill: parent
                                hoverEnabled: true
                                acceptedButtons: Qt.LeftButton | Qt.RightButton
                                cursorShape: Qt.PointingHandCursor
                                onClicked: function(mouse) {
                                    searchView.insertNamespacePrefix(modelData.ns, mouse.button === Qt.RightButton)
                                }
                            }
                        }
                    }
                }

                // Autocomplete tag database status / quick download
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Text {
                        text: TagTranslation.downloading
                              ? "Baixando índice automático de tags E-Hentai/ExHentai..."
                              : (TagTranslation.tagCountIndex > 0 || TagTranslation.tagCount > 0)
                                ? ("Autocomplete ativo: " + TagTranslation.tagCountIndex + " tags indexadas · " + TagTranslation.tagCount + " traduções.")
                                : "Baixe o índice de tags para categorizar nomes automaticamente ao digitar."
                        color: Theme.fgMuted
                        font.family: Theme.fontSans
                        font.pixelSize: 11
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                    }
                    AppButton {
                        visible: TagTranslation.tagCountIndex === 0 || TagTranslation.tagCount === 0
                        compact: true
                        variant: "accent-subtle"
                        iconName: "download"
                        enabled: !TagTranslation.downloading
                        text: TagTranslation.downloading ? "Baixando..." : "Baixar tags"
                        onClicked: TagTranslation.updateDatabase()
                    }
                }
            }
        }
    }
}
