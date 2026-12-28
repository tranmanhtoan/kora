#include "notification_rules.h"

#include "app_settings.h"

namespace Zalos::Core::Platform {

namespace {
const QString kPreviewKey = QStringLiteral("settings/notifyPreview");
constexpr int kMinutesPerDay = 24 * 60;
}

NotificationRules::NotificationRules(QObject* parent) : QObject(parent) {
    s_instance = this;
    m_tick.setInterval(20000);
    m_tick.setTimerType(Qt::VeryCoarseTimer);
    connect(&m_tick, &QTimer::timeout, this, &NotificationRules::refresh);
    m_tick.start();
    reload();
}

NotificationRules::~NotificationRules() {
    if (s_instance == this) s_instance = nullptr;
}

NotificationRules* NotificationRules::instance() {
    if (!s_instance) new NotificationRules();
    return s_instance;
}

bool NotificationRules::scheduled(const Config& config, const QDateTime& now) {
    if (!config.enabled) return false;
    const int minute = now.time().hour() * 60 + now.time().minute();
    const int today = now.date().dayOfWeek() - 1;
    const auto selected = [&config](int day) { return (config.days >> day) & 1; };
    if (config.from < config.to) return selected(today) && minute >= config.from && minute < config.to;
    if (minute >= config.from) return selected(today);
    return minute < config.to && selected((today + 6) % 7);
}

bool NotificationRules::quietAt(const Config& config, const QDateTime& now) {
    const qint64 nowMs = now.toMSecsSinceEpoch();
    if (config.offUntil > nowMs) return false;
    return config.onUntil > nowMs || scheduled(config, now);
}

bool NotificationRules::allowed(const Config& config, const Alert& alert, const QDateTime& now) {
    const bool chatAlert = alert.kind == Kind::Message || alert.kind == Kind::Reaction;
    if (chatAlert && !alert.forMe && config.mentionOnly.contains(alert.chatId)) return false;
    if (!quietAt(config, now)) return true;
    if (alert.kind == Kind::Call) return config.callsRing;
    if (config.passChats.contains(alert.chatId)) return true;
    return config.mentionsPass && alert.forMe;
}

QDateTime NotificationRules::nextMorning(const QDateTime& now) {
    QDateTime morning = now;
    morning.setTime(QTime(8, 0));
    return now.time().hour() >= 8 ? morning.addDays(1) : morning;
}

bool NotificationRules::allows(Kind kind, const QString& chatId, bool forMe) const {
    return allowed(m_config, {kind, chatId, forMe}, QDateTime::currentDateTime());
}

bool NotificationRules::preview() const {
    return AppSettings::readBool(kPreviewKey, true);
}

QStringList NotificationRules::timeChoices() const {
    QStringList choices;
    for (int minutes = 0; minutes < kMinutesPerDay; minutes += kTimeStepMinutes)
        choices << QTime(minutes / 60, minutes % 60).toString(QStringLiteral("HH:mm"));
    return choices;
}

void NotificationRules::reload() {
    const AppSettings::Scope settings(QStringLiteral("quiet"));
    const Config fallback;
    m_config.enabled = settings.value(QStringLiteral("enabled")).toBool();
    m_config.from = settings.value(QStringLiteral("from"), fallback.from).toInt();
    m_config.to = settings.value(QStringLiteral("to"), fallback.to).toInt();
    m_config.days = settings.value(QStringLiteral("days"), fallback.days).toInt();
    m_config.mentionsPass = settings.value(QStringLiteral("mentionsPass"), fallback.mentionsPass).toBool();
    m_config.callsRing = settings.value(QStringLiteral("callsRing"), fallback.callsRing).toBool();
    m_config.passChats = settings.value(QStringLiteral("passChats")).toStringList();
    m_config.mentionOnly = settings.value(QStringLiteral("mentionOnly")).toStringList();
    m_config.onUntil = settings.value(QStringLiteral("onUntil")).toLongLong();
    m_config.offUntil = settings.value(QStringLiteral("offUntil")).toLongLong();
    refresh();
    emit changed();
}

void NotificationRules::store(const QString& key, const QVariant& value) {
    AppSettings::setValue(QStringLiteral("quiet/") + key, value);
    refresh();
    emit changed();
}

void NotificationRules::refresh() {
    const QDateTime now = QDateTime::currentDateTime();
    const bool quiet = quietAt(m_config, now);
    const bool scheduledNow = scheduled(m_config, now);
    if (quiet == m_quiet && scheduledNow == m_scheduled) return;
    m_quiet = quiet;
    m_scheduled = scheduledNow;
    emit quietChanged();
}

void NotificationRules::setEnabled(bool on) {
    if (on == m_config.enabled) return;
    m_config.enabled = on;
    store(QStringLiteral("enabled"), on);
}

void NotificationRules::setFrom(int minutes) {
    minutes = qBound(0, minutes, kMinutesPerDay - 1);
    if (minutes == m_config.from) return;
    m_config.from = minutes;
    store(QStringLiteral("from"), minutes);
}

void NotificationRules::setTo(int minutes) {
    minutes = qBound(0, minutes, kMinutesPerDay - 1);
    if (minutes == m_config.to) return;
    m_config.to = minutes;
    store(QStringLiteral("to"), minutes);
}

void NotificationRules::setDays(int days) {
    days &= 0x7f;
    if (days == m_config.days) return;
    m_config.days = days;
    store(QStringLiteral("days"), days);
}

void NotificationRules::setMentionsPass(bool on) {
    if (on == m_config.mentionsPass) return;
    m_config.mentionsPass = on;
    store(QStringLiteral("mentionsPass"), on);
}

void NotificationRules::setCallsRing(bool on) {
    if (on == m_config.callsRing) return;
    m_config.callsRing = on;
    store(QStringLiteral("callsRing"), on);
}

void NotificationRules::setPassChats(const QStringList& chats) {
    if (chats == m_config.passChats) return;
    m_config.passChats = chats;
    store(QStringLiteral("passChats"), chats);
}

void NotificationRules::setPreview(bool on) {
    if (on == preview()) return;
    AppSettings::writeBool(kPreviewKey, on);
    emit changed();
}

void NotificationRules::setMentionOnly(const QString& chatId, bool on) {
    if (chatId.isEmpty() || on == m_config.mentionOnly.contains(chatId)) return;
    if (on) m_config.mentionOnly << chatId;
    else m_config.mentionOnly.removeAll(chatId);
    store(QStringLiteral("mentionOnly"), m_config.mentionOnly);
}

void NotificationRules::quietForAnHour() {
    m_config.offUntil = 0;
    m_config.onUntil = QDateTime::currentMSecsSinceEpoch() + 3600 * 1000;
    AppSettings::setValue(QStringLiteral("quiet/offUntil"), m_config.offUntil);
    store(QStringLiteral("onUntil"), m_config.onUntil);
}

void NotificationRules::resume() {
    const QDateTime now = QDateTime::currentDateTime();
    m_config.onUntil = 0;
    m_config.offUntil = scheduled(m_config, now) ? nextMorning(now).toMSecsSinceEpoch() : 0;
    AppSettings::setValue(QStringLiteral("quiet/onUntil"), m_config.onUntil);
    store(QStringLiteral("offUntil"), m_config.offUntil);
}

}
