#include "platform_manager.h"

#include "core/platform/app_settings.h"
#include "core/platform/popup_notifications.h"

#include <QCoreApplication>

namespace Zalos::Core::Platforms {

PlatformManager::PlatformManager(QObject* parent)
    : QObject(parent) {
    s_instance = this;

    m_telegram = new TelegramAdapter(this);
    m_whatsapp = new SidecarMessengerAdapter(
        QStringLiteral("whatsapp"),
        QStringLiteral("WhatsApp"),
        QStringLiteral("whatsapp"),
        QStringLiteral("#25D366"),
        QStringLiteral("noza-whatsapp-bridge"),
        QStringLiteral("WhatsApp Sidecar (whatsmeow)"),
        QStringLiteral("Chưa tìm thấy binary noza-whatsapp-bridge. Biên dịch sidecar Go whatsmeow hoặc chọn đường dẫn trong Cài đặt → Kết nối."),
        this);
    m_line = new SidecarMessengerAdapter(
        QStringLiteral("line"),
        QStringLiteral("LINE"),
        QStringLiteral("line"),
        QStringLiteral("#06C755"),
        QStringLiteral("noza-line-bridge"),
        QStringLiteral("LINE Sidecar Bridge"),
        QStringLiteral("Chưa tìm thấy binary noza-line-bridge. Cài đặt sidecar LINE hoặc chọn đường dẫn trong Cài đặt → Kết nối."),
        this);
    m_teams = new TeamsAdapter(this);

    wireAdapter(m_telegram);
    wireAdapter(m_whatsapp);
    wireAdapter(m_line);
    wireAdapter(m_teams);
    wirePopupNotifications();

    Platform::AppSettings::Scope settings;
    m_showPlatformIcons = settings.value(QStringLiteral("navigation/showPlatformIcons"), true).toBool();
    m_showZaloIcon = settings.value(QStringLiteral("navigation/showZaloIcon"), true).toBool();
    m_showTelegramIcon = settings.value(QStringLiteral("navigation/showTelegramIcon"), true).toBool();
    m_showWhatsAppIcon = settings.value(QStringLiteral("navigation/showWhatsAppIcon"), true).toBool();
    m_showLineIcon = settings.value(QStringLiteral("navigation/showLineIcon"), true).toBool();
    m_showTeamsIcon = settings.value(QStringLiteral("navigation/showTeamsIcon"), true).toBool();
    m_showConnectionsButton = settings.value(QStringLiteral("navigation/showConnectionsButton"), true).toBool();
}

PlatformManager::~PlatformManager() {
    if (s_instance == this) s_instance = nullptr;
}

PlatformManager* PlatformManager::instance() {
    if (!s_instance) new PlatformManager(QCoreApplication::instance());
    return s_instance;
}

void PlatformManager::setActivePlatform(const QString& platformId) {
    QString normalized = platformId.trimmed().toLower();
    if (normalized != QLatin1String("zalo")
        && normalized != QLatin1String("telegram")
        && normalized != QLatin1String("whatsapp")
        && normalized != QLatin1String("line")
        && normalized != QLatin1String("teams")) {
        normalized = QStringLiteral("zalo");
    }
    if (m_activePlatform == normalized) return;
    m_activePlatform = normalized;
    emit activePlatformChanged();
}

IMessengerAdapter* PlatformManager::currentAdapter() const {
    return adapterFor(m_activePlatform);
}

IMessengerAdapter* PlatformManager::adapterFor(const QString& platformId) const {
    if (platformId == QLatin1String("telegram")) return m_telegram;
    if (platformId == QLatin1String("whatsapp")) return m_whatsapp;
    if (platformId == QLatin1String("line")) return m_line;
    if (platformId == QLatin1String("teams")) return m_teams;
    return nullptr;
}

int PlatformManager::totalExternalUnreadCount() const {
    int total = 0;
    if (m_telegram && m_telegram->enabled()) total += m_telegram->unreadCount();
    if (m_whatsapp && m_whatsapp->enabled()) total += m_whatsapp->unreadCount();
    if (m_line && m_line->enabled()) total += m_line->unreadCount();
    if (m_teams && m_teams->enabled()) total += m_teams->unreadCount();
    return total;
}

bool PlatformManager::hasAnyExternalPlatformEnabled() const {
    return (m_telegram && m_telegram->enabled())
        || (m_whatsapp && m_whatsapp->enabled())
        || (m_line && m_line->enabled())
        || (m_teams && m_teams->enabled());
}

bool PlatformManager::hasAnyExternalIconVisible() const {
    if (!m_showPlatformIcons) return false;
    return (m_telegram && m_telegram->enabled() && m_showTelegramIcon)
        || (m_whatsapp && m_whatsapp->enabled() && m_showWhatsAppIcon)
        || (m_line && m_line->enabled() && m_showLineIcon)
        || (m_teams && m_teams->enabled() && m_showTeamsIcon);
}

void PlatformManager::setShowPlatformIcons(bool on) {
    if (m_showPlatformIcons == on) return;
    m_showPlatformIcons = on;
    Platform::AppSettings::Scope().setValue(QStringLiteral("navigation/showPlatformIcons"), on);
    emit railVisibilityChanged();
}

void PlatformManager::setShowZaloIcon(bool on) {
    if (m_showZaloIcon == on) return;
    m_showZaloIcon = on;
    Platform::AppSettings::Scope().setValue(QStringLiteral("navigation/showZaloIcon"), on);
    emit railVisibilityChanged();
}

void PlatformManager::setShowTelegramIcon(bool on) {
    if (m_showTelegramIcon == on) return;
    m_showTelegramIcon = on;
    Platform::AppSettings::Scope().setValue(QStringLiteral("navigation/showTelegramIcon"), on);
    emit railVisibilityChanged();
}

void PlatformManager::setShowWhatsAppIcon(bool on) {
    if (m_showWhatsAppIcon == on) return;
    m_showWhatsAppIcon = on;
    Platform::AppSettings::Scope().setValue(QStringLiteral("navigation/showWhatsAppIcon"), on);
    emit railVisibilityChanged();
}

void PlatformManager::setShowLineIcon(bool on) {
    if (m_showLineIcon == on) return;
    m_showLineIcon = on;
    Platform::AppSettings::Scope().setValue(QStringLiteral("navigation/showLineIcon"), on);
    emit railVisibilityChanged();
}

void PlatformManager::setShowTeamsIcon(bool on) {
    if (m_showTeamsIcon == on) return;
    m_showTeamsIcon = on;
    Platform::AppSettings::Scope().setValue(QStringLiteral("navigation/showTeamsIcon"), on);
    emit railVisibilityChanged();
}

void PlatformManager::setShowConnectionsButton(bool on) {
    if (m_showConnectionsButton == on) return;
    m_showConnectionsButton = on;
    Platform::AppSettings::Scope().setValue(QStringLiteral("navigation/showConnectionsButton"), on);
    emit railVisibilityChanged();
}

void PlatformManager::openConversation(const QString& platformId, const QString& conversationId) {
    auto* adapter = adapterFor(platformId);
    if (!adapter) {
        setActivePlatform(QStringLiteral("zalo"));
        return;
    }
    if (!adapter->enabled()) adapter->setEnabled(true);
    if (platformId == QLatin1String("teams") && m_teams && m_teams->isWebMode()) {
        m_teams->setWebActive(true);
    }
    setActivePlatform(platformId);
    if (!conversationId.isEmpty() && !(platformId == QLatin1String("teams") && m_teams && m_teams->isWebMode())) {
        adapter->selectConversation(conversationId);
    }
}

void PlatformManager::probeAllEngines() {
    if (m_telegram) m_telegram->probeEngine();
    if (m_whatsapp) m_whatsapp->probeEngine();
    if (m_line) m_line->probeEngine();
    if (m_teams) m_teams->probeEngine();
}

void PlatformManager::wireAdapter(IMessengerAdapter* adapter) {
    if (!adapter) return;
    connect(adapter, &IMessengerAdapter::enabledChanged, this, [this, adapter]() {
        if (!adapter->enabled() && m_activePlatform == adapter->platformId()) {
            setActivePlatform(QStringLiteral("zalo"));
        }
        emit platformsChanged();
        emit railVisibilityChanged();
        emit externalUnreadChanged();
    });
    connect(adapter, &IMessengerAdapter::unreadCountChanged, this, &PlatformManager::externalUnreadChanged);
    connect(adapter, &IMessengerAdapter::incomingMessage, this,
            [this, adapter](const QString& platformId, const QString& convId, const QString& convTitle,
                            const QString& senderName, const QString& previewText) {
                if (!adapter->enabled()) return;
                auto* popups = Platform::PopupNotifications::instance();
                if (!popups || !popups->enabled()) return;
                QString tag = platformId;
                if (platformId == QLatin1String("telegram")) tag = QStringLiteral("Telegram");
                else if (platformId == QLatin1String("whatsapp")) tag = QStringLiteral("WhatsApp");
                else if (platformId == QLatin1String("line")) tag = QStringLiteral("LINE");
                else if (platformId == QLatin1String("teams")) tag = QStringLiteral("MS Teams");

                const bool isTeamsWeb = (platformId == QLatin1String("teams") && m_teams && m_teams->isWebMode());

                Platform::PopupNotifications::Item item;
                item.key = QStringLiteral("platform:%1:%2").arg(platformId, convId);
                item.title = QStringLiteral("[%1] %2").arg(tag, convTitle.isEmpty() ? senderName : convTitle);
                item.body = previewText;
                item.canReply = !isTeamsWeb;
                item.replyPlaceholder = QStringLiteral("Trả lời qua %1...").arg(tag);
                item.hasMarkRead = !isTeamsWeb;
                popups->enqueue(item);
            });
}

void PlatformManager::wirePopupNotifications() {
    auto* popups = Platform::PopupNotifications::instance();
    if (!popups) return;

    connect(popups, &Platform::PopupNotifications::actionTriggered, this,
            [this](const QString& key, const QString& action) {
                if (!key.startsWith(QLatin1String("platform:"))) return;
                const QString rest = key.mid(9);
                const qsizetype sep = rest.indexOf(QLatin1Char(':'));
                if (sep <= 0) return;
                const QString platformId = rest.left(sep);
                const QString convId = rest.mid(sep + 1);
                if (action == QLatin1String("open")) {
                    openConversation(platformId, convId);
                } else if (action == QLatin1String("mark_read")) {
                    if (auto* adapter = adapterFor(platformId)) {
                        adapter->conversations()->clearUnread(convId);
                    }
                }
            });

    connect(popups, &Platform::PopupNotifications::replySubmitted, this,
            [this](const QString& key, const QString& text) {
                if (!key.startsWith(QLatin1String("platform:"))) return;
                const QString rest = key.mid(9);
                const qsizetype sep = rest.indexOf(QLatin1Char(':'));
                if (sep <= 0) return;
                const QString platformId = rest.left(sep);
                const QString convId = rest.mid(sep + 1);
                if (auto* adapter = adapterFor(platformId)) {
                    if (!adapter->sendMessage(convId, text)) {
                        openConversation(platformId, convId);
                    }
                }
            });
}

} // namespace Zalos::Core::Platforms
