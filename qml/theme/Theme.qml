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

    // Precomputed unified Rune surface & color tokens (zero per-frame JS blending)
    readonly property color surface: Omarchy.surface
    readonly property color surfaceElevated: Omarchy.surfaceElevated
    readonly property color surfaceElevatedHover: Omarchy.surfaceElevatedHover
    readonly property color surfaceElevatedPressed: Omarchy.surfaceElevatedPressed
    readonly property color surfaceRecessed: Omarchy.surfaceRecessed
    readonly property color surfaceHover: Omarchy.surfaceHover
    readonly property color ghostPressed: Omarchy.ghostPressed
    readonly property color surfaceHighlight: Omarchy.surfaceHighlight
    readonly property color textSecondary: Omarchy.textSecondary
    readonly property color textMuted: Omarchy.textMuted
    readonly property color accentForeground: Omarchy.accentForeground
    readonly property color dangerForeground: Omarchy.dangerForeground

    // Semantic surface aliases for Acervo views
    readonly property color bgCanvas: bg
    readonly property color bgRail: bgDark
    readonly property color bgToolbar: surface
    readonly property color bgCard: surface
    readonly property color bgCardHover: surfaceElevated
    readonly property color bgElevated: surfaceElevated
    readonly property color bgElevatedHover: surfaceElevatedHover
    readonly property color bgElevatedPressed: surfaceElevatedPressed
    readonly property color bgInput: surfaceRecessed

    readonly property color fg: Omarchy.foreground
    readonly property color fgMuted: Omarchy.darkForeground
    readonly property color fgLight: Omarchy.lightForeground
    readonly property color fgBright: Omarchy.brightForeground
    readonly property color muted: Omarchy.muted

    readonly property color accent: Omarchy.accent
    readonly property color accentHover: Qt.lighter(accent, 1.08)
    readonly property color accentFg: Omarchy.accentForeground
    readonly property color dangerFg: Omarchy.dangerForeground

    readonly property color red: Omarchy.red
    readonly property color yellow: Omarchy.yellow
    readonly property color orange: Omarchy.orange
    readonly property color green: Omarchy.green
    readonly property color cyan: Omarchy.cyan
    readonly property color blue: Omarchy.blue
    readonly property color magenta: Omarchy.magenta
    readonly property color brown: Omarchy.brown

    // Crisp hairline borders & interactive fills
    readonly property color borderSubtle: Omarchy.borderSubtle
    readonly property color borderNormal: Qt.rgba(fg.r, fg.g, fg.b, isDark ? 0.15 : 0.17)
    readonly property color borderStrong: Omarchy.borderStrong
    readonly property color hoverFill: Omarchy.surfaceHover
    readonly property color activeFill: Omarchy.ghostPressed
    readonly property color accentSubtle: Qt.rgba(accent.r, accent.g, accent.b, isDark ? 0.15 : 0.13)
    readonly property color accentBorder: Qt.rgba(accent.r, accent.g, accent.b, 0.55)
    readonly property color scrim: Qt.rgba(0.0, 0.0, 0.0, 0.78)

    // Resolved single-family system fonts from QFontDatabase (fixes Qt CSS comma-list bug)
    readonly property string fontSans: Omarchy.uiFont
    readonly property string fontMono: Omarchy.monoFont

    // Unified Rune / Hyprland-synced radii
    readonly property int controlRadius: Omarchy.controlRadius
    readonly property int panelRadius: Omarchy.panelRadius
    readonly property int rXs: Math.max(3, Omarchy.controlRadius - 2)
    readonly property int rSm: Omarchy.controlRadius
    readonly property int rMd: Omarchy.controlRadius
    readonly property int rLg: Omarchy.panelRadius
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
