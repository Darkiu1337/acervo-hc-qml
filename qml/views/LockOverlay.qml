import QtQuick
import QtQuick.Layouts
import "../theme"
import "../components/ui"

Item {
    id: lockRoot
    anchors.fill: parent
    visible: Security.locked || Security.blurred
    z: 180

    property string errMsg: ""

    Rectangle {
        anchors.fill: parent
        color: Theme.bgDeep
        opacity: Security.locked ? 0.99 : 0.96
        MouseArea { anchors.fill: parent }
    }

    Rectangle {
        visible: Security.locked
        anchors.centerIn: parent
        width: 360
        height: col.implicitHeight + 40
        radius: Theme.rLg
        color: Theme.bgRail
        border.width: 1
        border.color: Theme.borderStrong

        ColumnLayout {
            id: col
            anchors.fill: parent
            anchors.margins: 20
            spacing: 14

            AppIcon { name: "lock"; size: 28; color: Theme.accent; Layout.alignment: Qt.AlignHCenter }
            Text { text: "Acervo H&C Bloqueado"; color: Theme.fgBright; font.pixelSize: 16; font.weight: Font.Bold; Layout.alignment: Qt.AlignHCenter }

            AppInput {
                id: pwdInput
                Layout.fillWidth: true
                echoMode: TextInput.Password
                clearable: false
                placeholderText: "Digite sua senha..."
                onAccepted: attempt()
            }

            Text { visible: lockRoot.errMsg.length > 0; text: lockRoot.errMsg; color: Theme.red; font.pixelSize: 12; Layout.alignment: Qt.AlignHCenter }

            AppButton { Layout.fillWidth: true; variant: "primary"; text: "Desbloquear"; onClicked: attempt() }
        }
    }

    function attempt() {
        if (Security.unlock(pwdInput.text)) {
            pwdInput.text = ""
            errMsg = ""
        } else {
            errMsg = "Senha incorreta"
            pwdInput.selectAll()
        }
    }
}
