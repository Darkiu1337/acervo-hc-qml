import QtQuick
import QtQuick.Layouts
import "../theme"
import "ui"

DialogShell {
    id: dlg
    title: "Favoritar no E-Hentai"
    dialogWidth: 460

    property int selectedSlot: 0

    function openPicker() {
        selectedSlot = Math.max(0, Detail.detail.favoriteTagIndex || 0)
        noteField.text = ""
        Detail.loadFavoritePopup()
        open = true
    }

    Connections {
        target: Detail
        function onExtraChanged() {
            if (!dlg.open) return
            if (Detail.favoritePopup.currentNote !== undefined) {
                noteField.text = Detail.favoritePopup.currentNote || ""
            }
            if (Detail.favoritePopup.currentSlot !== undefined && Detail.favoritePopup.currentSlot >= 0) {
                dlg.selectedSlot = Detail.favoritePopup.currentSlot
            }
        }
    }

    GridLayout {
        Layout.fillWidth: true
        columns: 2
        columnSpacing: 8
        rowSpacing: 8

        Repeater {
            model: 10
            delegate: Rectangle {
                readonly property string slotName: (Detail.favoritePopup.slotNames && Detail.favoritePopup.slotNames[index])
                                                   || Settings.favoriteNames[index]
                                                   || ("Favorites " + index)
                readonly property bool sel: dlg.selectedSlot === index
                Layout.fillWidth: true
                Layout.preferredHeight: 36
                radius: Theme.rSm
                color: sel ? Theme.activeFill : (slotMa.containsMouse ? Theme.hoverFill : Theme.bgInput)
                border.width: 1
                border.color: sel ? Theme.favColor(index) : Theme.borderSubtle

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: 8
                    Rectangle { Layout.preferredWidth: 9; Layout.preferredHeight: 9; radius: 5; color: Theme.favColor(index) }
                    Text {
                        text: slotName
                        color: sel ? Theme.fgBright : Theme.fg
                        font.family: Theme.fontSans
                        font.pixelSize: 12
                        font.weight: sel ? Font.DemiBold : Font.Normal
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                    AppIcon {
                        visible: sel
                        name: "check"
                        size: 13
                        color: Theme.favColor(index)
                    }
                }
                MouseArea {
                    id: slotMa
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: dlg.selectedSlot = index
                }
            }
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 5
        Text { text: "Nota (opcional)"; color: Theme.fgMuted; font.family: Theme.fontSans; font.pixelSize: 11; font.weight: Font.DemiBold }
        AppInput {
            id: noteField
            Layout.fillWidth: true
            placeholderText: "Anotação pessoal..."
        }
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.topMargin: 4
        spacing: 8
        AppButton {
            visible: Detail.isFavorite
            text: Theme.tr("action.unfavorite")
            variant: "danger"
            iconName: "trash"
            onClicked: { Detail.removeEhFavorite(); dlg.open = false }
        }
        Item { Layout.fillWidth: true }
        AppButton { text: Theme.tr("action.cancel"); variant: "secondary"; onClicked: dlg.open = false }
        AppButton {
            text: Theme.tr("action.save")
            variant: "primary"
            iconName: "heart"
            onClicked: { Detail.saveEhFavorite(dlg.selectedSlot, noteField.text); dlg.open = false }
        }
    }
}
