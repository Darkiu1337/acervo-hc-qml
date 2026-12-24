import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../theme"
import "../components/ui"

Rectangle {
    id: drawer
    property bool open: false
    signal closed()

    width: open ? Math.min(340, Math.round(parent.width * 0.44)) : 0
    visible: width > 0
    color: Theme.bgRail
    z: 35
    clip: true

    Behavior on width { NumberAnimation { duration: 170; easing.type: Easing.OutCubic } }

    // Block all clicks, hovers, and unhandled wheel events from passing through to the viewer behind
    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.AllButtons
        z: -1
        onWheel: function(wheel) { wheel.accepted = true }
    }

    Rectangle { anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; width: 1; color: Theme.borderNormal }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true; Layout.preferredHeight: 54; color: Theme.bgToolbar
            Rectangle { anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.right: parent.right; height: 1; color: Theme.borderSubtle }
            RowLayout {
                anchors.fill: parent; anchors.leftMargin: 16; anchors.rightMargin: 12
                Text { text: "Ajustes do Leitor"; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 14; font.weight: Font.Bold; Layout.fillWidth: true }
                AppButton { compact: true; variant: "ghost"; iconName: "close"; onClicked: drawer.closed() }
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            Flickable {
                id: drawerFlick
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                anchors.right: drawerScroll.left
                contentWidth: width; contentHeight: col.implicitHeight + 32; clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: drawerScroll

                ColumnLayout {
                    id: col
                    width: Math.max(0, Math.min(340, Math.round((drawer.parent ? drawer.parent.width : 340) * 0.44)) - 32)
                    x: 16; y: 14; spacing: 14

                    Text { text: "LAYOUT E PÁGINAS"; color: Theme.muted; font.family: Theme.fontMono; font.pixelSize: 10; font.letterSpacing: 1.0 }

                    AppToggle { Layout.fillWidth: true; text: "Dividir páginas largas"; checked: Settings.splitWidePages; onToggled: function(c) { Settings.splitWidePages = c } }
                    AppToggle { Layout.fillWidth: true; text: "Inverter ordem das metades"; checked: Settings.reverseSplitWidePages; onToggled: function(c) { Settings.reverseSplitWidePages = c } }
                    AppToggle { Layout.fillWidth: true; text: "Isolar primeira página (capa)"; checked: Settings.displayFirstPageAlone; onToggled: function(c) { Settings.displayFirstPageAlone = c } }
                    AppToggle { Layout.fillWidth: true; text: "Alinhar ao topo com zoom"; checked: Settings.alignToTopWhenTurnPage; onToggled: function(c) { Settings.alignToTopWhenTurnPage = c } }
                    AppToggle { Layout.fillWidth: true; text: "Setas movem imagem com zoom"; description: "Com Ctrl ou Alt + ←/→ sempre troca de página"; checked: Settings.arrowPanWhenZoomed; onToggled: function(c) { Settings.arrowPanWhenZoomed = c } }

                    ColumnLayout {
                        Layout.fillWidth: true; spacing: 4
                        visible: Settings.arrowPanWhenZoomed
                        Text { text: "Movimento das setas (zoom): " + Settings.arrowPanStepPercent + "% da tela"; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 12; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                        AppSlider { Layout.fillWidth: true; from: 4; to: 40; stepSize: 2; value: Settings.arrowPanStepPercent; onMoved: function(v) { Settings.arrowPanStepPercent = Math.round(v) } }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Text { text: "Animação de passada"; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 12; Layout.fillWidth: true; elide: Text.ElideRight }
                        AppSelect {
                            compact: true; Layout.preferredWidth: 148; Layout.minimumWidth: 100
                            model: ["Deslizar suave", "Deslizar completo", "Esmaecer (Fade)", "Instantâneo"]
                            currentIndex: Math.max(0, ["slideFade", "slide", "fade", "none"].indexOf(Settings.pageTurnTransition))
                            onActivated: function(i) { Settings.pageTurnTransition = ["slideFade", "slide", "fade", "none"][i] }
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true; spacing: 4
                        visible: Settings.pageTurnTransition !== "none"
                        Text { text: "Velocidade da passada: " + Settings.pageTurnDurationMs + " ms"; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 12; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                        AppSlider { Layout.fillWidth: true; from: 80; to: 400; stepSize: 20; value: Settings.pageTurnDurationMs; onMoved: function(v) { Settings.pageTurnDurationMs = Math.round(v) } }
                    }

                    AppToggle { Layout.fillWidth: true; text: "Tira de miniaturas no HUD"; checked: Settings.showThumbnails; onToggled: function(c) { Settings.showThumbnails = c } }
                    AppToggle { Layout.fillWidth: true; text: "Barra de status no canto"; checked: Settings.showStatusInfo; onToggled: function(c) { Settings.showStatusInfo = c } }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Text { text: "Passo de zoom"; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 12; Layout.fillWidth: true; elide: Text.ElideRight }
                        AppSelect {
                            compact: true; Layout.preferredWidth: 96; Layout.minimumWidth: 80
                            model: ["5%", "8%", "12%", "20%"]
                            currentIndex: Math.max(0, [5, 8, 12, 20].indexOf(Settings.zoomStepPercent))
                            onActivated: function(i) { Settings.zoomStepPercent = [5, 8, 12, 20][i] }
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true; spacing: 4
                        Text { text: "Largura vertical: " + Settings.imageRegionWidthRatio + "%"; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 12; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                        AppSlider { Layout.fillWidth: true; from: 35; to: 100; stepSize: 5; value: Settings.imageRegionWidthRatio; onMoved: function(v) { Settings.imageRegionWidthRatio = Math.round(v) } }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true; spacing: 4
                        Text { text: "Intervalo Auto-Mode: " + Settings.autoModeInterval.toFixed(1) + "s"; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 12; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                        AppSlider { Layout.fillWidth: true; from: 0.5; to: 15.0; stepSize: 0.5; value: Settings.autoModeInterval; onMoved: function(v) { Settings.autoModeInterval = v } }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Text { text: "Zonas de clique"; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 12; Layout.fillWidth: true; elide: Text.ElideRight }
                        AppSelect {
                            compact: true; Layout.preferredWidth: 148; Layout.minimumWidth: 100
                            model: ["Clássico", "Vertical"]
                            currentIndex: Settings.tapZonePreset === "vertical" ? 1 : 0
                            onActivated: function(i) { Settings.tapZonePreset = (i === 1 ? "vertical" : "classic") }
                        }
                    }

                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.borderSubtle }
                    Text { text: "UPSCALE NEURAL (VULKAN)"; color: Theme.muted; font.family: Theme.fontMono; font.pixelSize: 10; font.letterSpacing: 1.0 }

                    AppToggle { Layout.fillWidth: true; text: "Ativar globalmente"; checked: Settings.enableNeuralUpscale; onToggled: function(c) { Settings.enableNeuralUpscale = c } }

                    AppSelect {
                        Layout.fillWidth: true
                        compact: true
                        model: NeuralUpscale.models.map(function(m) { return m.label + (m.installed ? " ✓" : "") })
                        currentIndex: Settings.neuralUpscaleModel
                        onActivated: function(i) { Settings.neuralUpscaleModel = i }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Text { text: "Escala"; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 12; Layout.fillWidth: true; elide: Text.ElideRight }
                        AppSelect {
                            compact: true; Layout.preferredWidth: 110; Layout.minimumWidth: 84
                            model: ["Auto", "2×", "3×", "4×"]
                            currentIndex: Math.max(0, [0, 2, 3, 4].indexOf(Settings.neuralUpscaleScale))
                            onActivated: function(i) { Settings.neuralUpscaleScale = [0, 2, 3, 4][i] }
                        }
                    }

                    Text {
                        text: "Atalhos: +/- zoom · 0 reset · Setas movem c/ zoom · Ctrl/Alt+←/→ página · F11 Tela cheia · Space HUD · U Vulkan · G Ir p/ pág · Esc Sair"
                        color: Theme.muted
                        font.family: Theme.fontMono
                        font.pixelSize: 10
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                }
            }

            AppScrollBar {
                id: drawerScroll
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.right: parent.right
                anchors.rightMargin: 2
            }
        }
    }
}
