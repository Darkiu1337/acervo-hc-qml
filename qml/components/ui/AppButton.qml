import QtQuick
import QtQuick.Layouts
import "../../theme"

Rectangle {
    id: btn
    property string text: ""
    property string iconName: ""
    property string variant: "secondary" // primary, secondary, ghost, danger, accent-subtle
    property bool active: false
    property bool compact: false
    property string tooltip: ""
    signal clicked()

    readonly property bool iconOnly: text.length === 0 && iconName.length > 0
    readonly property int hPad: iconOnly ? 0 : (compact ? 10 : 14)

    implicitHeight: compact ? 28 : 34
    implicitWidth: iconOnly ? implicitHeight : Math.max(implicitHeight, row.implicitWidth + hPad * 2)
    radius: Theme.rSm
    opacity: enabled ? 1.0 : 0.45

    color: {
        if (!enabled) return variant === "ghost" ? "transparent" : Theme.bgCard
        if (variant === "primary") return ma.pressed ? Qt.darker(Theme.accent, 1.12) : (ma.containsMouse ? Theme.accentHover : Theme.accent)
        if (variant === "accent-subtle" || active) return ma.pressed ? Theme.activeFill : Theme.accentSubtle
        if (variant === "danger") return ma.containsMouse ? Qt.rgba(Theme.red.r, Theme.red.g, Theme.red.b, 0.22) : Qt.rgba(Theme.red.r, Theme.red.g, Theme.red.b, 0.12)
        if (variant === "ghost") return ma.pressed ? Theme.activeFill : (ma.containsMouse ? Theme.hoverFill : "transparent")
        return ma.pressed ? Theme.activeFill : (ma.containsMouse ? Theme.bgElevated : Theme.bgCard)
    }

    border.width: (variant === "primary" || (variant === "ghost" && !active)) ? 0 : 1
    border.color: {
        if (variant === "accent-subtle" || active) return Theme.accentBorder
        if (variant === "danger") return Qt.rgba(Theme.red.r, Theme.red.g, Theme.red.b, 0.5)
        return ma.containsMouse ? Theme.borderStrong : Theme.borderNormal
    }

    Behavior on color { ColorAnimation { duration: 90; easing.type: Easing.OutCubic } }
    Behavior on border.color { ColorAnimation { duration: 90; easing.type: Easing.OutCubic } }

    readonly property color fgColor: {
        if (!enabled) return Theme.muted
        if (variant === "primary") return Theme.accentFg
        if (variant === "accent-subtle" || active) return Theme.accent
        if (variant === "danger") return Theme.red
        return ma.containsMouse ? Theme.fgBright : Theme.fg
    }

    Row {
        id: row
        anchors.centerIn: parent
        spacing: 6

        AppIcon {
            visible: btn.iconName.length > 0
            name: btn.iconName
            size: btn.compact ? 14 : 15
            color: btn.fgColor
            anchors.verticalCenter: parent.verticalCenter
        }

        Text {
            visible: btn.text.length > 0
            text: btn.text
            color: btn.fgColor
            font.family: Theme.fontSans
            font.pixelSize: btn.compact ? 12 : 13
            font.weight: (btn.variant === "primary" || btn.active) ? Font.DemiBold : Font.Medium
            anchors.verticalCenter: parent.verticalCenter
        }
    }

    MouseArea {
        id: ma
        anchors.fill: parent
        enabled: btn.enabled
        hoverEnabled: true
        cursorShape: btn.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: btn.clicked()
    }
}
