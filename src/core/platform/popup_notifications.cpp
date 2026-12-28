#include "popup_notifications.h"
#include "app_settings.h"

#include <QDateTime>
#include <QUrl>
#include <QVariantMap>

namespace Zalos::Core::Platform {

namespace {

constexpr int kTickIntervalMs = 200;

QString defaultPosition() {
#ifdef Q_OS_MACOS
    return QStringLiteral("top-right");
#else
    return QStringLiteral("bottom-right");
#endif
}

bool defaultEnabled() {
#if defined(Q_OS_MACOS) || defined(Q_OS_WIN)
    return true;
#else
    return false;
#endif
}

QString sanitizePosition(const QString& pos) {
    if (pos == QLatin1String("top-right") || pos == QLatin1String("bottom-right")
        || pos == QLatin1String("top-left") || pos == QLatin1String("bottom-left")) {
        return pos;
    }
    return defaultPosition();
}

}

PopupNotifications* PopupNotifications::instance() {
    if (!s_instance) new PopupNotifications();
    return s_instance;
}

PopupNotifications::PopupNotifications(QObject* parent) : QObject(parent) {
    if (!s_instance) s_instance = this;
    loadSettings();
    m_tick.setInterval(kTickIntervalMs);
    connect(&m_tick, &QTimer::timeout, this, &PopupNotifications::tick);
}

PopupNotifications::~PopupNotifications() {
    if (s_instance == this) s_instance = nullptr;
}

void PopupNotifications::loadSettings() {
    m_enabled = AppSettings::value("notifications/popup/enabled", defaultEnabled()).toBool();
    m_position = sanitizePosition(AppSettings::value("notifications/popup/position", defaultPosition()).toString());
    m_durationSeconds = qBound(0, AppSettings::value("notifications/popup/durationSeconds", 6).toInt(), 60);
    m_maxVisible = qBound(1, AppSettings::value("notifications/popup/maxVisible", 3).toInt(), 5);
    m_coalesceBursts = AppSettings::value("notifications/popup/coalesceBursts", true).toBool();
    m_inlineReplyEnabled = AppSettings::value("notifications/popup/inlineReplyEnabled", true).toBool();
}

QVariantList PopupNotifications::items() const {
    QVariantList out;
    out.reserve(m_items.size());
    const qint64 totalMs = m_durationSeconds > 0 ? qint64(m_durationSeconds) * 1000 : 0;
    for (const Item& item : m_items) {
        QVariantMap m;
        m.insert(QStringLiteral("key"), item.key);
        m.insert(QStringLiteral("title"), item.title);
        m.insert(QStringLiteral("body"), item.body);
        m.insert(QStringLiteral("imageUrl"),
                 item.imagePath.isEmpty() ? QString() : QUrl::fromLocalFile(item.imagePath).toString());
        m.insert(QStringLiteral("canReply"), item.canReply && m_inlineReplyEnabled);
        m.insert(QStringLiteral("replyPlaceholder"),
                 item.replyPlaceholder.isEmpty() ? QStringLiteral("Trả lời nhanh…") : item.replyPlaceholder);
        m.insert(QStringLiteral("hasMarkRead"), item.hasMarkRead);
        m.insert(QStringLiteral("urgent"), item.urgent);
        m.insert(QStringLiteral("repeatCount"), item.repeatCount);
        const qreal progress = (totalMs > 0 && !item.urgent)
            ? qBound(0.0, qreal(item.remainingMs) / qreal(totalMs), 1.0)
            : 1.0;
        m.insert(QStringLiteral("progress"), progress);
        out.append(m);
    }
    return out;
}

void PopupNotifications::setEnabled(bool on) {
    if (m_enabled == on) return;
    m_enabled = on;
    AppSettings::setValue("notifications/popup/enabled", on);
    if (!on) dismissAll();
    emit settingsChanged();
}

void PopupNotifications::setPosition(const QString& pos) {
    const QString clean = sanitizePosition(pos);
    if (m_position == clean) return;
    m_position = clean;
    AppSettings::setValue("notifications/popup/position", clean);
    emit settingsChanged();
}

void PopupNotifications::setDurationSeconds(int seconds) {
    const int clamped = qBound(0, seconds, 60);
    if (m_durationSeconds == clamped) return;
    m_durationSeconds = clamped;
    AppSettings::setValue("notifications/popup/durationSeconds", clamped);
    emit settingsChanged();
}

void PopupNotifications::setMaxVisible(int max) {
    const int clamped = qBound(1, max, 5);
    if (m_maxVisible == clamped) return;
    m_maxVisible = clamped;
    AppSettings::setValue("notifications/popup/maxVisible", clamped);
    trimToMax();
    emit settingsChanged();
}

void PopupNotifications::setCoalesceBursts(bool on) {
    if (m_coalesceBursts == on) return;
    m_coalesceBursts = on;
    AppSettings::setValue("notifications/popup/coalesceBursts", on);
    emit settingsChanged();
}

void PopupNotifications::setInlineReplyEnabled(bool on) {
    if (m_inlineReplyEnabled == on) return;
    m_inlineReplyEnabled = on;
    AppSettings::setValue("notifications/popup/inlineReplyEnabled", on);
    emit settingsChanged();
    emit itemsChanged();
}

void PopupNotifications::setPaused(bool paused) {
    if (m_paused == paused) return;
    m_paused = paused;
    m_lastTickMs = QDateTime::currentMSecsSinceEpoch();
    emit pausedChanged();
}

void PopupNotifications::enqueue(const Item& incoming) {
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const qint64 durationMs = m_durationSeconds > 0 ? qint64(m_durationSeconds) * 1000 : 0;

    Item next = incoming;
    next.shownAtMs = now;
    next.remainingMs = next.urgent ? 0 : durationMs;

    int existingIdx = -1;
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items.at(i).key == next.key) {
            existingIdx = i;
            break;
        }
    }

    if (existingIdx >= 0) {
        if (m_coalesceBursts) {
            next.repeatCount = m_items.at(existingIdx).repeatCount + 1;
        }
        m_items.removeAt(existingIdx);
    }

    m_items.prepend(next);
    trimToMax();

    if (!m_tick.isActive() && !m_items.isEmpty()) {
        m_lastTickMs = now;
        m_tick.start();
    }
    emit itemsChanged();
}

void PopupNotifications::dismiss(const QString& key) {
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items.at(i).key == key) {
            m_items.removeAt(i);
            if (m_items.isEmpty()) m_tick.stop();
            emit itemsChanged();
            return;
        }
    }
}

void PopupNotifications::dismissAll() {
    if (m_items.isEmpty()) return;
    m_items.clear();
    m_tick.stop();
    emit itemsChanged();
}

void PopupNotifications::openItem(const QString& key) {
    dismiss(key);
    if (!key.startsWith(QLatin1String("test:"))) {
        emit actionTriggered(key, QStringLiteral("default"));
    }
}

void PopupNotifications::markReadItem(const QString& key) {
    dismiss(key);
    if (!key.startsWith(QLatin1String("test:"))) {
        emit actionTriggered(key, QStringLiteral("mark_read"));
    }
}

void PopupNotifications::replyItem(const QString& key, const QString& text) {
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty()) return;
    dismiss(key);
    if (!key.startsWith(QLatin1String("test:"))) {
        emit replySubmitted(key, trimmed);
    }
}

void PopupNotifications::sendTestPopup() {
    ++m_testSeq;
    Item item;
    item.key = m_coalesceBursts ? QStringLiteral("test:demo") : QStringLiteral("test:demo:%1").arg(m_testSeq);
    item.title = QStringLiteral("Kora Pop-up");
    item.body = QStringLiteral("Tin nhắn thử #%1 — bấm trả lời nhanh hoặc rê chuột để tạm dừng đếm ngược.").arg(m_testSeq);
    item.canReply = true;
    item.replyPlaceholder = QStringLiteral("Nhập trả lời nhanh…");
    item.hasMarkRead = true;
    enqueue(item);
}

void PopupNotifications::trimToMax() {
    while (m_items.size() > m_maxVisible) {
        int dropIdx = m_items.size() - 1;
        while (dropIdx >= 0 && m_items.at(dropIdx).urgent) --dropIdx;
        if (dropIdx < 0) break;
        m_items.removeAt(dropIdx);
    }
}

void PopupNotifications::tick() {
    if (m_items.isEmpty()) {
        m_tick.stop();
        return;
    }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const qint64 elapsed = qMax<qint64>(0, now - m_lastTickMs);
    m_lastTickMs = now;
    if (m_paused || m_durationSeconds == 0) return;

    bool changed = false;
    for (int i = m_items.size() - 1; i >= 0; --i) {
        Item& item = m_items[i];
        if (item.urgent || item.remainingMs <= 0) continue;
        item.remainingMs -= elapsed;
        if (item.remainingMs <= 0) {
            m_items.removeAt(i);
        }
        changed = true;
    }
    if (m_items.isEmpty()) m_tick.stop();
    if (changed) emit itemsChanged();
}

}
