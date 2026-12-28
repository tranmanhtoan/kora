#include "network/send_delay.h"

#include "models/rich_composer.h"
#include "models/message_model.h"
#include "network/zalo_client.h"
#include "platform/app_settings.h"

#include <QCoreApplication>
#include <QEvent>
#include <QFileInfo>
#include <QJsonDocument>
#include <QTextCursor>
#include <QTextDocument>
#include <QUrl>

namespace Zalos::Core::Network {

namespace {

constexpr int kTickMs = 250;
constexpr int kQuitWaitMs = 10000;
constexpr auto kSecondsKey = "settings/sendDelaySeconds";

int allowedSeconds(int seconds) {
    return seconds == 5 || seconds == 10 || seconds == 30 ? seconds : 0;
}

}

SendDelay::SendDelay(ZaloClient* client, QObject* parent)
    : QAbstractListModel(parent), m_client(client),
      m_seconds(allowedSeconds(Platform::AppSettings::readInt(QLatin1String(kSecondsKey)))) {
    m_tick.setInterval(kTickMs);
    connect(&m_tick, &QTimer::timeout, this, &SendDelay::tick);
    connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this, &SendDelay::keepAsDrafts);
}

int SendDelay::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : count();
}

QVariant SendDelay::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= m_batches.size()) return {};
    const Batch& batch = m_batches.at(index.row());
    switch (role) {
    case BatchIdRole:
        return batch.id;
    case ConvIdRole:
        return batch.convId;
    case BodyRole: {
        QStringList texts;
        for (const Part& part : batch.parts) {
            const QString& text = part.file.isEmpty() ? part.text : part.caption;
            if (!text.isEmpty()) texts << text;
        }
        return texts.join(QLatin1Char('\n'));
    }
    case FilesRole: {
        QStringList names;
        for (const Part& part : batch.parts) {
            if (part.file.isEmpty()) continue;
            const QUrl url(part.file);
            names << QFileInfo(url.isLocalFile() ? url.toLocalFile() : part.file).fileName();
        }
        return names.join(QStringLiteral(", "));
    }
    case QuoteRole: {
        const QVariantMap& quote = batch.parts.constFirst().quoteView;
        if (quote.isEmpty()) return QString();
        return QStringLiteral("%1: %2").arg(quote.value(QStringLiteral("senderName")).toString(),
                                            quote.value(QStringLiteral("text")).toString());
    }
    case SecondsLeftRole:
        return int((batch.due.remainingTime() + 999) / 1000);
    case WaitingRole:
        return batch.due.hasExpired() && !m_client->isLoggedIn();
    }
    return {};
}

QHash<int, QByteArray> SendDelay::roleNames() const {
    return {{BatchIdRole, "batchId"},   {ConvIdRole, "convId"},           {BodyRole, "body"},      {FilesRole, "files"},
            {QuoteRole, "quote"},       {SecondsLeftRole, "secondsLeft"}, {WaitingRole, "waiting"}};
}

void SendDelay::setSeconds(int seconds) {
    const int next = allowedSeconds(seconds);
    if (next == m_seconds) return;
    m_seconds = next;
    Platform::AppSettings::writeInt(QLatin1String(kSecondsKey), next);
    emit secondsChanged();
    if (next == 0) flush();
}

bool SendDelay::collect(const std::function<bool()>& submit) {
    m_collecting = m_seconds > 0;
    const bool sent = submit();
    m_collecting = false;
    if (m_collected.parts.isEmpty()) return sent;
    m_collected.id = ++m_lastId;
    m_collected.due = QDeadlineTimer(m_seconds * 1000);
    if (!m_batches.isEmpty() && m_collected.due < m_batches.constLast().due) m_collected.due = m_batches.constLast().due;
    beginInsertRows({}, count(), count());
    m_batches.append(std::move(m_collected));
    endInsertRows();
    m_collected = {};
    m_tick.start();
    QCoreApplication::instance()->installEventFilter(this);
    emit countChanged();
    return sent;
}

void SendDelay::hold(const QString& convId, bool isGroup, Part part) {
    m_collected.convId = convId;
    m_collected.isGroup = isGroup;
    m_collected.parts.append(std::move(part));
}

bool SendDelay::holdText(const QString& convId, bool isGroup, const QString& text, const QJsonArray& mentions,
                         const QJsonObject& quoted, const QJsonArray& styles, const QVariantMap& quoteView, int urgency) {
    if (!m_collecting) return false;
    hold(convId, isGroup, {.text = text, .mentions = mentions, .quoted = quoted, .styles = styles,
                           .quoteView = quoteView, .urgency = urgency});
    m_client->setDraft(convId, QString());
    if (convId == m_client->currentConversationId()) m_client->messageModel()->clearUnreadMarker();
    if (!quoted.isEmpty()) m_client->clearReplyTarget();
    return true;
}

bool SendDelay::holdFile(const QString& convId, bool isGroup, const QString& file, const QString& caption,
                         const QJsonObject& album) {
    if (!m_collecting) return false;
    hold(convId, isGroup, {.file = file, .caption = caption, .album = album});
    return true;
}

void SendDelay::tick() {
    while (!m_batches.isEmpty() && m_batches.constFirst().due.hasExpired() && m_client->isLoggedIn()) {
        beginRemoveRows({}, 0, 0);
        const Batch batch = m_batches.takeFirst();
        endRemoveRows();
        emit countChanged();
        send(batch);
    }
    if (m_batches.isEmpty()) {
        m_tick.stop();
        return;
    }
    emit dataChanged(index(0), index(count() - 1), {SecondsLeftRole, WaitingRole});
}

void SendDelay::flush() {
    for (Batch& batch : m_batches) batch.due = QDeadlineTimer(0);
    tick();
}

void SendDelay::send(const Batch& batch) {
    const auto done = [this](bool, int) { settle(); };
    for (const Part& part : batch.parts) {
        ++m_inFlight;
        if (part.file.isEmpty()) {
            m_client->sendTextTo(batch.convId, batch.isGroup, part.text, part.mentions, part.quoted, part.styles,
                                 part.quoteView, part.urgency, done);
        } else {
            m_client->sendFileToWithAlbum(batch.convId, batch.isGroup, part.file, part.caption, part.album, done);
        }
    }
}

void SendDelay::settle() {
    if (m_inFlight > 0) --m_inFlight;
    if (!m_quitting || m_inFlight > 0 || !m_batches.isEmpty()) return;
    QMetaObject::invokeMethod(QCoreApplication::instance(), &QCoreApplication::quit, Qt::QueuedConnection);
}

bool SendDelay::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() != QEvent::Quit || watched != QCoreApplication::instance() || m_quitting) return false;
    if (!m_client->isLoggedIn() || !m_client->isConnected()) return false;
    if (m_batches.isEmpty() && m_inFlight == 0) return false;
    m_quitting = true;
    QTimer::singleShot(kQuitWaitMs, QCoreApplication::instance(), &QCoreApplication::quit);
    flush();
    return true;
}

void SendDelay::keepAsDrafts() {
    m_inFlight = 0;
    if (m_batches.isEmpty()) return;
    for (auto batch = m_batches.crbegin(); batch != m_batches.crend(); ++batch) {
        QStringList texts;
        for (const Part& part : batch->parts) {
            const QString& text = part.file.isEmpty() ? part.text : part.caption;
            if (!text.isEmpty()) texts << text;
        }
        if (texts.isEmpty()) continue;
        const QString draft = m_client->draftFor(batch->convId);
        if (!draft.isEmpty()) texts << draft;
        m_client->setDraft(batch->convId, texts.join(QLatin1Char('\n')));
    }
    beginResetModel();
    m_batches.clear();
    endResetModel();
    m_tick.stop();
    emit countChanged();
}

void SendDelay::undo(int batchId, QQuickTextDocument* document, Views::DraftAttachmentModel* attachments) {
    int row = 0;
    while (row < m_batches.size() && m_batches.at(row).id != batchId) ++row;
    if (row == m_batches.size() || !document || !attachments) return;
    beginRemoveRows({}, row, row);
    const Batch batch = m_batches.takeAt(row);
    endRemoveRows();
    emit countChanged();

    QVariantList files;
    for (const Part& part : batch.parts) {
        if (!part.file.isEmpty()) files << part.file;
    }
    attachments->addRows(m_client->fileInfosForUrls(files));

    const Part& first = batch.parts.constFirst();
    const QString text = first.file.isEmpty() ? first.text : first.caption;
    if (!text.isEmpty()) {
        QTextDocument* target = document->textDocument();
        const bool hasDraft = target->characterCount() > 1;
        QTextCursor cursor(target);
        cursor.insertText(hasDraft ? text + QLatin1Char('\n') : text);
        Models::RichComposer::applyStyles(target, first.styles.toVariantList());
        Models::RichComposer* rich = m_client->composer();
        QVariantList tags = rich->mentionsFor(target->toPlainText());
        const QJsonArray held = first.file.isEmpty() ? first.mentions
            : QJsonDocument::fromJson(first.album.value(QStringLiteral("mentionInfo")).toString().toUtf8()).array();
        for (const QJsonValue& value : held) tags.append(value.toObject().toVariantMap());
        rich->setMentions(tags);
    }
    if (!first.quoteView.isEmpty()) m_client->setReplyTarget(first.quoteView.value(QStringLiteral("id")).toString());
    if (first.urgency > 0) m_client->setComposerUrgency(first.urgency);
}

}
