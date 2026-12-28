#pragma once

#include <QtQml/qqmlregistration.h>

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>

#include <functional>

#include "service_hooks.h"

class QTimer;

namespace Zalos::Core::Network {

class Broadcast : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(bool isOpen READ isOpen NOTIFY openChanged FINAL)
    Q_PROPERTY(QStringList presetIds READ presetIds NOTIFY openChanged FINAL)
    Q_PROPERTY(int maxRecipients READ maxRecipients CONSTANT FINAL)
    Q_PROPERTY(int maxListNameLength READ maxListNameLength CONSTANT FINAL)
    Q_PROPERTY(bool running READ running NOTIFY progressChanged FINAL)
    Q_PROPERTY(bool stopping READ stopping NOTIFY progressChanged FINAL)
    Q_PROPERTY(int total READ total NOTIFY progressChanged FINAL)
    Q_PROPERTY(int sent READ sent NOTIFY progressChanged FINAL)
    Q_PROPERTY(int failed READ failed NOTIFY progressChanged FINAL)
    Q_PROPERTY(int unsent READ unsent NOTIFY progressChanged FINAL)
    Q_PROPERTY(QString currentName READ currentName NOTIFY progressChanged FINAL)
    Q_PROPERTY(QStringList listNames READ listNames NOTIFY listsChanged FINAL)

public:
    using Done = std::function<void(bool ok, int code)>;
    using Sender = std::function<void(const QString& convId, Done done)>;
    struct Hooks : ServiceHooks {
        std::function<void(const QString& convId, const QString& text, Done done)> sendText;
        std::function<QVariantList()> candidates;
        std::function<QString(const QString& convId)> nameOf;
        std::function<QString()> account;
    };

    static constexpr int kMaxRecipients = 100;
    static constexpr int kMaxListNameLength = 30;
    static constexpr int kShortRun = 5;
    static constexpr int kShortGapMs = 400;
    static constexpr int kGapMs = 2000;
    static constexpr int kMaxFailuresInRow = 3;

    explicit Broadcast(Hooks hooks, QObject* parent = nullptr);

    bool isOpen() const { return m_open; }
    QStringList presetIds() const { return m_presetIds; }
    int maxRecipients() const { return kMaxRecipients; }
    int maxListNameLength() const { return kMaxListNameLength; }
    bool running() const { return m_running; }
    bool stopping() const { return m_running && m_stopped; }
    int total() const { return m_total; }
    int sent() const { return m_sent; }
    int failed() const { return m_failed; }
    int unsent() const { return static_cast<int>(m_unsent.size()); }
    QString currentName() const { return m_currentName; }
    QStringList listNames() const;

    Q_INVOKABLE void openFor(const QStringList& ids = {});
    Q_INVOKABLE void openForLabel(int labelId);
    Q_INVOKABLE void showProgress();
    Q_INVOKABLE void close();
    Q_INVOKABLE QVariantList candidates() const;

    Q_INVOKABLE QString send(const QStringList& ids, const QString& text);
    bool start(const QStringList& ids, Sender sender);
    Q_INVOKABLE void stop();
    Q_INVOKABLE void resume();
    void reset();

    Q_INVOKABLE QStringList listIds(const QString& name) const;
    Q_INVOKABLE void saveList(const QString& name, const QStringList& ids);
    Q_INVOKABLE void removeList(const QString& name);

    void setGapForTesting(int ms) { m_testGapMs = ms; }

signals:
    void openChanged();
    void progressChanged();
    void listsChanged();

private:
    QString t(const QString& vi, const QString& en) const { return m_hooks.tr ? m_hooks.tr(vi, en) : vi; }
    QString listsKey() const { return QStringLiteral("broadcast/") + m_hooks.account(); }
    QStringList reachable(const QStringList& ids) const;
    void clearResult();
    void sendNext();
    void settle(const QString& convId, bool ok, int code);
    void finish();

    Hooks m_hooks;
    bool m_open{false};
    QStringList m_presetIds;
    Sender m_sender;
    QStringList m_queue;
    QStringList m_unsent;
    QString m_currentName;
    QTimer* m_timer{nullptr};
    quint64 m_run{0};
    int m_total{0};
    int m_sent{0};
    int m_failed{0};
    int m_failuresInRow{0};
    int m_testGapMs{-1};
    bool m_running{false};
    bool m_stopped{false};
};

}
