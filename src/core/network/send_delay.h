#pragma once

#include "views/chat_composer_views.h"

#include <QAbstractListModel>
#include <QDeadlineTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QQuickTextDocument>
#include <QTimer>
#include <QVariantMap>

#include <functional>

namespace Zalos::Core::Network {

class ZaloClient;

class SendDelay : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int seconds READ seconds WRITE setSeconds NOTIFY secondsChanged FINAL)
    Q_PROPERTY(int count READ count NOTIFY countChanged FINAL)

public:
    enum Role { BatchIdRole = Qt::UserRole + 1, ConvIdRole, BodyRole, FilesRole, QuoteRole, SecondsLeftRole, WaitingRole };

    SendDelay(ZaloClient* client, QObject* parent);

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int seconds() const { return m_seconds; }
    void setSeconds(int seconds);
    int count() const { return int(m_batches.size()); }

    bool collect(const std::function<bool()>& submit);
    bool holdText(const QString& convId, bool isGroup, const QString& text, const QJsonArray& mentions,
                  const QJsonObject& quoted, const QJsonArray& styles, const QVariantMap& quoteView, int urgency);
    bool holdFile(const QString& convId, bool isGroup, const QString& file, const QString& caption, const QJsonObject& album);
    void keepAsDrafts();

    Q_INVOKABLE void undo(int batchId, QQuickTextDocument* document, Zalos::Core::Views::DraftAttachmentModel* attachments);

    bool eventFilter(QObject* watched, QEvent* event) override;

signals:
    void secondsChanged();
    void countChanged();

private:
    struct Part {
        QString text;
        QJsonArray mentions;
        QJsonObject quoted;
        QJsonArray styles;
        QVariantMap quoteView;
        int urgency{0};
        QString file;
        QString caption;
        QJsonObject album;
    };
    struct Batch {
        int id{0};
        QString convId;
        bool isGroup{false};
        QList<Part> parts;
        QDeadlineTimer due;
    };

    void hold(const QString& convId, bool isGroup, Part part);
    void tick();
    void flush();
    void send(const Batch& batch);
    void settle();

    ZaloClient* m_client;
    QList<Batch> m_batches;
    Batch m_collected;
    QTimer m_tick;
    int m_seconds{0};
    int m_lastId{0};
    int m_inFlight{0};
    bool m_collecting{false};
    bool m_quitting{false};
};

}
