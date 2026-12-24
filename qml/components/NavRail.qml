import QtQuick
import QtQuick.Layouts
import "../theme"
import "ui"

Rectangle {
    id: rail
    property bool expanded: Settings.navExpanded
    property string activeTab: App.currentTab
    signal openAccountDialog()

    readonly property int targetWidth: expanded ? 212 : 62
    implicitWidth: targetWidth
    Layout.preferredWidth: targetWidth
    Layout.minimumWidth: 62
    Layout.maximumWidth: 212
    color: Theme.bgRail
    clip: true
    z: 10

    Behavior on Layout.preferredWidth {
        NumberAnimation { duration: 160; easing.type: Easing.OutCubic }
    }

    // Right hairline separator
    Rectangle {
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: 1
        color: Theme.borderSubtle
        z: 2
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 8
        spacing: 2

        // Brand + Collapse toggle
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 42
            radius: Theme.controlRadius
            color: brandMa.containsMouse ? Theme.surfaceHover : Qt.rgba(Theme.fg.r, Theme.fg.g, Theme.fg.b, 0)
            Behavior on color { ColorAnimation { duration: 100; easing.type: Easing.OutCubic } }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                spacing: 10

                Image {
                    source: "qrc:/AcervoHC/assets/icon/acervo-hc.png"
                    Layout.preferredWidth: 26
                    Layout.preferredHeight: 26
                    Layout.alignment: Qt.AlignVCenter
                    fillMode: Image.PreserveAspectFit
                    mipmap: true
                }

                Text {
                    visible: rail.width > 120
                    text: "Acervo H&C"
                    color: Theme.fgBright
                    font.family: Theme.fontSans
                    font.pixelSize: 14
                    font.weight: Font.Bold
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                }

                AppIcon {
                    visible: rail.width > 150
                    name: "chevron-left"
                    size: 15
                    color: Theme.fgMuted
                }
            }

            MouseArea {
                id: brandMa
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: Settings.navExpanded = !Settings.navExpanded
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            Layout.topMargin: 4
            Layout.bottomMargin: 6
            color: Theme.borderSubtle
        }

        // Section: Explorar
        Text {
            visible: rail.width > 130
            text: Theme.tr("nav.explore").toUpperCase()
            color: Theme.muted
            font.family: Theme.fontMono
            font.pixelSize: 10
            font.letterSpacing: 1.1
            Layout.leftMargin: 10
            Layout.topMargin: 2
            Layout.bottomMargin: 4
        }

        Repeater {
            model: [
                { id: "home", icon: "home", labelKey: "nav.home" },
                { id: "search", icon: "search", labelKey: "nav.search" },
                { id: "popular", icon: "flame", labelKey: "nav.popular" },
                { id: "ranklist", icon: "trophy", labelKey: "nav.ranklist" },
                { id: "xlecx", icon: "xlecx", labelKey: "nav.xlecx" },
                { id: "nhentai", icon: "nhentai", labelKey: "nav.nhentai" }
            ]
            delegate: NavItem {
                iconName: modelData.icon
                label: Theme.tr(modelData.labelKey)
                showLabel: rail.width > 120
                active: rail.activeTab === modelData.id
                onClicked: App.currentTab = modelData.id
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            Layout.topMargin: 8
            Layout.bottomMargin: 6
            color: Theme.borderSubtle
        }

        // Section: Biblioteca
        Text {
            visible: rail.width > 130
            text: Theme.tr("nav.library").toUpperCase()
            color: Theme.muted
            font.family: Theme.fontMono
            font.pixelSize: 10
            font.letterSpacing: 1.1
            Layout.leftMargin: 10
            Layout.topMargin: 2
            Layout.bottomMargin: 4
        }

        Repeater {
            model: [
                { id: "favorites", icon: "heart", labelKey: "nav.favorites" },
                { id: "watched", icon: "eye", labelKey: "nav.watched" },
                { id: "downloads", icon: "download", labelKey: "nav.downloads" },
                { id: "history", icon: "history", labelKey: "nav.history" },
                { id: "alreadyRead", icon: "check-circle", labelKey: "nav.alreadyRead" }
            ]
            delegate: NavItem {
                iconName: modelData.icon
                label: Theme.tr(modelData.labelKey)
                badge: modelData.id === "downloads" && Downloads.activeDownloads > 0
                       ? String(Downloads.activeDownloads)
                       : (modelData.id === "alreadyRead" && AlreadyRead.count > 0 ? String(AlreadyRead.count) : "")
                showLabel: rail.width > 120
                active: rail.activeTab === modelData.id
                onClicked: App.currentTab = modelData.id
            }
        }

        Item { Layout.fillHeight: true }

        // EH / EX site switcher pill
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 34
            radius: Theme.controlRadius
            color: Settings.ehSite === "EX"
                   ? (siteMa.containsMouse ? Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.22) : Theme.accentSubtle)
                   : (siteMa.pressed ? Theme.surfaceElevatedPressed : (siteMa.containsMouse ? Theme.surfaceElevatedHover : Theme.surfaceElevated))
            border.width: 1
            border.color: Settings.ehSite === "EX" ? Theme.accentBorder : (siteMa.containsMouse ? Theme.borderStrong : Theme.borderSubtle)
            Behavior on color { ColorAnimation { duration: 100; easing.type: Easing.OutCubic } }
            Behavior on border.color { ColorAnimation { duration: 100; easing.type: Easing.OutCubic } }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                spacing: 8

                Rectangle {
                    Layout.preferredWidth: 8
                    Layout.preferredHeight: 8
                    radius: 4
                    color: Settings.ehSite === "EX" ? Theme.accent : Theme.green
                    Layout.alignment: Qt.AlignVCenter
                }

                Text {
                    text: rail.width > 120
                          ? (Settings.ehSite === "EX" ? "ExHentai (EX)" : "E-Hentai (EH)")
                          : Settings.ehSite
                    color: Settings.ehSite === "EX" ? Theme.accent : Theme.fgBright
                    font.family: Theme.fontMono
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    horizontalAlignment: rail.width > 120 ? Text.AlignLeft : Text.AlignHCenter
                }
            }

            MouseArea {
                id: siteMa
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: App.toggleEhSite()
            }
        }

        // Account button
        NavItem {
            iconName: "user"
            iconColor: Cookies.ehLoggedIn ? Theme.green : Theme.fgMuted
            label: Cookies.ehLoggedIn ? (Cookies.ehUserName || ("ID " + Cookies.ehMemberId)) : "Contas"
            showLabel: rail.width > 120
            active: false
            onClicked: rail.openAccountDialog()
        }

        // Settings button
        NavItem {
            iconName: "settings"
            label: Theme.tr("nav.settings")
            badge: GoogleSync.syncing ? "sync" : ""
            showLabel: rail.width > 120
            active: rail.activeTab === "settings"
            onClicked: App.currentTab = "settings"
        }
    }

    component NavItem: Rectangle {
        property string iconName
        property color iconColor: active ? Theme.accent : (ma.containsMouse ? Theme.fgBright : Theme.fgMuted)
        property string label
        property string badge: ""
        property bool showLabel: false
        property bool active: false
        signal clicked()

        Layout.fillWidth: true
        Layout.preferredHeight: 36
        radius: Theme.controlRadius
        color: active
               ? Theme.ghostPressed
               : (ma.containsMouse ? Theme.surfaceHover : Qt.rgba(Theme.fg.r, Theme.fg.g, Theme.fg.b, 0))
        border.width: active ? 1 : 0
        border.color: Theme.borderSubtle
        Behavior on color { ColorAnimation { duration: 100; easing.type: Easing.OutCubic } }

        // Crisp inset left active accent pill
        Rectangle {
            visible: active
            anchors.left: parent.left
            anchors.leftMargin: 2
            anchors.verticalCenter: parent.verticalCenter
            width: 3
            height: 16
            radius: 2
            color: Theme.accent
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: showLabel ? 12 : 0
            anchors.rightMargin: showLabel ? 10 : 0
            spacing: 11

            Item {
                Layout.preferredWidth: showLabel ? 20 : parent.width
                Layout.fillHeight: true
                AppIcon {
                    anchors.centerIn: parent
                    name: iconName
                    size: (iconName === "nhentai" || iconName === "xlecx") ? 20 : 17
                    color: iconColor
                }
            }

            Text {
                visible: showLabel
                text: label
                color: active ? Theme.fgBright : (ma.containsMouse ? Theme.fgBright : Theme.fgLight)
                font.family: Theme.fontSans
                font.pixelSize: 13
                font.weight: active ? Font.DemiBold : Font.Normal
                Layout.fillWidth: true
                elide: Text.ElideRight
            }

            Rectangle {
                visible: showLabel && badge.length > 0
                radius: Theme.rXs
                color: Theme.accentSubtle
                border.width: 1
                border.color: Theme.accentBorder
                Layout.preferredHeight: 18
                Layout.preferredWidth: Math.max(22, badgeLbl.implicitWidth + 10)
                Text {
                    id: badgeLbl
                    anchors.centerIn: parent
                    text: badge
                    color: Theme.accent
                    font.family: Theme.fontMono
                    font.pixelSize: 10
                    font.weight: Font.DemiBold
                }
            }
        }

        MouseArea {
            id: ma
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: parent.clicked()
        }
    }
}
