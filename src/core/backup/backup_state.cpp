#include "backup_state.h"

#include "seal.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QSaveFile>

namespace Zalos::Core::Backup {

namespace {

QMutex tombstoneMutex;

QString tombstonePath(const QString& directory) {
    return QDir(directory).filePath(QStringLiteral("tombstones.json"));
}

bool writePrivate(const QString& path, const QByteArray& content) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return false;
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    return file.write(content) == content.size() && file.commit();
}

QJsonArray readTombstones(const QString& directory) {
    QFile file(tombstonePath(directory));
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).array() : QJsonArray();
}

QString statePath(const QString& directory) {
    return QDir(directory).filePath(QStringLiteral("state.json"));
}

QJsonArray toArray(const QSet<QString>& ids) {
    QJsonArray out;
    for (const QString& id : ids) out.append(id);
    return out;
}

QSet<QString> toSet(const QJsonValue& value) {
    QSet<QString> out;
    for (const QJsonValue& id : value.toArray()) out.insert(id.toString());
    return out;
}

}

AccountState loadState(const QString& directory) {
    AccountState state;
    QFile file(statePath(directory));
    const QJsonObject root = file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
    const QJsonObject store = root.value("store").toObject();
    state.configured = root.value("configured").toBool();
    state.store = {store.value("endpoint").toString(), store.value("region").toString(), store.value("bucket").toString(),
                   store.value("prefix").toString(), store.value("accessKey").toString(),
                   store.value("pathStyle").toBool(true), store.value("allowPlainHttp").toBool(),
                   store.value("kind").toString(kStoreS3), store.value("folder").toString(),
                   store.value("account").toString(), store.value("recycles").toBool()};
    state.machine = root.value("machine").toString();
    state.writer = {root.value("lastSeq").toInteger(), root.value("lastNonce").toString(), root.value("pendingSeq").toInteger(),
                    root.value("pendingNonce").toString()};
    state.hidden = toSet(root.value("hidden"));
    state.purge = toSet(root.value("purge"));
    state.keep = toSet(root.value("keep"));
    state.damaged = toSet(root.value("damaged"));
    state.lastSuccess = root.value("lastSuccess").toInteger();
    state.nextExpiry = root.value("nextExpiry").toInteger();
    state.messages = root.value("messages").toInt();
    state.collectPending = root.value("collectPending").toBool();
    state.mediaPending = root.value("mediaPending").toBool();
    state.mediaChecked = root.value("mediaChecked").toInteger();
    if (state.machine.isEmpty()) takeNewMachine(state);
    return state;
}

bool saveState(const QString& directory, const AccountState& state) {
    if (!makePrivateDir(directory)) return false;
    const QJsonObject store{{"endpoint", state.store.endpoint}, {"region", state.store.region},
                            {"bucket", state.store.bucket}, {"prefix", state.store.prefix},
                            {"accessKey", state.store.accessKey}, {"pathStyle", state.store.pathStyle},
                            {"allowPlainHttp", state.store.allowPlainHttp}, {"kind", state.store.kind},
                            {"folder", state.store.folder}, {"account", state.store.account},
                            {"recycles", state.store.recycles}};
    const QByteArray json = QJsonDocument(QJsonObject{
        {"configured", state.configured}, {"store", store}, {"machine", state.machine},
        {"lastSeq", state.writer.lastSeq}, {"lastNonce", state.writer.lastNonce},
        {"pendingSeq", state.writer.pendingSeq}, {"pendingNonce", state.writer.pendingNonce},
        {"hidden", toArray(state.hidden)}, {"purge", toArray(state.purge)}, {"keep", toArray(state.keep)},
        {"damaged", toArray(state.damaged)},
        {"lastSuccess", state.lastSuccess}, {"nextExpiry", state.nextExpiry}, {"messages", state.messages},
        {"collectPending", state.collectPending}, {"mediaPending", state.mediaPending},
        {"mediaChecked", state.mediaChecked}}).toJson(QJsonDocument::Compact);
    return writePrivate(statePath(directory), json);
}

QJsonArray keptTombstones(const QString& directory) {
    const QMutexLocker lock(&tombstoneMutex);
    return readTombstones(directory);
}

bool keepTombstones(const QString& directory, const QJsonArray& rows) {
    const QMutexLocker lock(&tombstoneMutex);
    QHash<std::pair<QString, QString>, QJsonValue> merged;
    for (const QJsonArray& list : {readTombstones(directory), rows}) {
        for (const QJsonValue& row : list) merged.insert({row[0].toString(), row[1].toString()}, row);
    }
    QJsonArray out;
    for (const QJsonValue& row : std::as_const(merged)) out.append(row);
    return makePrivateDir(directory)
        && writePrivate(tombstonePath(directory), QJsonDocument(out).toJson(QJsonDocument::Compact));
}

bool dropTombstones(const QString& directory, const QJsonArray& rows) {
    const QMutexLocker lock(&tombstoneMutex);
    QJsonArray left;
    for (const QJsonValue& row : readTombstones(directory)) {
        if (!rows.contains(row)) left.append(row);
    }
    if (left.isEmpty()) return !QFile::exists(tombstonePath(directory)) || QFile::remove(tombstonePath(directory));
    return writePrivate(tombstonePath(directory), QJsonDocument(left).toJson(QJsonDocument::Compact));
}

void takeNewMachine(AccountState& state) {
    state.machine = randomObjectName();
    state.writer = {};
    state.lastSuccess = 0;
    state.messages = 0;
}

bool makePrivateDir(const QString& path) {
    return QDir().mkpath(path)
        && QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
}

bool emptyPrivateDir(const QString& path) {
    return QDir(path).removeRecursively() && makePrivateDir(path);
}

}
