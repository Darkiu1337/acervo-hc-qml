pragma Singleton
import QtQuick

QtObject {
    // Live Omarchy theme bindings
    readonly property bool isDark: Omarchy.isDark
    readonly property string themeName: Omarchy.themeName

    // Base palette from Omarchy
    readonly property color bg: Omarchy.background
    readonly property color bgDark: Omarchy.darkBackground
    readonly property color bgDeep: Omarchy.darkerBackground
    readonly property color bgSurface: Omarchy.lighterBackground
    readonly property color selection: Omarchy.selection

    // Refined tonal elevation surfaces (clear depth hierarchy, zero harsh pure-black voids)
    readonly property color bgCanvas: bg
    readonly property color bgRail: bgDark
    readonly property color bgToolbar: Qt.tint(bgDark, Qt.rgba(fg.r, fg.g, fg.b, isDark ? 0.015 : 0.01))
    readonly property color bgCard: Qt.tint(bg, Qt.rgba(fg.r, fg.g, fg.b, isDark ? 0.032 : 0.02))
    readonly property color bgCardHover: bgSurface
    readonly property color bgElevated: Qt.lighter(bgSurface, isDark ? 1.12 : 1.0)
    readonly property color bgInput: bgDeep

    readonly property color fg: Omarchy.foreground
    readonly property color fgMuted: Omarchy.darkForeground
    readonly property color fgLight: Omarchy.lightForeground
    readonly property color fgBright: Omarchy.brightForeground
    readonly property color muted: Omarchy.muted

    readonly property color accent: Omarchy.accent
    readonly property color accentHover: Qt.lighter(accent, 1.12)
    readonly property color accentFg: {
        var c = accent
        var f = function(v) { return v <= 0.04045 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4) }
        var lum = 0.2126 * f(c.r) + 0.7152 * f(c.g) + 0.0722 * f(c.b)
        return lum > 0.179 ? "#050505" : "#ffffff"
    }

    readonly property color red: Omarchy.red
    readonly property color yellow: Omarchy.yellow
    readonly property color orange: Omarchy.orange
    readonly property color green: Omarchy.green
    readonly property color cyan: Omarchy.cyan
    readonly property color blue: Omarchy.blue
    readonly property color magenta: Omarchy.magenta
    readonly property color brown: Omarchy.brown

    // Crisp hairline borders & interactive fills
    readonly property color borderSubtle: Qt.rgba(fg.r, fg.g, fg.b, isDark ? 0.07 : 0.10)
    readonly property color borderNormal: Qt.rgba(fg.r, fg.g, fg.b, isDark ? 0.13 : 0.18)
    readonly property color borderStrong: Qt.rgba(fg.r, fg.g, fg.b, isDark ? 0.24 : 0.30)
    readonly property color hoverFill: Qt.rgba(fg.r, fg.g, fg.b, isDark ? 0.065 : 0.055)
    readonly property color activeFill: Qt.rgba(fg.r, fg.g, fg.b, isDark ? 0.115 : 0.095)
    readonly property color accentSubtle: Qt.rgba(accent.r, accent.g, accent.b, isDark ? 0.15 : 0.13)
    readonly property color accentBorder: Qt.rgba(accent.r, accent.g, accent.b, 0.55)
    readonly property color scrim: Qt.rgba(0.0, 0.0, 0.0, 0.78)

    // Typography
    readonly property string fontSans: "Liberation Sans, Inter, Noto Sans, sans-serif"
    readonly property string fontMono: "JetBrainsMono Nerd Font, JetBrains Mono, monospace"

    // Crisp sharp radii (anomalyco-style)
    readonly property int rXs: 3
    readonly property int rSm: 4
    readonly property int rMd: 5
    readonly property int rLg: 6
    readonly property int rFull: 999

    readonly property int spXs: 4
    readonly property int spSm: 8
    readonly property int spMd: 12
    readonly property int spLg: 16
    readonly property int spXl: 24

    function tr(key) {
        var _rev = I18n.revision
        return I18n.t(key)
    }

    function catColor(cat) {
        return Omarchy.categoryColor(cat || "")
    }

    function nsColor(ns) {
        return Omarchy.namespaceColor(ns || "")
    }

    function favColor(idx) {
        return Omarchy.favoriteColor(idx)
    }
}
