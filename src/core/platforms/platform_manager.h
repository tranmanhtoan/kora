#pragma once

#include "messenger_adapter.h"
#include "sidecar_adapter.h"
#include "teams_adapter.h"
#include "telegram_adapter.h"

#include <QtQml/qqmlregistration.h>

#include <QObject>
#include <QString>

namespace Zalos::Core::Platforms {

class PlatformManager : public QObject {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(QString activePlatform READ activePlatform WRITE setActivePlatform NOTIFY activePlatformChanged FINAL)
    Q_PROPERTY(bool isZaloActive READ isZaloActive NOTIFY activePlatformChanged FINAL)
    Q_PROPERTY(IMessengerAdapter* currentAdapter READ currentAdapter NOTIFY activePlatformChanged FINAL)

    Q_PROPERTY(TelegramAdapter* telegram READ telegram CONSTANT FINAL)
    Q_PROPERTY(SidecarMessengerAdapter* whatsapp READ whatsapp CONSTANT FINAL)
    Q_PROPERTY(SidecarMessengerAdapter* line READ line CONSTANT FINAL)
    Q_PROPERTY(TeamsAdapter* teams READ teams CONSTANT FINAL)

    Q_PROPERTY(int totalExternalUnreadCount READ totalExternalUnreadCount NOTIFY externalUnreadChanged FINAL)
    Q_PROPERTY(bool hasAnyExternalPlatformEnabled READ hasAnyExternalPlatformEnabled NOTIFY platformsChanged FINAL)
    Q_PROPERTY(bool hasAnyExternalIconVisible READ hasAnyExternalIconVisible NOTIFY railVisibilityChanged FINAL)

    Q_PROPERTY(bool showPlatformIcons READ showPlatformIcons WRITE setShowPlatformIcons NOTIFY railVisibilityChanged FINAL)
    Q_PROPERTY(bool showZaloIcon READ showZaloIcon WRITE setShowZaloIcon NOTIFY railVisibilityChanged FINAL)
    Q_PROPERTY(bool showTelegramIcon READ showTelegramIcon WRITE setShowTelegramIcon NOTIFY railVisibilityChanged FINAL)
    Q_PROPERTY(bool showWhatsAppIcon READ showWhatsAppIcon WRITE setShowWhatsAppIcon NOTIFY railVisibilityChanged FINAL)
    Q_PROPERTY(bool showLineIcon READ showLineIcon WRITE setShowLineIcon NOTIFY railVisibilityChanged FINAL)
    Q_PROPERTY(bool showTeamsIcon READ showTeamsIcon WRITE setShowTeamsIcon NOTIFY railVisibilityChanged FINAL)
    Q_PROPERTY(bool showConnectionsButton READ showConnectionsButton WRITE setShowConnectionsButton NOTIFY railVisibilityChanged FINAL)

public:
    explicit PlatformManager(QObject* parent = nullptr);
    ~PlatformManager() override;

    static PlatformManager* instance();
    static inline PlatformManager* s_instance = nullptr;

    QString activePlatform() const { return m_activePlatform; }
    bool isZaloActive() const { return m_activePlatform == QLatin1String("zalo"); }
    Q_INVOKABLE void setActivePlatform(const QString& platformId);

    IMessengerAdapter* currentAdapter() const;
    Q_INVOKABLE IMessengerAdapter* adapterFor(const QString& platformId) const;

    TelegramAdapter* telegram() const { return m_telegram; }
    SidecarMessengerAdapter* whatsapp() const { return m_whatsapp; }
    SidecarMessengerAdapter* line() const { return m_line; }
    TeamsAdapter* teams() const { return m_teams; }

    int totalExternalUnreadCount() const;
    bool hasAnyExternalPlatformEnabled() const;
    bool hasAnyExternalIconVisible() const;

    bool showPlatformIcons() const { return m_showPlatformIcons; }
    bool showZaloIcon() const { return m_showZaloIcon; }
    bool showTelegramIcon() const { return m_showTelegramIcon; }
    bool showWhatsAppIcon() const { return m_showWhatsAppIcon; }
    bool showLineIcon() const { return m_showLineIcon; }
    bool showTeamsIcon() const { return m_showTeamsIcon; }
    bool showConnectionsButton() const { return m_showConnectionsButton; }

    Q_INVOKABLE void setShowPlatformIcons(bool on);
    Q_INVOKABLE void setShowZaloIcon(bool on);
    Q_INVOKABLE void setShowTelegramIcon(bool on);
    Q_INVOKABLE void setShowWhatsAppIcon(bool on);
    Q_INVOKABLE void setShowLineIcon(bool on);
    Q_INVOKABLE void setShowTeamsIcon(bool on);
    Q_INVOKABLE void setShowConnectionsButton(bool on);

    Q_INVOKABLE void openConversation(const QString& platformId, const QString& conversationId);
    Q_INVOKABLE void probeAllEngines();

signals:
    void activePlatformChanged();
    void externalUnreadChanged();
    void platformsChanged();
    void railVisibilityChanged();

private:
    void wireAdapter(IMessengerAdapter* adapter);
    void wirePopupNotifications();

    QString m_activePlatform{QStringLiteral("zalo")};
    TelegramAdapter* m_telegram{nullptr};
    SidecarMessengerAdapter* m_whatsapp{nullptr};
    SidecarMessengerAdapter* m_line{nullptr};
    TeamsAdapter* m_teams{nullptr};

    bool m_showPlatformIcons{true};
    bool m_showZaloIcon{true};
    bool m_showTelegramIcon{true};
    bool m_showWhatsAppIcon{true};
    bool m_showLineIcon{true};
    bool m_showTeamsIcon{true};
    bool m_showConnectionsButton{true};
};

} // namespace Zalos::Core::Platforms
