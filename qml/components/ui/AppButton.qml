import QtQuick
import QtQuick.Controls
import "../../theme"

// Tactile Rune-style button: precomputed flicker-free opaque/same-RGB hover colors,
// 1px top specular highlight on solid buttons, press scale, and lazy ToolTip.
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
    readonly property int hPad: iconOnly ? 0 : (compact ? 9 : 12)
    readonly property bool isSolidSecondary: variant === "secondary" && !active

    implicitHeight: compact ? 26 : 30
    implicitWidth: iconOnly ? implicitHeight : Math.max(implicitHeight, row.implicitWidth + hPad * 2)
    radius: Theme.controlRadius
    opacity: enabled ? 1.0 : 0.45

    scale: (enabled && ma.pressed) ? 0.97 : 1.0
    Behavior on scale { NumberAnimation { duration: 70; easing.type: Easing.OutCubic } }

    color: {
        if (!enabled) {
            return variant === "ghost"
                   ? Qt.rgba(Theme.fg.r, Theme.fg.g, Theme.fg.b, 0)
                   : Theme.surfaceElevated
        }
        if (variant === "primary") {
            return ma.pressed ? Qt.darker(Theme.accent, 1.15) : (ma.containsMouse ? Qt.lighter(Theme.accent, 1.08) : Theme.accent)
        }
        if (variant === "accent-subtle" || active) {
            return ma.pressed
                   ? Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.28)
                   : (ma.containsMouse ? Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.22)
                                       : Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.14))
        }
        if (variant === "danger") {
            return ma.pressed
                   ? Qt.rgba(Theme.red.r, Theme.red.g, Theme.red.b, 0.30)
                   : (ma.containsMouse ? Qt.rgba(Theme.red.r, Theme.red.g, Theme.red.b, 0.22)
                                       : Qt.rgba(Theme.red.r, Theme.red.g, Theme.red.b, 0.12))
        }
        if (variant === "ghost") {
            if (ma.pressed) return Theme.ghostPressed
            if (ma.containsMouse) return Theme.surfaceHover
            return Qt.rgba(Theme.fg.r, Theme.fg.g, Theme.fg.b, 0)
        }
        if (ma.pressed) return Theme.surfaceElevatedPressed
        if (ma.containsMouse) return Theme.surfaceElevatedHover
        return Theme.surfaceElevated
    }

    border.width: (variant === "ghost" && !active) ? 0 : 1
    border.color: {
        if (variant === "primary") return Theme.accent
        if (variant === "accent-subtle" || active) return Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.50)
        if (variant === "danger") return Qt.rgba(Theme.red.r, Theme.red.g, Theme.red.b, 0.50)
        return ma.containsMouse ? Theme.borderStrong : Theme.borderSubtle
    }

    Behavior on color { ColorAnimation { duration: 100; easing.type: Easing.OutCubic } }
    Behavior on border.color { ColorAnimation { duration: 100; easing.type: Easing.OutCubic } }

    readonly property color fgColor: {
        if (!enabled) return Theme.textMuted
        if (variant === "primary") return Theme.accentForeground
        if (variant === "accent-subtle" || active) return Theme.accent
        if (variant === "danger") return Theme.red
        return ma.containsMouse ? Theme.fgBright : Theme.fg
    }

    Row {
        id: row
        anchors.centerIn: parent
        spacing: btn.compact ? 5 : 6

        AppIcon {
            visible: btn.iconName.length > 0
            name: btn.iconName
            size: btn.compact ? 13 : 14
            color: btn.fgColor
            anchors.verticalCenter: parent.verticalCenter
        }

        Text {
            visible: btn.text.length > 0
            text: btn.text
            color: btn.fgColor
            font.family: Theme.fontSans
            font.pixelSize: btn.compact ? 11 : 12
            font.weight: (btn.variant === "primary" || btn.variant === "danger" || btn.active) ? Font.DemiBold : Font.Medium
            anchors.verticalCenter: parent.verticalCenter
        }
    }

    // Lazy ToolTip instantiated only while hovered so idle buttons hold zero popups
    Loader {
        active: btn.tooltip.length > 0 && ma.containsMouse && !ma.pressed
        sourceComponent: ToolTip {
            id: tip
            visible: true
            delay: 650
            y: btn.height + 8
            padding: 0
            text: btn.tooltip
            contentItem: Text {
                text: tip.text
                font.pixelSize: 11
                font.family: Theme.fontSans
                color: Theme.fg
                leftPadding: 9
                rightPadding: 9
                topPadding: 5
                bottomPadding: 5
            }
            background: Rectangle {
                color: Theme.surfaceElevated
                border.width: 1
                border.color: Theme.borderStrong
                radius: Theme.controlRadius
            }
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
