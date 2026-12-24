import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../theme"
import "../components/ui"

Popup {
    id: lockRoot
    parent: Overlay.overlay
    x: 0
    y: 0
    width: parent ? parent.width : 0
    height: parent ? parent.height : 0
    padding: 0
    modal: true
    focus: true
    z: 1000
    closePolicy: Popup.NoAutoClose
    visible: Security.locked || Security.blurred

    property string errMsg: ""

    onVisibleChanged: {
        if (visible && Security.locked) {
            errMsg = ""
            pwdInput.forceInputFocus()
        }
    }

    Connections {
        target: Security
        function onStateChanged() {
            if (Security.locked) {
                lockRoot.errMsg = ""
                pwdInput.forceInputFocus()
            }
        }
    }

    background: Rectangle {
        color: Theme.bgDeep
        opacity: 1.0
        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.AllButtons
            onWheel: function(w) { w.accepted = true }
        }
    }

    contentItem: FocusScope {
        anchors.fill: parent
        focus: true
        Keys.onPressed: function(event) {
            // Trap all keyboard events while locked/blurred so shortcuts & reader cannot be controlled underneath
            event.accepted = true
        }

        Rectangle {
            visible: Security.locked
            anchors.centerIn: parent
            width: Math.min(360, parent.width - 32)
            height: col.implicitHeight + 40
            radius: Theme.panelRadius
            color: Theme.bgRail
            border.width: 1
            border.color: Theme.borderStrong

            ColumnLayout {
                id: col
                anchors.fill: parent
                anchors.margins: 20
                spacing: 14

                AppIcon { name: "lock"; size: 28; color: Theme.accent; Layout.alignment: Qt.AlignHCenter }
                Text { text: "Acervo H&C Bloqueado"; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 16; font.weight: Font.Bold; Layout.alignment: Qt.AlignHCenter }

                AppInput {
                    id: pwdInput
                    Layout.fillWidth: true
                    echoMode: TextInput.Password
                    clearable: false
                    placeholderText: "Digite sua senha..."
                    onAccepted: lockRoot.attempt()
                }

                Text { visible: lockRoot.errMsg.length > 0; text: lockRoot.errMsg; color: Theme.red; font.family: Theme.fontSans; font.pixelSize: 12; Layout.alignment: Qt.AlignHCenter }

                AppButton { Layout.fillWidth: true; variant: "primary"; text: "Desbloquear"; onClicked: lockRoot.attempt() }
            }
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
