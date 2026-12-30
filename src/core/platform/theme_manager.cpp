#include "theme_manager.h"
#include "theme_manager_p.h"
#include "app_settings.h"
#include "window_frame.h"

#include <QSet>
#include <QGuiApplication>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QFont>
#include <QPalette>
#include <QProcessEnvironment>
#include <QCoreApplication>
#include <algorithm>
#include <cmath>

namespace Zalos::Core::Platform {

using ThemeDetail::isKdeSession;

ThemeManager::ThemeManager(QObject* parent)
    : QObject(parent) {
    s_instance = this;
    QObject::connect(this, &QObject::destroyed, [](QObject* gone) {
        if (static_cast<QObject*>(s_instance) == gone) s_instance = nullptr;
    });
    AppSettings::Scope settings;
    m_themeMode = settings.value("appearance/themeMode", DaybreakTheme).toInt();
    m_daybreakTone = normalizeDaybreakTone(settings.value("appearance/daybreakTone", DaybreakAuto).toInt());
    m_lightVariant = normalizeLightVariant(settings.value("appearance/lightVariant", LightStandard).toInt());
    m_darkVariant = normalizeDarkVariant(settings.value("appearance/darkVariant", DarkStandard).toInt());
    const auto restore = [&settings](int& field, int lowest, int highest, const char* key) {
        const int stored = settings.value(key, field).toInt();
        if (stored >= lowest && stored <= highest) field = stored;
    };
    restore(m_cornerStyle, CornersSubtle, CornersFull, "appearance/cornerStyle");
    restore(m_avatarShape, AvatarCircle, AvatarRounded, "appearance/avatarShape");
    restore(m_listDensity, ListCompact, ListRoomy, "appearance/listDensity");
    restore(m_listWidth, ListNarrow, ListWide, "appearance/listWidth");
    restore(m_messageTextSize, kMinMessageText, kMaxMessageText, "appearance/messageTextSize");
    restore(m_coloredNames, 0, 1, "appearance/coloredNames");
    restore(m_scrollFeel, WheelScroll::Instant, WheelScroll::Soft, "appearance/scrollFeel");
    restore(m_scrollSpeed, WheelScroll::Slow, WheelScroll::Fast, "appearance/scrollSpeed");
    restore(m_reducedMotion, 0, 1, "appearance/reducedMotion");
    restore(m_glassEffects, 0, 1, "appearance/glassEffects");
    m_accentPreset = normalizeAccentPreset(settings.value("appearance/accentPreset", QStringLiteral("orange")).toString());
    const QColor storedCustom(settings.value("appearance/customAccent", QStringLiteral("#F45C25")).toString());
    if (storedCustom.isValid()) m_customAccent = QColor(storedCustom.rgb());
    m_configuredScale = normalizeScalePercent(settings.value("appearance/interfaceScale", 100).toInt());
    recomputeUiScale();
    m_isGtkEnv = isGtkDesktop(qEnvironmentVariable("XDG_CURRENT_DESKTOP"));
    m_systemIsDark = settings.value("appearance/cachedSystemDark", false).toBool();
    m_systemPalette = QGuiApplication::palette();
    if (paletteIsDark(m_systemPalette)) {
        m_systemIsDark = true;
    }
    const QString cachedAccent = settings.value("appearance/cachedAccentColor").toString();
    if (!cachedAccent.isEmpty()) {
        const QColor c(cachedAccent);
        if (c.isValid()) m_systemAccentColor = c;
    }
    const bool kdeSession = isKdeSession();
    if (!kdeSession) {
        const QString cachedButtonLayout = settings.value("appearance/cachedButtonLayout").toString();
        if (!cachedButtonLayout.isEmpty()) {
            applyWindowButtonLayout(cachedButtonLayout, false);
        }
    }
    settings.remove("appearance/cachedSystemFont");
    m_fontChoice = settings.value("appearance/fontFamily").toString().trimmed();
    connect(qGuiApp, &QGuiApplication::fontDatabaseChanged, this, [this]() {
        m_availableFontFamilies.clear();
        if (m_loadsFontsInBackground)
            QMetaObject::invokeMethod(this, &ThemeManager::loadFontsInBackground, Qt::QueuedConnection);
    });
    const QString cachedFont = installedFamilyName(settings.value("appearance/cachedDesktopFont").toString());
    if (isUsableUiFamily(cachedFont)) m_desktopFontFamily = cachedFont;
    applyFontChoice();

    initSystemThemeDetection();
    detectSystemFont();
    if (!kdeSession) detectWindowButtonLayout();

    setDarkMode(darkForMode());
    syncApplicationPalette();
    refreshThemeTokens();
    refreshPreviewColors();
    connect(this, &ThemeManager::systemAccentColorChanged, this, &ThemeManager::refreshSystemPreview);
    connect(this, &ThemeManager::themeVariantChanged, this, &ThemeManager::refreshPreviewColors);
    connect(this, &ThemeManager::accentPresetChanged, this, &ThemeManager::refreshPreviewColors);
    connect(this, &ThemeManager::darkModeChanged, this, &ThemeManager::refreshPreviewColors);
    connect(this, &ThemeManager::accentPresetChanged, this, &ThemeManager::customAccentAdjustedChanged);
    connect(this, &ThemeManager::themeColorsChanged, this, &ThemeManager::customAccentAdjustedChanged);
}

ThemeManager::~ThemeManager() {
    stopLoadingFonts();
}

void ThemeManager::setThemeMode(int mode) {
    m_themeMode = mode;
    AppSettings::Scope settings;
    settings.setValue("appearance/themeMode", m_themeMode);
    emit themeModeChanged(m_themeMode);

    if (followsSystemTone()) {
        detectGnomeOrPortalTheme();
        detectKdeTheme();
        detectSystemAccentColor();
    }
    setDarkMode(darkForMode());
    syncApplicationPalette();
    notifyThemeColorsChanged();
}

bool ThemeManager::followsSystemTone() const {
    if (m_themeMode == DaybreakTheme) return m_daybreakTone == DaybreakAuto;
    return m_themeMode != ZaloLight && m_themeMode != ZaloDark;
}

bool ThemeManager::darkForMode() const {
    if (followsSystemTone()) return m_systemIsDark;
    return m_themeMode == ZaloDark || (m_themeMode == DaybreakTheme && m_daybreakTone == DaybreakDark);
}

int ThemeManager::normalizeDaybreakTone(int tone) {
    return tone >= DaybreakAuto && tone <= DaybreakDark ? tone : DaybreakAuto;
}

void ThemeManager::setDaybreakTone(int tone) {
    if (tone != normalizeDaybreakTone(tone) || tone == m_daybreakTone) return;
    m_daybreakTone = tone;
    AppSettings::Scope().setValue("appearance/daybreakTone", m_daybreakTone);
    emit themeVariantChanged();
    if (m_themeMode == DaybreakTheme) setThemeMode(DaybreakTheme);
}

void ThemeManager::personalize(int& field, int value, int lowest, int highest, const char* key) {
    if (value == field || value < lowest || value > highest) return;
    field = value;
    AppSettings::Scope().setValue(key, value);
    emit personalizationChanged();
}

bool ThemeManager::effectiveGlassEffects() const {
    if (m_glassEffects == 0 || m_reducedMotion != 0) return false;
    return QQuickWindow::graphicsApi() != QSGRendererInterface::Software;
}

void ThemeManager::resetAppearance() {
    setCornerStyle(CornersRound);
    setAvatarShape(AvatarCircle);
    setListDensity(ListNormal);
    setListWidth(ListMedium);
    setMessageTextSize(kDefaultMessageText);
    setColoredNames(true);
    setScrollFeel(WheelScroll::Crisp);
    setScrollSpeed(WheelScroll::Medium);
    setReducedMotion(false);
    setGlassEffects(true);
    setFontChoice({});
    setLightVariant(LightStandard);
    setDarkVariant(DarkStandard);
    setAccentPreset(QStringLiteral("orange"));
    setDaybreakTone(DaybreakAuto);
    if (m_themeMode != DaybreakTheme) setThemeMode(DaybreakTheme);
}

int ThemeManager::normalizeVariant(int variant) {
    return variant >= 0 && variant <= 2 ? variant : 0;
}

int ThemeManager::normalizeLightVariant(int variant) {
    return variant >= 0 && variant <= 3 ? variant : 0;
}

int ThemeManager::normalizeDarkVariant(int variant) {
    return variant >= 0 && variant <= 3 ? variant : 0;
}

QString ThemeManager::normalizeAccentPreset(const QString& preset) {
    const QString p = preset.trimmed().toLower();
    if (p == QLatin1String("custom") || p == QLatin1String("blue") || p == QLatin1String("sky")
        || p == QLatin1String("indigo") || p == QLatin1String("teal")
        || p == QLatin1String("emerald") || p == QLatin1String("amber") || p == QLatin1String("orange")
        || p == QLatin1String("rose") || p == QLatin1String("pink") || p == QLatin1String("violet")
        || p == QLatin1String("brown") || p == QLatin1String("gray")) {
        return p;
    }
    return QStringLiteral("orange");
}

void ThemeManager::setLightVariant(int variant) {
    if (variant != normalizeLightVariant(variant) || variant == m_lightVariant) return;
    m_lightVariant = variant;
    AppSettings::Scope().setValue("appearance/lightVariant", m_lightVariant);
    emit themeVariantChanged();
    if (m_themeMode == ZaloLight) {
        syncApplicationPalette();
        notifyThemeColorsChanged();
    }
}

void ThemeManager::setDarkVariant(int variant) {
    if (variant != normalizeDarkVariant(variant) || variant == m_darkVariant) return;
    m_darkVariant = variant;
    AppSettings::Scope().setValue("appearance/darkVariant", m_darkVariant);
    emit themeVariantChanged();
    if (m_themeMode == ZaloDark) {
        syncApplicationPalette();
        notifyThemeColorsChanged();
    }
}

void ThemeManager::setAccentPreset(const QString& preset) {
    const QString next = normalizeAccentPreset(preset);
    if (next == m_accentPreset) return;
    m_accentPreset = next;
    AppSettings::Scope().setValue("appearance/accentPreset", m_accentPreset);
    emit accentPresetChanged();
    if (m_themeMode != SystemTheme) {
        syncApplicationPalette();
        notifyThemeColorsChanged();
    }
}

bool ThemeManager::setCustomAccent(const QString& hex) {
    const QColor next(hex.trimmed());
    if (!next.isValid()) return false;
    m_customAccent = QColor(next.rgb());
    AppSettings::Scope().setValue("appearance/customAccent", customAccentHex());
    if (m_accentPreset == QLatin1String("custom")) {
        emit accentPresetChanged();
        if (m_themeMode != SystemTheme) {
            syncApplicationPalette();
            notifyThemeColorsChanged();
        }
        return true;
    }
    setAccentPreset(QStringLiteral("custom"));
    return true;
}

QString ThemeManager::hexFromHsv(qreal h, qreal s, qreal v) const {
    return QColor::fromHsvF(std::clamp(h, 0.0, 1.0), std::clamp(s, 0.0, 1.0), std::clamp(v, 0.0, 1.0)).name(QColor::HexRgb);
}

qreal ThemeManager::hueOfHex(const QString& hex) const {
    return std::max<qreal>(0.0, static_cast<qreal>(QColor(hex).hsvHueF()));
}

qreal ThemeManager::saturationOfHex(const QString& hex) const {
    return std::max<qreal>(0.0, static_cast<qreal>(QColor(hex).hsvSaturationF()));
}

qreal ThemeManager::valueOfHex(const QString& hex) const {
    return std::max<qreal>(0.0, static_cast<qreal>(QColor(hex).valueF()));
}

bool ThemeManager::hasCustomAccent() const {
    return (m_themeMode == ZaloLight || m_themeMode == ZaloDark || m_themeMode == DaybreakTheme)
           && m_accentPreset != QLatin1String("orange");
}

void ThemeManager::setDarkMode(bool dark) {
    if (m_isDarkMode != dark) {
        m_isDarkMode = dark;
        syncApplicationPalette();
        emit darkModeChanged(m_isDarkMode);
        notifyThemeColorsChanged();
    }
}

void ThemeManager::notifyThemeColorsChanged() {
    refreshThemeTokens();
    refreshSystemPreview();
    emit themeColorsChanged();
}

void ThemeManager::syncApplicationPalette() {
    QPalette pal;
    const QColor bg = backgroundColor();
    const QColor txt = textColor();
    const QColor base = inputFillColor();
    const QColor card = cardBackgroundColor();
    const QColor accent = accentColor();
    const QColor placeholder = placeholderColor();

    pal.setColor(QPalette::Window, bg);
    pal.setColor(QPalette::WindowText, txt);
    pal.setColor(QPalette::Base, base);
    pal.setColor(QPalette::AlternateBase, card);
    pal.setColor(QPalette::Text, txt);
    pal.setColor(QPalette::Button, card);
    pal.setColor(QPalette::ButtonText, txt);
    pal.setColor(QPalette::PlaceholderText, placeholder);
    pal.setColor(QPalette::Highlight, accent);
    pal.setColor(QPalette::HighlightedText, Qt::white);
    pal.setColor(QPalette::ToolTipBase, elevatedSurfaceColor());
    pal.setColor(QPalette::ToolTipText, txt);

    const QColor disabledTxt = inactiveSubtleColor();
    pal.setColor(QPalette::Disabled, QPalette::WindowText, disabledTxt);
    pal.setColor(QPalette::Disabled, QPalette::Text, disabledTxt);
    pal.setColor(QPalette::Disabled, QPalette::ButtonText, disabledTxt);
    pal.setColor(QPalette::Disabled, QPalette::Highlight, activeDisabledColor());

    QGuiApplication::setPalette(pal);
}

void ThemeManager::toggleTheme() {
    if (m_themeMode == DaybreakTheme) setDaybreakTone(m_isDarkMode ? DaybreakLight : DaybreakDark);
    else setThemeMode(m_isDarkMode ? ZaloLight : ZaloDark);
}

bool ThemeManager::isWayland() const {
    const QString platformName = QGuiApplication::platformName();
    if (platformName.contains("wayland", Qt::CaseInsensitive)) {
        return true;
    }
    const auto env = QProcessEnvironment::systemEnvironment();
    return env.value("XDG_SESSION_TYPE").compare("wayland", Qt::CaseInsensitive) == 0;
}

bool ThemeManager::isGtkDesktop(const QString& desktopEnv) {
    return WindowFrame::isGtkDesktop(desktopEnv);
}

bool ThemeManager::isGtkEnvironment() const {
    return m_isGtkEnv;
}

bool ThemeManager::paletteIsDark(const QPalette& pal) {
    const QColor win = pal.color(QPalette::Window);
    if (!win.isValid()) return false;
    return 0.299 * win.red() + 0.587 * win.green() + 0.114 * win.blue() < 128.0;
}

QPalette ThemeManager::adwaitaPalette(bool dark) {
    static const QPalette cachedDark = buildAdwaitaPalette(true);
    static const QPalette cachedLight = buildAdwaitaPalette(false);
    return dark ? cachedDark : cachedLight;
}

QPalette ThemeManager::buildAdwaitaPalette(bool dark) {
    QPalette pal;
    if (dark) {
        pal.setColor(QPalette::Window, QColor("#222226"));
        pal.setColor(QPalette::Base, QColor("#1D1D20"));
        pal.setColor(QPalette::AlternateBase, QColor("#333337"));
        pal.setColor(QPalette::WindowText, QColor("#FFFFFF"));
        pal.setColor(QPalette::Text, QColor("#FFFFFF"));
        pal.setColor(QPalette::PlaceholderText, QColor("#9A9996"));
    } else {
        pal.setColor(QPalette::Window, QColor("#FAFAFB"));
        pal.setColor(QPalette::Base, QColor("#FFFFFF"));
        pal.setColor(QPalette::AlternateBase, QColor("#FFFFFF"));
        pal.setColor(QPalette::WindowText, QColor("#323237"));
        pal.setColor(QPalette::Text, QColor("#323237"));
        pal.setColor(QPalette::PlaceholderText, QColor("#636363"));
    }
    return pal;
}

bool ThemeManager::adwaitaStyleActive() const {
    return m_isGtkEnv && !isKdeSession();
}

bool ThemeManager::gnomeStyleActive() const {
    return adwaitaStyleActive()
           && qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains(QStringLiteral("GNOME"), Qt::CaseInsensitive);
}

QColor ThemeManager::systemPaletteColor(QPalette::ColorRole role) const {
    if (m_hasExplicitSystemPalette) {
        const QColor win = m_systemPalette.color(QPalette::Window);
        if (win.isValid() && paletteIsDark(m_systemPalette) == m_isDarkMode) {
            return m_systemPalette.color(role);
        }
    }
    if (adwaitaStyleActive()) {
        switch (role) {
        case QPalette::Window:
        case QPalette::WindowText:
        case QPalette::Text:
        case QPalette::Base:
        case QPalette::AlternateBase:
        case QPalette::PlaceholderText:
            return adwaitaPalette(m_isDarkMode).color(role);
        default:
            return {};
        }
    }
    const QColor win = m_systemPalette.color(QPalette::Window);
    if (!win.isValid() || paletteIsDark(m_systemPalette) != m_isDarkMode) return QColor();
    return m_systemPalette.color(role);
}

int ThemeManager::normalizeScalePercent(int pct) {
    if (pct < kMinInterfaceScale || pct > kMaxInterfaceScale) return 100;
    return std::clamp(((pct + 2) / kInterfaceScaleStep) * kInterfaceScaleStep,
                      kMinInterfaceScale, kMaxInterfaceScale);
}

void ThemeManager::setInterfaceScalePercent(int pct) {
    const int normalized = normalizeScalePercent(pct);
    if (m_configuredScale == normalized) return;
    m_configuredScale = normalized;
    recomputeUiScale();
}

void ThemeManager::recomputeUiScale() {
    const int nextEff = m_configuredScale;
    const qreal nextUi = nextEff / 100.0;
    const bool changed = (m_effectiveScale != nextEff) || (std::abs(m_uiScale - nextUi) > 0.0001);
    m_effectiveScale = nextEff;
    m_uiScale = nextUi;
    if (changed) emit uiScaleChanged();
}

namespace {
QColor withAlpha(QColor color, qreal alpha) {
    color.setAlphaF(float(alpha));
    return color;
}
}

QColor ThemeManager::glassTintColor() const {
    return withAlpha(surfaceColor(), m_isDarkMode ? 0.68 : 0.6);
}

QColor ThemeManager::surfaceAlpha55Color() const {
    return withAlpha(surfaceColor(), 0.55);
}

QColor ThemeManager::surfaceAlpha60Color() const {
    return withAlpha(surfaceColor(), 0.6);
}

QColor ThemeManager::surfaceAlpha90Color() const {
    return withAlpha(surfaceColor(), 0.9);
}

QColor ThemeManager::surfaceAlpha95Color() const {
    return withAlpha(surfaceColor(), 0.95);
}

QColor ThemeManager::surfaceAlpha96Color() const {
    return withAlpha(surfaceColor(), 0.96);
}

QColor ThemeManager::textAlpha10Color() const {
    return withAlpha(textColor(), 0.1);
}

QColor ThemeManager::accentLighterColor() const {
    return accentColor().lighter(115);
}

QColor ThemeManager::successLighterColor() const {
    return successColor().lighter(115);
}

ThemeManager::WindowButtonLayout ThemeManager::parseWindowButtonLayout(const QString& spec) {
    WindowButtonLayout def;
    def.right = {QStringLiteral("minimize"), QStringLiteral("maximize"), QStringLiteral("close")};
    const QString trimmed = spec.trimmed().toLower();
    if (trimmed.isEmpty()) return def;

    const int colon = trimmed.indexOf(QLatin1Char(':'));
    const QString leftStr = colon >= 0 ? trimmed.left(colon) : trimmed;
    const QString rightStr = colon >= 0 ? trimmed.mid(colon + 1) : QString();

    QSet<QString> seen;
    auto parseSide = [&seen](const QString& side) -> QStringList {
        QStringList out;
        for (const QString& raw : side.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
            const QString tok = raw.trimmed();
            if ((tok == QLatin1String("minimize") || tok == QLatin1String("maximize") || tok == QLatin1String("close"))
                && !seen.contains(tok)) {
                seen.insert(tok);
                out << tok;
            }
        }
        return out;
    };

    WindowButtonLayout parsed;
    parsed.left = parseSide(leftStr);
    parsed.right = parseSide(rightStr);
    if (parsed.left.isEmpty() && parsed.right.isEmpty()) return def;
    return parsed;
}

void ThemeManager::applyWindowButtonLayout(const QString& spec, bool persist) {
    const WindowButtonLayout layout = parseWindowButtonLayout(spec);
    if (persist && !spec.trimmed().isEmpty()) {
        AppSettings::setValue(QStringLiteral("appearance/cachedButtonLayout"), spec.trimmed());
    }
    if (m_titleBarLeftButtons != layout.left || m_titleBarRightButtons != layout.right) {
        m_titleBarLeftButtons = layout.left;
        m_titleBarRightButtons = layout.right;
        emit windowButtonLayoutChanged();
    }
}

void ThemeManager::setWindowButtonLayoutForTesting(const QString& spec) {
    applyWindowButtonLayout(spec, false);
}

}
