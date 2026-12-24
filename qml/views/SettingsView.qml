import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../theme"
import "../components/ui"

Rectangle {
    id: settingsView
    color: Theme.bgCanvas
    signal openAccountDialog()

    property int sectionIndex: 0
    property var detectedViewers: []
    property string selectedLogContent: ""
    property int blockTargetIdx: 0
    property int blockAttrIdx: 0
    property int selectedLogIdx: 0

    readonly property var sections: [
        { id: "appearance", icon: "sparkles", labelKey: "settings.appearance" },
        { id: "reader", icon: "book-open", labelKey: "settings.reader" },
        { id: "upscale", icon: "sliders", labelKey: "settings.upscale" },
        { id: "downloads", icon: "download", labelKey: "settings.downloads" },
        { id: "accounts", icon: "user", labelKey: "settings.accounts" },
        { id: "network", icon: "globe", labelKey: "settings.network" },
        { id: "blocking", icon: "filter", labelKey: "settings.blocking" },
        { id: "sync", icon: "cloud", labelKey: "settings.sync" },
        { id: "security", icon: "lock", labelKey: "settings.security" },
        { id: "advanced", icon: "settings", labelKey: "settings.advanced" }
    ]

    Component.onCompleted: {
        detectedViewers = ExternalViewer.scanInstalledViewers()
        App.refreshImageCacheBytes()
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // Settings Category Sidebar
        Rectangle {
            Layout.preferredWidth: settingsView.width < 700 ? 196 : 238
            Layout.minimumWidth: Layout.preferredWidth
            Layout.maximumWidth: Layout.preferredWidth
            Layout.fillHeight: true
            color: Theme.bgRail
            clip: true
            Rectangle { anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom; width: 1; color: Theme.borderSubtle; z: 2 }

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 12
                spacing: 3

                Text {
                    text: Theme.tr("nav.settings")
                    color: Theme.fgBright
                    font.family: Theme.fontSans
                    font.pixelSize: 16
                    font.weight: Font.Bold
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.leftMargin: 8
                    Layout.bottomMargin: 10
                    elide: Text.ElideRight
                }

                Repeater {
                    model: settingsView.sections
                    delegate: Rectangle {
                        readonly property bool active: settingsView.sectionIndex === index
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.preferredHeight: 36
                        radius: Theme.controlRadius
                        clip: true
                        color: active ? Theme.ghostPressed : (sMa.containsMouse ? Theme.surfaceHover : Qt.rgba(Theme.fg.r, Theme.fg.g, Theme.fg.b, 0))
                        border.width: active ? 1 : 0
                        border.color: Theme.borderSubtle
                        Behavior on color { ColorAnimation { duration: 100; easing.type: Easing.OutCubic } }

                        Rectangle { visible: active; anchors.left: parent.left; anchors.leftMargin: 2; anchors.verticalCenter: parent.verticalCenter; width: 3; height: 16; radius: 2; color: Theme.accent }

                        RowLayout {
                            anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 10; spacing: 10
                            AppIcon { name: modelData.icon; size: 15; color: active ? Theme.accent : Theme.fgMuted }
                            Text {
                                text: Theme.tr(modelData.labelKey)
                                color: active ? Theme.fgBright : Theme.fgLight
                                font.family: Theme.fontSans
                                font.pixelSize: 13
                                font.weight: active ? Font.DemiBold : Font.Normal
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                            }
                        }

                        MouseArea { id: sMa; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: settingsView.sectionIndex = index }
                    }
                }

                Item { Layout.fillHeight: true }
                Text {
                    text: "Acervo H&C v" + App.appVersion + " · C++20/Qt6"
                    color: Theme.muted
                    font.family: Theme.fontMono
                    font.pixelSize: 10
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.leftMargin: 8
                    elide: Text.ElideRight
                }
            }
        }

        // Settings Content Area with dedicated non-overlapping scrollbar gutter
        Item {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            Layout.fillHeight: true

            Flickable {
                id: settingsFlick
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                anchors.right: settingsScroll.left
                contentWidth: width
                contentHeight: contentPane.implicitHeight + 56
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: settingsScroll

                ColumnLayout {
                    id: contentPane
                    width: Math.max(240, Math.min(760, settingsFlick.width - 36))
                    x: 24; y: 24
                    spacing: 16

                // 0: APPEARANCE & OMARCHY
                ColumnLayout {
                    visible: settingsView.sectionIndex === 0
                    Layout.fillWidth: true; spacing: 14
                    SectionTitle { text: "Aparência e Integração Omarchy" }

                    SettingCard {
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 16
                            ColumnLayout {
                                Layout.fillWidth: true; Layout.minimumWidth: 0; spacing: 2
                                Text { text: "Modo de Tema"; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 13; font.weight: Font.Medium; Layout.fillWidth: true; elide: Text.ElideRight }
                                Text { text: "Tema ativo: " + Theme.themeName + (Settings.themeMode === "omarchy" ? " (sincroniza ao vivo com o Omarchy)" : ""); color: Theme.fgMuted; font.family: Theme.fontSans; font.pixelSize: 11; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                            }
                            AppSelect {
                                Layout.preferredWidth: Math.min(220, Math.max(120, contentPane.width * 0.42))
                                Layout.minimumWidth: 100
                                model: ["Acervo Crimson (Escuro)", "Seguir Omarchy (ao vivo)", "Paper Claro"]
                                currentIndex: Settings.themeMode === "omarchy" ? 1 : (Settings.themeMode === "light" ? 2 : 0)
                                onActivated: function(i) { Settings.themeMode = (i === 1 ? "omarchy" : (i === 2 ? "light" : "dark")) }
                            }
                        }
                        Divider {}
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 16
                            Text { text: "Idioma da Interface"; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 13; Layout.fillWidth: true; Layout.minimumWidth: 0; wrapMode: Text.WordWrap }
                            AppSelect {
                                Layout.preferredWidth: Math.min(220, Math.max(120, contentPane.width * 0.42))
                                Layout.minimumWidth: 100
                                model: ["Português (Brasil)", "English (US)"]
                                currentIndex: Settings.locale.startsWith("en") ? 1 : 0
                                onActivated: function(i) { Settings.locale = (i === 1 ? "en-US" : "pt-BR") }
                            }
                        }
                        Divider {}
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 16
                            Text { text: Theme.tr("settings.font"); color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 13; Layout.fillWidth: true; Layout.minimumWidth: 0; wrapMode: Text.WordWrap }
                            AppSelect {
                                Layout.preferredWidth: Math.min(220, Math.max(120, contentPane.width * 0.42))
                                Layout.minimumWidth: 100
                                model: [Theme.tr("settings.fontSystemDefault").arg(Omarchy.systemFont)].concat(Omarchy.availableFonts)
                                currentIndex: {
                                    if (!Settings.fontFamily) return 0
                                    var idx = Omarchy.availableFonts.indexOf(Settings.fontFamily)
                                    return idx >= 0 ? idx + 1 : 0
                                }
                                onActivated: function(i) { Settings.fontFamily = (i === 0 ? "" : Omarchy.availableFonts[i - 1]) }
                            }
                        }
                        Divider {}
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 16
                            Text { text: "Visualização padrão das galerias"; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 13; Layout.fillWidth: true; Layout.minimumWidth: 0; wrapMode: Text.WordWrap }
                            AppSelect {
                                Layout.preferredWidth: Math.min(220, Math.max(120, contentPane.width * 0.42))
                                Layout.minimumWidth: 100
                                model: ["Grade compacta", "Grade detalhada", "Lista detalhada"]
                                currentIndex: Settings.listMode === "gridDetailed" ? 1 : (Settings.listMode === "listDetailed" ? 2 : 0)
                                onActivated: function(i) { Settings.listMode = ["gridCompact", "gridDetailed", "listDetailed"][i] }
                            }
                        }
                        Divider {}
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 16
                            Text { text: "Colunas na grade (0 = automático)"; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 13; Layout.fillWidth: true; Layout.minimumWidth: 0; wrapMode: Text.WordWrap }
                            AppSpinBox { from: 0; to: 10; value: Settings.gridColumnCount; onValueModified: function(v) { Settings.gridColumnCount = v } }
                        }
                    }
                }

                // 1: READER & EXTERNAL VIEWER
                ColumnLayout {
                    visible: settingsView.sectionIndex === 1
                    Layout.fillWidth: true; spacing: 14
                    SectionTitle { text: "Leitor e Visualizador Externo" }

                    SettingCard {
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12
                            Text { text: "Modo de leitura padrão"; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 13; Layout.fillWidth: true; Layout.minimumWidth: 0; wrapMode: Text.WordWrap }
                            AppSelect {
                                Layout.preferredWidth: Math.min(220, Math.max(120, contentPane.width * 0.42))
                                Layout.minimumWidth: 100
                                model: [Theme.tr("reader.singleLtr"), Theme.tr("reader.singleRtl"), Theme.tr("reader.fitWidthLtr"), Theme.tr("reader.fitWidthRtl"), Theme.tr("reader.doubleLtr"), Theme.tr("reader.doubleRtl"), Theme.tr("reader.vertical"), Theme.tr("reader.horizontalLtr"), Theme.tr("reader.horizontalRtl")]
                                currentIndex: Settings.readDirection
                                onActivated: function(i) { Settings.readDirection = i }
                            }
                        }
                        Divider {}
                        AppToggle { Layout.fillWidth: true; text: "Dividir páginas largas automaticamente"; checked: Settings.splitWidePages; onToggled: function(c) { Settings.splitWidePages = c } }
                        AppToggle { Layout.fillWidth: true; text: "Detectar tag webtoon e usar rolagem vertical"; checked: Settings.autoDetectWebtoon; onToggled: function(c) { Settings.autoDetectWebtoon = c } }
                        AppToggle { Layout.fillWidth: true; text: "Alinhar ao topo ao virar página com zoom"; checked: Settings.alignToTopWhenTurnPage; onToggled: function(c) { Settings.alignToTopWhenTurnPage = c } }
                        AppToggle { Layout.fillWidth: true; text: "Setas movem imagem com zoom"; description: "Com + / - para zoom e Ctrl ou Alt + ←/→ para trocar de página"; checked: Settings.arrowPanWhenZoomed; onToggled: function(c) { Settings.arrowPanWhenZoomed = c } }
                        RowLayout {
                            Layout.fillWidth: true; spacing: 12
                            visible: Settings.arrowPanWhenZoomed
                            Text { text: "Distância de movimento das setas: " + Settings.arrowPanStepPercent + "% da tela"; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 13; Layout.fillWidth: true; Layout.minimumWidth: 0; wrapMode: Text.WordWrap }
                            AppSlider { Layout.preferredWidth: Math.min(200, Math.max(120, contentPane.width * 0.34)); Layout.minimumWidth: 110; from: 4; to: 40; stepSize: 2; value: Settings.arrowPanStepPercent; onMoved: function(v) { Settings.arrowPanStepPercent = Math.round(v) } }
                        }
                        Divider {}
                        RowLayout {
                            Layout.fillWidth: true; spacing: 12
                            Text { text: "Animação ao passar página"; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 13; Layout.fillWidth: true; Layout.minimumWidth: 0; wrapMode: Text.WordWrap }
                            AppSelect {
                                Layout.preferredWidth: Math.min(220, Math.max(120, contentPane.width * 0.42))
                                Layout.minimumWidth: 100
                                model: ["Deslizar suave", "Deslizar completo", "Esmaecer (Fade)", "Instantâneo"]
                                currentIndex: Math.max(0, ["slideFade", "slide", "fade", "none"].indexOf(Settings.pageTurnTransition))
                                onActivated: function(i) { Settings.pageTurnTransition = ["slideFade", "slide", "fade", "none"][i] }
                            }
                        }
                        RowLayout {
                            Layout.fillWidth: true; spacing: 12
                            visible: Settings.pageTurnTransition !== "none"
                            Text { text: "Duração da animação: " + Settings.pageTurnDurationMs + " ms"; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 13; Layout.fillWidth: true; Layout.minimumWidth: 0; wrapMode: Text.WordWrap }
                            AppSlider { Layout.preferredWidth: Math.min(200, Math.max(120, contentPane.width * 0.34)); Layout.minimumWidth: 110; from: 80; to: 400; stepSize: 20; value: Settings.pageTurnDurationMs; onMoved: function(v) { Settings.pageTurnDurationMs = Math.round(v) } }
                        }
                        Divider {}
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12
                            Text { text: "Páginas pré-carregadas à frente"; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 13; Layout.fillWidth: true; Layout.minimumWidth: 0; wrapMode: Text.WordWrap }
                            AppSpinBox { from: 1; to: 10; value: Settings.preloadPageCount; onValueModified: function(v) { Settings.preloadPageCount = v } }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12
                            Text { text: "Velocidade da roda do mouse: " + Settings.wheelScrollSpeed.toFixed(1) + "×"; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 13; Layout.fillWidth: true; Layout.minimumWidth: 0; wrapMode: Text.WordWrap }
                            AppSlider { Layout.preferredWidth: Math.min(190, Math.max(120, contentPane.width * 0.34)); Layout.minimumWidth: 110; from: 0.4; to: 3.0; stepSize: 0.1; value: Settings.wheelScrollSpeed; onMoved: function(v) { Settings.wheelScrollSpeed = v } }
                        }
                    }

                    SettingCard {
                        Text { text: "VISUALIZADOR EXTERNO DE IMAGENS"; color: Theme.muted; font.family: Theme.fontMono; font.pixelSize: 10; font.letterSpacing: 1.0 }
                        AppToggle { Layout.fillWidth: true; text: "Abrir galerias baixadas/locais direto no visualizador externo"; checked: Settings.useExternalViewer; onToggled: function(c) { Settings.useExternalViewer = c } }
                        RowLayout {
                            Layout.fillWidth: true; spacing: 8
                            AppInput {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 100
                                text: Settings.externalViewerPath
                                placeholderText: "/usr/bin/nomacs ou /usr/bin/imv"
                                onEdited: Settings.externalViewerPath = text
                            }
                            AppSelect {
                                Layout.preferredWidth: Math.min(184, Math.max(116, contentPane.width * 0.36))
                                Layout.minimumWidth: 96
                                model: ["Auto (stream nomacs)", "Stream imediato", "Baixar tudo antes"]
                                currentIndex: Settings.externalViewerStreamMode === "stream" ? 1 : (Settings.externalViewerStreamMode === "waitAll" ? 2 : 0)
                                onActivated: function(i) { Settings.externalViewerStreamMode = ["auto", "stream", "waitAll"][i] }
                            }
                        }
                        Flow {
                            visible: settingsView.detectedViewers.length > 0
                            Layout.fillWidth: true; spacing: 6
                            Repeater {
                                model: settingsView.detectedViewers
                                delegate: AppChip {
                                    compact: true
                                    text: modelData.name
                                    active: Settings.externalViewerPath === modelData.path
                                    onClicked: Settings.externalViewerPath = modelData.path
                                }
                            }
                        }
                    }
                }

                // 2: NEURAL UPSCALE (VULKAN)
                ColumnLayout {
                    visible: settingsView.sectionIndex === 2
                    Layout.fillWidth: true; spacing: 14
                    SectionTitle { text: "Upscale Neural sob Demanda (Vulkan)" }

                    SettingCard {
                        AppToggle { Layout.fillWidth: true; text: "Ativar upscale neural automaticamente no leitor"; checked: Settings.enableNeuralUpscale; onToggled: function(c) { Settings.enableNeuralUpscale = c } }
                        Divider {}
                        RowLayout {
                            Layout.fillWidth: true; spacing: 12
                            Text { text: "GPU Vulkan"; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 13; Layout.fillWidth: true; Layout.minimumWidth: 0; wrapMode: Text.WordWrap }
                            RowLayout {
                                spacing: 8
                                Layout.preferredWidth: Math.min(300, Math.max(150, contentPane.width * 0.52))
                                Layout.minimumWidth: 130
                                Layout.maximumWidth: 300
                                AppSelect {
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 96
                                    model: NeuralUpscale.gpus.map(function(g) { return g.name })
                                    currentIndex: {
                                        for (var i = 0; i < NeuralUpscale.gpus.length; ++i) {
                                            if (NeuralUpscale.gpus[i].id === Settings.neuralUpscaleGpuId) return i
                                        }
                                        return 0
                                    }
                                    onActivated: function(i) {
                                        if (i >= 0 && i < NeuralUpscale.gpus.length) {
                                            Settings.neuralUpscaleGpuId = NeuralUpscale.gpus[i].id
                                        }
                                    }
                                }
                                AppButton { compact: true; iconName: "refresh"; tooltip: "Detectar GPUs"; onClicked: NeuralUpscale.refreshGpus() }
                            }
                        }
                        Divider {}
                        RowLayout {
                            Layout.fillWidth: true; spacing: 12
                            Text { text: "Escala"; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 13; Layout.fillWidth: true; Layout.minimumWidth: 0; wrapMode: Text.WordWrap }
                            AppSelect {
                                Layout.preferredWidth: Math.min(300, Math.max(140, contentPane.width * 0.52))
                                Layout.minimumWidth: 110
                                Layout.maximumWidth: 300
                                model: ["Auto (<900px→3×, ≥2400px pula)", "2×", "3×", "4×"]
                                currentIndex: Math.max(0, [0, 2, 3, 4].indexOf(Settings.neuralUpscaleScale))
                                onActivated: function(i) { Settings.neuralUpscaleScale = [0, 2, 3, 4][i] }
                            }
                        }
                        Divider {}
                        RowLayout {
                            Layout.fillWidth: true; spacing: 12
                            Text { text: "Denoise (Real-CUGAN)"; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 13; Layout.fillWidth: true; Layout.minimumWidth: 0; wrapMode: Text.WordWrap }
                            AppSpinBox { Layout.preferredWidth: 116; from: -1; to: 3; value: Settings.neuralUpscaleDenoise; onValueModified: function(v) { Settings.neuralUpscaleDenoise = v } }
                        }
                        Divider {}
                        RowLayout {
                            Layout.fillWidth: true; spacing: 12
                            Text { text: "Pré-carregamento neural (páginas à frente)"; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 13; Layout.fillWidth: true; Layout.minimumWidth: 0; wrapMode: Text.WordWrap }
                            AppSpinBox { Layout.preferredWidth: 116; from: 0; to: 8; value: Settings.neuralUpscalePreload; onValueModified: function(v) { Settings.neuralUpscalePreload = v } }
                        }
                    }

                    SettingCard {
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Text { text: "MODELOS NEURAIS (6)"; color: Theme.muted; font.family: Theme.fontMono; font.pixelSize: 10; font.letterSpacing: 1.0; Layout.fillWidth: true; elide: Text.ElideRight }
                            Text { visible: NeuralUpscale.statusText.length > 0; text: NeuralUpscale.statusText + " (" + Math.round(NeuralUpscale.downloadProgress * 100) + "%)"; color: Theme.accent; font.family: Theme.fontMono; font.pixelSize: 11; elide: Text.ElideRight; Layout.maximumWidth: contentPane.width * 0.6 }
                        }
                        Repeater {
                            model: NeuralUpscale.models
                            delegate: Rectangle {
                                readonly property bool active: Settings.neuralUpscaleModel === modelData.index
                                Layout.fillWidth: true; Layout.preferredHeight: 58; radius: Theme.rSm
                                color: active ? Theme.accentSubtle : Theme.bgInput
                                border.width: 1; border.color: active ? Theme.accentBorder : Theme.borderSubtle

                                RowLayout {
                                    anchors.fill: parent; anchors.leftMargin: 14; anchors.rightMargin: 12; spacing: 12

                                    Rectangle {
                                        Layout.preferredWidth: 16; Layout.preferredHeight: 16
                                        Layout.alignment: Qt.AlignVCenter
                                        radius: 8
                                        color: "transparent"
                                        border.width: 2; border.color: active ? Theme.accent : Theme.muted
                                        Rectangle { visible: active; anchors.centerIn: parent; width: 8; height: 8; radius: 4; color: Theme.accent }
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true; Layout.alignment: Qt.AlignVCenter; spacing: 2
                                        Text { text: modelData.label; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 13; font.weight: active ? Font.DemiBold : Font.Normal; Layout.fillWidth: true; elide: Text.ElideRight }
                                        Text { text: modelData.engine + " · até " + modelData.maxScale + "× · " + modelData.sizeHint; color: Theme.fgMuted; font.family: Theme.fontMono; font.pixelSize: 10 }
                                    }

                                    RowLayout {
                                        spacing: 8
                                        Layout.alignment: Qt.AlignVCenter
                                        Text { visible: modelData.installed; text: "Instalado"; color: Theme.green; font.family: Theme.fontMono; font.pixelSize: 11; font.weight: Font.DemiBold }
                                        AppButton {
                                            visible: !modelData.installed
                                            compact: true; variant: "primary"
                                            text: NeuralUpscale.downloadingModelIndex === modelData.index ? "Baixando..." : "Instalar"
                                            enabled: NeuralUpscale.downloadingModelIndex < 0
                                            onClicked: NeuralUpscale.downloadModel(modelData.index)
                                        }
                                        AppButton {
                                            visible: modelData.installed
                                            compact: true; variant: "danger"; iconName: "trash"
                                            onClicked: NeuralUpscale.deleteModel(modelData.index)
                                        }
                                    }
                                }

                                MouseArea {
                                    anchors.fill: parent; z: -1; cursorShape: Qt.PointingHandCursor
                                    onClicked: Settings.neuralUpscaleModel = modelData.index
                                }
                            }
                        }
                    }
                }

                // 3: DOWNLOADS & ARCHIVE BOT
                ColumnLayout {
                    visible: settingsView.sectionIndex === 3
                    Layout.fillWidth: true; spacing: 14
                    SectionTitle { text: "Downloads, Biblioteca Local e Archive Bot" }

                    SettingCard {
                        Text { text: "Pasta de downloads"; color: Theme.fgMuted; font.family: Theme.fontSans; font.pixelSize: 11 }
                        AppInput { Layout.fillWidth: true; text: Settings.downloadPath; onEdited: Settings.downloadPath = text }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12
                            Text { text: "Downloads paralelos simultâneos"; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 13; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                            AppSpinBox { from: 1; to: 16; value: Settings.downloadConcurrency; onValueModified: function(v) { Settings.downloadConcurrency = v } }
                        }
                        AppToggle { Layout.fillWidth: true; text: "Baixar imagem original por padrão (requer login EH)"; checked: Settings.downloadOriginalByDefault; onToggled: function(c) { Settings.downloadOriginalByDefault = c } }
                        AppToggle { Layout.fillWidth: true; text: "Apagar .zip automaticamente após extrair"; checked: Settings.deleteArchiveAfterDownload; onToggled: function(c) { Settings.deleteArchiveAfterDownload = c } }
                    }

                    SettingCard {
                        Text { text: "ARCHIVE BOT (EH-ArBot / Archive-at-Home)"; color: Theme.muted; font.family: Theme.fontMono; font.pixelSize: 10; font.letterSpacing: 1.0 }
                        RowLayout {
                            Layout.fillWidth: true; spacing: 8
                            AppSelect {
                                Layout.preferredWidth: Math.min(165, Math.max(110, contentPane.width * 0.34))
                                Layout.minimumWidth: 96
                                model: ["EH-ArBot", "Archive-at-Home"]
                                currentIndex: Settings.archiveBotType === "archiveAtHome" ? 1 : 0
                                onActivated: function(i) { Settings.archiveBotType = (i === 1 ? "archiveAtHome" : "ehArBot") }
                            }
                            AppInput { Layout.fillWidth: true; Layout.minimumWidth: 90; text: Settings.archiveBotAddress; placeholderText: "URL da API"; onEdited: Settings.archiveBotAddress = text }
                        }
                        RowLayout {
                            Layout.fillWidth: true; spacing: 8
                            AppInput { Layout.fillWidth: true; text: Settings.archiveBotApiKey; echoMode: TextInput.Password; placeholderText: "API Key"; onEdited: Settings.archiveBotApiKey = text }
                            AppButton { compact: true; text: "Saldo"; onClicked: App.checkArchiveBotBalance() }
                            AppButton { compact: true; variant: "accent-subtle"; text: "Check-in"; onClicked: App.checkInArchiveBot() }
                        }
                    }
                }

                // 4: ACCOUNTS & E-HENTAI
                ColumnLayout {
                    visible: settingsView.sectionIndex === 4
                    Layout.fillWidth: true; spacing: 14
                    SectionTitle { text: "Contas, E-Hentai e Tradução de Tags" }

                    SettingCard {
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12
                            ColumnLayout {
                                Layout.fillWidth: true; Layout.minimumWidth: 0; spacing: 2
                                Text { text: "E-Hentai / ExHentai & Xlecx"; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 13; font.weight: Font.Medium; Layout.fillWidth: true; elide: Text.ElideRight }
                                Text { text: "EH: " + (Cookies.ehLoggedIn ? (Cookies.ehUserName || Cookies.ehMemberId) : "Desconectado") + "  ·  Xlecx: " + (Cookies.xlecxLoggedIn ? (Cookies.xlecxUserName || "Conectado") : "Visitante"); color: Theme.fgMuted; font.family: Theme.fontSans; font.pixelSize: 11; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                            }
                            AppButton { variant: "primary"; iconName: "user"; text: "Gerenciar Contas"; onClicked: settingsView.openAccountDialog() }
                        }
                        Divider {}
                        AppToggle { Layout.fillWidth: true; text: "Redirecionar links ExHentai para E-Hentai quando em modo EH"; checked: Settings.redirect2Eh; onToggled: function(c) { Settings.redirect2Eh = c } }
                        AppToggle { Layout.fillWidth: true; text: "Mostrar comentários nos detalhes"; checked: Settings.showComments; onToggled: function(c) { Settings.showComments = c } }
                        AppToggle { Layout.fillWidth: true; text: "Carregar todos os comentários (hc=1)"; checked: Settings.showAllComments; onToggled: function(c) { Settings.showAllComments = c } }
                        AppToggle { Layout.fillWidth: true; text: "Usar slot padrão ao favoritar rapidamente"; checked: Settings.enableDefaultFavorite; onToggled: function(c) { Settings.enableDefaultFavorite = c } }
                    }

                    SettingCard {
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12
                            ColumnLayout {
                                Layout.fillWidth: true; Layout.minimumWidth: 0; spacing: 2
                                Text { text: "Índice de Tags E-Hentai / ExHentai"; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 13; font.weight: Font.Medium; Layout.fillWidth: true; elide: Text.ElideRight }
                                Text {
                                    text: TagTranslation.downloading
                                          ? "Baixando tags e contagens do E-Hentai..."
                                          : (TagTranslation.tagCountIndex + " tags com contagem · " + TagTranslation.tagCount + " traduções (EhTagTranslation)")
                                    color: Theme.fgMuted
                                    font.family: Theme.fontMono
                                    font.pixelSize: 11
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                }
                            }
                            AppButton {
                                variant: "secondary"
                                iconName: "refresh"
                                text: TagTranslation.downloading ? "Baixando..." : "Atualizar Banco"
                                enabled: !TagTranslation.downloading
                                onClicked: TagTranslation.updateDatabase()
                            }
                        }
                        AppToggle { Layout.fillWidth: true; text: "Exibir traduções das tags (ZH)"; checked: Settings.enableTagTranslation; onToggled: function(c) { Settings.enableTagTranslation = c } }
                    }
                }

                // 5: NETWORK & PROXY
                ColumnLayout {
                    visible: settingsView.sectionIndex === 5
                    Layout.fillWidth: true; spacing: 14
                    SectionTitle { text: "Rede, Domain Fronting e Cache" }

                    SettingCard {
                        AppToggle { Layout.fillWidth: true; text: "Ativar Domain Fronting para E-Hentai / ExHentai"; checked: Settings.enableDomainFronting; onToggled: function(c) { Settings.enableDomainFronting = c } }
                        Divider {}
                        RowLayout {
                            Layout.fillWidth: true; spacing: 8
                            Text { text: "Proxy"; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 13 }
                            AppSelect {
                                Layout.preferredWidth: 116
                                Layout.minimumWidth: 88
                                model: ["system", "direct", "http", "socks5"]
                                currentIndex: Math.max(0, ["system", "direct", "http", "socks5"].indexOf(Settings.proxyType))
                                onActivated: function(i) { Settings.proxyType = ["system", "direct", "http", "socks5"][i] }
                            }
                            AppInput { Layout.fillWidth: true; Layout.minimumWidth: 80; text: Settings.proxyAddress; placeholderText: "127.0.0.1:1080"; onEdited: Settings.proxyAddress = text }
                        }
                        Divider {}
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12
                            Text { text: "Cache de imagens em disco: " + App.formatBytes(App.imageCacheBytes); color: Theme.fgLight; font.family: Theme.fontMono; font.pixelSize: 12; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                            AppButton { compact: true; variant: "danger"; iconName: "trash"; text: "Limpar Cache"; onClicked: App.clearImageCache() }
                        }
                    }
                }

                // 6: BLOCK RULES
                ColumnLayout {
                    visible: settingsView.sectionIndex === 6
                    Layout.fillWidth: true; spacing: 14
                    SectionTitle { text: "Regras de Bloqueio Local" }

                    SettingCard {
                        AppToggle { Layout.fillWidth: true; text: "Usar lista embutida de usuários bloqueados em comentários"; checked: Settings.useBuiltInBlockedUsers; onToggled: function(c) { Settings.useBuiltInBlockedUsers = c } }
                        Divider {}
                        RowLayout {
                            Layout.fillWidth: true; spacing: 8
                            AppSelect {
                                compact: true; Layout.preferredWidth: 112; Layout.minimumWidth: 88
                                model: ["Galeria", "Comentário"]
                                currentIndex: settingsView.blockTargetIdx
                                onActivated: function(i) { settingsView.blockTargetIdx = i; settingsView.blockAttrIdx = 0 }
                            }
                            AppSelect {
                                compact: true; Layout.preferredWidth: 108; Layout.minimumWidth: 86
                                model: settingsView.blockTargetIdx === 0 ? ["Título", "Tag", "Uploader", "GID"] : ["Usuário", "User ID", "Conteúdo"]
                                currentIndex: settingsView.blockAttrIdx
                                onActivated: function(i) { settingsView.blockAttrIdx = i }
                            }
                            AppInput { id: brExpr; compact: true; Layout.fillWidth: true; Layout.minimumWidth: 72; placeholderText: "Texto ou regex..." }
                            AppButton {
                                compact: true; variant: "primary"; text: "Adicionar"
                                enabled: brExpr.text.trim().length > 0
                                onClicked: {
                                    var attrCodes = settingsView.blockTargetIdx === 0 ? [0, 10, 20, 30] : [100, 110, 130]
                                    BlockRules.addSimpleRule(settingsView.blockTargetIdx, attrCodes[settingsView.blockAttrIdx], 50, brExpr.text)
                                    brExpr.text = ""
                                }
                            }
                        }
                        Repeater {
                            model: BlockRules.rules
                            delegate: RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                Text { text: (modelData.target === 0 ? "[Galeria]" : "[Comentário]") + " " + modelData.expression; color: Theme.fgBright; font.family: Theme.fontMono; font.pixelSize: 12; Layout.fillWidth: true; elide: Text.ElideRight }
                                AppButton { compact: true; variant: "danger"; iconName: "trash"; onClicked: BlockRules.removeRuleGroup(modelData.groupId) }
                            }
                        }
                    }
                }

                // 7: GOOGLE DRIVE SYNC
                ColumnLayout {
                    visible: settingsView.sectionIndex === 7
                    Layout.fillWidth: true; spacing: 14
                    SectionTitle { text: "Google Drive Sync (appDataFolder)" }

                    SettingCard {
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12
                            ColumnLayout {
                                Layout.fillWidth: true; Layout.minimumWidth: 0; spacing: 3
                                Text { text: GoogleSync.signedIn ? (GoogleSync.accountName + " (" + GoogleSync.accountEmail + ")") : "Não conectado ao Google Drive"; color: GoogleSync.signedIn ? Theme.green : Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 13; font.weight: Font.DemiBold; Layout.fillWidth: true; elide: Text.ElideRight }
                                Text { text: "Status: " + GoogleSync.statusText + (GoogleSync.lastSyncTime ? (" · Último sync: " + GoogleSync.lastSyncTime + " (" + App.formatBytes(GoogleSync.backupSizeBytes) + ")") : ""); color: Theme.fgMuted; font.family: Theme.fontMono; font.pixelSize: 11; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                                Text { visible: GoogleSync.lastError.length > 0; text: GoogleSync.lastError; color: Theme.red; font.family: Theme.fontSans; font.pixelSize: 11; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                            }
                            AppButton { visible: !GoogleSync.signedIn; variant: "primary"; iconName: "cloud"; text: "Entrar com Google"; onClicked: GoogleSync.signIn() }
                            AppButton { visible: GoogleSync.signedIn; variant: "danger"; text: "Sair"; onClicked: GoogleSync.signOut() }
                        }

                        Flow {
                            visible: GoogleSync.signedIn
                            Layout.fillWidth: true; spacing: 8
                            AppButton { compact: true; variant: "primary"; iconName: "refresh"; text: GoogleSync.syncing ? "Sincronizando..." : "Sincronizar Agora"; enabled: !GoogleSync.syncing; onClicked: GoogleSync.syncNow() }
                            AppButton { compact: true; text: "Enviar (Upload)"; enabled: !GoogleSync.syncing; onClicked: GoogleSync.forceUpload() }
                            AppButton { compact: true; text: "Baixar (Restore)"; enabled: !GoogleSync.syncing; onClicked: GoogleSync.forceDownload() }
                            AppButton { compact: true; variant: "danger"; iconName: "trash"; text: "Apagar Backup"; enabled: !GoogleSync.syncing; onClicked: GoogleSync.deleteCloudBackup() }
                        }

                        Divider {}
                        AppToggle { Layout.fillWidth: true; text: "Sincronização automática periódica"; checked: Settings.syncEnabled; onToggled: function(c) { Settings.syncEnabled = c } }
                        AppToggle { Layout.fillWidth: true; text: "Sincronizar ao abrir o aplicativo"; checked: Settings.syncOnStartup; onToggled: function(c) { Settings.syncOnStartup = c } }
                        Divider {}

                        Text { text: "Credenciais OAuth Desktop (cole JSON client_secret_*.json ou client_id:client_secret)"; color: Theme.fgMuted; font.family: Theme.fontSans; font.pixelSize: 11; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                        RowLayout {
                            Layout.fillWidth: true; spacing: 8
                            AppInput { id: oauthPaste; Layout.fillWidth: true; placeholderText: "Cole o conteúdo JSON ou ID:SECRET..." }
                            AppButton { compact: true; variant: "secondary"; text: "Aplicar"; enabled: oauthPaste.text.trim().length > 0; onClicked: { if (GoogleSync.importCredentialsText(oauthPaste.text)) oauthPaste.text = "" } }
                        }
                    }
                }

                // 8: SECURITY
                ColumnLayout {
                    visible: settingsView.sectionIndex === 8
                    Layout.fillWidth: true; spacing: 14
                    SectionTitle { text: "Segurança e Privacidade" }

                    SettingCard {
                        AppToggle { Layout.fillWidth: true; text: "Ocultar tela quando a janela ficar em segundo plano"; checked: Settings.enablePrivacyBlur; onToggled: function(c) { Settings.enablePrivacyBlur = c } }
                        AppToggle { Layout.fillWidth: true; text: "Bloquear com senha ao retornar após 3s inativo"; checked: Settings.enableAuthOnResume; onToggled: function(c) { Settings.enableAuthOnResume = c } }
                        Divider {}
                        RowLayout {
                            Layout.fillWidth: true; spacing: 8
                            AppInput { id: pinField; Layout.fillWidth: true; echoMode: TextInput.Password; placeholderText: Security.hasPassword ? "Alterar senha de bloqueio..." : "Definir senha de bloqueio..." }
                            AppButton { variant: "primary"; text: "Salvar Senha"; enabled: pinField.text.length >= 3; onClicked: { Security.setPassword(pinField.text); pinField.text = ""; App.showToast("Senha de bloqueio ativada") } }
                            AppButton { visible: Security.hasPassword; variant: "danger"; text: "Remover"; onClicked: { Security.clearPassword(); App.showToast("Bloqueio desativado") } }
                        }
                    }
                }

                // 9: ADVANCED & LOGS
                ColumnLayout {
                    visible: settingsView.sectionIndex === 9
                    Layout.fillWidth: true; spacing: 14
                    SectionTitle { text: "Avançado e Logs" }

                    SettingCard {
                        AppToggle { Layout.fillWidth: true; text: "Detectar links de galerias na área de transferência"; checked: Settings.checkClipboard; onToggled: function(c) { Settings.checkClipboard = c } }
                        AppToggle { Layout.fillWidth: true; text: "Iniciar em tela cheia"; checked: Settings.launchInFullScreen; onToggled: function(c) { Settings.launchInFullScreen = c } }
                        Divider {}
                        RowLayout {
                            Layout.fillWidth: true; spacing: 8
                            AppSelect {
                                id: logPicker
                                Layout.fillWidth: true
                                Layout.minimumWidth: 100
                                model: App.logFiles()
                                currentIndex: settingsView.selectedLogIdx
                                onActivated: function(i) { settingsView.selectedLogIdx = i; settingsView.selectedLogContent = App.readLogFile(model[i]) }
                            }
                            AppButton { compact: true; text: "Ler Log"; onClicked: { var f = App.logFiles(); if (f.length > 0) settingsView.selectedLogContent = App.readLogFile(f[Math.min(settingsView.selectedLogIdx, f.length - 1)]) } }
                            AppButton { compact: true; variant: "danger"; iconName: "trash"; text: "Limpar"; onClicked: { App.clearLogs(); settingsView.selectedLogContent = ""; logPicker.model = App.logFiles() } }
                        }
                        Rectangle {
                            visible: settingsView.selectedLogContent.length > 0
                            Layout.fillWidth: true; Layout.preferredHeight: 220
                            radius: Theme.rSm; color: Theme.bgDeep; border.width: 1; border.color: Theme.borderSubtle; clip: true
                            Flickable {
                                anchors.fill: parent; anchors.margins: 8; contentWidth: width; contentHeight: logTxt.implicitHeight; clip: true
                                TextEdit { id: logTxt; width: parent.width; readOnly: true; selectByMouse: true; wrapMode: TextEdit.Wrap; text: settingsView.selectedLogContent; color: Theme.fgLight; font.family: Theme.fontMono; font.pixelSize: 11 }
                            }
                        }
                    }
                }
            }
        }

            AppScrollBar {
                id: settingsScroll
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.right: parent.right
                anchors.rightMargin: 2
            }
        }
    }

    component SectionTitle: Text {
        color: Theme.fgBright
        font.family: Theme.fontSans
        font.pixelSize: 17
        font.weight: Font.Bold
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
    }

    component Divider: Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: 1
        color: Theme.borderSubtle
    }

    component SettingCard: Rectangle {
        default property alias body: innerCol.data
        Layout.fillWidth: true
        Layout.preferredHeight: innerCol.implicitHeight + 28
        radius: Theme.panelRadius
        color: Theme.bgCard
        border.width: 1
        border.color: Theme.borderSubtle
        clip: true
        ColumnLayout {
            id: innerCol
            anchors.fill: parent
            anchors.margins: 14
            spacing: 12
        }
    }
}
