import QtQuick
import QtQuick.Layouts
import "../theme"
import "ui"

DialogShell {
    id: dlg
    title: "Contas (E-Hentai / ExHentai & Xlecx)"
    dialogWidth: 560

    property int tabIndex: 0

    // Segmented tab bar
    Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: 36
        radius: Theme.rSm
        color: Theme.bgInput
        border.width: 1
        border.color: Theme.borderSubtle

        RowLayout {
            anchors.fill: parent
            anchors.margins: 3
            spacing: 4
            Repeater {
                model: ["E-Hentai / ExHentai", "Xlecx"]
                delegate: Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: Theme.rXs
                    color: dlg.tabIndex === index ? Theme.bgElevated : "transparent"
                    border.width: dlg.tabIndex === index ? 1 : 0
                    border.color: Theme.accentBorder
                    Text {
                        anchors.centerIn: parent
                        text: modelData
                        color: dlg.tabIndex === index ? Theme.accent : Theme.fgMuted
                        font.family: Theme.fontSans
                        font.pixelSize: 12
                        font.weight: dlg.tabIndex === index ? Font.DemiBold : Font.Normal
                    }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: dlg.tabIndex = index
                    }
                }
            }
        }
    }

    // E-Hentai / ExHentai Tab
    ColumnLayout {
        visible: dlg.tabIndex === 0
        Layout.fillWidth: true
        spacing: 12

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: ehStatusCol.implicitHeight + 20
            radius: Theme.rMd
            color: Theme.bgInput
            border.width: 1
            border.color: Cookies.ehLoggedIn ? Theme.green : Theme.borderSubtle

            ColumnLayout {
                id: ehStatusCol
                anchors.fill: parent
                anchors.margins: 10
                spacing: 8
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Rectangle { Layout.preferredWidth: 8; Layout.preferredHeight: 8; radius: 4; color: Cookies.ehLoggedIn ? Theme.green : Theme.muted }
                    Text {
                        text: Cookies.ehLoggedIn
                              ? ("Conectado: " + (Cookies.ehUserName || ("ID " + Cookies.ehMemberId)) + (Cookies.hasIgneous ? "  [EX OK]" : "  [Sem igneous]"))
                              : "Não conectado ao E-Hentai"
                        color: Cookies.ehLoggedIn ? Theme.green : Theme.fgMuted
                        font.family: Theme.fontSans
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                    }
                    AppButton {
                        visible: Cookies.ehLoggedIn
                        text: "Sair"
                        variant: "danger"
                        compact: true
                        onClicked: Cookies.clearEhSession()
                    }
                }
                RowLayout {
                    visible: Cookies.ehLoggedIn
                    Layout.fillWidth: true
                    spacing: 6
                    Text {
                        text: App.imageLimitInfo.limit ? ("Limite: " + App.imageLimitInfo.current + " / " + App.imageLimitInfo.limit) : "Limite: —"
                        color: Theme.fgLight
                        font.family: Theme.fontMono
                        font.pixelSize: 11
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                    }
                    AppButton { text: "Atualizar"; compact: true; onClicked: App.fetchEhProfileAndLimit() }
                    AppButton { text: "Resetar"; compact: true; onClicked: App.resetEhImageLimit() }
                    AppButton { text: "Igneous"; compact: true; onClicked: App.refreshIgneous() }
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 5
            Text {
                text: "Importar Cookies (recomendado — ipb_member_id, ipb_pass_hash, igneous)"
                color: Theme.fgMuted
                font.family: Theme.fontSans
                font.pixelSize: 11
                font.weight: Font.DemiBold
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 74
                radius: Theme.rSm
                color: Theme.bgInput
                border.width: 1
                border.color: ehCookieEdit.activeFocus ? Theme.accent : Theme.borderNormal
                clip: true

                Flickable {
                    anchors.fill: parent
                    anchors.margins: 8
                    contentWidth: width
                    contentHeight: ehCookieEdit.implicitHeight
                    clip: true
                    TextEdit {
                        id: ehCookieEdit
                        width: parent.width
                        color: Theme.fgBright
                        selectionColor: Theme.accent
                        selectedTextColor: Theme.accentFg
                        font.family: Theme.fontMono
                        font.pixelSize: 11
                        wrapMode: TextEdit.Wrap
                        selectByMouse: true
                        Text {
                            visible: ehCookieEdit.text.length === 0
                            text: "ipb_member_id=...; ipb_pass_hash=...; igneous=..."
                            color: Theme.muted
                            font: ehCookieEdit.font
                        }
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            AppButton {
                text: "Abrir login no navegador"
                iconName: "external"
                variant: "ghost"
                compact: true
                onClicked: App.openExternalUrl("https://forums.e-hentai.org/index.php?act=Login&CODE=00")
            }
            Item { Layout.fillWidth: true }
            AppButton {
                text: "Importar Cookies"
                variant: "primary"
                iconName: "check"
                enabled: ehCookieEdit.text.trim().length > 0
                onClicked: { App.importEhCookies(ehCookieEdit.text); ehCookieEdit.text = "" }
            }
        }

        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.borderSubtle }

        Text { text: "Ou entrar com usuário e senha do fórum"; color: Theme.fgMuted; font.family: Theme.fontSans; font.pixelSize: 11 }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            AppInput { id: ehUser; Layout.fillWidth: true; compact: true; placeholderText: "Usuário" }
            AppInput { id: ehPass; Layout.fillWidth: true; compact: true; placeholderText: "Senha"; echoMode: TextInput.Password }
            AppButton {
                text: "Entrar"
                variant: "secondary"
                compact: true
                enabled: ehUser.text.length > 0 && ehPass.text.length > 0
                onClicked: { App.loginEh(ehUser.text, ehPass.text); ehPass.text = "" }
            }
        }
    }

    // Xlecx Tab
    ColumnLayout {
        visible: dlg.tabIndex === 1
        Layout.fillWidth: true
        spacing: 12

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 42
            radius: Theme.rMd
            color: Theme.bgInput
            border.width: 1
            border.color: Cookies.xlecxLoggedIn ? Theme.green : Theme.borderSubtle

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                spacing: 8
                Rectangle { Layout.preferredWidth: 8; Layout.preferredHeight: 8; radius: 4; color: Cookies.xlecxLoggedIn ? Theme.green : Theme.muted }
                Text {
                    text: Cookies.xlecxLoggedIn ? ("Xlecx conectado: " + (Cookies.xlecxUserName || "Sessão ativa")) : "Xlecx: visitante (posts restritos bloqueados)"
                    color: Cookies.xlecxLoggedIn ? Theme.green : Theme.fgMuted
                    font.family: Theme.fontSans
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                }
                AppButton {
                    visible: Cookies.xlecxLoggedIn
                    text: "Sair"
                    variant: "danger"
                    compact: true
                    onClicked: Cookies.clearXlecxSession()
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            AppInput { id: xlUser; Layout.fillWidth: true; compact: true; placeholderText: "Usuário ou e-mail" }
            AppInput { id: xlPass; Layout.fillWidth: true; compact: true; placeholderText: "Senha (nunca salva)"; echoMode: TextInput.Password }
            AppButton {
                text: "Entrar"
                variant: "primary"
                compact: true
                enabled: xlUser.text.length > 0 && xlPass.text.length > 0
                onClicked: { App.loginXlecx(xlUser.text, xlPass.text); xlPass.text = "" }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 5
            Text {
                text: "Ou importar cookies de sessão (contas Google): PHPSESSID, dle_user_id, dle_password"
                color: Theme.fgMuted
                font.family: Theme.fontSans
                font.pixelSize: 11
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 66
                radius: Theme.rSm
                color: Theme.bgInput
                border.width: 1
                border.color: xlCookieEdit.activeFocus ? Theme.accent : Theme.borderNormal
                clip: true

                Flickable {
                    anchors.fill: parent
                    anchors.margins: 8
                    contentWidth: width
                    contentHeight: xlCookieEdit.implicitHeight
                    clip: true
                    TextEdit {
                        id: xlCookieEdit
                        width: parent.width
                        color: Theme.fgBright
                        selectionColor: Theme.accent
                        selectedTextColor: Theme.accentFg
                        font.family: Theme.fontMono
                        font.pixelSize: 11
                        wrapMode: TextEdit.Wrap
                        selectByMouse: true
                        Text {
                            visible: xlCookieEdit.text.length === 0
                            text: "dle_user_id=...; dle_password=...; PHPSESSID=..."
                            color: Theme.muted
                            font: xlCookieEdit.font
                        }
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }
            AppButton {
                text: "Importar Cookies Xlecx"
                variant: "primary"
                iconName: "check"
                enabled: xlCookieEdit.text.trim().length > 0
                onClicked: { App.importXlecxCookies(xlCookieEdit.text); xlCookieEdit.text = "" }
            }
        }
    }
}
