#include "desktop_notifications.h"
#include "app_identity.h"
#include "popup_notifications.h"

#include <QGuiApplication>
#include <QUrl>
#include <QVariantMap>
#ifdef Q_OS_LINUX
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#endif
#ifdef Q_OS_WIN
#include "system_tray.h"
#include "win/shell_icon.h"
#include <QImage>
#include <QTimer>

#include <utility>
#endif

namespace Zalos::Core::Platform {

#ifdef Q_OS_LINUX
namespace {

constexpr auto kService = "org.freedesktop.Notifications";
constexpr auto kPath = "/org/freedesktop/Notifications";
constexpr auto kInterface = "org.freedesktop.Notifications";

}
#endif

#ifdef Q_OS_WIN
namespace {

constexpr std::chrono::milliseconds kLongestRepeatGap{80000};

}
#endif

DesktopNotifications::DesktopNotifications(QObject* parent) : QObject(parent) {
    auto* popups = PopupNotifications::instance();
    connect(popups, &PopupNotifications::actionTriggered, this, [this](const QString& key, const QString& action) {
        emit actionInvoked(key, action, {});
    });
    connect(popups, &PopupNotifications::replySubmitted, this, [this](const QString& key, const QString& text) {
        emit replied(key, text);
    });
#ifdef Q_OS_LINUX
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) return;
    bus.connect(kService, kPath, kInterface, "ActionInvoked", this, SLOT(onActionInvoked(uint, QString)));
    bus.connect(kService, kPath, kInterface, "NotificationReplied", this, SLOT(onReplied(uint, QString)));
    bus.connect(kService, kPath, kInterface, "ActivationToken", this, SLOT(onActivationToken(uint, QString)));
    bus.connect(kService, kPath, kInterface, "NotificationClosed", this, SLOT(onClosed(uint, uint)));

    auto* watcher = new QDBusPendingCallWatcher(
        bus.asyncCall(QDBusMessage::createMethodCall(kService, kPath, kInterface, "GetCapabilities")), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher* w) {
        const QDBusPendingReply<QStringList> reply = *w;
        if (reply.isValid()) m_capabilities = reply.value();
        w->deleteLater();
    });
#endif
}

bool DesktopNotifications::supportsInlineReply() const {
    if (auto* popups = PopupNotifications::instance(); popups && popups->enabled() && popups->inlineReplyEnabled()) {
        return true;
    }
    return m_capabilities.contains(QStringLiteral("inline-reply"));
}

QStringList DesktopNotifications::actionList(const Request& request) const {
    QStringList actions;
    for (const auto& action : request.actions) actions << action.first << action.second;
    if (request.inlineReply && supportsInlineReply()) {
        actions << QStringLiteral("inline-reply") << request.replyPlaceholder;
    }
    return actions;
}

void DesktopNotifications::show(const QString& key, const Request& request) {
    ++m_shownCounts[key];
    const QString imageHint = request.imagePath.isEmpty() ? QString() : QUrl::fromLocalFile(request.imagePath).toString();
    m_imageHints.insert(key, imageHint);
    if (auto* popups = PopupNotifications::instance(); popups && popups->enabled()) {
        PopupNotifications::Item item;
        item.key = key;
        item.title = request.title;
        item.body = request.body;
        item.imagePath = request.imagePath;
        item.canReply = request.inlineReply;
        item.replyPlaceholder = request.replyPlaceholder;
        item.urgent = request.urgency >= 2;
        for (const auto& action : request.actions) {
            if (action.first == QLatin1String("mark_read")) item.hasMarkRead = true;
        }
        popups->enqueue(item);
        return;
    }
#ifdef Q_OS_LINUX
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) return;
    QDBusMessage msg = QDBusMessage::createMethodCall(kService, kPath, kInterface, "Notify");
    QVariantMap hints;
    if (!request.category.isEmpty()) hints["category"] = request.category;
    const QString desktopId = QGuiApplication::desktopFileName();
    hints["desktop-entry"] = desktopId.isEmpty() ? QStringLiteral(ZALOS_APP_SLUG) : desktopId;
    hints["urgency"] = static_cast<uchar>(request.urgency);
    if (request.inlineReply && !request.replyPlaceholder.isEmpty()) {
        hints["x-kde-reply-placeholder-text"] = request.replyPlaceholder;
    }
    if (!imageHint.isEmpty()) hints["image-path"] = imageHint;
    const uint replaces = m_ids.value(key, 0);
    const QString body = m_capabilities.contains(QStringLiteral("body-markup"))
        ? request.body.toHtmlEscaped()
        : request.body;
    msg << QStringLiteral(ZALOS_APP_NAME) << replaces << request.icon << request.title << body << actionList(request)
        << hints << request.timeoutMs;
    auto* watcher = new QDBusPendingCallWatcher(bus.asyncCall(msg), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, key](QDBusPendingCallWatcher* w) {
        const QDBusPendingReply<uint> reply = *w;
        if (reply.isValid()) remember(key, reply.value());
        w->deleteLater();
    });
#elif defined(Q_OS_WIN)
    if (m_balloonUrgent && request.urgency < 2 && m_keys.contains(m_balloonId)) return;
    if (request.mergeRepeats && holdRepeat(key, request)) return;
    raiseBalloon(key, request);
#endif
}

#ifdef Q_OS_WIN
void DesktopNotifications::raiseBalloon(const QString& key, const Request& request) {
    SystemTrayController* tray = SystemTrayController::s_instance;
    if (!tray) return;
    if (m_tray != tray) {
        m_tray = tray;
        connect(tray, &SystemTrayController::messageClicked, this, &DesktopNotifications::onBalloonClicked);
    }
    remember(key, ++m_balloonId);
    m_balloonUrgent = request.urgency >= 2;
    const QString account = tray->accountName();
    tray->shell()->showBalloon(account.isEmpty() ? request.title : request.title + QStringLiteral(" - ") + account, request.body,
                               request.imagePath.isEmpty() ? QImage() : QImage(request.imagePath));
}

bool DesktopNotifications::holdRepeat(const QString& key, const Request& request) {
    Repeat& repeat = m_repeats[key];
    if (!repeat.timer) {
        repeat.gap = m_firstGap;
        repeat.timer = new QTimer(this);
        repeat.timer->setSingleShot(true);
        connect(repeat.timer, &QTimer::timeout, this, [this, key]() { releaseRepeat(key); });
    }
    if (repeat.timer->isActive()) {
        repeat.latest = request;
        repeat.waiting = true;
        return true;
    }
    repeat.timer->start(repeat.gap);
    return false;
}

void DesktopNotifications::releaseRepeat(const QString& key) {
    Repeat& repeat = m_repeats[key];
    if (!std::exchange(repeat.waiting, false)) {
        repeat.gap = m_firstGap;
        return;
    }
    if (QGuiApplication::focusWindow()) return;
    repeat.gap = qMin(repeat.gap * 2, kLongestRepeatGap);
    repeat.timer->start(repeat.gap);
    raiseBalloon(key, repeat.latest);
}

void DesktopNotifications::onBalloonClicked() {
    const QString key = m_keys.value(m_balloonId);
    if (key.isEmpty()) return;
    onActionInvoked(m_balloonId, QStringLiteral("default"));
    close(key);
}
#endif

void DesktopNotifications::close(const QString& key) {
    if (auto* popups = PopupNotifications::s_instance) popups->dismiss(key);
#ifdef Q_OS_WIN
    delete m_repeats.take(key).timer;
#endif
    const uint id = m_ids.value(key, 0);
    if (id == 0) return;
    forget(id);
#ifdef Q_OS_LINUX
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) return;
    QDBusMessage msg = QDBusMessage::createMethodCall(kService, kPath, kInterface, "CloseNotification");
    msg << id;
    bus.asyncCall(msg);
#elif defined(Q_OS_WIN)
    if (id == m_balloonId && m_tray) m_tray->shell()->hideBalloon();
#endif
}

void DesktopNotifications::closeAll() {
    if (auto* popups = PopupNotifications::s_instance) popups->dismissAll();
    const QStringList keys = m_ids.keys();
    for (const QString& key : keys) close(key);
}

void DesktopNotifications::remember(const QString& key, uint id) {
    const uint old = m_ids.value(key, 0);
    if (old != 0 && old != id) m_keys.remove(old);
    m_ids.insert(key, id);
    m_keys.insert(id, key);
}

void DesktopNotifications::forget(uint id) {
    const QString key = m_keys.take(id);
    if (!key.isEmpty() && m_ids.value(key) == id) m_ids.remove(key);
    m_tokens.remove(id);
}

void DesktopNotifications::onActionInvoked(uint id, const QString& action) {
    const QString key = m_keys.value(id);
    if (key.isEmpty() || action == QLatin1String("inline-reply")) return;
    const QString token = m_tokens.take(id);
    emit actionInvoked(key, action, token);
}

void DesktopNotifications::onReplied(uint id, const QString& text) {
    const QString key = m_keys.value(id);
    if (key.isEmpty() || text.trimmed().isEmpty()) return;
    emit replied(key, text);
}

void DesktopNotifications::onActivationToken(uint id, const QString& token) {
    if (m_keys.contains(id)) m_tokens.insert(id, token);
}

void DesktopNotifications::onClosed(uint id, uint reason) {
    Q_UNUSED(reason);
    forget(id);
}

}
