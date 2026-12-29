#include "theme_manager.h"
#include "theme_manager_p.h"

#include <QGuiApplication>
#include <QPalette>
#include <algorithm>
#include <cmath>

namespace Zalos::Core::Platform {

namespace {

constexpr ZaloPalette kLightStandard{
    .accent = 0xFF5B5CE6, .accentHover = 0xFF4B4CD4, .accentTonal = 0xFFEEF0FF, .accentTonalText = 0xFF4338CA,
    .rail = 0xFFF2F3F7, .chat = 0xFFF6F7FB, .surface = 0xFFFAFAFC, .elevatedSurface = 0xFFFFFFFF, .card = 0xFFFFFFFF,
    .text = 0xFF0F172A, .secondaryText = 0xFF525B6B, .border = 0x140F172A, .bubbleMine = 0xFFEAEBFF,
    .bubbleTheir = 0xFFFFFFFF, .hover = 0x0C0F172A, .selected = 0xFFEAEBFF, .pinned = 0xFFF1F2F7,
    .inputFill = 0xFFEFF1F5, .inputFillHover = 0xFFE6E9F0, .controlFill = 0xFFF3F4F8, .controlFillHover = 0xFFE8EAF0,
    .controlBorder = 0x1F0F172A, .mediaPlaceholder = 0xFFE2E5EC, .divider = 0x120F172A, .placeholder = 0xFF6B7485,
    .icon = 0xFF525B6B, .link = 0xFF4B4CD4, .focusRing = 0xFF5B5CE6, .railHover = 0x0F0F172A, .railSelected = 0x1C5B5CE6,
    .timestamp = 0x800F172A, .uiAccent = 0xFF5B5CE6, .activeness = 0xFF5B5CE6, .uiLink = 0xFF4B4CD4,
    .reactionSurface = 0xFFFFFFFF, .inactiveSubtle = 0xFF7B8494, .inactiveDisabled = 0xFFDFE2E8, .activeDisabled = 0xFFB8B9F7,
    .dropOverlay = 0xFFF1F2FF, .badge = 0xFFE11D48, .success = 0xFF16A34A, .errorBackground = 0xFFFEE2E2,
    .warningBackground = 0xFFFEF3C7
};

constexpr ZaloPalette kLightSoft{
    .accent = 0xFF5B5CE6, .accentHover = 0xFF4B4CD4, .accentTonal = 0xFFECECFD, .accentTonalText = 0xFF4338CA,
    .rail = 0xFFF1ECE4, .chat = 0xFFF5F0E8, .surface = 0xFFFCF9F4, .elevatedSurface = 0xFFFFFEFC, .card = 0xFFF9F5EE,
    .text = 0xFF1F1C18, .secondaryText = 0xFF5C5449, .border = 0x16292218, .bubbleMine = 0xFFEBEBFF,
    .bubbleTheir = 0xFFFFFEFC, .hover = 0x0C292218, .selected = 0xFFE8E6F7, .pinned = 0xFFEFE9DF,
    .inputFill = 0xFFEDE7DC, .inputFillHover = 0xFFE4DDD0, .controlFill = 0xFFF2ECE2, .controlFillHover = 0xFFE8E0D4,
    .controlBorder = 0x22292218, .mediaPlaceholder = 0xFFE2DACD, .divider = 0x14292218, .placeholder = 0xFF6B6257,
    .icon = 0xFF5C5449, .link = 0xFF4B4CD4, .focusRing = 0xFF5B5CE6, .railHover = 0x10292218, .railSelected = 0x1C5B5CE6,
    .timestamp = 0x80292218, .uiAccent = 0xFF5B5CE6, .activeness = 0xFF5B5CE6, .uiLink = 0xFF4B4CD4,
    .reactionSurface = 0xFFFFFEFC, .inactiveSubtle = 0xFF82796D, .inactiveDisabled = 0xFFDFD8CC, .activeDisabled = 0xFFB8B9F7,
    .dropOverlay = 0xFFF2F0FA, .badge = 0xFFDC2626, .success = 0xFF15803D, .errorBackground = 0xFFFCE4DF,
    .warningBackground = 0xFFFAF0D4
};

constexpr ZaloPalette kLightHighContrast{
    .accent = 0xFF4338CA, .accentHover = 0xFF3730A3, .accentTonal = 0xFFE0E2FF, .accentTonalText = 0xFF28207A,
    .rail = 0xFFECEEF3, .chat = 0xFFF0F2F6, .surface = 0xFFFFFFFF, .elevatedSurface = 0xFFFFFFFF, .card = 0xFFFFFFFF,
    .text = 0xFF000000, .secondaryText = 0xFF1E293B, .border = 0x66000000, .bubbleMine = 0xFFE2E4FF,
    .bubbleTheir = 0xFFFFFFFF, .hover = 0xFFE6E8EE, .selected = 0xFFDCDEFF, .pinned = 0xFFE8EBF0,
    .inputFill = 0xFFE6E9F0, .inputFillHover = 0xFFD9DEE8, .controlFill = 0xFFF0F2F7, .controlFillHover = 0xFFE2E6EF,
    .controlBorder = 0x8C000000, .mediaPlaceholder = 0xFFCBD1DC, .divider = 0x52000000, .placeholder = 0xFF2E3847,
    .icon = 0xFF1E293B, .link = 0xFF312E81, .focusRing = 0xFF4338CA, .railHover = 0x24000000, .railSelected = 0x384338CA,
    .timestamp = 0x8C000000, .uiAccent = 0xFF4338CA, .activeness = 0xFF312E81, .uiLink = 0xFF312E81,
    .reactionSurface = 0xFFFFFFFF, .inactiveSubtle = 0xFF444D59, .inactiveDisabled = 0xFFC2C7CE, .activeDisabled = 0xFF9EA2EE,
    .dropOverlay = 0xFFE6E8FF, .badge = 0xFFB91C1C, .success = 0xFF15803D, .errorBackground = 0xFFF9D4D4,
    .warningBackground = 0xFFFCEDC2
};

constexpr ZaloPalette kLightAtmosphere{
    .accent = 0xFF5B5CE6, .accentHover = 0xFF4B4CD4, .accentTonal = 0xFFEEF0FF, .accentTonalText = 0xFF4338CA,
    .rail = 0xFFEEEFFA, .chat = 0xFFF1F2FA, .surface = 0xFFF8F8FD, .elevatedSurface = 0xFFFFFFFF, .card = 0xFFFFFFFF,
    .text = 0xFF0F172A, .secondaryText = 0xFF4E576B, .border = 0x160F172A, .bubbleMine = 0xFFE7E8FF,
    .bubbleTheir = 0xFFFFFFFF, .hover = 0x0C0F172A, .selected = 0xFFE4E6FF, .pinned = 0xFFECEEF8,
    .inputFill = 0xFFE9EBF5, .inputFillHover = 0xFFDFE2F0, .controlFill = 0xFFF0F1F9, .controlFillHover = 0xFFE5E7F4,
    .controlBorder = 0x200F172A, .mediaPlaceholder = 0xFFDBDDF0, .divider = 0x140F172A, .placeholder = 0xFF5D677B,
    .icon = 0xFF525B6B, .link = 0xFF4B4CD4, .focusRing = 0xFF5B5CE6, .railHover = 0x100F172A, .railSelected = 0x1E5B5CE6,
    .timestamp = 0x800F172A, .uiAccent = 0xFF5B5CE6, .activeness = 0xFF5B5CE6, .uiLink = 0xFF4B4CD4,
    .reactionSurface = 0xFFFFFFFF, .inactiveSubtle = 0xFF757E91, .inactiveDisabled = 0xFFDFE1EC, .activeDisabled = 0xFFB8B9F7,
    .dropOverlay = 0xFFEEF0FF, .badge = 0xFFE11D48, .success = 0xFF16A34A, .errorBackground = 0xFFFEE2E2,
    .warningBackground = 0xFFFEF3C7
};

constexpr ZaloPalette kDaybreakLight{
    .accent = 0xFF5B5CE6, .accentHover = 0xFF4B4CD4, .accentTonal = 0xFFEEF0FF, .accentTonalText = 0xFF4338CA,
    .rail = 0xFFF2F3F7, .chat = 0xFFF6F7FB, .surface = 0xFFFAFAFC, .elevatedSurface = 0xFFFFFFFF, .card = 0xFFFFFFFF,
    .text = 0xFF0F172A, .secondaryText = 0xFF525B6B, .border = 0x140F172A, .bubbleMine = 0xFFEAEBFF,
    .bubbleTheir = 0xFFFFFFFF, .hover = 0x0C0F172A, .selected = 0xFFEAEBFF, .pinned = 0xFFF1F2F7,
    .inputFill = 0xFFEFF1F5, .inputFillHover = 0xFFE6E9F0, .controlFill = 0xFFF3F4F8, .controlFillHover = 0xFFE8EAF0,
    .controlBorder = 0x1F0F172A, .mediaPlaceholder = 0xFFE2E5EC, .divider = 0x120F172A, .placeholder = 0xFF6B7485,
    .icon = 0xFF525B6B, .link = 0xFF4B4CD4, .focusRing = 0xFF5B5CE6, .railHover = 0x0F0F172A, .railSelected = 0x1C5B5CE6,
    .timestamp = 0x800F172A, .uiAccent = 0xFF5B5CE6, .activeness = 0xFF5B5CE6, .uiLink = 0xFF4B4CD4,
    .reactionSurface = 0xFFFFFFFF, .inactiveSubtle = 0xFF7B8494, .inactiveDisabled = 0xFFDFE2E8, .activeDisabled = 0xFFB8B9F7,
    .dropOverlay = 0xFFF1F2FF, .badge = 0xFFE11D48, .success = 0xFF16A34A, .errorBackground = 0xFFFEE2E2,
    .warningBackground = 0xFFFEF3C7
};

constexpr ZaloPalette kDaybreakDark{
    .accent = 0xFF6D6EF2, .accentHover = 0xFF8183F8, .accentTonal = 0xFF23244A, .accentTonalText = 0xFFB4B6FF,
    .rail = 0xFF0C0D10, .chat = 0xFF101116, .surface = 0xFF14151B, .elevatedSurface = 0xFF1F222B, .card = 0xFF1A1C23,
    .text = 0xFFF4F5F8, .secondaryText = 0xFF98A0B3, .border = 0x17FFFFFF, .bubbleMine = 0xFF252754,
    .bubbleTheir = 0xFF1C1E27, .hover = 0x0FFFFFFF, .selected = 0xFF222442, .pinned = 0xFF171921,
    .inputFill = 0xFF181A21, .inputFillHover = 0xFF21242E, .controlFill = 0xFF1C1E26, .controlFillHover = 0xFF262934,
    .controlBorder = 0x1CFFFFFF, .mediaPlaceholder = 0xFF20232E, .divider = 0x12FFFFFF, .placeholder = 0xFF7D8599,
    .icon = 0xFF98A0B3, .link = 0xFF9597FF, .focusRing = 0xFF8183F8, .railHover = 0x14FFFFFF, .railSelected = 0x266D6EF2,
    .timestamp = 0x14FFFFFF, .uiAccent = 0xFF6D6EF2, .activeness = 0xFF8183F8, .uiLink = 0xFF9597FF,
    .reactionSurface = 0xFF1C1E27, .inactiveSubtle = 0xFF687082, .inactiveDisabled = 0xFF282B36, .activeDisabled = 0xFF2E3061,
    .dropOverlay = 0xFF171833, .badge = 0xFFF43F5E, .success = 0xFF34D399, .errorBackground = 0xFF3D1720,
    .warningBackground = 0xFF3B2E12
};

constexpr QRgb kDaybreakTop[] = {0xFFFAFBFD, 0xFF101116};
constexpr QRgb kDaybreakBottom[] = {0xFFF4F6FA, 0xFF13141B};

QColor tintLightBase(QRgb baseRgba, const QColor& accent, double ratio) {
    const QColor base = QColor::fromRgba(baseRgba);
    if (!accent.isValid()) return base;
    return QColor::fromRgbF(
        base.redF() * (1.0 - ratio) + accent.redF() * ratio,
        base.greenF() * (1.0 - ratio) + accent.greenF() * ratio,
        base.blueF() * (1.0 - ratio) + accent.blueF() * ratio,
        1.0);
}

constexpr ZaloPalette kDarkStandard{
    .accent = 0xFF6D6EF2, .accentHover = 0xFF8183F8, .accentTonal = 0xFF23244A, .accentTonalText = 0xFFB4B6FF,
    .rail = 0xFF0C0D10, .chat = 0xFF101116, .surface = 0xFF14151B, .elevatedSurface = 0xFF1F222B, .card = 0xFF1A1C23,
    .text = 0xFFF4F5F8, .secondaryText = 0xFF98A0B3, .border = 0x17FFFFFF, .bubbleMine = 0xFF252754,
    .bubbleTheir = 0xFF1C1E27, .hover = 0x0FFFFFFF, .selected = 0xFF222442, .pinned = 0xFF171921,
    .inputFill = 0xFF181A21, .inputFillHover = 0xFF21242E, .controlFill = 0xFF1C1E26, .controlFillHover = 0xFF262934,
    .controlBorder = 0x1CFFFFFF, .mediaPlaceholder = 0xFF20232E, .divider = 0x12FFFFFF, .placeholder = 0xFF7D8599,
    .icon = 0xFF98A0B3, .link = 0xFF9597FF, .focusRing = 0xFF8183F8, .railHover = 0x14FFFFFF, .railSelected = 0x266D6EF2,
    .timestamp = 0x14FFFFFF, .uiAccent = 0xFF6D6EF2, .activeness = 0xFF8183F8, .uiLink = 0xFF9597FF,
    .reactionSurface = 0xFF1C1E27, .inactiveSubtle = 0xFF687082, .inactiveDisabled = 0xFF282B36, .activeDisabled = 0xFF2E3061,
    .dropOverlay = 0xFF171833, .badge = 0xFFF43F5E, .success = 0xFF34D399, .errorBackground = 0xFF3D1720,
    .warningBackground = 0xFF3B2E12
};

constexpr ZaloPalette kDarkBlack{
    .accent = 0xFF6D6EF2, .accentHover = 0xFF8183F8, .accentTonal = 0xFF1C1D3D, .accentTonalText = 0xFFB4B6FF,
    .rail = 0xFF000000, .chat = 0xFF000000, .surface = 0xFF0A0B0E, .elevatedSurface = 0xFF161820, .card = 0xFF12141B,
    .text = 0xFFF4F5F8, .secondaryText = 0xFF98A0B3, .border = 0x1AFFFFFF, .bubbleMine = 0xFF1E204A,
    .bubbleTheir = 0xFF14161E, .hover = 0x12FFFFFF, .selected = 0xFF1B1D3B, .pinned = 0xFF0F1117,
    .inputFill = 0xFF0E1015, .inputFillHover = 0xFF181B24, .controlFill = 0xFF12141B, .controlFillHover = 0xFF1C1F29,
    .controlBorder = 0x1FFFFFFF, .mediaPlaceholder = 0xFF14161E, .divider = 0x16FFFFFF, .placeholder = 0xFF7D8599,
    .icon = 0xFF98A0B3, .link = 0xFF9597FF, .focusRing = 0xFF8183F8, .railHover = 0x16FFFFFF, .railSelected = 0x266D6EF2,
    .timestamp = 0x14FFFFFF, .uiAccent = 0xFF6D6EF2, .activeness = 0xFF8183F8, .uiLink = 0xFF9597FF,
    .reactionSurface = 0xFF14161E, .inactiveSubtle = 0xFF687082, .inactiveDisabled = 0xFF23262E, .activeDisabled = 0xFF262854,
    .dropOverlay = 0xFF12132B, .badge = 0xFFF43F5E, .success = 0xFF34D399, .errorBackground = 0xFF2E0F16,
    .warningBackground = 0xFF2B220B
};

constexpr ZaloPalette kDarkHighContrast{
    .accent = 0xFF7C7DF5, .accentHover = 0xFF9799FA, .accentTonal = 0xFF282A5C, .accentTonalText = 0xFFD9DAFF,
    .rail = 0xFF090A0D, .chat = 0xFF0B0C10, .surface = 0xFF1A1C24, .elevatedSurface = 0xFF282B36, .card = 0xFF222530,
    .text = 0xFFFFFFFF, .secondaryText = 0xFFE2E6F0, .border = 0x59FFFFFF, .bubbleMine = 0xFF2B2E66,
    .bubbleTheir = 0xFF242733, .hover = 0x1AFFFFFF, .selected = 0xFF282B5E, .pinned = 0xFF20232E,
    .inputFill = 0xFF11131A, .inputFillHover = 0xFF222530, .controlFill = 0xFF1A1C24, .controlFillHover = 0xFF2A2E3B,
    .controlBorder = 0x80FFFFFF, .mediaPlaceholder = 0xFF242733, .divider = 0x40FFFFFF, .placeholder = 0xFFD0D6E5,
    .icon = 0xFFE2E6F0, .link = 0xFFC7C8FF, .focusRing = 0xFF9799FA, .railHover = 0x26FFFFFF, .railSelected = 0x337C7DF5,
    .timestamp = 0x1AFFFFFF, .uiAccent = 0xFF7C7DF5, .activeness = 0xFFC7C8FF, .uiLink = 0xFFC7C8FF,
    .reactionSurface = 0xFF242733, .inactiveSubtle = 0xFFB8C0D1, .inactiveDisabled = 0xFF3A3E4C, .activeDisabled = 0xFF36397A,
    .dropOverlay = 0xFF1A1C47, .badge = 0xFFFB7185, .success = 0xFF6EE7B7, .errorBackground = 0xFF4A1722,
    .warningBackground = 0xFF47390C
};

constexpr ZaloPalette kDarkMidnight{
    .accent = 0xFF6D6EF2, .accentHover = 0xFF8183F8, .accentTonal = 0xFF1D274A, .accentTonalText = 0xFFB4B6FF,
    .rail = 0xFF0A0F1A, .chat = 0xFF0D1321, .surface = 0xFF131B2C, .elevatedSurface = 0xFF1E2940, .card = 0xFF192236,
    .text = 0xFFF4F6FA, .secondaryText = 0xFF9BA8C0, .border = 0x18FFFFFF, .bubbleMine = 0xFF232E59,
    .bubbleTheir = 0xFF1B253B, .hover = 0x12FFFFFF, .selected = 0xFF202A4F, .pinned = 0xFF151E30,
    .inputFill = 0xFF101726, .inputFillHover = 0xFF192236, .controlFill = 0xFF161F33, .controlFillHover = 0xFF222E47,
    .controlBorder = 0x1EFFFFFF, .mediaPlaceholder = 0xFF1C263B, .divider = 0x14FFFFFF, .placeholder = 0xFF818FA8,
    .icon = 0xFF9BA8C0, .link = 0xFF9597FF, .focusRing = 0xFF8183F8, .railHover = 0x16FFFFFF, .railSelected = 0x266D6EF2,
    .timestamp = 0x14FFFFFF, .uiAccent = 0xFF6D6EF2, .activeness = 0xFF8183F8, .uiLink = 0xFF9597FF,
    .reactionSurface = 0xFF1B253B, .inactiveSubtle = 0xFF6B7991, .inactiveDisabled = 0xFF253047, .activeDisabled = 0xFF2A3461,
    .dropOverlay = 0xFF141B38, .badge = 0xFFF43F5E, .success = 0xFF34D399, .errorBackground = 0xFF3D1824,
    .warningBackground = 0xFF3A2F12
};

}

namespace ThemeDetail {

QColor accentPresetBaseColor(const QString& preset) {
    if (preset == QLatin1String("blue")) return QColor(QStringLiteral("#2563EB"));
    if (preset == QLatin1String("sky")) return QColor(QStringLiteral("#0284C7"));
    if (preset == QLatin1String("indigo")) return QColor(QStringLiteral("#5B5CE6"));
    if (preset == QLatin1String("teal")) return QColor(QStringLiteral("#0D9488"));
    if (preset == QLatin1String("emerald")) return QColor(QStringLiteral("#059669"));
    if (preset == QLatin1String("amber")) return QColor(QStringLiteral("#D97706"));
    if (preset == QLatin1String("orange")) return QColor(QStringLiteral("#EA580C"));
    if (preset == QLatin1String("rose")) return QColor(QStringLiteral("#E11D48"));
    if (preset == QLatin1String("pink")) return QColor(QStringLiteral("#DB2777"));
    if (preset == QLatin1String("violet")) return QColor(QStringLiteral("#7C3AED"));
    if (preset == QLatin1String("brown")) return QColor(QStringLiteral("#8B5E3C"));
    if (preset == QLatin1String("gray")) return QColor(QStringLiteral("#6B7280"));
    return QColor(QStringLiteral("#5B5CE6"));
}

const ZaloPalette* paletteFor(int mode, int variant) {
    static constexpr const ZaloPalette* light[] = {&kLightStandard, &kLightSoft, &kLightHighContrast, &kLightAtmosphere};
    static constexpr const ZaloPalette* dark[] = {&kDarkStandard, &kDarkBlack, &kDarkHighContrast, &kDarkMidnight};
    if (mode == ThemeManager::ZaloLight) return light[ThemeManager::normalizeLightVariant(variant)];
    if (mode == ThemeManager::ZaloDark) return dark[ThemeManager::normalizeDarkVariant(variant)];
    if (mode == ThemeManager::DaybreakTheme) return variant == 0 ? &kDaybreakLight : &kDaybreakDark;
    return nullptr;
}

}

using ThemeDetail::accentPresetBaseColor;
using ThemeDetail::paletteFor;

namespace {

double srgbToLinear(double c) {
    return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
}

double linearToSrgb(double c) {
    c = std::clamp(c, 0.0, 1.0);
    return c <= 0.0031308 ? 12.92 * c : 1.055 * std::pow(c, 1.0 / 2.4) - 0.055;
}

double relativeLuminance(const QColor& c) {
    return 0.2126 * srgbToLinear(c.redF()) + 0.7152 * srgbToLinear(c.greenF()) + 0.0722 * srgbToLinear(c.blueF());
}

QColor compositeOver(const QColor& fg, const QColor& bg) {
    if (fg.alpha() >= 255) return fg;
    const double a = fg.alphaF();
    return QColor::fromRgbF(
        fg.redF() * a + bg.redF() * (1.0 - a),
        fg.greenF() * a + bg.greenF() * (1.0 - a),
        fg.blueF() * a + bg.blueF() * (1.0 - a),
        1.0);
}

struct OklabColor {
    double L{0.0};
    double a{0.0};
    double b{0.0};
};

OklabColor rgbToOklab(const QColor& c) {
    const double r = srgbToLinear(c.redF());
    const double g = srgbToLinear(c.greenF());
    const double b = srgbToLinear(c.blueF());
    const double l = 0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b;
    const double m = 0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b;
    const double s = 0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b;
    const double l_ = std::cbrt(std::max(0.0, l));
    const double m_ = std::cbrt(std::max(0.0, m));
    const double s_ = std::cbrt(std::max(0.0, s));
    return {
        0.2104542553 * l_ + 0.7936177850 * m_ - 0.0040720468 * s_,
        1.9779984951 * l_ - 2.4285922050 * m_ + 0.4505937099 * s_,
        0.0259040371 * l_ + 0.7827717662 * m_ - 0.8086757660 * s_
    };
}

bool oklabToLinearRgb(double L, double a, double b, double* outR, double* outG, double* outB) {
    const double l_ = L + 0.3963377774 * a + 0.2158037573 * b;
    const double m_ = L - 0.1055613458 * a - 0.0638541728 * b;
    const double s_ = L - 0.0894841775 * a - 1.2914855480 * b;
    const double l = l_ * l_ * l_;
    const double m = m_ * m_ * m_;
    const double s = s_ * s_ * s_;
    *outR = 4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s;
    *outG = -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s;
    *outB = -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s;
    return *outR >= -1e-6 && *outR <= 1.0 + 1e-6
           && *outG >= -1e-6 && *outG <= 1.0 + 1.0e-6
           && *outB >= -1e-6 && *outB <= 1.0 + 1e-6;
}

}

const ZaloPalette* ThemeManager::zaloPalette() const {
    if (m_themeMode == DaybreakTheme) return paletteFor(DaybreakTheme, m_isDarkMode ? 1 : 0);
    return paletteFor(m_themeMode, m_themeMode == ZaloDark ? m_darkVariant : m_lightVariant);
}

QColor ThemeManager::daybreakTint(QRgb base, double ratio) const {
    if (m_isDarkMode || !hasCustomAccent()) return QColor::fromRgba(base);
    return tintLightBase(0xFFFFFFFF, accentColor(), ratio);
}

QColor ThemeManager::chatBackdropTopColor() const {
    if (m_themeMode != DaybreakTheme) return chatBackgroundColor();
    return daybreakTint(kDaybreakTop[m_isDarkMode ? 1 : 0], 0.07);
}

QColor ThemeManager::chatBackdropBottomColor() const {
    if (m_themeMode != DaybreakTheme) return chatBackgroundColor();
    return daybreakTint(kDaybreakBottom[m_isDarkMode ? 1 : 0], 0.07);
}

QColor ThemeManager::previewColor(int mode, int variant, const QString& role) const {
    const ZaloPalette* p = paletteFor(mode, variant);
    if (!p) return {};
    const bool atmosphere = mode == ZaloLight && normalizeLightVariant(variant) == LightAtmosphere;
    const bool ownAccent = m_accentPreset != QLatin1String("indigo");
    const bool darkPreview = mode == ZaloDark || (mode == DaybreakTheme && variant != 0);
    const QColor acc = ownAccent ? presetColorOn(QColor::fromRgba(p->surface), darkPreview) : QColor::fromRgba(p->accent);
    if (mode == DaybreakTheme && ownAccent) {
        const bool light = variant == 0;
        if (role == QLatin1String("bubbleMine")) return tintLightBase(light ? p->surface : p->chat, acc, light ? 0.16 : 0.28);
        if (light && role == QLatin1String("chat")) return tintLightBase(p->surface, acc, 0.035);
    }
    if (role == QLatin1String("surface")) {
        return atmosphere ? tintLightBase(p->surface, acc, 0.045) : QColor::fromRgba(p->surface);
    }
    if (role == QLatin1String("rail")) {
        return QColor::fromRgba(p->rail);
    }
    if (role == QLatin1String("chat")) {
        return atmosphere ? tintLightBase(p->chat, acc, 0.09) : QColor::fromRgba(p->chat);
    }
    if (role == QLatin1String("bubbleMine")) {
        if (ownAccent) {
            const QColor chatBg = QColor::fromRgba(p->chat);
            const int alpha = mode == ZaloDark ? 75 : 42;
            return QColor::fromRgbF(
                acc.redF() * (alpha / 255.0) + chatBg.redF() * (1.0 - alpha / 255.0),
                acc.greenF() * (alpha / 255.0) + chatBg.greenF() * (1.0 - alpha / 255.0),
                acc.blueF() * (alpha / 255.0) + chatBg.blueF() * (1.0 - alpha / 255.0),
                1.0);
        }
        return QColor::fromRgba(p->bubbleMine);
    }
    return {};
}

QVariantMap ThemeManager::computeSystemPreview() const {
    auto* self = const_cast<ThemeManager*>(this);
    const int mode = m_themeMode;
    const bool dark = m_isDarkMode;
    self->m_themeMode = SystemTheme;
    self->m_isDarkMode = m_systemIsDark;
    const QVariantMap out{
        {QStringLiteral("dark"), m_systemIsDark},
        {QStringLiteral("surface"), surfaceColor()},
        {QStringLiteral("rail"), railBackgroundColor()},
        {QStringLiteral("chat"), chatBackgroundColor()},
        {QStringLiteral("bubbleMine"), chatBubbleMine()},
    };
    self->m_themeMode = mode;
    self->m_isDarkMode = dark;
    return out;
}

QColor ThemeManager::systemPreviewColor(const QString& role) const {
    const QVariant v = systemPreview().value(role);
    return v.canConvert<QColor>() ? v.value<QColor>() : QColor();
}

QColor ThemeManager::systemPreviewSurfaceColor() const {
    return systemPreviewColor(QStringLiteral("surface"));
}

QColor ThemeManager::systemPreviewRailColor() const {
    return systemPreviewColor(QStringLiteral("rail"));
}

QColor ThemeManager::systemPreviewChatColor() const {
    return systemPreviewColor(QStringLiteral("chat"));
}

QColor ThemeManager::systemPreviewBubbleMineColor() const {
    return systemPreviewColor(QStringLiteral("bubbleMine"));
}

bool ThemeManager::systemPreviewDark() const {
    return systemPreview().value(QStringLiteral("dark")).toBool();
}

QString ThemeManager::uiLinkColorHex() const {
    return uiLinkColor().name(QColor::HexRgb);
}

QVariantMap ThemeManager::systemPreview() const {
    if (m_systemPreview.isEmpty()) m_systemPreview = computeSystemPreview();
    return m_systemPreview;
}

void ThemeManager::refreshSystemPreview() {
    QVariantMap next = computeSystemPreview();
    if (next == m_systemPreview) return;
    m_systemPreview = std::move(next);
    emit systemPreviewChanged();
}

void ThemeManager::refreshThemeTokens() {
    m_dangerHoverColor = badgeColor().darker(110);
    m_successTintColor = successColor();
    m_successTintColor.setAlphaF(0.16f);
    m_dangerTintColor = badgeColor();
    m_dangerTintColor.setAlphaF(0.16f);
    if (m_isDarkMode) {
        const QColor rail = railBackgroundColor();
        const auto tint = [&rail](const QColor& base, float alpha) {
            QColor c = base;
            c.setAlphaF(alpha);
            return compositeOver(c, rail);
        };
        QColor base = accentColor();
        for (int i = 0; i < 12 && contrastRatio(tint(base, 0.34f), rail) < 1.8; ++i) base = liftLightness(base, 0.04);
        m_railButtonHoverColor = QColor(255, 255, 255, 18);
        m_railButtonPressedColor = QColor(255, 255, 255, 28);
        m_railActiveButtonColor = tint(base, 0.30f);
        m_railActiveHoverColor = tint(base, 0.38f);
    } else {
        const QColor rail = railBackgroundColor();
        const bool light = railIsLight();
        if (light) {
            QColor acc = accentColor();
            acc.setAlphaF(0.14f);
            m_railActiveButtonColor = compositeOver(acc, rail);
            acc.setAlphaF(0.20f);
            m_railActiveHoverColor = compositeOver(acc, rail);
            m_railButtonHoverColor = QColor(15, 23, 42, 14);
            m_railButtonPressedColor = QColor(15, 23, 42, 24);
        } else {
            m_railButtonHoverColor = railSurfaceTint();
            m_railButtonPressedColor = railSurfaceActiveTint();
            m_railActiveButtonColor = QColor(0, 16, 56, 112);
            m_railActiveHoverColor = QColor(0, 16, 56, 132);
        }
    }
    QColor warning(0xF5, 0x9E, 0x0B);
    warning.setAlphaF(0.2f);
    m_warningTintColor = warning;
    const bool highContrast = highContrastActive();
    const QColor fill = surfaceColor();
    const auto opaque = [&fill](const QColor& c) { return c.alpha() < 255 ? compositeOver(c, fill) : c; };
    m_popupBorderColor = highContrast
        ? mixUntilContrast(fill, textColor(),
              {fill, opaque(elevatedSurfaceColor()), opaque(chatBackgroundColor()), opaque(chatChromeColor()), opaque(chatBubbleTheir()),
               opaque(chatBubbleMine()), opaque(inputFillColor()), opaque(selectedColor())}, kPopupBorderContrastHigh)
        : mixUntilContrast(fill, textColor(), {fill, elevatedSurfaceColor()}, kPopupBorderContrast);
    const QColor rail = railBackgroundColor();
    m_railDividerColor = mixUntilContrast(rail, railForegroundColor(), {rail},
                                          highContrast ? kRailDividerContrastHigh : kRailDividerContrast);
}

bool ThemeManager::highContrastActive() const {
    return (m_themeMode == ZaloLight && m_lightVariant == LightHighContrast)
           || (m_themeMode == ZaloDark && m_darkVariant == DarkHighContrast);
}

QColor ThemeManager::mixUntilContrast(const QColor& base, const QColor& ink, std::initializer_list<QColor> regions,
                                      double target) {
    for (int step = 0; step <= 100; ++step) {
        const double t = step / 100.0;
        const QColor candidate = QColor::fromRgbF(base.redF() * (1.0 - t) + ink.redF() * t,
                                                  base.greenF() * (1.0 - t) + ink.greenF() * t,
                                                  base.blueF() * (1.0 - t) + ink.blueF() * t, 1.0);
        double worst = 21.0;
        for (const QColor& region : regions) worst = std::min(worst, contrastRatio(candidate, region));
        if (worst >= target) return candidate;
    }
    return QColor::fromRgbF(ink.redF(), ink.greenF(), ink.blueF(), 1.0);
}

void ThemeManager::refreshPreviewColors() {
    const QColor ls = previewColor(ZaloLight, m_lightVariant, QStringLiteral("surface"));
    const QColor lr = previewColor(ZaloLight, m_lightVariant, QStringLiteral("rail"));
    const QColor lc = previewColor(ZaloLight, m_lightVariant, QStringLiteral("chat"));
    const QColor lb = previewColor(ZaloLight, m_lightVariant, QStringLiteral("bubbleMine"));
    const QColor ds = previewColor(ZaloDark, m_darkVariant, QStringLiteral("surface"));
    const QColor dr = previewColor(ZaloDark, m_darkVariant, QStringLiteral("rail"));
    const QColor dc = previewColor(ZaloDark, m_darkVariant, QStringLiteral("chat"));
    const QColor db = previewColor(ZaloDark, m_darkVariant, QStringLiteral("bubbleMine"));
    const int daybreakVariant = m_isDarkMode ? 1 : 0;
    const QColor bs = previewColor(DaybreakTheme, daybreakVariant, QStringLiteral("surface"));
    const QColor br = previewColor(DaybreakTheme, daybreakVariant, QStringLiteral("rail"));
    const QColor bc = previewColor(DaybreakTheme, daybreakVariant, QStringLiteral("chat"));
    const QColor bb = previewColor(DaybreakTheme, daybreakVariant, QStringLiteral("bubbleMine"));
    const bool changed = ls != m_lightPreviewSurfaceColor
                      || bs != m_daybreakPreviewSurfaceColor
                      || br != m_daybreakPreviewRailColor
                      || bc != m_daybreakPreviewChatColor
                      || bb != m_daybreakPreviewBubbleMineColor
                      || lr != m_lightPreviewRailColor
                      || lc != m_lightPreviewChatColor
                      || lb != m_lightPreviewBubbleMineColor
                      || ds != m_darkPreviewSurfaceColor
                      || dr != m_darkPreviewRailColor
                      || dc != m_darkPreviewChatColor
                      || db != m_darkPreviewBubbleMineColor;
    if (!changed) return;
    m_daybreakPreviewSurfaceColor = bs;
    m_daybreakPreviewRailColor = br;
    m_daybreakPreviewChatColor = bc;
    m_daybreakPreviewBubbleMineColor = bb;
    m_lightPreviewSurfaceColor = ls;
    m_lightPreviewRailColor = lr;
    m_lightPreviewChatColor = lc;
    m_lightPreviewBubbleMineColor = lb;
    m_darkPreviewSurfaceColor = ds;
    m_darkPreviewRailColor = dr;
    m_darkPreviewChatColor = dc;
    m_darkPreviewBubbleMineColor = db;
    emit previewColorsChanged();
}

bool ThemeManager::hasSystemButtonColor() const {
    return m_themeMode == SystemTheme
           && m_systemPalette.color(QPalette::Button).isValid()
           && paletteIsDark(m_systemPalette) == m_isDarkMode
           && !m_isGtkEnv;
}

QColor ThemeManager::buttonFillColor() const {
    return hasSystemButtonColor() ? m_systemPalette.color(QPalette::Button) : accentColor();
}

QColor ThemeManager::buttonHoverColor() const {
    return hasSystemButtonColor() ? buttonFillColor().darker(110) : accentHoverColor();
}

QColor ThemeManager::buttonTextColor() const {
    const QColor fill = buttonFillColor();
    const QColor white(QStringLiteral("#FFFFFF"));
    const QColor dark(QStringLiteral("#111827"));
    return contrastRatio(white, fill) >= contrastRatio(dark, fill) ? white : dark;
}

QColor ThemeManager::selectionTextColor() const {
    const QColor bg = accentColor();
    const QColor white(QStringLiteral("#FFFFFF"));
    const QColor dark(QStringLiteral("#111827"));
    return contrastRatio(white, bg) >= contrastRatio(dark, bg) ? white : dark;
}

QColor ThemeManager::disabledButtonFillColor() const {
    if (!hasSystemButtonColor()) return controlFillColor();
    QColor fill = m_systemPalette.color(QPalette::Disabled, QPalette::Button);
    if (!fill.isValid()) fill = m_systemPalette.color(QPalette::Button);
    const bool fillDark = fill.isValid() && (0.299 * fill.red() + 0.587 * fill.green() + 0.114 * fill.blue() < 128.0);
    if (!fill.isValid() || fillDark != m_isDarkMode) return controlFillColor();
    return fill;
}

QColor ThemeManager::disabledButtonTextColor() const {
    const QColor fill = disabledButtonFillColor();
    QColor text = secondaryTextColor();
    if (hasSystemButtonColor()) {
        QColor sysText = m_systemPalette.color(QPalette::Disabled, QPalette::ButtonText);
        if (!sysText.isValid()) sysText = m_systemPalette.color(QPalette::ButtonText);
        const bool textDark = sysText.isValid() && (0.299 * sysText.red() + 0.587 * sysText.green() + 0.114 * sysText.blue() < 128.0);
        if (sysText.isValid() && textDark == !m_isDarkMode) text = sysText;
    }
    return ensureContrast(text, fill, 3.0, m_isDarkMode);
}

QColor ThemeManager::secondaryButtonFillColor() const {
    if (hasSystemButtonColor()) return m_systemPalette.color(QPalette::Button);
    return controlFillColor();
}

QColor ThemeManager::secondaryButtonHoverColor() const {
    if (!hasSystemButtonColor()) return controlFillHoverColor();
    const QColor base = m_systemPalette.color(QPalette::Button);
    return base.lightnessF() > 0.5 ? base.darker(106) : base.lighter(120);
}

QColor ThemeManager::secondaryButtonBorderColor() const {
    return controlBorderColor();
}

QColor ThemeManager::secondaryButtonTextColor() const {
    const QColor fill = secondaryButtonFillColor();
    const QColor candidate = hasSystemButtonColor() ? m_systemPalette.color(QPalette::ButtonText) : textColor();
    return ensureContrast(candidate.isValid() ? candidate : textColor(), fill, 4.5, m_isDarkMode);
}

QColor ThemeManager::tonalButtonFillColor() const {
    if (!hasSystemButtonColor()) return accentTonalColor();
    QColor fill = m_systemPalette.color(QPalette::Highlight);
    fill.setAlpha(48);
    return fill;
}

QColor ThemeManager::tonalButtonHoverColor() const {
    if (!hasSystemButtonColor()) return accentTonalColor().darker(106);
    QColor fill = m_systemPalette.color(QPalette::Highlight);
    fill.setAlpha(80);
    return fill;
}

QColor ThemeManager::primaryColor() const {
    if (m_themeMode == 2 && m_systemAccentColor.isValid()) {
        return m_systemAccentColor;
    }
    if (hasCustomAccent() || m_themeMode == DaybreakTheme) return accentColor();
    return m_isDarkMode ? QColor("#6D6EF2") : QColor("#5B5CE6");
}

QColor ThemeManager::presetColorOn(const QColor& surface, bool dark) const {
    if (m_accentPreset != QLatin1String("custom")) return accentPresetBaseColor(m_accentPreset);
    return ensureContrast(m_customAccent, surface, 3.0, dark);
}

QColor ThemeManager::presetBaseColor() const {
    const ZaloPalette* p = zaloPalette();
    const QColor bg = p ? QColor::fromRgba(p->surface) : (m_isDarkMode ? QColor("#1E2228") : QColor("#FFFFFF"));
    return presetColorOn(bg, m_isDarkMode);
}

bool ThemeManager::customAccentAdjusted() const {
    return m_accentPreset == QLatin1String("custom") && presetBaseColor().rgb() != m_customAccent.rgb();
}

QColor ThemeManager::accentColor() const {
    if (hasCustomAccent()) return presetBaseColor();
    if (const ZaloPalette* p = zaloPalette()) return QColor::fromRgba(p->accent);
    if (m_systemAccentColor.isValid()) return m_systemAccentColor;
    return m_isDarkMode ? QColor("#6D6EF2") : QColor("#5B5CE6");
}

double ThemeManager::contrastRatio(const QColor& fg, const QColor& bg) {
    if (!fg.isValid() || !bg.isValid()) return 1.0;
    const QColor effBg = bg.alpha() < 255 ? QColor(bg.red(), bg.green(), bg.blue(), 255) : bg;
    const QColor effFg = fg.alpha() < 255 ? compositeOver(fg, effBg) : fg;
    const double l1 = relativeLuminance(effFg);
    const double l2 = relativeLuminance(effBg);
    return (std::max(l1, l2) + 0.05) / (std::min(l1, l2) + 0.05);
}

double ThemeManager::oklabLightness(const QColor& color) {
    if (!color.isValid()) return 0.0;
    return rgbToOklab(color).L;
}

QColor ThemeManager::liftLightness(const QColor& color, double deltaL) {
    if (!color.isValid()) return color;
    const OklabColor lab = rgbToOklab(color);
    const double targetL = std::clamp(lab.L + deltaL, 0.0, 1.0);
    double r = 0.0, g = 0.0, b = 0.0;
    if (!oklabToLinearRgb(targetL, lab.a, lab.b, &r, &g, &b)) {
        double lo = 0.0;
        double hi = 1.0;
        for (int i = 0; i < 16; ++i) {
            const double mid = 0.5 * (lo + hi);
            double tr = 0.0, tg = 0.0, tb = 0.0;
            if (oklabToLinearRgb(targetL, lab.a * mid, lab.b * mid, &tr, &tg, &tb)) lo = mid;
            else hi = mid;
        }
        oklabToLinearRgb(targetL, lab.a * lo, lab.b * lo, &r, &g, &b);
    }
    return QColor::fromRgbF(linearToSrgb(r), linearToSrgb(g), linearToSrgb(b), color.alphaF());
}

QColor ThemeManager::ensureContrast(const QColor& fg, const QColor& bg, double minRatio, bool preferLighter) {
    if (!bg.isValid()) return fg;
    const QColor base = fg.isValid() ? compositeOver(fg, bg) : (preferLighter ? QColor("#FFFFFF") : QColor("#000000"));
    if (contrastRatio(base, bg) >= minRatio) return base;

    auto searchDirection = [&](bool lighter) -> QColor {
        const double curL = oklabLightness(base);
        const double maxSpan = lighter ? (1.0 - curL) : curL;
        if (maxSpan <= 1e-4) return {};
        const QColor limit = liftLightness(base, lighter ? maxSpan : -maxSpan);
        if (contrastRatio(limit, bg) < minRatio) return {};
        double lo = 0.0;
        double hi = maxSpan;
        QColor best = limit;
        for (int i = 0; i < 16; ++i) {
            const double mid = 0.5 * (lo + hi);
            const QColor cand = liftLightness(base, lighter ? mid : -mid);
            if (contrastRatio(cand, bg) >= minRatio) {
                best = cand;
                hi = mid;
            } else {
                lo = mid;
            }
        }
        return best;
    };

    const QColor primary = searchDirection(preferLighter);
    if (primary.isValid()) return primary;
    const QColor fallback = searchDirection(!preferLighter);
    if (fallback.isValid()) return fallback;
    return contrastRatio(QColor("#FFFFFF"), bg) >= contrastRatio(QColor("#000000"), bg)
        ? QColor("#FFFFFF") : QColor("#000000");
}

QColor ThemeManager::accentHoverColor() const {
    if (hasCustomAccent()) return liftLightness(accentColor(), m_isDarkMode ? 0.07 : -0.07);
    if (const ZaloPalette* p = zaloPalette()) return QColor::fromRgba(p->accentHover);
    return liftLightness(accentColor(), m_isDarkMode ? 0.07 : -0.07);
}

QColor ThemeManager::accentTonalColor() const {
    if (hasCustomAccent()) {
        const QColor acc = accentColor();
        return compositeOver(QColor(acc.red(), acc.green(), acc.blue(), m_isDarkMode ? 64 : 36), cardBackgroundColor());
    }
    if (const ZaloPalette* p = zaloPalette()) return QColor::fromRgba(p->accentTonal);
    QColor acc = accentColor();
    return m_isDarkMode ? QColor(acc.red(), acc.green(), acc.blue(), 60)
                        : QColor(acc.red(), acc.green(), acc.blue(), 35);
}

QColor ThemeManager::adwaitaAccentTextColor(const QColor& accent) const {
    if (!gnomeStyleActive() || !accent.isValid()) return accent;
    const double l = oklabLightness(accent);
    const double target = m_isDarkMode ? std::max(l, 0.85) : std::min(l, 0.5);
    return liftLightness(accent, target - l);
}

QColor ThemeManager::accentTonalTextColor() const {
    if (hasCustomAccent()) {
        const QColor effectiveBg = compositeOver(accentTonalColor(), cardBackgroundColor());
        return ensureContrast(accentColor(), effectiveBg, 4.5, m_isDarkMode);
    }
    if (const ZaloPalette* p = zaloPalette()) return QColor::fromRgba(p->accentTonalText);
    const QColor effectiveBg = compositeOver(accentTonalColor(), cardBackgroundColor());
    return ensureContrast(adwaitaAccentTextColor(accentColor()), effectiveBg, 4.5, m_isDarkMode);
}

QColor ThemeManager::tonalButtonTextColor() const {
    if (!hasSystemButtonColor()) {
        if (zaloPalette()) return accentTonalTextColor();
    }
    const QColor effectiveBg = compositeOver(tonalButtonFillColor(), cardBackgroundColor());
    const QColor candidate = hasSystemButtonColor() ? m_systemPalette.color(QPalette::Highlight) : accentColor();
    return ensureContrast(candidate.isValid() ? candidate : accentColor(), effectiveBg, 4.5, m_isDarkMode);
}

QColor ThemeManager::railBackgroundColor() const {
    if (const ZaloPalette* p = zaloPalette()) return QColor::fromRgba(p->rail);
    if (gnomeStyleActive()) return m_isDarkMode ? QColor("#2E2E32") : QColor("#EBEBED");
    if (m_isDarkMode) {
        const QColor surf = surfaceColor();
        return oklabLightness(surf) >= 0.21 ? liftLightness(surf, -0.055) : liftLightness(surf, -0.035);
    }
    return QColor(QStringLiteral("#F2F3F7"));
}

bool ThemeManager::railIsLight() const {
    return relativeLuminance(railBackgroundColor()) > 0.45;
}

QColor ThemeManager::railForegroundColor() const {
    return railIsLight() ? QColor(QStringLiteral("#1F2937")) : QColor(QStringLiteral("#FFFFFF"));
}

QColor ThemeManager::railSurfaceTint() const {
    QColor c = railForegroundColor();
    c.setAlphaF(0.16f);
    return c;
}

QColor ThemeManager::railSurfaceActiveTint() const {
    QColor c = railForegroundColor();
    c.setAlphaF(0.28f);
    return c;
}

QColor ThemeManager::chatBackgroundColor() const {
    if (const ZaloPalette* p = zaloPalette()) {
        if (m_themeMode == DaybreakTheme) return daybreakTint(p->chat, 0.07);
        if (m_themeMode == ZaloLight && m_lightVariant == LightAtmosphere) {
            return tintLightBase(p->chat, accentColor(), 0.09);
        }
        return QColor::fromRgba(p->chat);
    }
    if (m_isDarkMode) {
        const QColor base = systemPaletteColor(QPalette::Base);
        if (base.isValid()) return base;
        const QColor win = systemPaletteColor(QPalette::Window);
        return win.isValid() ? win : QColor("#16191D");
    }
    const QColor surf = surfaceColor();
    QColor win = systemPaletteColor(QPalette::AlternateBase);
    if (!win.isValid() || oklabLightness(win) <= 0.5) win = systemPaletteColor(QPalette::Window);
    if (win.isValid() && oklabLightness(win) > 0.5 && oklabLightness(surf) - oklabLightness(win) >= 0.07) return win;
    return liftLightness(surf, -0.07);
}

QColor ThemeManager::backgroundColor() const {
    return surfaceColor();
}

QColor ThemeManager::surfaceColor() const {
    if (const ZaloPalette* p = zaloPalette()) {
        if (m_themeMode == ZaloLight && m_lightVariant == LightAtmosphere) {
            return tintLightBase(p->surface, accentColor(), 0.045);
        }
        return QColor::fromRgba(p->surface);
    }
    QColor win = systemPaletteColor(QPalette::Window);
    if (!win.isValid()) return m_isDarkMode ? QColor("#22262B") : QColor("#FFFFFF");
    if (m_isDarkMode) {
        const QColor chat = chatBackgroundColor();
        if (oklabLightness(win) - oklabLightness(chat) < 0.065) {
            return liftLightness(chat, 0.068);
        }
    }
    return win;
}

QColor ThemeManager::chatChromeColor() const {
    const QColor surf = surfaceColor();
    if (m_themeMode == DaybreakTheme && !m_isDarkMode) return surf;
    const QColor chat = chatBackgroundColor();
    return QColor::fromRgbF((surf.redF() + chat.redF()) * 0.5, (surf.greenF() + chat.greenF()) * 0.5,
                            (surf.blueF() + chat.blueF()) * 0.5, 1.0);
}

QColor ThemeManager::elevatedSurfaceColor() const {
    if (const ZaloPalette* p = zaloPalette()) {
        if (m_themeMode == ZaloLight && m_lightVariant == LightAtmosphere) {
            return tintLightBase(p->elevatedSurface, accentColor(), 0.015);
        }
        return QColor::fromRgba(p->elevatedSurface);
    }
    if (m_isDarkMode) return liftLightness(cardBackgroundColor(), 0.04);
    return QColor(QStringLiteral("#FFFFFF"));
}

QColor ThemeManager::cardBackgroundColor() const {
    if (const ZaloPalette* p = zaloPalette()) {
        if (m_themeMode == DaybreakTheme) return daybreakTint(p->card, 0.05);
        if (m_themeMode == ZaloLight && m_lightVariant == LightAtmosphere) {
            return tintLightBase(p->card, accentColor(), 0.015);
        }
        return QColor::fromRgba(p->card);
    }
    if (adwaitaStyleActive()) return adwaitaPalette(m_isDarkMode).color(QPalette::AlternateBase);
    const QColor surf = surfaceColor();
    const QColor alt = systemPaletteColor(QPalette::AlternateBase);
    const bool altMatchesMode = m_isDarkMode ? (oklabLightness(alt) < 0.5) : (oklabLightness(alt) > 0.5);
    if (alt.isValid() && altMatchesMode && std::abs(oklabLightness(alt) - oklabLightness(surf)) >= 0.03) return alt;
    return liftLightness(surf, -0.035);
}

QColor ThemeManager::textColor() const {
    if (const ZaloPalette* p = zaloPalette()) return QColor::fromRgba(p->text);
    const QColor fg = systemPaletteColor(QPalette::WindowText);
    const QColor surf = surfaceColor();
    return ensureContrast(fg.isValid() ? fg : (m_isDarkMode ? QColor("#DFE2E7") : QColor("#081B3A")),
                          surf, 4.5, m_isDarkMode);
}

QColor ThemeManager::secondaryTextColor() const {
    if (const ZaloPalette* p = zaloPalette()) return QColor::fromRgba(p->secondaryText);
    const QColor surf = surfaceColor();
    const QColor t = systemPaletteColor(QPalette::WindowText);
    const QColor c = t.isValid() ? QColor(t.red(), t.green(), t.blue(), 190)
                                 : (m_isDarkMode ? QColor("#9FACBC") : QColor("#5A6981"));
    return ensureContrast(c, surf, 4.5, m_isDarkMode);
}

QColor ThemeManager::borderColor() const {
    if (highContrastActive()) return m_popupBorderColor;
    if (const ZaloPalette* p = zaloPalette()) return QColor::fromRgba(p->border);
    return m_isDarkMode ? QColor(255, 255, 255, 28) : QColor(0, 0, 0, 28);
}

QColor ThemeManager::chatBubbleMine() const {
    if (hasCustomAccent()) {
        const QColor acc = accentColor();
        const int alpha = m_isDarkMode ? 75 : (m_themeMode == DaybreakTheme ? 54 : 42);
        return compositeOver(QColor(acc.red(), acc.green(), acc.blue(), alpha),
                             m_isDarkMode ? chatBackgroundColor() : surfaceColor());
    }
    if (const ZaloPalette* p = zaloPalette()) return QColor::fromRgba(p->bubbleMine);
    QColor acc = accentColor();
    return m_isDarkMode ? QColor(acc.red(), acc.green(), acc.blue(), 75)
                        : QColor(acc.red(), acc.green(), acc.blue(), 40);
}

QColor ThemeManager::chatBubbleTheir() const {
    if (const ZaloPalette* p = zaloPalette()) {
        if (m_themeMode == ZaloLight && m_lightVariant == LightAtmosphere) {
            return tintLightBase(p->bubbleTheir, accentColor(), 0.015);
        }
        return QColor::fromRgba(p->bubbleTheir);
    }
    if (m_isDarkMode) {
        const QColor chat = chatBackgroundColor();
        const QColor win = systemPaletteColor(QPalette::Window);
        if (win.isValid() && oklabLightness(win) - oklabLightness(chat) >= 0.095) return win;
        return liftLightness(chat, 0.095);
    }
    const QColor base = systemPaletteColor(QPalette::Base);
    const QColor chat = chatBackgroundColor();
    if (base.isValid() && oklabLightness(base) - oklabLightness(chat) >= 0.04) return base;
    return QColor("#FFFFFF");
}

QColor ThemeManager::hoverColor() const {
    if (const ZaloPalette* p = zaloPalette()) return QColor::fromRgba(p->hover);
    return m_isDarkMode ? QColor(255, 255, 255, 18) : QColor(0, 0, 0, 15);
}

QColor ThemeManager::selectedColor() const {
    if (hasCustomAccent()) {
        const QColor acc = accentColor();
        return compositeOver(QColor(acc.red(), acc.green(), acc.blue(), m_isDarkMode ? 64 : 38), surfaceColor());
    }
    if (const ZaloPalette* p = zaloPalette()) return QColor::fromRgba(p->selected);
    QColor acc = accentColor();
    return QColor(acc.red(), acc.green(), acc.blue(), m_isDarkMode ? 50 : 35);
}

QColor ThemeManager::pinnedColor() const {
    if (const ZaloPalette* p = zaloPalette()) {
        if (m_themeMode == DaybreakTheme) return daybreakTint(p->pinned, 0.15);
        if (m_themeMode == ZaloLight && m_lightVariant == LightAtmosphere) {
            return tintLightBase(p->pinned, accentColor(), 0.06);
        }
        return QColor::fromRgba(p->pinned);
    }
    return compositeOver(m_isDarkMode ? QColor(0, 0, 0, 45) : QColor(0, 0, 0, 24), surfaceColor());
}

QColor ThemeManager::pinnedHoverColor() const {
    return liftLightness(pinnedColor(), m_isDarkMode ? 0.03 : -0.02);
}

QColor ThemeManager::titleBarColor() const {
    if (!m_isDarkMode) return liftLightness(chatBackgroundColor(), m_themeMode == DaybreakTheme ? -0.065 : -0.035);
    if (m_themeMode == ZaloDark && m_darkVariant == DarkBlack) return liftLightness(chatBackgroundColor(), 0.07);
    return liftLightness(surfaceColor(), 0.035);
}

QColor ThemeManager::titleBarInactiveTextColor() const {
    return ensureContrast(secondaryTextColor(), titleBarColor(), 4.5, m_isDarkMode);
}

QColor ThemeManager::pinBarColor() const {
    if (m_isDarkMode) {
        const QColor base = pinnedColor();
        const auto shift = [](int channel) { return std::min(255, channel + 11); };
        return QColor(shift(base.red()), shift(base.green()), shift(base.blue()));
    }
    const bool highContrast = m_themeMode != DaybreakTheme && m_lightVariant == LightHighContrast;
    QColor chrome = chatChromeColor();
    if (highContrast) {
        const ZaloPalette* standard = paletteFor(ZaloLight, LightStandard);
        const QColor surface = QColor::fromRgba(standard->surface);
        const QColor chat = QColor::fromRgba(standard->chat);
        chrome = QColor::fromRgbF((surface.redF() + chat.redF()) * 0.5, (surface.greenF() + chat.greenF()) * 0.5,
                                  (surface.blueF() + chat.blueF()) * 0.5, 1.0);
    }
    const int offset = highContrast ? 11 : 7;
    const auto shift = [offset](int channel) { return std::max(0, channel - offset); };
    return QColor(shift(chrome.red()), shift(chrome.green()), shift(chrome.blue()));
}

QColor ThemeManager::inputFillColor() const {
    if (const ZaloPalette* p = zaloPalette()) {
        if (m_themeMode == DaybreakTheme) return daybreakTint(p->inputFill, 0.06);
        if (m_themeMode == ZaloLight && m_lightVariant == LightAtmosphere) {
            return tintLightBase(p->inputFill, accentColor(), 0.08);
        }
        return QColor::fromRgba(p->inputFill);
    }
    const QColor surf = surfaceColor();
    if (m_isDarkMode) {
        const QColor base = systemPaletteColor(QPalette::Base);
        if (base.isValid() && std::abs(oklabLightness(base) - oklabLightness(surf)) >= 0.045) return base;
        return oklabLightness(surf) >= 0.22 ? liftLightness(surf, -0.05) : liftLightness(surf, 0.055);
    }
    const QColor alt = systemPaletteColor(QPalette::AlternateBase);
    const bool altMatchesMode = m_isDarkMode ? (oklabLightness(alt) < 0.5) : (oklabLightness(alt) > 0.5);
    if (alt.isValid() && altMatchesMode && std::abs(oklabLightness(alt) - oklabLightness(surf)) >= 0.04) return alt;
    return liftLightness(surf, -0.055);
}

QColor ThemeManager::inputFillHoverColor() const {
    if (const ZaloPalette* p = zaloPalette()) {
        if (m_themeMode == DaybreakTheme) return daybreakTint(p->inputFillHover, 0.10);
        if (m_themeMode == ZaloLight && m_lightVariant == LightAtmosphere) {
            return tintLightBase(p->inputFillHover, accentColor(), 0.11);
        }
        return QColor::fromRgba(p->inputFillHover);
    }
    return cardBackgroundColor();
}

QColor ThemeManager::controlFillColor() const {
    if (const ZaloPalette* p = zaloPalette()) {
        if (m_themeMode == DaybreakTheme) return daybreakTint(p->controlFill, 0.15);
        if (m_themeMode == ZaloLight && m_lightVariant == LightAtmosphere) {
            return tintLightBase(p->controlFill, accentColor(), 0.07);
        }
        return QColor::fromRgba(p->controlFill);
    }
    return m_isDarkMode ? inputFillColor() : surfaceColor();
}

QColor ThemeManager::controlFillHoverColor() const {
    if (const ZaloPalette* p = zaloPalette()) {
        if (m_themeMode == DaybreakTheme) return daybreakTint(p->controlFillHover, 0.20);
        if (m_themeMode == ZaloLight && m_lightVariant == LightAtmosphere) {
            return tintLightBase(p->controlFillHover, accentColor(), 0.10);
        }
        return QColor::fromRgba(p->controlFillHover);
    }
    if (m_isDarkMode) return inputFillHoverColor();
    return liftLightness(surfaceColor(), -0.02);
}

QColor ThemeManager::controlBorderColor() const {
    if (const ZaloPalette* p = zaloPalette()) return QColor::fromRgba(p->controlBorder);
    if (m_isDarkMode) return borderColor();
    return QColor(0, 0, 0, 46);
}

QColor ThemeManager::mediaPlaceholderColor() const {
    if (const ZaloPalette* p = zaloPalette()) {
        if (m_themeMode == DaybreakTheme) return daybreakTint(p->mediaPlaceholder, 0.24);
        if (m_themeMode == ZaloLight && m_lightVariant == LightAtmosphere) {
            return tintLightBase(p->mediaPlaceholder, accentColor(), 0.09);
        }
        return QColor::fromRgba(p->mediaPlaceholder);
    }
    if (m_isDarkMode) return cardBackgroundColor();
    return liftLightness(chatBackgroundColor(), -0.05);
}

QColor ThemeManager::dividerColor() const {
    if (const ZaloPalette* p = zaloPalette()) return QColor::fromRgba(p->divider);
    return m_isDarkMode ? QColor(255, 255, 255, 20) : QColor(0, 0, 0, 22);
}

QColor ThemeManager::placeholderColor() const {
    if (const ZaloPalette* p = zaloPalette()) return QColor::fromRgba(p->placeholder);
    const QColor surf = surfaceColor();
    const QColor inBg = inputFillColor();
    const QColor raw = systemPaletteColor(QPalette::PlaceholderText);
    const QColor seed = (raw.isValid() && raw.alpha() >= 100) ? raw : (m_isDarkMode ? QColor("#8B98A8") : QColor("#5C697D"));
    QColor out = ensureContrast(seed, surf, 4.5, m_isDarkMode);
    if (contrastRatio(out, inBg) < 4.5) out = ensureContrast(out, inBg, 4.5, m_isDarkMode);
    if (contrastRatio(out, surf) < 4.5 || contrastRatio(out, inBg) < 4.5) {
        return m_isDarkMode ? QColor("#C6CFD9") : QColor("#495566");
    }
    return out;
}

QColor ThemeManager::iconColor() const {
    if (const ZaloPalette* p = zaloPalette()) return QColor::fromRgba(p->icon);
    return secondaryTextColor();
}

QColor ThemeManager::linkColor() const {
    if (hasCustomAccent()) {
        QColor out = ensureContrast(accentColor(), surfaceColor(), 4.5, m_isDarkMode);
        if (contrastRatio(out, cardBackgroundColor()) < 4.5) {
            out = ensureContrast(out, cardBackgroundColor(), 4.5, m_isDarkMode);
        }
        if (m_themeMode == DaybreakTheme && contrastRatio(out, chatBubbleMine()) < 4.5) {
            out = ensureContrast(out, chatBubbleMine(), 4.5, m_isDarkMode);
        }
        return out;
    }
    if (const ZaloPalette* p = zaloPalette()) return QColor::fromRgba(p->link);
    const QColor l = systemPaletteColor(QPalette::Link);
    const QColor candidate = l.isValid() ? l : accentColor();
    QColor out = ensureContrast(candidate, surfaceColor(), 4.5, m_isDarkMode);
    if (contrastRatio(out, cardBackgroundColor()) < 4.5) {
        out = ensureContrast(out, cardBackgroundColor(), 4.5, m_isDarkMode);
    }
    return out;
}

QColor ThemeManager::focusRingColor() const {
    if (hasCustomAccent()) return ensureContrast(accentColor(), surfaceColor(), 3.0, m_isDarkMode);
    if (const ZaloPalette* p = zaloPalette()) return QColor::fromRgba(p->focusRing);
    return ensureContrast(accentColor(), surfaceColor(), 3.0, m_isDarkMode);
}

QColor ThemeManager::badgeColor() const {
    if (const ZaloPalette* p = zaloPalette()) return QColor::fromRgba(p->badge);
    return QColor(m_isDarkMode ? "#D63636" : "#C31818");
}

QColor ThemeManager::successColor() const {
    if (const ZaloPalette* p = zaloPalette()) return QColor::fromRgba(p->success);
    return QColor(m_isDarkMode ? "#6ACD8B" : "#37B361");
}

QColor ThemeManager::errorBackgroundColor() const {
    if (const ZaloPalette* p = zaloPalette()) return QColor::fromRgba(p->errorBackground);
    return QColor(m_isDarkMode ? "#3D1515" : "#FBE4E4");
}

QColor ThemeManager::warningBackgroundColor() const {
    if (const ZaloPalette* p = zaloPalette()) return QColor::fromRgba(p->warningBackground);
    return QColor(m_isDarkMode ? "#3A2F0A" : "#FFF7E0");
}

QColor ThemeManager::infoBackgroundColor() const {
    return selectedColor();
}

QColor ThemeManager::railHoverColor() const {
    if (const ZaloPalette* p = zaloPalette()) return QColor::fromRgba(p->railHover);
    return m_isDarkMode ? QColor(255, 255, 255, 25) : QColor(0, 0, 0, 35);
}

QColor ThemeManager::railSelectedColor() const {
    if (const ZaloPalette* p = zaloPalette()) return QColor::fromRgba(p->railSelected);
    return m_isDarkMode ? QColor(255, 255, 255, 40) : QColor(0, 0, 0, 60);
}

QColor ThemeManager::timestampColor() const {
    if (const ZaloPalette* p = zaloPalette()) return QColor::fromRgba(p->timestamp);
    return m_isDarkMode ? QColor(255, 255, 255, 25) : QColor(0, 0, 0, 50);
}

QColor ThemeManager::reactionBackgroundColor() const {
    return cardBackgroundColor();
}

QColor ThemeManager::uiAccentColor() const {
    if (hasCustomAccent()) return accentColor();
    if (const ZaloPalette* p = zaloPalette()) return QColor::fromRgba(p->uiAccent);
    return accentColor();
}

QColor ThemeManager::activenessColor() const {
    if (hasCustomAccent()) return focusRingColor();
    if (const ZaloPalette* p = zaloPalette()) return QColor::fromRgba(p->activeness);
    return accentColor();
}

QColor ThemeManager::uiLinkColor() const {
    if (hasCustomAccent()) return linkColor();
    if (const ZaloPalette* p = zaloPalette()) return QColor::fromRgba(p->uiLink);
    const QColor l = systemPaletteColor(QPalette::Link);
    const QColor candidate = l.isValid() ? l : accentColor();
    QColor out = ensureContrast(candidate, surfaceColor(), 4.5, m_isDarkMode);
    if (contrastRatio(out, cardBackgroundColor()) < 4.5) {
        out = ensureContrast(out, cardBackgroundColor(), 4.5, m_isDarkMode);
    }
    return out;
}

QColor ThemeManager::reactionSurfaceColor() const {
    if (const ZaloPalette* p = zaloPalette()) return QColor::fromRgba(p->reactionSurface);
    QColor b = systemPaletteColor(QPalette::Base);
    return b.isValid() ? b : (m_isDarkMode ? QColor("#1D2025") : QColor("#FFFFFF"));
}

QColor ThemeManager::inactiveSubtleColor() const {
    if (const ZaloPalette* p = zaloPalette()) return QColor::fromRgba(p->inactiveSubtle);
    const QColor surf = surfaceColor();
    const QColor raw = systemPaletteColor(QPalette::PlaceholderText);
    const QColor seed = (raw.isValid() && raw.alpha() >= 100) ? raw : (m_isDarkMode ? QColor("#6F7883") : QColor("#8A929B"));
    return ensureContrast(seed, surf, 3.0, m_isDarkMode);
}

QColor ThemeManager::inactiveDisabledColor() const {
    if (const ZaloPalette* p = zaloPalette()) return QColor::fromRgba(p->inactiveDisabled);
    QColor t = systemPaletteColor(QPalette::WindowText);
    return t.isValid() ? QColor(t.red(), t.green(), t.blue(), 90)
                       : (m_isDarkMode ? QColor("#333333") : QColor("#DBDBDB"));
}

QColor ThemeManager::activeDisabledColor() const {
    if (hasCustomAccent()) {
        const QColor acc = accentColor();
        return QColor(acc.red(), acc.green(), acc.blue(), m_isDarkMode ? 130 : 150);
    }
    if (const ZaloPalette* p = zaloPalette()) return QColor::fromRgba(p->activeDisabled);
    QColor acc = accentColor();
    return QColor(acc.red(), acc.green(), acc.blue(), m_isDarkMode ? 130 : 150);
}

QColor ThemeManager::dropOverlayColor() const {
    if (hasCustomAccent()) {
        const QColor acc = accentColor();
        return compositeOver(QColor(acc.red(), acc.green(), acc.blue(), m_isDarkMode ? 45 : 28), surfaceColor());
    }
    if (const ZaloPalette* p = zaloPalette()) return QColor::fromRgba(p->dropOverlay);
    QColor acc = accentColor();
    return QColor(acc.red(), acc.green(), acc.blue(), m_isDarkMode ? 45 : 28);
}

}
