pragma Singleton
import QtQuick
import Zalos

QtObject {
    id: root

    readonly property color zaloBlue: ThemeManager.accentColor
    readonly property color zaloBlueHover: ThemeManager.accentHoverColor
    readonly property color zaloBlueLight: ThemeManager.accentTonalColor
    readonly property color zaloBlueTonalText: ThemeManager.accentTonalTextColor
    readonly property color onlineGreen: ThemeManager.successColor
    readonly property color badgeRed: ThemeManager.badgeColor
    readonly property color goldStar: "#F5A623"

    readonly property color accent: ThemeManager.uiAccentColor
    readonly property color activeness: ThemeManager.activenessColor
    readonly property color inactiveSubtle: ThemeManager.inactiveSubtleColor
    readonly property color inactiveDisabled: ThemeManager.inactiveDisabledColor
    readonly property color activeDisabled: ThemeManager.activeDisabledColor
    readonly property color textOnColor: "#FFFFFF"
    readonly property color textOnColorSoft: "#D9FFFFFF"
    readonly property color clearColor: "transparent"
    readonly property color textOnWarning: "#1F1400"
    readonly property color warningColor: "#F59E0B"
    readonly property color logoPlate: "#FFFFFF"
    readonly property color linkColor: ThemeManager.uiLinkColor
    readonly property string linkStyle: "<style>a{color:" + ThemeManager.linkColorHex + ";text-decoration:none}</style>"
    readonly property color mediaPlaceholder: ThemeManager.mediaPlaceholderColor
    readonly property color mediaHover: "#33000000"
    readonly property color timestampPill: ThemeManager.timestampColor
    readonly property color reactionBackground: ThemeManager.reactionSurfaceColor
    readonly property color dropOverlay: ThemeManager.dropOverlayColor

    readonly property string fontFamily: ThemeManager.systemFontFamily !== "" ? ThemeManager.systemFontFamily : ThemeManager.appFontFamily
    readonly property string fontMonoFamily: ThemeManager.monoFontFamily
    readonly property real uiScale: ThemeManager.uiScale
    readonly property bool reducedMotion: ThemeManager.reducedMotion

    function ms(duration: int): int {
        return root.reducedMotion ? 0 : duration;
    }

    readonly property real trackingDisplay: -0.5
    readonly property real trackingTitle: -0.25
    readonly property real trackingBody: 0.0
    readonly property real trackingMicro: 0.25
    readonly property real lineHeightMessage: 1.42

    function dp(px: int): int {
        return px <= 0 ? 0 : Math.max(1, Math.round(px * root.uiScale));
    }

    readonly property real roundness: ThemeManager.cornerStyle === 0 ? 0.75 : (ThemeManager.cornerStyle === 2 ? 1.35 : 1.0)

    function corner(px: int): int {
        return px <= 0 ? 0 : Math.max(1, Math.round(px * root.uiScale * root.roundness));
    }

    function avatarCorner(side: real): real {
        return ThemeManager.avatarShape === 0 ? side / 2 : Math.round(side * 0.3);
    }

    readonly property int menuGap: root.dp(10)

    function emojiPx(px: int): int {
        return Math.max(12, Math.round(px * root.uiScale));
    }

    readonly property int fontMicro: Math.max(8, Math.round(10 * root.uiScale))
    readonly property int fontTiny: Math.max(8, Math.round(11 * root.uiScale))
    readonly property int fontCaption: Math.max(9, Math.round(12 * root.uiScale))
    readonly property int fontSmall: Math.max(10, Math.round(13 * root.uiScale))
    readonly property int fontBody: Math.max(11, Math.round(14 * root.uiScale))
    readonly property int fontBodyLarge: Math.max(12, Math.round(15 * root.uiScale))
    readonly property int fontMessage: Math.max(11, Math.round(ThemeManager.messageTextSize * root.uiScale))
    readonly property int fontComposer: root.fontMessage
    readonly property int fontSubtitle: Math.max(12, Math.round(16 * root.uiScale))
    readonly property int fontTitle: Math.max(12, Math.round(16 * root.uiScale))
    readonly property int fontTitleLarge: Math.max(13, Math.round(18 * root.uiScale))
    readonly property int fontHeadline: Math.max(14, Math.round(20 * root.uiScale))
    readonly property int fontEmojiPicker: emojiPx(22)
    readonly property int fontHero: Math.max(16, Math.round(24 * root.uiScale))
    readonly property int fontDisplay: Math.max(18, Math.round(28 * root.uiScale))
    readonly property int fontEmojiStrike: emojiPx(36)

    readonly property int railWidth: dp(56)
    readonly property int sidebarWidth: dp(ThemeManager.listWidth === 0 ? 296 : (ThemeManager.listWidth === 2 ? 420 : 320))
    readonly property int sidebarMaxWidth: Math.max(dp(360), root.sidebarWidth)
    readonly property int listRowHeight: dp(ThemeManager.listDensity === 0 ? 54 : (ThemeManager.listDensity === 2 ? 78 : 66))
    readonly property int listAvatarSize: ThemeManager.listDensity === 0 ? 38 : (ThemeManager.listDensity === 2 ? 52 : 44)

    function sidebarWidthIn(windowWidth: real): int {
        const share = Math.round(windowWidth * (ThemeManager.listWidth === 2 ? 0.42 : 0.34));
        return Math.max(root.dp(260), Math.min(root.sidebarWidth, share));
    }

    readonly property int spacingTiny: dp(4)
    readonly property int spacingSmall: dp(8)
    readonly property int spacingMedium: dp(12)
    readonly property int spacingLarge: dp(20)
    readonly property int spacingXLarge: dp(24)

    readonly property int radiusSmall: corner(8)
    readonly property int radiusMedium: corner(12)
    readonly property int radiusLarge: corner(16)
    readonly property int bubbleRadius: corner(14)
    readonly property int bubbleJoinRadius: corner(5)
    readonly property int radiusRound: 999

    readonly property int animInstant: ms(90)
    readonly property int animFast: ms(130)
    readonly property int animNormal: ms(190)
    readonly property int animSlow: ms(250)
    readonly property int animSpring: ms(260)

    readonly property int glassBlur: dp(2)
    readonly property color glassTint: ThemeManager.glassTintColor
    readonly property bool glassEnabled: ThemeManager.effectiveGlassEffects
    readonly property color glassSurface: root.glassEnabled
        ? (ThemeManager.isDarkMode ? Qt.rgba(22 / 255, 24 / 255, 32 / 255, 0.86)
                                   : Qt.rgba(252 / 255, 252 / 255, 255 / 255, 0.88))
        : ThemeManager.elevatedSurfaceColor
    readonly property color glassSurfaceFooter: root.glassEnabled
        ? (ThemeManager.isDarkMode ? Qt.rgba(16 / 255, 18 / 255, 24 / 255, 0.72)
                                   : Qt.rgba(244 / 255, 246 / 255, 252 / 255, 0.82))
        : ThemeManager.surfaceColor
    readonly property color glassBorder: root.glassEnabled
        ? (ThemeManager.isDarkMode ? Qt.rgba(1.0, 1.0, 1.0, 0.14)
                                   : Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.11))
        : ThemeManager.popupBorderColor
    readonly property color glassTopHighlight: root.glassEnabled
        ? (ThemeManager.isDarkMode ? Qt.rgba(1.0, 1.0, 1.0, 0.14)
                                   : Qt.rgba(1.0, 1.0, 1.0, 0.75))
        : "transparent"

    function nameColor(name: string): color {
        const dark = ThemeManager.isDarkMode;
        switch (TextUtils.paletteIndex(name)) {
        case 0: return dark ? "#7DD3FC" : "#075985";
        case 1: return dark ? "#6EE7B7" : "#065F46";
        case 2: return dark ? "#FDBA74" : "#9A3412";
        case 3: return dark ? "#FCA5A5" : "#991B1B";
        case 4: return dark ? "#C4B5FD" : "#5B21B6";
        case 5: return dark ? "#93C5FD" : "#1E40AF";
        default: return dark ? "#5EEAD4" : "#115E59";
        }
    }

    function fileTypeColor(ext: string): color {
        switch (TextUtils.fileTypeIndex(ext)) {
        case 0: return "#2B579A";
        case 1: return "#217346";
        case 2: return "#D24726";
        case 3: return "#E2574C";
        case 4: return "#2E9E6B";
        case 5: return "#8E6E53";
        case 6: return "#7E57C2";
        case 7: return "#EC407A";
        case 8: return "#0288D1";
        case 9: return "#D97706";
        case 10: return "#00897B";
        case 11: return "#607D8B";
        default: return "#8A94A6";
        }
    }
}
