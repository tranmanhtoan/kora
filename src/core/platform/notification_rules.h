#pragma once

#include <QtQml/qqmlregistration.h>

#include <QDateTime>
#include <QObject>
#include <QStringList>
#include <QTimer>

namespace Zalos::Core::Platform {

class NotificationRules : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY changed FINAL)
    Q_PROPERTY(int from READ from WRITE setFrom NOTIFY changed FINAL)
    Q_PROPERTY(int to READ to WRITE setTo NOTIFY changed FINAL)
    Q_PROPERTY(int days READ days WRITE setDays NOTIFY changed FINAL)
    Q_PROPERTY(bool mentionsPass READ mentionsPass WRITE setMentionsPass NOTIFY changed FINAL)
    Q_PROPERTY(bool callsRing READ callsRing WRITE setCallsRing NOTIFY changed FINAL)
    Q_PROPERTY(QStringList passChats READ passChats WRITE setPassChats NOTIFY changed FINAL)
    Q_PROPERTY(QStringList mentionOnlyChats READ mentionOnlyChats NOTIFY changed FINAL)
    Q_PROPERTY(bool preview READ preview WRITE setPreview NOTIFY changed FINAL)
    Q_PROPERTY(bool quiet READ quiet NOTIFY quietChanged FINAL)
    Q_PROPERTY(bool scheduledNow READ scheduledNow NOTIFY quietChanged FINAL)
    Q_PROPERTY(QStringList timeChoices READ timeChoices CONSTANT FINAL)

public:
    enum class Kind { Message, Reaction, FriendRequest, Call };

    struct Alert {
        Kind kind{Kind::Message};
        QString chatId;
        bool forMe{false};
    };

    struct Config {
        bool enabled{false};
        int from{22 * 60};
        int to{7 * 60};
        int days{0x7f};
        bool mentionsPass{true};
        bool callsRing{true};
        QStringList passChats;
        QStringList mentionOnly;
        qint64 onUntil{0};
        qint64 offUntil{0};
    };

    static constexpr int kTimeStepMinutes = 30;

    static inline NotificationRules* s_instance = nullptr;
    static NotificationRules* instance();

    explicit NotificationRules(QObject* parent = nullptr);
    ~NotificationRules() override;

    static bool scheduled(const Config& config, const QDateTime& now);
    static bool quietAt(const Config& config, const QDateTime& now);
    static bool allowed(const Config& config, const Alert& alert, const QDateTime& now);
    static QDateTime nextMorning(const QDateTime& now);

    bool allows(Kind kind, const QString& chatId = QString(), bool forMe = false) const;

    bool enabled() const { return m_config.enabled; }
    int from() const { return m_config.from; }
    int to() const { return m_config.to; }
    int days() const { return m_config.days; }
    bool mentionsPass() const { return m_config.mentionsPass; }
    bool callsRing() const { return m_config.callsRing; }
    QStringList passChats() const { return m_config.passChats; }
    QStringList mentionOnlyChats() const { return m_config.mentionOnly; }
    bool preview() const;
    bool quiet() const { return m_quiet; }
    bool scheduledNow() const { return m_scheduled; }
    QStringList timeChoices() const;

    void setEnabled(bool on);
    void setFrom(int minutes);
    void setTo(int minutes);
    void setDays(int days);
    void setMentionsPass(bool on);
    void setCallsRing(bool on);
    void setPassChats(const QStringList& chats);
    void setPreview(bool on);

    Q_INVOKABLE void setMentionOnly(const QString& chatId, bool on);
    Q_INVOKABLE void quietForAnHour();
    Q_INVOKABLE void resume();
    void reload();

signals:
    void changed();
    void quietChanged();

private:
    void store(const QString& key, const QVariant& value);
    void refresh();

    Config m_config;
    QTimer m_tick;
    bool m_quiet{false};
    bool m_scheduled{false};
};

}
