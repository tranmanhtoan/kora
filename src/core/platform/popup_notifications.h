#pragma once

#include <QtQml/qqmlregistration.h>

#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantList>

namespace Zalos::Core::Platform {

class PopupNotifications : public QObject {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY settingsChanged FINAL)
    Q_PROPERTY(QString position READ position WRITE setPosition NOTIFY settingsChanged FINAL)
    Q_PROPERTY(int durationSeconds READ durationSeconds WRITE setDurationSeconds NOTIFY settingsChanged FINAL)
    Q_PROPERTY(int maxVisible READ maxVisible WRITE setMaxVisible NOTIFY settingsChanged FINAL)
    Q_PROPERTY(bool coalesceBursts READ coalesceBursts WRITE setCoalesceBursts NOTIFY settingsChanged FINAL)
    Q_PROPERTY(bool inlineReplyEnabled READ inlineReplyEnabled WRITE setInlineReplyEnabled NOTIFY settingsChanged FINAL)
    Q_PROPERTY(bool paused READ paused WRITE setPaused NOTIFY pausedChanged FINAL)
    Q_PROPERTY(QVariantList items READ items NOTIFY itemsChanged FINAL)
    Q_PROPERTY(int count READ count NOTIFY itemsChanged FINAL)

public:
    struct Item {
        QString key;
        QString title;
        QString body;
        QString imagePath;
        bool canReply{false};
        QString replyPlaceholder;
        bool hasMarkRead{false};
        bool urgent{false};
        int repeatCount{1};
        qint64 shownAtMs{0};
        qint64 remainingMs{0};
    };

    static inline PopupNotifications* s_instance = nullptr;
    static PopupNotifications* instance();

    explicit PopupNotifications(QObject* parent = nullptr);
    ~PopupNotifications() override;

    bool enabled() const { return m_enabled; }
    QString position() const { return m_position; }
    int durationSeconds() const { return m_durationSeconds; }
    int maxVisible() const { return m_maxVisible; }
    bool coalesceBursts() const { return m_coalesceBursts; }
    bool inlineReplyEnabled() const { return m_inlineReplyEnabled; }
    bool paused() const { return m_paused; }
    QVariantList items() const;
    int count() const { return m_items.size(); }

    void setEnabled(bool on);
    void setPosition(const QString& pos);
    void setDurationSeconds(int seconds);
    void setMaxVisible(int max);
    void setCoalesceBursts(bool on);
    void setInlineReplyEnabled(bool on);
    void setPaused(bool paused);

    void enqueue(const Item& item);
    Q_INVOKABLE void dismiss(const QString& key);
    Q_INVOKABLE void dismissAll();
    Q_INVOKABLE void openItem(const QString& key);
    Q_INVOKABLE void markReadItem(const QString& key);
    Q_INVOKABLE void replyItem(const QString& key, const QString& text);
    Q_INVOKABLE void sendTestPopup();

signals:
    void settingsChanged();
    void pausedChanged();
    void itemsChanged();
    void actionTriggered(const QString& key, const QString& action);
    void replySubmitted(const QString& key, const QString& text);

private:
    void loadSettings();
    void tick();
    void trimToMax();

    QList<Item> m_items;
    QTimer m_tick;
    qint64 m_lastTickMs{0};
    int m_testSeq{0};

    bool m_enabled{true};
    QString m_position;
    int m_durationSeconds{6};
    int m_maxVisible{3};
    bool m_coalesceBursts{true};
    bool m_inlineReplyEnabled{true};
    bool m_paused{false};
};

}
