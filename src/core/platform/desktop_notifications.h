#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QPair>
#include <QString>
#include <QStringList>
#include "app_identity.h"

#include <chrono>

class QTimer;

namespace Zalos::Core::Platform {

class SystemTrayController;

class DesktopNotifications : public QObject {
    Q_OBJECT
public:
    struct Request {
        QString title;
        QString body;
        QString icon = QStringLiteral(ZALOS_APP_SLUG);
        QString category;
        QList<QPair<QString, QString>> actions;
        bool inlineReply = false;
        bool mergeRepeats = false;
        QString replyPlaceholder;
        QString imagePath;
        int urgency = 1;
        int timeoutMs = -1;
    };

    explicit DesktopNotifications(QObject* parent = nullptr);

    void show(const QString& key, const Request& request);
    void close(const QString& key);
    void closeAll();
    bool supportsInlineReply() const;

    QStringList actionList(const Request& request) const;

    void setCapabilitiesForTesting(const QStringList& caps) { m_capabilities = caps; }
    void registerForTesting(const QString& key, uint id) { remember(key, id); }
    void invokeForTesting(uint id, const QString& action) { onActionInvoked(id, action); }
    void replyForTesting(uint id, const QString& text) { onReplied(id, text); }
    void tokenForTesting(uint id, const QString& token) { onActivationToken(id, token); }
    void closedForTesting(uint id) { onClosed(id, 2); }
    uint idForTesting(const QString& key) const { return m_ids.value(key, 0); }
    int shownForTesting(const QString& key) const { return m_shownCounts.value(key); }
    QString imageHintForTesting(const QString& key) const { return m_imageHints.value(key); }
#ifdef Q_OS_WIN
    void setRepeatGapForTesting(std::chrono::milliseconds gap) { m_firstGap = gap; }
#endif

signals:
    void actionInvoked(const QString& key, const QString& action, const QString& activationToken);
    void replied(const QString& key, const QString& text);

private slots:
    void onActionInvoked(uint id, const QString& action);
    void onReplied(uint id, const QString& text);
    void onActivationToken(uint id, const QString& token);
    void onClosed(uint id, uint reason);

private:
    void remember(const QString& key, uint id);
    void forget(uint id);

    QStringList m_capabilities;
    QHash<QString, uint> m_ids;
    QHash<uint, QString> m_keys;
    QHash<uint, QString> m_tokens;
    QHash<QString, int> m_shownCounts;
    QHash<QString, QString> m_imageHints;
#ifdef Q_OS_WIN
    struct Repeat {
        QTimer* timer{nullptr};
        std::chrono::milliseconds gap{0};
        Request latest;
        bool waiting{false};
    };

    void raiseBalloon(const QString& key, const Request& request);
    bool holdRepeat(const QString& key, const Request& request);
    void releaseRepeat(const QString& key);
    void onBalloonClicked();

    QPointer<SystemTrayController> m_tray;
    QHash<QString, Repeat> m_repeats;
    std::chrono::milliseconds m_firstGap{10000};
    uint m_balloonId{0};
    bool m_balloonUrgent{false};
#endif
};

}
