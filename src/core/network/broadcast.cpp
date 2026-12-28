#include "broadcast.h"

#include "models/message_splitter.h"
#include "platform/app_settings.h"
#include "platform/policy.h"

#include <QPointer>
#include <QSet>
#include <QTimer>

#include <algorithm>
#include <utility>

namespace Zalos::Core::Network {

Broadcast::Broadcast(Hooks hooks, QObject* parent) : QObject(parent), m_hooks(std::move(hooks)), m_timer(new QTimer(this)) {
    m_timer->setSingleShot(true);
    connect(m_timer, &QTimer::timeout, this, &Broadcast::sendNext);
}

void Broadcast::openFor(const QStringList& ids) {
    if (!Platform::Policy::allowed(Platform::PolicyKey::kMassSendAllowed)) return;
    if (!m_running) clearResult();
    m_presetIds = reachable(ids);
    m_open = true;
    emit openChanged();
}

void Broadcast::openForLabel(int labelId) {
    QStringList ids;
    for (const QVariant& row : candidates()) {
        const QVariantMap chat = row.toMap();
        if (chat.value(QStringLiteral("labelId")).toInt() == labelId) ids << chat.value(QStringLiteral("id")).toString();
    }
    openFor(ids);
}

void Broadcast::showProgress() {
    if (m_open) return;
    m_open = true;
    emit openChanged();
}

void Broadcast::close() {
    if (!m_open) return;
    if (!m_running) clearResult();
    m_open = false;
    m_presetIds.clear();
    emit openChanged();
}

QVariantList Broadcast::candidates() const { return m_hooks.candidates(); }

QStringList Broadcast::reachable(const QStringList& ids) const {
    QSet<QString> known;
    for (const QVariant& row : candidates()) known.insert(row.toMap().value(QStringLiteral("id")).toString());
    QStringList out;
    for (const QString& id : ids) {
        if (known.remove(id)) out << id;
    }
    return out;
}

QString Broadcast::send(const QStringList& ids, const QString& text) {
    const QString clean = text.trimmed();
    if (clean.isEmpty()) return t(QStringLiteral("Hãy nhập nội dung tin nhắn."), QStringLiteral("Write a message first."));
    if (!Models::MessageSplitter::fitsOneMessage(clean, {}))
        return t(QStringLiteral("Tin nhắn dài quá. Hãy rút gọn để gửi được trong một tin."),
                 QStringLiteral("This message is too long. Shorten it so it fits in one message."));
    const QStringList targets = reachable(ids);
    if (targets.isEmpty()) return t(QStringLiteral("Hãy chọn người nhận."), QStringLiteral("Pick who gets the message."));
    start(targets, [this, clean](const QString& convId, Done done) { m_hooks.sendText(convId, clean, std::move(done)); });
    return {};
}

bool Broadcast::start(const QStringList& ids, Sender sender) {
    if (!Platform::Policy::allowed(Platform::PolicyKey::kMassSendAllowed)) return false;
    if (m_running) {
        m_hooks.notice(t(QStringLiteral("Đang gửi một đợt khác. Hãy đợi gửi xong rồi thử lại."),
                         QStringLiteral("Another send is still running. Try again when it finishes.")));
        return false;
    }
    if (ids.isEmpty()) return false;
    if (ids.size() > kMaxRecipients) {
        m_hooks.notice(t(QStringLiteral("Mỗi lần chỉ gửi được cho tối đa %1 hội thoại."),
                         QStringLiteral("You can send to at most %1 chats at a time.")).arg(kMaxRecipients));
        return false;
    }
    clearResult();
    m_queue = ids;
    m_total = static_cast<int>(ids.size());
    m_sender = std::move(sender);
    m_running = true;
    ++m_run;
    sendNext();
    return true;
}

void Broadcast::sendNext() {
    const QString convId = m_queue.takeFirst();
    m_currentName = m_hooks.nameOf(convId);
    emit progressChanged();
    const QPointer<Broadcast> self(this);
    const Sender sender = m_sender;
    sender(convId, [self, run = m_run, convId](bool ok, int code) {
        if (self && self->m_running && self->m_run == run) self->settle(convId, ok, code);
    });
}

void Broadcast::settle(const QString& convId, bool ok, int code) {
    if (ok) {
        ++m_sent;
        m_failuresInRow = 0;
    } else {
        ++m_failed;
        ++m_failuresInRow;
        if (code != -1) m_unsent << convId;
    }
    if (m_failuresInRow >= kMaxFailuresInRow) m_stopped = true;
    if (m_stopped || m_queue.isEmpty()) {
        finish();
        return;
    }
    emit progressChanged();
    m_timer->start(m_testGapMs >= 0 ? m_testGapMs : (m_total > kShortRun ? kGapMs : kShortGapMs));
}

void Broadcast::stop() {
    if (!m_running || m_stopped) return;
    m_stopped = true;
    if (m_timer->isActive()) {
        m_timer->stop();
        finish();
        return;
    }
    emit progressChanged();
}

void Broadcast::finish() {
    m_running = false;
    m_unsent << std::exchange(m_queue, {});
    m_currentName.clear();
    emit progressChanged();
    const QString summary = t(QStringLiteral("Đã gửi %1/%2 hội thoại"), QStringLiteral("Sent to %1/%2 chats")).arg(m_sent).arg(m_total);
    m_hooks.notice(m_failuresInRow >= kMaxFailuresInRow
                       ? summary + t(QStringLiteral(". Đã dừng vì gửi lỗi nhiều lần liên tiếp."),
                                     QStringLiteral(". Stopped after several failures in a row."))
                       : summary);
}

void Broadcast::resume() {
    if (m_running || m_unsent.isEmpty()) return;
    const QStringList ids = m_unsent;
    start(ids, m_sender);
}

void Broadcast::clearResult() {
    if (m_total == 0) return;
    m_total = m_sent = m_failed = m_failuresInRow = 0;
    m_stopped = false;
    m_queue.clear();
    m_unsent.clear();
    emit progressChanged();
}

void Broadcast::reset() {
    ++m_run;
    m_timer->stop();
    m_running = false;
    m_sender = {};
    clearResult();
    close();
}

QStringList Broadcast::listNames() const {
    QStringList out;
    for (const QVariant& entry : Platform::AppSettings::value(listsKey()).toList())
        out << entry.toMap().value(QStringLiteral("name")).toString();
    return out;
}

QStringList Broadcast::listIds(const QString& name) const {
    for (const QVariant& entry : Platform::AppSettings::value(listsKey()).toList()) {
        const QVariantMap list = entry.toMap();
        if (list.value(QStringLiteral("name")).toString() == name) return reachable(list.value(QStringLiteral("ids")).toStringList());
    }
    return {};
}

void Broadcast::saveList(const QString& name, const QStringList& ids) {
    const QString clean = name.simplified().left(kMaxListNameLength);
    if (clean.isEmpty() || ids.isEmpty()) return;
    QVariantList lists = Platform::AppSettings::value(listsKey()).toList();
    const QVariantMap list{{QStringLiteral("name"), clean}, {QStringLiteral("ids"), ids}};
    const auto same = std::find_if(lists.begin(), lists.end(), [&clean](const QVariant& entry) {
        return entry.toMap().value(QStringLiteral("name")).toString().compare(clean, Qt::CaseInsensitive) == 0;
    });
    if (same != lists.end()) *same = list;
    else lists.append(list);
    Platform::AppSettings::setValue(listsKey(), lists);
    emit listsChanged();
}

void Broadcast::removeList(const QString& name) {
    QVariantList lists = Platform::AppSettings::value(listsKey()).toList();
    lists.removeIf([&name](const QVariant& entry) { return entry.toMap().value(QStringLiteral("name")).toString() == name; });
    Platform::AppSettings::setValue(listsKey(), lists);
    emit listsChanged();
}

}
