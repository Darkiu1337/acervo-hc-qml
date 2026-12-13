import QtQuick
import QtQuick.Layouts
import "../theme"
import "ui"

DialogShell {
    id: dlg
    property string mode: "eh" // "eh" or "client"
    property var initialConfig: ({})
    signal applied(var cfg)

    title: mode === "client" ? "Filtro Local (Popular / Ranking)" : "Filtros Avançados E-Hentai"
    dialogWidth: 600

    property var catsState: ({
        includeDoujinshi: true, includeManga: true, includeArtistCG: true, includeGameCG: true,
        includeWestern: true, includeNonH: true, includeImageSet: true, includeCosplay: true,
        includeAsianPorn: true, includeMisc: true
    })
    property var clientCats: []

    function openWith(newMode, cfg) {
        mode = newMode
        initialConfig = cfg || {}
        kwField.text = initialConfig.keyword || ""
        langField.text = initialConfig.language || ""
        if (mode === "eh") {
            catsState = {
                includeDoujinshi: initialConfig.includeDoujinshi !== false,
                includeManga: initialConfig.includeManga !== false,
                includeArtistCG: initialConfig.includeArtistCG !== false,
                includeGameCG: initialConfig.includeGameCG !== false,
                includeWestern: initialConfig.includeWestern !== false,
                includeNonH: initialConfig.includeNonH !== false,
                includeImageSet: initialConfig.includeImageSet !== false,
                includeCosplay: initialConfig.includeCosplay !== false,
                includeAsianPorn: initialConfig.includeAsianPorn !== false,
                includeMisc: initialConfig.includeMisc !== false
            }
            minPageField.text = initialConfig.pageAtLeast > 0 ? String(initialConfig.pageAtLeast) : ""
            maxPageField.text = initialConfig.pageAtMost > 0 ? String(initialConfig.pageAtMost) : ""
            minRatingSpin.value = initialConfig.minimumRating || 1
            expungedCheck.checked = Boolean(initialConfig.onlySearchExpunged)
            torrentsCheck.checked = Boolean(initialConfig.onlyWithTorrents)
            quickNameField.text = ""
        } else {
            clientCats = initialConfig.categories ? initialConfig.categories.slice() : []
        }
        open = true
    }

    // Keyword
    ColumnLayout {
        Layout.fillWidth: true
        spacing: 5
        Text {
            text: mode === "client" ? "Palavras-chave / tags (use -termo para excluir)" : "Palavras-chave / Tags"
            color: Theme.fgMuted
            font.family: Theme.fontSans
            font.pixelSize: 11
            font.weight: Font.DemiBold
        }
        AppInput {
            id: kwField
            Layout.fillWidth: true
            leadingIcon: "search"
            placeholderText: mode === "client" ? "ex: english -males_only" : 'ex: female:"sole female$" artist:"nome$" -l:chinese'
        }
        Flow {
            visible: dlg.mode === "eh"
            Layout.fillWidth: true
            spacing: 5
            Repeater {
                model: ["female", "male", "mixed", "artist", "group", "parody", "character", "language", "other", "cosplayer", "reclass", "uploader"]
                delegate: Rectangle {
                    readonly property color tint: Theme.nsColor(modelData)
                    height: 20
                    width: dlgNsLbl.implicitWidth + 10
                    radius: Theme.rXs
                    color: dlgNsMa.containsMouse
                           ? Qt.rgba(tint.r, tint.g, tint.b, 0.24)
                           : Qt.rgba(tint.r, tint.g, tint.b, 0.12)
                    border.width: 1
                    border.color: Qt.rgba(tint.r, tint.g, tint.b, dlgNsMa.containsMouse ? 0.55 : 0.25)
                    Text {
                        id: dlgNsLbl
                        anchors.centerIn: parent
                        text: modelData + ":"
                        color: Theme.fgLight
                        font.family: Theme.fontMono
                        font.pixelSize: 10
                    }
                    MouseArea {
                        id: dlgNsMa
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        cursorShape: Qt.PointingHandCursor
                        onClicked: function(mouse) {
                            var cur = kwField.text || ""
                            var sep = (cur.length > 0 && !cur.endsWith(" ")) ? " " : ""
                            kwField.text = cur + sep + (mouse.button === Qt.RightButton ? "-" : "") + modelData + ":"
                            kwField.forceInputFocus()
                            kwField.moveCursorToEnd()
                        }
                    }
                }
            }
        }
        Text {
            visible: dlg.mode === "eh"
            text: 'Sintaxe: categoria:"tag com espaço$" · -excluir · ~ou · *curinga (botão direito insere -)'
            color: Theme.muted
            font.family: Theme.fontMono
            font.pixelSize: 10
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
    }

    // Language
    ColumnLayout {
        Layout.fillWidth: true
        spacing: 5
        Text {
            text: "Idioma"
            color: Theme.fgMuted
            font.family: Theme.fontSans
            font.pixelSize: 11
            font.weight: Font.DemiBold
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            AppInput {
                id: langField
                Layout.fillWidth: true
                placeholderText: "Qualquer (ex: portuguese, english, japanese, chinese)"
            }
            Repeater {
                model: [
                    { code: "PT", value: "portuguese" },
                    { code: "EN", value: "english" },
                    { code: "JA", value: "japanese" },
                    { code: "ZH", value: "chinese" }
                ]
                delegate: AppChip {
                    text: modelData.code
                    active: langField.text.toLowerCase() === modelData.value
                    onClicked: langField.text = (langField.text.toLowerCase() === modelData.value ? "" : modelData.value)
                }
            }
        }
    }

    // Categories
    ColumnLayout {
        Layout.fillWidth: true
        spacing: 6
        Text {
            text: "Categorias"
            color: Theme.fgMuted
            font.family: Theme.fontSans
            font.pixelSize: 11
            font.weight: Font.DemiBold
        }
        Flow {
            Layout.fillWidth: true
            spacing: 6
            Repeater {
                model: [
                    { key: "includeDoujinshi", name: "Doujinshi" },
                    { key: "includeManga", name: "Manga" },
                    { key: "includeArtistCG", name: "Artist CG" },
                    { key: "includeGameCG", name: "Game CG" },
                    { key: "includeWestern", name: "Western" },
                    { key: "includeNonH", name: "Non-H" },
                    { key: "includeImageSet", name: "Image Set" },
                    { key: "includeCosplay", name: "Cosplay" },
                    { key: "includeAsianPorn", name: "Asian Porn" },
                    { key: "includeMisc", name: "Misc" }
                ]
                delegate: Rectangle {
                    readonly property bool active: dlg.mode === "eh"
                                                   ? Boolean(dlg.catsState[modelData.key])
                                                   : (dlg.clientCats.indexOf(modelData.name) >= 0)
                    readonly property color cc: Theme.catColor(modelData.name)
                    height: 28
                    width: catRow.implicitWidth + 18
                    radius: Theme.rSm
                    color: active ? Qt.rgba(cc.r, cc.g, cc.b, 0.22) : Theme.bgInput
                    border.width: 1
                    border.color: active ? cc : Theme.borderSubtle

                    Row {
                        id: catRow
                        anchors.centerIn: parent
                        spacing: 6
                        Rectangle {
                            width: 6; height: 6; radius: 3
                            color: active ? cc : Theme.muted
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        Text {
                            text: modelData.name
                            color: active ? Theme.fgBright : Theme.fgMuted
                            font.family: Theme.fontSans
                            font.pixelSize: 12
                            font.weight: active ? Font.Medium : Font.Normal
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (dlg.mode === "eh") {
                                var copy = Object.assign({}, dlg.catsState)
                                copy[modelData.key] = !copy[modelData.key]
                                dlg.catsState = copy
                            } else {
                                var arr = dlg.clientCats.slice()
                                var i = arr.indexOf(modelData.name)
                                if (i >= 0) arr.splice(i, 1); else arr.push(modelData.name)
                                dlg.clientCats = arr
                            }
                        }
                    }
                }
            }
        }
    }

    // EH-only advanced constraints
    ColumnLayout {
        visible: dlg.mode === "eh"
        Layout.fillWidth: true
        spacing: 10

        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            ColumnLayout {
                spacing: 4
                Text { text: "Páginas mín."; color: Theme.fgMuted; font.family: Theme.fontSans; font.pixelSize: 11 }
                AppInput {
                    id: minPageField
                    Layout.preferredWidth: 110
                    compact: true
                    clearable: false
                    placeholderText: "0"
                }
            }
            ColumnLayout {
                spacing: 4
                Text { text: "Páginas máx."; color: Theme.fgMuted; font.family: Theme.fontSans; font.pixelSize: 11 }
                AppInput {
                    id: maxPageField
                    Layout.preferredWidth: 110
                    compact: true
                    clearable: false
                    placeholderText: "∞"
                }
            }
            ColumnLayout {
                spacing: 4
                Text { text: "Nota mínima (1 = qualquer)"; color: Theme.fgMuted; font.family: Theme.fontSans; font.pixelSize: 11 }
                AppSpinBox { id: minRatingSpin; controlled: false; from: 1; to: 5; value: 1; suffix: " ★" }
            }
            Item { Layout.fillWidth: true }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6
            AppToggle {
                id: expungedCheck
                controlled: false
                Layout.fillWidth: true
                text: "Incluir galerias removidas (Expunged)"
            }
            AppToggle {
                id: torrentsCheck
                controlled: false
                Layout.fillWidth: true
                text: "Somente galerias com torrents"
            }
        }

        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.borderSubtle }

        // Optional save as Quick Search
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            AppInput {
                id: quickNameField
                Layout.fillWidth: true
                compact: true
                placeholderText: "Salvar como Busca Rápida (opcional)..."
            }
            AppButton {
                text: "Salvar"
                iconName: "bookmark"
                compact: true
                enabled: quickNameField.text.trim().length > 0
                onClicked: {
                    QuickSearch.addQuickSearch(quickNameField.text.trim(), buildEhConfig())
                    App.showToast("Busca rápida salva: " + quickNameField.text.trim())
                    quickNameField.text = ""
                }
            }
        }
    }

    function buildEhConfig() {
        return Object.assign({}, catsState, {
            keyword: kwField.text.trim(),
            language: langField.text.trim(),
            pageAtLeast: parseInt(minPageField.text) || 0,
            pageAtMost: parseInt(maxPageField.text) || 0,
            minimumRating: minRatingSpin.value,
            onlySearchExpunged: expungedCheck.checked,
            onlyWithTorrents: torrentsCheck.checked
        })
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.topMargin: 6
        spacing: 8

        AppButton {
            text: Theme.tr("action.reset")
            variant: "ghost"
            onClicked: {
                if (dlg.mode === "eh") dlg.applied({})
                else dlg.applied({ keyword: "", language: "", categories: [] })
                dlg.open = false
            }
        }
        Item { Layout.fillWidth: true }
        AppButton { text: Theme.tr("action.cancel"); variant: "secondary"; onClicked: dlg.open = false }
        AppButton {
            text: Theme.tr("action.apply")
            variant: "primary"
            iconName: "check"
            onClicked: {
                if (dlg.mode === "eh") {
                    dlg.applied(buildEhConfig())
                } else {
                    dlg.applied({
                        keyword: kwField.text.trim(),
                        language: langField.text.trim(),
                        categories: dlg.clientCats
                    })
                }
                dlg.open = false
            }
        }
    }
}
