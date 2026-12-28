#include "account_profiles.h"

#include "account_desktop.h"
#include "app_identity.h"
#include "policy.h"
#include "single_instance.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>
#include <string_view>

namespace Zalos::Core::Platform {

namespace {

constexpr int kReloadDelayMs = 80;
constexpr int kSaveDelayMs = 400;
constexpr int kLockTimeoutMs = 2000;
constexpr int kPollMs = 250;
constexpr int kRemoveTries = 120;
constexpr qint64 kMaxFileBytes = 1 << 20;
constexpr QLatin1StringView kFirstProfile("1");

bool validId(const QString& id) {
    static const QRegularExpression pattern(QStringLiteral("^([2-9]|[1-9][0-9])$"));
    return pattern.match(id).hasMatch();
}

QStringList profileIds() {
    QStringList ids{QString()};
    for (int number = 2; number <= AccountProfiles::kMaxAccounts + 1; ++number) ids << QString::number(number);
    return ids;
}

QString fileStem(const QString& id) { return id.isEmpty() ? QString(kFirstProfile) : id; }

QString profilePath(QStandardPaths::StandardLocation location, const QString& id) {
    QStringList parts = QDir::fromNativeSeparators(QStandardPaths::writableLocation(location)).split(QLatin1Char('/'));
    const qsizetype at = parts.lastIndexOf(QCoreApplication::applicationName());
    if (at < 1 || parts.at(at - 1) != QCoreApplication::organizationName()) return {};
    parts.resize(at + 1);
    parts[at] = profileName(id);
    return parts.join(QLatin1Char('/'));
}

bool eraseFolders(const QString& id) {
    bool erased = true;
    for (const auto location : {QStandardPaths::AppDataLocation, QStandardPaths::AppLocalDataLocation, QStandardPaths::CacheLocation}) {
        const QString path = profilePath(location, id);
        if (!path.isEmpty() && QDir(path).exists() && !QDir(path).removeRecursively()) erased = false;
    }
    return erased;
}

QString instanceId(const QString& id) { return profilePath(QStandardPaths::AppDataLocation, id); }

QString listFile(const QString& directory) { return directory + QStringLiteral("/accounts.json"); }

QString defaultColor(const QString& id) {
    const QStringList colors = AccountProfiles::palette();
    return colors.at(qMax(0, id.toInt() - 1) % colors.size());
}

AccountList readList(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    const QJsonObject root = QJsonDocument::fromJson(file.read(kMaxFileBytes)).object();
    AccountList list;
    list.pick = root.value(QStringLiteral("pick")).toBool();
    list.last = root.value(QStringLiteral("last")).toString();
    const QJsonArray rows = root.value(QStringLiteral("accounts")).toArray();
    for (const QJsonValue& value : rows) {
        const QJsonObject row = value.toObject();
        const QString id = row.value(QStringLiteral("id")).toString();
        if (!row.contains(QStringLiteral("id")) || (!id.isEmpty() && !validId(id))) continue;
        AccountEntry entry;
        entry.id = id;
        entry.uid = row.value(QStringLiteral("uid")).toString();
        entry.name = row.value(QStringLiteral("name")).toString();
        entry.avatar = row.value(QStringLiteral("avatar")).toString();
        entry.label = row.value(QStringLiteral("label")).toString();
        const QString color = row.value(QStringLiteral("color")).toString();
        if (AccountProfiles::palette().contains(color)) entry.color = color;
        entry.picture = row.value(QStringLiteral("picture")).toInteger();
        entry.unread = row.value(QStringLiteral("unread")).toInt();
        entry.open = row.value(QStringLiteral("open")).toBool();
        list.accounts.append(entry);
    }
    return list;
}

bool writeList(const QString& path, const AccountList& list) {
    QJsonArray rows;
    for (const AccountEntry& entry : list.accounts) {
        rows.append(QJsonObject{{QStringLiteral("id"), entry.id},
                                {QStringLiteral("uid"), entry.uid},
                                {QStringLiteral("name"), entry.name},
                                {QStringLiteral("avatar"), entry.avatar},
                                {QStringLiteral("label"), entry.label},
                                {QStringLiteral("color"), entry.color},
                                {QStringLiteral("picture"), entry.picture},
                                {QStringLiteral("unread"), entry.unread},
                                {QStringLiteral("open"), entry.open}});
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return false;
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    file.write(QJsonDocument(QJsonObject{{QStringLiteral("accounts"), rows},
                                         {QStringLiteral("last"), list.last},
                                         {QStringLiteral("pick"), list.pick}})
                   .toJson(QJsonDocument::Compact));
    return file.commit();
}

}

QString AccountProfiles::sharedDirectory() {
    return QFileInfo(instanceId({})).path() + QStringLiteral("/accounts");
}

std::optional<QString> AccountProfiles::fromArguments(int argc, char* argv[]) {
    constexpr std::string_view option = "--profile";
    for (int i = 1; i < argc; ++i) {
        const std::string_view argument(argv[i]);
        QString id;
        if (argument == option && i + 1 < argc) id = QString::fromLatin1(argv[i + 1]);
        else if (argument.starts_with(option) && argument.substr(option.size()).starts_with('='))
            id = QString::fromLatin1(argv[i] + option.size() + 1);
        if (id == kFirstProfile) return QString();
        if (validId(id)) return id;
    }
    return std::nullopt;
}

QStringList AccountProfiles::argumentsFor(const QString& id) {
    return {QStringLiteral("--profile"), fileStem(id)};
}

AccountStart AccountProfiles::chooseStart(const QString& directory, bool quiet,
                                          const std::function<bool(const QString&)>& running) {
    const AccountList list = readList(listFile(directory));
    QList<AccountEntry> signedIn;
    std::ranges::copy_if(list.accounts, std::back_inserter(signedIn), [](const AccountEntry& entry) { return !entry.uid.isEmpty(); });
    if (signedIn.isEmpty()) return {};
    if (signedIn.size() == 1) return {signedIn.first().id};
    const auto lastUsed = std::ranges::find(signedIn, list.last, &AccountEntry::id);
    if (lastUsed != signedIn.end()) std::rotate(signedIn.begin(), lastUsed, lastUsed + 1);

    const auto active = std::ranges::find_if(signedIn, [&running](const AccountEntry& entry) { return running(entry.id); });
    if (active != signedIn.end()) return {active->id};
    if (list.pick && !quiet) return {{}, true};
    const auto open = std::ranges::find_if(signedIn, &AccountEntry::open);
    return {open == signedIn.end() ? signedIn.first().id : open->id, false, true};
}

bool AccountProfiles::isRunning(const QString& id) { return !SingleInstance(instanceId(id)).lockIfClosed(0); }

bool AccountProfiles::severalAllowed() { return Policy::allowed(PolicyKey::kMultipleAccountsAllowed); }

QStringList AccountProfiles::palette() {
    return {QStringLiteral("#0068FF"), QStringLiteral("#12A594"), QStringLiteral("#F76B15"), QStringLiteral("#8E4EC6"),
            QStringLiteral("#E93D82"), QStringLiteral("#30A46C"), QStringLiteral("#A18072"), QStringLiteral("#5B6B7F")};
}

bool AccountProfiles::canMakeShortcut() { return AccountDesktop::canMakeShortcut(); }

AccountProfiles::AccountProfiles(QObject* parent) : AccountProfiles(sharedDirectory(), profileId(), parent) {}

AccountProfiles::AccountProfiles(const QString& directory, const QString& ownId, QObject* parent)
    : QObject(parent), m_directory(directory), m_file(listFile(directory)), m_ownId(ownId) {
    s_instance = this;
    m_own.id = ownId;
    QDir().mkpath(m_directory);
    m_list = readList(m_file);
    if (const AccountEntry* own = find(m_ownId)) m_own = *own;
    m_watcher.addPath(m_directory);
    m_reload.setSingleShot(true);
    m_reload.setInterval(kReloadDelayMs);
    m_save.setSingleShot(true);
    m_save.setInterval(kSaveDelayMs);
    m_remove.setInterval(kPollMs);
    m_close.setInterval(kPollMs);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_reload, qOverload<>(&QTimer::start));
    connect(&m_reload, &QTimer::timeout, this, [this]() { adopt(readList(m_file)); });
    connect(&m_save, &QTimer::timeout, this, &AccountProfiles::save);
    connect(&m_remove, &QTimer::timeout, this, &AccountProfiles::finishRemoving);
    connect(&m_close, &QTimer::timeout, this, &AccountProfiles::finishClosing);
}

AccountProfiles::~AccountProfiles() {
    if (m_dirty) save();
    if (s_instance == this) s_instance = nullptr;
}

const AccountEntry* AccountProfiles::find(const QString& id) const {
    const auto it = std::ranges::find(m_list.accounts, id, &AccountEntry::id);
    return it == m_list.accounts.cend() ? nullptr : &*it;
}

QVariantList AccountProfiles::rows(bool withOwn) const {
    QVariantList rows;
    for (const AccountEntry& entry : m_list.accounts) {
        const bool own = entry.id == m_ownId;
        if (entry.uid.isEmpty() || (own && !withOwn)) continue;
        QUrl picture;
        if (entry.picture > 0) {
            picture = QUrl::fromLocalFile(m_directory + QLatin1Char('/') + fileStem(entry.id) + QStringLiteral(".png"));
            picture.setQuery(QString::number(entry.picture));
        }
        rows.append(QVariantMap{{QStringLiteral("profile"), entry.id},
                                {QStringLiteral("name"), entry.title()},
                                {QStringLiteral("detail"), entry.label.isEmpty() ? QString() : entry.name},
                                {QStringLiteral("label"), entry.label},
                                {QStringLiteral("ringColor"), entry.color.isEmpty() ? defaultColor(entry.id) : entry.color},
                                {QStringLiteral("picture"), picture.toString()},
                                {QStringLiteral("unread"), entry.open ? entry.unread : 0},
                                {QStringLiteral("running"), own || entry.open},
                                {QStringLiteral("current"), own}});
    }
    return rows;
}

bool AccountProfiles::several() const {
    return std::ranges::any_of(m_list.accounts, [this](const AccountEntry& entry) {
        return entry.id != m_ownId && !entry.uid.isEmpty();
    });
}

int AccountProfiles::unreadElsewhere() const {
    int total = 0;
    for (const AccountEntry& entry : m_list.accounts) {
        if (entry.id != m_ownId && !entry.uid.isEmpty() && entry.open) total += entry.unread;
    }
    return total;
}

bool AccountProfiles::canAdd() const {
    return severalAllowed()
        && std::ranges::count_if(m_list.accounts, [](const AccountEntry& entry) { return !entry.uid.isEmpty(); }) < kMaxAccounts;
}

QString AccountProfiles::ownName() const {
    const AccountEntry* own = find(m_ownId);
    return own && !own->label.isEmpty() ? own->label : m_own.name;
}

QString AccountProfiles::title() const {
    return m_own.uid.isEmpty() || !several() ? QString() : ownName();
}

QString AccountProfiles::color() const {
    const AccountEntry* own = find(m_ownId);
    return own && !own->color.isEmpty() ? own->color : defaultColor(m_ownId);
}

QString AccountProfiles::picturePath() const {
    return m_own.picture > 0 ? m_directory + QLatin1Char('/') + fileStem(m_ownId) + QStringLiteral(".png") : QString();
}

QString AccountProfiles::iconPath() const {
    return m_directory + QLatin1Char('/') + fileStem(m_ownId) + QStringLiteral(".ico");
}

void AccountProfiles::setPickAtStart(bool pick) {
    if (pick != m_list.pick) edit([pick](AccountList& list) { list.pick = pick; });
}

void AccountProfiles::open(const QString& id) {
    if (id != m_ownId && find(id)) launch(id);
}

void AccountProfiles::openOnly(const QString& id) {
    edit([&id](AccountList& list) {
        for (AccountEntry& entry : list.accounts) entry.open = entry.id == id;
    });
    launch(id);
}

void AccountProfiles::add() {
    if (!canAdd()) return;
    for (const QString& id : profileIds()) {
        const AccountEntry* entry = find(id);
        if (id.isEmpty() || id == m_ownId || id == m_removing || (entry && !entry->uid.isEmpty())) continue;
        copyPreferences(id);
        launch(id);
        return;
    }
}

void AccountProfiles::decorate(const QString& id, const QString& label, const QString& color) {
    const QString text = label.simplified().left(maxLabelLength());
    edit([&](AccountList& list) {
        const auto entry = std::ranges::find(list.accounts, id, &AccountEntry::id);
        if (entry == list.accounts.end()) return;
        entry->label = text == entry->name ? QString() : text;
        if (palette().contains(color)) entry->color = color;
    });
}

bool AccountProfiles::makeShortcut(const QString& id) const {
    const AccountEntry* entry = find(id);
    return entry && AccountDesktop::makeShortcut(argumentsFor(id), entry->title(),
                                                 m_directory + QLatin1Char('/') + fileStem(id) + QStringLiteral(".ico"));
}

void AccountProfiles::remove(const QString& id) {
    if (id == m_ownId || !m_removing.isNull() || !find(id)) return;
    m_removing = fileStem(id);
    m_removeTries = 0;
    emit removingChanged();
    SingleInstance(instanceId(id)).ask("leave");
    m_remove.start();
}

void AccountProfiles::finishRemoving() {
    const QString id = m_removing == kFirstProfile ? QString() : m_removing;
    const std::unique_ptr<QLockFile> closed = SingleInstance(instanceId(id)).lockIfClosed(0);
    const bool done = closed && eraseFolders(id);
    if (!done && ++m_removeTries < kRemoveTries) return;
    m_remove.stop();
    if (done) {
        QFile::remove(QSettings(QSettings::defaultFormat(), QSettings::UserScope, QCoreApplication::organizationName(), profileName(id))
                          .fileName());
        for (const char* suffix : {".png", ".ico"}) QFile::remove(m_directory + QLatin1Char('/') + fileStem(id) + QLatin1String(suffix));
        edit([&id](AccountList& list) { list.accounts.removeIf([&id](const AccountEntry& entry) { return entry.id == id; }); });
    }
    m_removing = {};
    emit removingChanged();
    emit removed(done);
}

bool AccountProfiles::launch(const QString& id, const QStringList& more) {
    return m_launcher && m_launcher(argumentsFor(id) + more);
}

void AccountProfiles::copyPreferences(const QString& id) const {
    const QString organization = QCoreApplication::organizationName();
    QSettings target(QSettings::defaultFormat(), QSettings::UserScope, organization, profileName(id));
    if (!target.allKeys().isEmpty()) return;
    static const QStringList groups{QStringLiteral("appearance/"), QStringLiteral("legal/"),   QStringLiteral("mediaArchive/"),
                                    QStringLiteral("privacy/"),    QStringLiteral("render/"),  QStringLiteral("settings/"),
                                    QStringLiteral("sound/"),      QStringLiteral("storage/"), QStringLiteral("quiet/")};
    static const QStringList own{QStringLiteral("settings/hiddenUnreadDismissedAt"), QStringLiteral("quiet/passChats"),
                                 QStringLiteral("quiet/mentionOnly"), QStringLiteral("quiet/onUntil"),
                                 QStringLiteral("quiet/offUntil")};
    const QSettings source;
    for (const QString& key : source.allKeys()) {
        if (key.startsWith(QStringLiteral("settings/update")) || own.contains(key)) continue;
        if (std::ranges::any_of(groups, [&key](const QString& group) { return key.startsWith(group); }))
            target.setValue(key, source.value(key));
    }
}

void AccountProfiles::signedIn(const QString& uid, const QString& name, const QString& avatar) {
    AccountEntry next = m_own;
    const bool newAccount = uid != m_own.uid;
    next.uid = uid;
    next.name = name;
    next.avatar = avatar;
    next.open = true;
    if (next == m_own) return;
    m_own = next;
    m_dirty = true;
    if (!newAccount) {
        m_save.start();
        return;
    }
    save();
    for (const AccountEntry& entry : std::as_const(m_list.accounts)) {
        if (entry.id != m_ownId && entry.uid == uid && entry.open) emit alreadySignedIn(entry.name);
    }
}

void AccountProfiles::signedOut() {
    m_own = {};
    m_own.id = m_ownId;
    m_dirty = true;
    save();
}

void AccountProfiles::setPicture(const QImage& picture) {
    if (m_own.uid.isEmpty()) return;
    const QString path = m_directory + QLatin1Char('/') + fileStem(m_ownId);
    QSaveFile file(path + QStringLiteral(".png"));
    if (!file.open(QIODevice::WriteOnly) || !picture.save(&file, "PNG") || !file.commit()) return;
    if (canMakeShortcut()) picture.save(path + QStringLiteral(".ico"), "ICO");
    m_own.picture = QDateTime::currentMSecsSinceEpoch();
    m_dirty = true;
    save();
}

void AccountProfiles::setUnread(int unread) {
    if (m_own.uid.isEmpty() || m_own.unread == unread) return;
    m_own.unread = unread;
    m_dirty = true;
    m_save.start();
}

void AccountProfiles::setOpen(bool open) {
    if (m_own.uid.isEmpty() || m_own.open == open) return;
    m_own.open = open;
    m_dirty = true;
    save();
}

void AccountProfiles::used() {
    if (m_own.uid.isEmpty() || m_list.last == m_ownId) return;
    edit([this](AccountList& list) { list.last = m_ownId; });
}

void AccountProfiles::startOthers() {
    for (const AccountEntry& entry : std::as_const(m_list.accounts)) {
        if (entry.id != m_ownId && !entry.uid.isEmpty() && entry.open) launch(entry.id, {QStringLiteral("--hidden")});
    }
}

void AccountProfiles::quitOthers() const {
    for (const QString& id : profileIds()) {
        if (id != m_ownId) SingleInstance(instanceId(id)).ask("quit");
    }
}

void AccountProfiles::closeOthers(int timeoutMs) {
    quitOthers();
    m_closeBy.setRemainingTime(timeoutMs);
    m_close.start();
    finishClosing();
}

void AccountProfiles::finishClosing() {
    const bool closed = std::ranges::all_of(profileIds(), [this](const QString& id) {
        return id == m_ownId || SingleInstance(instanceId(id)).lockIfClosed(0);
    });
    if (closed || m_closeBy.hasExpired()) {
        m_close.stop();
        emit othersClosed();
    } else if (!m_closingOthers) {
        m_closingOthers = true;
        emit closingOthersChanged();
    }
}

bool AccountProfiles::leadsUpdates() {
    if (!m_lead) {
        m_lead = std::make_unique<QLockFile>(m_directory + QStringLiteral("/updates.lock"));
        m_lead->setStaleLockTime(0);
    }
    return m_lead->isLocked() || m_lead->tryLock(0);
}

void AccountProfiles::adopt(AccountList list) {
    if (list == m_list) return;
    m_list = std::move(list);
    emit changed();
}

bool AccountProfiles::edit(const std::function<void(AccountList&)>& change) {
    QLockFile lock(m_file + QStringLiteral(".lock"));
    if (!lock.tryLock(kLockTimeoutMs)) return false;
    AccountList list = readList(m_file);
    change(list);
    if (!writeList(m_file, list)) return false;
    lock.unlock();
    adopt(std::move(list));
    return true;
}

void AccountProfiles::save() {
    m_save.stop();
    m_dirty = !edit([this](AccountList& list) {
        AccountEntry next = m_own;
        const auto own = std::ranges::find(list.accounts, m_ownId, &AccountEntry::id);
        if (own == list.accounts.end()) {
            list.accounts.append(next);
        } else {
            const bool same = own->uid == next.uid;
            next.label = same ? own->label : QString();
            next.color = same ? own->color : QString();
            *own = next;
        }
        std::ranges::sort(list.accounts, {}, [](const AccountEntry& entry) { return entry.id.toInt(); });
    });
    if (m_dirty) m_save.start();
}

}
