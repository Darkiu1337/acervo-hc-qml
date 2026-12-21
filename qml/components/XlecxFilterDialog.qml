import QtQuick
import QtQuick.Layouts
import "../theme"
import "ui"

DialogShell {
    id: dlg
    title: "Filtros Xlecx"
    dialogWidth: 620

    property int selectedCat: 0
    property string selectedSort: "date"
    property var includeTags: []
    property var excludeTags: []

    function openWith(f) {
        selectedCat = f.categoryId || 0
        selectedSort = f.sort || "date"
        artistField.text = f.artist || ""
        parodyField.text = f.parody || ""
        groupField.text = f.group || ""
        includeTags = f.includeTags ? f.includeTags.slice() : []
        excludeTags = f.excludeTags ? f.excludeTags.slice() : []
        tagSearchField.text = ""
        open = true
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 6
        Text { text: "Categoria"; color: Theme.fgMuted; font.family: Theme.fontSans; font.pixelSize: 11; font.weight: Font.DemiBold }
        Flow {
            Layout.fillWidth: true
            spacing: 6
            Repeater {
                model: Browse.xlecxCategories
                delegate: AppChip {
                    text: modelData.label
                    compact: true
                    active: dlg.selectedCat === modelData.id
                    onClicked: dlg.selectedCat = modelData.id
                }
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 8
        ColumnLayout {
            Layout.fillWidth: true; spacing: 4
            Text { text: "Artista"; color: Theme.fgMuted; font.family: Theme.fontSans; font.pixelSize: 11 }
            AppInput { id: artistField; Layout.fillWidth: true; compact: true; placeholderText: "Nome do artista" }
        }
        ColumnLayout {
            Layout.fillWidth: true; spacing: 4
            Text { text: "Paródia"; color: Theme.fgMuted; font.family: Theme.fontSans; font.pixelSize: 11 }
            AppInput { id: parodyField; Layout.fillWidth: true; compact: true; placeholderText: "Obra / série" }
        }
        ColumnLayout {
            Layout.fillWidth: true; spacing: 4
            Text { text: "Grupo"; color: Theme.fgMuted; font.family: Theme.fontSans; font.pixelSize: 11 }
            AppInput { id: groupField; Layout.fillWidth: true; compact: true; placeholderText: "Círculo / grupo" }
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 6
        RowLayout {
            Layout.fillWidth: true
            Text {
                text: "Tags (clique esquerdo = incluir, direito = excluir)"
                color: Theme.fgMuted
                font.family: Theme.fontSans
                font.pixelSize: 11
                font.weight: Font.DemiBold
                Layout.fillWidth: true
                elide: Text.ElideRight
            }
            Text {
                text: "+" + dlg.includeTags.length + " / -" + dlg.excludeTags.length
                color: Theme.accent
                font.family: Theme.fontMono
                font.pixelSize: 11
            }
        }
        AppInput {
            id: tagSearchField
            Layout.fillWidth: true
            compact: true
            leadingIcon: "search"
            placeholderText: "Filtrar entre " + Browse.xlecxTags.length + " tags do Xlecx..."
        }
        Flow {
            Layout.fillWidth: true
            spacing: 5
            Repeater {
                model: {
                    var q = tagSearchField.text.trim().toLowerCase()
                    var out = []
                    var all = Browse.xlecxTags
                    for (var i = 0; i < all.length && out.length < 36; ++i) {
                        if (!q || all[i].label.toLowerCase().indexOf(q) >= 0) out.push(all[i])
                    }
                    return out
                }
                delegate: Rectangle {
                    readonly property bool inc: dlg.includeTags.indexOf(modelData.slug) >= 0
                    readonly property bool exc: dlg.excludeTags.indexOf(modelData.slug) >= 0
                    height: 24
                    width: tl.implicitWidth + 14
                    radius: Theme.rSm
                    color: inc ? Theme.accentSubtle : (exc ? Qt.rgba(Theme.red.r, Theme.red.g, Theme.red.b, 0.2) : Theme.bgInput)
                    border.width: 1
                    border.color: inc ? Theme.accent : (exc ? Theme.red : Theme.borderSubtle)
                    Text {
                        id: tl
                        anchors.centerIn: parent
                        text: (inc ? "+" : (exc ? "-" : "")) + modelData.label
                        color: inc ? Theme.accent : (exc ? Theme.red : Theme.fgLight)
                        font.family: Theme.fontSans
                        font.pixelSize: 11
                    }
                    MouseArea {
                        anchors.fill: parent
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        cursorShape: Qt.PointingHandCursor
                        onClicked: function(m) {
                            var incA = dlg.includeTags.slice()
                            var excA = dlg.excludeTags.slice()
                            var s = modelData.slug
                            if (m.button === Qt.RightButton) {
                                var ii = incA.indexOf(s); if (ii >= 0) incA.splice(ii, 1)
                                var ei = excA.indexOf(s); if (ei >= 0) excA.splice(ei, 1); else excA.push(s)
                            } else {
                                var ei2 = excA.indexOf(s); if (ei2 >= 0) excA.splice(ei2, 1)
                                var ii2 = incA.indexOf(s); if (ii2 >= 0) incA.splice(ii2, 1); else incA.push(s)
                            }
                            dlg.includeTags = incA
                            dlg.excludeTags = excA
                        }
                    }
                }
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.topMargin: 6
        spacing: 8
        AppButton {
            text: Theme.tr("action.reset")
            variant: "ghost"
            onClicked: {
                Browse.setXlecxFilter({ sort: "date", order: "desc", categoryId: 0, artist: "", parody: "", group: "", includeTags: [], excludeTags: [], keyword: "" })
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
                Browse.setXlecxFilter({
                    sort: dlg.selectedSort,
                    order: dlg.selectedSort === "title" ? "asc" : "desc",
                    categoryId: dlg.selectedCat,
                    artist: artistField.text.trim(),
                    parody: parodyField.text.trim(),
                    group: groupField.text.trim(),
                    includeTags: dlg.includeTags,
                    excludeTags: dlg.excludeTags,
                    keyword: ""
                })
                dlg.open = false
            }
        }
    }
}
