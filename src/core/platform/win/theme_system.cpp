#include "theme_manager.h"
#include "theme_manager_p.h"
#include "app_settings.h"

#include <QAbstractNativeEventFilter>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QStyleHints>

#include <functional>

#include <windows.h>

namespace Zalos::Core::Platform {

namespace ThemeDetail {
bool isKdeSession() { return false; }

QColor accentFromRegistry(const QString& key) {
    DWORD abgr = 0;
    DWORD size = sizeof(abgr);
    if (RegGetValueW(HKEY_CURRENT_USER, reinterpret_cast<const wchar_t*>(key.utf16()), L"AccentColor", RRF_RT_REG_DWORD,
                     nullptr, &abgr, &size)
        != ERROR_SUCCESS)
        return {};
    return QColor(GetRValue(abgr), GetGValue(abgr), GetBValue(abgr));
}
}

namespace {

class AccentWatcher : public QObject, public QAbstractNativeEventFilter {
public:
    AccentWatcher(QObject* parent, std::function<void()> changed) : QObject(parent), m_changed(std::move(changed)) {
        qApp->installNativeEventFilter(this);
    }

    bool nativeEventFilter(const QByteArray&, void* message, qintptr*) override {
        const MSG& msg = *static_cast<MSG*>(message);
        const bool colors = msg.message == WM_DWMCOLORIZATIONCOLORCHANGED
                            || (msg.message == WM_SETTINGCHANGE && msg.lParam
                                && wcscmp(reinterpret_cast<const wchar_t*>(msg.lParam), L"ImmersiveColorSet") == 0);
        if (colors) QMetaObject::invokeMethod(this, m_changed, Qt::QueuedConnection);
        return false;
    }

private:
    std::function<void()> m_changed;
};

}

const QByteArray& ThemeManager::kdeGlobals() { return m_kdeGlobals; }

void ThemeManager::initSystemThemeDetection() {
    detectGnomeOrPortalTheme();
    detectSystemAccentColor();
    detectSystemFont();
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this,
            &ThemeManager::detectGnomeOrPortalTheme);
    if (QGuiApplication::platformName() == QLatin1String("windows"))
        new AccentWatcher(this, [this]() { detectSystemAccentColor(); });
}

void ThemeManager::detectGnomeOrPortalTheme() {
    const Qt::ColorScheme scheme = QGuiApplication::styleHints()->colorScheme();
    const bool fromPalette = m_hasExplicitSystemPalette || scheme == Qt::ColorScheme::Unknown;
    applyPortalDarkMode(fromPalette ? paletteIsDark(m_systemPalette) : scheme == Qt::ColorScheme::Dark);
}

void ThemeManager::applyPortalDarkMode(bool dark) {
    m_systemIsDark = dark;
    AppSettings::setValue("appearance/cachedSystemDark", m_systemIsDark);
    if (followsSystemTone()) setDarkMode(m_systemIsDark);
    refreshSystemPreview();
}

void ThemeManager::detectSystemAccentColor() {
    QColor accent;
    if (QGuiApplication::platformName() == QLatin1String("windows"))
        accent = ThemeDetail::accentFromRegistry(QStringLiteral("Software\\Microsoft\\Windows\\DWM"));
    applySystemAccentColor(accent.isValid() ? accent : QGuiApplication::palette().color(QPalette::Highlight));
}

void ThemeManager::applySystemAccentColor(const QColor& accent) {
    if (!accent.isValid() || accent == m_systemAccentColor) return;
    m_systemAccentColor = accent;
    emit systemAccentColorChanged(m_systemAccentColor);
    if (m_themeMode == 2) notifyThemeColorsChanged();
}

void ThemeManager::detectSystemFont() {
    const QString family = QFontDatabase::systemFont(QFontDatabase::GeneralFont).family();
    applyDetectedFont(chooseUiFont({family}, &ThemeManager::isUsableUiFamily, fallbackUiFamily()));
}
void ThemeManager::detectWindowButtonLayout() {}
void ThemeManager::detectKdeTheme() {}
void ThemeManager::onPortalSettingChanged(const QString&, const QString&) {}
void ThemeManager::onPortalSettingChanged(const QString&, const QString&, const QVariant&) {}

}
