#include "theme_manager.h"
#include "theme_manager_p.h"
#include "app_settings.h"

#include <QFontDatabase>
#include <QGuiApplication>
#include <QPalette>
#include <QStyleHints>

namespace Zalos::Core::Platform {

namespace ThemeDetail {
bool isKdeSession() { return false; }
}

const QByteArray& ThemeManager::kdeGlobals() { return m_kdeGlobals; }

void ThemeManager::initSystemThemeDetection() {
    detectGnomeOrPortalTheme();
    detectSystemAccentColor();
    detectSystemFont();
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, [this]() {
        detectGnomeOrPortalTheme();
        detectSystemAccentColor();
    });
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
    const QColor accent = QGuiApplication::palette().color(QPalette::Highlight);
    applySystemAccentColor(accent);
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
