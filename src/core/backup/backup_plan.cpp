#include "backup_plan.h"

#include "../offline/offline_store.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

namespace Zalos::Core::Backup {

namespace {

QJsonObject toJson(const ObjectRef& ref) {
    return {{"object", ref.object}, {"rows", ref.rows}, {"expired", ref.expired}, {"gen", ref.gen}, {"epoch", ref.epoch}};
}

const QRegularExpression& objectShape() {
    static const QRegularExpression shape(QStringLiteral("^[0-9a-f]{32}$"));
    return shape;
}

bool fromJson(const QJsonValue& value, ObjectRef* ref) {
    const QJsonObject obj = value.toObject();
    *ref = {obj.value("object").toString(), obj.value("rows").toInt(), obj.value("expired").toInt(),
            obj.value("gen").toInteger(), obj.value("epoch").toString()};
    return objectShape().match(ref->object).hasMatch();
}

}

QByteArray encodeManifest(const Manifest& manifest) {
    QJsonObject months;
    for (auto it = manifest.months.cbegin(); it != manifest.months.cend(); ++it) {
        QJsonObject month;
        if (it->current) month.insert("current", toJson(*it->current));
        QJsonArray bases;
        for (const ObjectRef& base : it->bases) bases.append(toJson(base));
        if (!bases.isEmpty()) month.insert("bases", bases);
        months.insert(it.key(), month);
    }
    QJsonObject root{{"version", kManifestVersion}, {"machine", manifest.machine}, {"seq", manifest.seq},
                     {"nonce", manifest.nonce}, {"time", manifest.time}, {"months", months}};
    if (manifest.media)
        root.insert("media", QJsonObject{{"object", manifest.media->object}, {"digest", manifest.media->digest}});
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

ManifestParse parseManifest(const QByteArray& json, Manifest* manifest) {
    const QJsonObject root = QJsonDocument::fromJson(json).object();
    const int version = root.value("version").toInt();
    if (version > kManifestVersion) return ManifestParse::Newer;
    Manifest parsed{root.value("machine").toString(), root.value("seq").toInteger(), root.value("nonce").toString(),
                    root.value("time").toInteger(), {}};
    if (version < 1 || parsed.machine.isEmpty() || parsed.seq <= 0 || !root.value("months").isObject())
        return ManifestParse::Invalid;
    const QJsonObject months = root.value("months").toObject();
    for (auto it = months.begin(); it != months.end(); ++it) {
        const QJsonObject month = it.value().toObject();
        MonthEntry entry;
        if (month.contains("current")) {
            ObjectRef ref;
            if (!fromJson(month.value("current"), &ref)) return ManifestParse::Invalid;
            entry.current = ref;
        }
        for (const QJsonValue& value : month.value("bases").toArray()) {
            ObjectRef ref;
            if (!fromJson(value, &ref)) return ManifestParse::Invalid;
            entry.bases.append(ref);
        }
        parsed.months.insert(it.key(), entry);
    }
    if (root.contains("media")) {
        const QJsonObject media = root.value("media").toObject();
        parsed.media = MediaList{media.value("object").toString(), media.value("digest").toString()};
        if (!objectShape().match(parsed.media->object).hasMatch()) return ManifestParse::Invalid;
    }
    parsed.version = version;
    *manifest = parsed;
    return ManifestParse::Ok;
}

QString machinePrefix(const QString& machine) {
    return QStringLiteral("d/%1/").arg(machine);
}

QString manifestName(const QString& machine) {
    return machinePrefix(machine) + QStringLiteral("manifest");
}

QString machineOfManifest(const QString& name) {
    static const QRegularExpression shape(QStringLiteral("^d/([0-9a-f]{32})/manifest$"));
    return shape.match(name).captured(1);
}

QSet<QString> objectsOf(const Manifest& manifest) {
    QSet<QString> objects;
    for (const MonthEntry& entry : manifest.months) {
        if (entry.current) objects.insert(entry.current->object);
        for (const ObjectRef& base : entry.bases) objects.insert(base.object);
    }
    return objects;
}

bool writtenByThisMachine(const std::optional<Manifest>& remote, const WriterMarks& writer) {
    if (!remote) return writer.lastSeq == 0;
    return (writer.lastSeq > 0 && remote->seq == writer.lastSeq && remote->nonce == writer.lastNonce)
        || (writer.pendingSeq > 0 && remote->seq == writer.pendingSeq && remote->nonce == writer.pendingNonce);
}

bool demoteCurrent(MonthEntry& entry) {
    if (!entry.current) return false;
    entry.bases.append(*entry.current);
    entry.current.reset();
    return true;
}

bool demoteOtherEpochs(Manifest& manifest, const QString& epoch) {
    bool demoted = false;
    for (MonthEntry& entry : manifest.months) {
        if (entry.current && entry.current->epoch != epoch) demoted = demoteCurrent(entry) || demoted;
    }
    return demoted;
}

QStringList monthsToExport(const Manifest& manifest, const QVector<DirtyMark>& marks, const QStringList& localMonths,
                           const QSet<QString>& held) {
    const QString aux = QLatin1String(Offline::ZaloOfflineStore::kBackupAuxMonth);
    QSet<QString> months;
    for (const DirtyMark& mark : marks) months.insert(mark.month);
    for (const QString& month : localMonths) {
        if (!manifest.months.value(month).current) months.insert(month);
    }
    for (auto it = manifest.months.cbegin(); it != manifest.months.cend(); ++it) {
        if (it->current && it->current->rows > 0 && !localMonths.contains(it.key())) months.insert(it.key());
    }
    months.remove(aux);
    months.subtract(held);
    QStringList sorted = months.values();
    sorted.sort();
    return sorted;
}

bool lostTooMuch(const ObjectRef& before, int rows, int removed, int expired) {
    const int lost = before.rows - rows;
    return lost * 2 > before.rows && lost > qMax(0, removed + expired - before.expired);
}

QStringList garbage(const QStringList& listing, const Manifest& manifest, const QSet<QString>& journal) {
    const QString prefix = machinePrefix(manifest.machine);
    QSet<QString> live = objectsOf(manifest) + journal;
    if (manifest.media) live.insert(manifest.media->object);
    QStringList out;
    for (const QString& name : listing) {
        if (!name.startsWith(prefix)) continue;
        const QString object = name.mid(prefix.size());
        if (objectShape().match(object).hasMatch() && !live.contains(object)) out << name;
    }
    return out;
}

void Schedule::observe(const QVector<DirtyMark>& marks, qint64 now) {
    QHash<QString, qint64> current;
    bool changed = false;
    bool urgent = false;
    for (const DirtyMark& mark : marks) {
        current.insert(mark.month, mark.gen);
        if (seen.value(mark.month) == mark.gen) continue;
        changed = true;
        urgent = urgent || mark.urgent;
    }
    seen = current;
    if (!changed) return;
    if (!firstChange) firstChange = now;
    lastChange = now;
    if (urgent && !urgentSince) urgentSince = now;
}

void Schedule::finished(const QVector<DirtyMark>& marksAtStart) {
    seen.clear();
    for (const DirtyMark& mark : marksAtStart) seen.insert(mark.month, mark.gen);
    firstChange = lastChange = urgentSince = 0;
}

qint64 Schedule::dueAt() const {
    if (!firstChange) return 0;
    const qint64 due = qMin(lastChange + kQuietMs, firstChange + kMaxWaitMs);
    return urgentSince ? qMin(due, urgentSince + kUrgentMs) : due;
}

qint64 backoffMs(int failures) {
    return failures <= 0 ? 0 : qint64(60000) << qMin(failures - 1, 5);
}

}
