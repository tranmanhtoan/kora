#include "segment.h"

#include "../db/sqlite_db.h"
#include "../offline/offline_store.h"

#include <QDate>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTimeZone>

namespace Zalos::Core::Backup {

using Offline::ZaloOfflineStore;

namespace {

constexpr int kFormatVersion = 1;

struct Table {
    QString name;
    QStringList key;
    QString columns;
    QString prefer;
};

const QList<Table>& tables() {
    static const QList<Table> list = [] {
        const QString score = QStringLiteral(
            "((coalesce(%1.text, '') <> '') + (coalesce(%1.media_url, '') <> '') + (coalesce(%1.href, '') <> '') "
            "+ (length(coalesce(%1.raw, '')) > 0) + (coalesce(%1.sender_name, '') <> '') "
            "+ (coalesce(%1.quote_text, '') <> '') + (coalesce(%1.reaction, '') <> '') "
            "+ (coalesce(%1.cli_msg_id, '') <> '') + (coalesce(%1.seen_uids, '') <> ''))");
        const QString rank = QStringLiteral("(coalesce(%1.is_recalled, 0), ") + score
            + QStringLiteral(", coalesce(%1.ts, 0), length(coalesce(%1.raw, '')) + length(coalesce(%1.text, '')))");
        return QList<Table>{
            {"messages", {"id"},
             "id TEXT, conv_id TEXT, sender_name TEXT, text TEXT, time_str TEXT, is_mine INTEGER, is_e2ee INTEGER, "
             "reaction TEXT, message_type TEXT, media_url TEXT, ts INTEGER, sender_id TEXT, sender_avatar TEXT, "
             "status TEXT, is_recalled INTEGER, cli_msg_id TEXT, quote_msg_id TEXT, quote_sender TEXT, "
             "quote_text TEXT, is_group INTEGER, raw TEXT, href TEXT, file_size INTEGER, expire_on INTEGER, "
             "seen_uids TEXT",
             rank.arg(QStringLiteral("excluded")) + QStringLiteral(" > ") + rank.arg(QStringLiteral("messages"))},
            {"reaction_events", {"msg_id", "event_id"}, "msg_id TEXT, uid TEXT, icon TEXT, event_id TEXT, ts INTEGER", {}},
            {"conversations", {"id"},
             "id TEXT, name TEXT, last_message TEXT, timestamp_str TEXT, unread_count INTEGER, is_online INTEGER, "
             "is_pinned INTEGER, avatar_url TEXT, category TEXT, sender_prefix TEXT, last_ts INTEGER, "
             "is_group INTEGER, is_muted INTEGER, member_count INTEGER",
             "coalesce(excluded.last_ts, 0) > coalesce(conversations.last_ts, 0)"},
            {"profiles", {"id"},
             "id TEXT, name TEXT, avatar TEXT, is_group INTEGER, member_count INTEGER, is_friend INTEGER, is_oa INTEGER",
             "(coalesce(excluded.name, '') <> '') + (coalesce(excluded.avatar, '') <> '') "
             "> (coalesce(profiles.name, '') <> '') + (coalesce(profiles.avatar, '') <> '')"},
            {"read_points", {"conv_id"}, "conv_id TEXT, msg_id TEXT",
             "CAST(excluded.msg_id AS INTEGER) > CAST(read_points.msg_id AS INTEGER)"},
            {"message_tombstones", {"conv_id", "msg_id"},
             "conv_id TEXT, msg_id TEXT, kind TEXT, actor TEXT, text TEXT, ts INTEGER",
             "(excluded.kind = 'remove', coalesce(excluded.ts, 0)) "
             "> (message_tombstones.kind = 'remove', coalesce(message_tombstones.ts, 0))"},
            {"reactions", {"msg_id", "uid"}, "msg_id TEXT, uid TEXT, icon TEXT, ts INTEGER", {}},
            {"unread_reactions", {"msg_id", "event_id"},
             "conv_id TEXT, msg_id TEXT, event_id TEXT, uid TEXT, icon TEXT, ts INTEGER", {}},
        };
    }();
    return list;
}

QStringList columnNames(const Table& table) {
    QStringList names;
    const QStringList columns = table.columns.split(QStringLiteral(", "));
    for (const QString& column : columns) names << column.section(QLatin1Char(' '), 0, 0);
    return names;
}

bool run(const Db::Database& db, const QString& sql, const QVariantList& values = {}) {
    Db::Query q(db);
    if (!q.prepare(sql)) return false;
    for (const QVariant& value : values) q.addBindValue(value);
    return q.exec();
}

Db::Database openLive(const QString& dbPath, bool writable) {
    if (!QFileInfo::exists(dbPath)) return {};
    Db::Database db = Db::Database::open(dbPath, Db::OpenMode::ReadWrite);
    if (db.isOpen() && !writable) run(db, QStringLiteral("PRAGMA query_only = ON;"));
    return db;
}

Db::Database createSegment(const QString& path, const QSet<QString>& hidden) {
    QFile::remove(path);
    Db::Database db = Db::Database::open(path, Db::OpenMode::ReadWriteCreate);
    if (!db.isOpen()) return {};
    bool ok = run(db, QStringLiteral("PRAGMA synchronous = OFF;"))
        && run(db, QStringLiteral("PRAGMA secure_delete = ON;"))
        && run(db, QStringLiteral("PRAGMA trusted_schema = OFF;"))
        && run(db, QStringLiteral("PRAGMA cell_size_check = ON;"))
        && run(db, QStringLiteral("PRAGMA user_version = %1;").arg(kFormatVersion));
    for (const Table& table : tables()) {
        ok = ok && run(db, QStringLiteral("CREATE TABLE %1 (%2, PRIMARY KEY (%3));")
                               .arg(table.name, table.columns, table.key.join(QStringLiteral(", "))));
    }
    ok = ok && run(db, QStringLiteral("CREATE TEMP TABLE hidden (id TEXT PRIMARY KEY);"));
    for (const QString& id : hidden) ok = ok && run(db, QStringLiteral("INSERT INTO temp.hidden VALUES (?);"), {id});
    return ok ? std::move(db) : Db::Database();
}

QString visible(const QString& column) {
    return QStringLiteral("coalesce(%1, '') NOT IN (SELECT id FROM temp.hidden)").arg(column);
}

bool attach(const Db::Database& db, const QString& path, const QString& alias) {
    return run(db, QStringLiteral("ATTACH DATABASE ? AS %1;").arg(alias), {path});
}

bool scalar(const Db::Database& db, const QString& sql, const QVariantList& values, QVariant* out) {
    Db::Query q(db);
    if (!q.prepare(sql)) return false;
    for (const QVariant& value : values) q.addBindValue(value);
    if (!q.exec()) return false;
    *out = q.next() ? q.value(0) : QVariant();
    return q.lastErrorText().isEmpty();
}

QJsonObject withoutQuote(QJsonObject raw) {
    raw.remove(QLatin1String("quote"));
    QJsonObject record = raw.value(QLatin1String("_zaloPcRecord")).toObject();
    if (record.contains(QLatin1String("quote"))) {
        record.remove(QLatin1String("quote"));
        raw.insert(QStringLiteral("_zaloPcRecord"), record);
    }
    return raw;
}

QVariant packed(const QJsonObject& raw) {
    const QByteArray bytes = ZaloOfflineStore::encodeRaw(raw);
    return bytes.isEmpty() ? QVariant() : QVariant(bytes);
}

bool applyRecalls(const Db::Database& db, const QString& source) {
    const QString match = QStringLiteral(
        "t.conv_id = messages.conv_id AND t.msg_id = messages.id AND t.actor = messages.sender_id");
    if (!run(db, QStringLiteral("DELETE FROM main.messages WHERE EXISTS (SELECT 1 FROM %1.message_tombstones t "
                                "WHERE %2 AND t.kind = 'remove');").arg(source, match))
        || !run(db, QStringLiteral(
                        "UPDATE main.messages SET is_recalled = 1, message_type = 'text', text = (SELECT t.text FROM "
                        "%1.message_tombstones t WHERE %2) WHERE coalesce(is_recalled, 0) = 0 AND EXISTS "
                        "(SELECT 1 FROM %1.message_tombstones t WHERE %2 AND t.kind IN ('undo', 'delete'));")
                        .arg(source, match))) {
        return false;
    }

    struct Fix {
        qint64 rowid;
        QVariant raw;
        QString text;
    };
    const auto collect = [&db](const QString& sql, auto&& add) {
        Db::Query q(db);
        if (!q.exec(sql)) return false;
        while (q.next()) add(q);
        return q.lastErrorText().isEmpty();
    };

    QVector<Fix> recalled;
    if (!collect(QStringLiteral("SELECT rowid, raw FROM main.messages WHERE is_recalled = 1;"), [&](const Db::Query& q) {
            recalled.append({q.int64At(0), packed(ZaloOfflineStore::recalledRaw(ZaloOfflineStore::decodeRaw(q.value(1)))), {}});
        })) {
        return false;
    }
    for (const Fix& fix : std::as_const(recalled)) {
        if (!run(db, QStringLiteral("UPDATE main.messages SET media_url = '', href = '', file_size = 0, reaction = '', "
                                    "raw = ? WHERE rowid = ?;"), {fix.raw, fix.rowid})) {
            return false;
        }
    }

    const QString quoting = QStringLiteral(
        "SELECT m.rowid, m.raw, %2 FROM main.messages m JOIN %1.%3 AND m.quote_msg_id NOT IN ('', '0')%4;");
    const QStringList queries{
        quoting.arg(source, "r.text", "messages r ON r.id = m.quote_msg_id AND r.conv_id = m.conv_id",
                    " AND r.is_recalled = 1"),
        quoting.arg(source, "r.text",
                    "messages r ON r.conv_id = m.conv_id AND r.cli_msg_id = m.quote_msg_id AND r.cli_msg_id <> ''",
                    " AND r.is_recalled = 1"),
        quoting.arg(source, "t.text", "message_tombstones t ON t.conv_id = m.conv_id AND t.msg_id = m.quote_msg_id", "")};
    for (const QString& sql : queries) {
        QVector<Fix> quotes;
        if (!collect(sql, [&](const Db::Query& q) {
                quotes.append({q.int64At(0), packed(withoutQuote(ZaloOfflineStore::decodeRaw(q.value(1)))), q.textAt(2)});
            })) {
            return false;
        }
        for (const Fix& fix : std::as_const(quotes)) {
            if (!run(db, QStringLiteral("UPDATE main.messages SET quote_text = ?, raw = ? WHERE rowid = ?;"),
                     {fix.text, fix.raw, fix.rowid})) {
                return false;
            }
        }
    }
    return true;
}

template <typename Copy>
ExportResult exportFrom(const QString& dbPath, const QString& ownerUid, const QSet<QString>& hidden, const QString& destPath,
                        const QString& mark, Copy&& copy) {
    ExportResult result;
    if (!QFileInfo::exists(dbPath)) {
        result.error = QStringLiteral("database missing");
        return result;
    }
    Db::Database out = createSegment(destPath, hidden);
    if (!out.isOpen() || !attach(out, dbPath, QStringLiteral("src"))) {
        result.error = out.isOpen() ? out.lastErrorText() : QStringLiteral("cannot create segment");
        return result;
    }
    if (!out.transaction()) {
        result.error = out.lastErrorText();
        return result;
    }
    QVariant epoch;
    Db::Query tracked(out);
    tracked.prepare(QStringLiteral(
        "SELECT e.value FROM src.meta o, src.meta b, src.meta e WHERE o.key = 'owner_uid' AND b.key = 'backup_owner' "
        "AND e.key = 'backup_epoch' AND o.value = ?1 AND b.value = ?1;"));
    tracked.bindText(1, ownerUid);
    if (!tracked.exec() || !tracked.next()) {
        result.error = QStringLiteral("backup tracking is not enabled for this account");
        return result;
    }
    result.epoch = tracked.textAt(0);
    tracked.finish();
    Db::Query dirty(out);
    dirty.prepare(QStringLiteral("SELECT gen, removed FROM src.backup_dirty WHERE month = ?1;"));
    dirty.bindText(1, mark);
    if (!dirty.exec()) {
        result.error = dirty.lastErrorText();
        return result;
    }
    if (dirty.next()) {
        result.gen = dirty.int64At(0);
        result.removed = static_cast<int>(dirty.int64At(1));
    }
    dirty.finish();
    if (!copy(out, result) || !out.commit()) {
        result.error = out.lastErrorText();
        return result;
    }
    result.ok = true;
    return result;
}

bool copyRows(const Db::Database& db, const QString& table, const QString& select, const QVariantList& values, int* count) {
    for (const Table& spec : tables()) {
        if (spec.name != table) continue;
        const QString columns = columnNames(spec).join(QStringLiteral(", "));
        Db::Query q(db);
        if (!q.prepare(QStringLiteral("INSERT INTO main.%1 (%2) SELECT %3").arg(table, columns, select))) return false;
        for (const QVariant& value : values) q.addBindValue(value);
        if (!q.exec()) return false;
        if (count) *count = q.numRowsAffected();
        return true;
    }
    return false;
}

QString allColumns(const QString& table) {
    for (const Table& spec : tables()) {
        if (spec.name == table) return columnNames(spec).join(QStringLiteral(", "));
    }
    return {};
}

bool mergeSegment(const Db::Database& db) {
    QVariant value;
    if (!scalar(db, QStringLiteral("PRAGMA seg.quick_check;"), {}, &value) || value.toString() != QLatin1String("ok"))
        return false;
    if (!scalar(db, QStringLiteral("PRAGMA seg.user_version;"), {}, &value) || value.toInt() != kFormatVersion) return false;
    for (const Table& table : tables()) {
        if (table.name == QLatin1String("reactions") || table.name == QLatin1String("unread_reactions")) continue;
        if (!scalar(db, QStringLiteral("SELECT count(*) FROM seg.sqlite_master WHERE name = ? AND type = 'table' "
                                       "AND sql NOT LIKE 'CREATE VIRTUAL%';"), {table.name}, &value)
            || value.toInt() != 1) {
            return false;
        }
        QSet<QString> present;
        Db::Query info(db);
        if (!info.exec(QStringLiteral("PRAGMA seg.table_info(%1);").arg(table.name))) return false;
        while (info.next()) present.insert(info.textAt(1));

        const QStringList names = columnNames(table);
        QStringList selected;
        QStringList updates;
        for (const QString& name : names) {
            selected << (present.contains(name) ? name : QStringLiteral("NULL"));
            if (!table.key.contains(name)) updates << QStringLiteral("%1 = excluded.%1").arg(name);
        }
        QStringList filters;
        for (const QString& key : table.key) filters << key + QStringLiteral(" IS NOT NULL");
        if (names.contains(QStringLiteral("conv_id"))) filters << visible(QStringLiteral("conv_id"));
        if (table.name == QLatin1String("conversations") || table.name == QLatin1String("profiles"))
            filters << visible(QStringLiteral("id"));
        const QString conflict = table.prefer.isEmpty()
            ? QStringLiteral("DO NOTHING")
            : QStringLiteral("DO UPDATE SET %1 WHERE %2").arg(updates.join(QStringLiteral(", ")), table.prefer);
        if (!run(db, QStringLiteral("INSERT INTO main.%1 (%2) SELECT %3 FROM seg.%1 WHERE %4 ON CONFLICT(%5) %6;")
                         .arg(table.name, names.join(QStringLiteral(", ")), selected.join(QStringLiteral(", ")),
                              filters.join(QStringLiteral(" AND ")), table.key.join(QStringLiteral(", ")), conflict))) {
            return false;
        }
    }
    return true;
}

}

QVector<DirtyMark> dirtyMarks(const QString& dbPath) {
    QVector<DirtyMark> marks;
    const Db::Database db = openLive(dbPath, false);
    if (!db.isOpen()) return marks;
    Db::Query q(db);
    if (!q.exec(QStringLiteral("SELECT month, gen, urgent, removed FROM backup_dirty ORDER BY month;"))) return marks;
    while (q.next()) marks.append({q.textAt(0), q.int64At(1), q.int64At(2) != 0, static_cast<int>(q.int64At(3))});
    return marks;
}

ExportResult exportMonth(const QString& dbPath, const QString& ownerUid, const QString& month, const QSet<QString>& hidden,
                         const QString& destPath) {
    static const QRegularExpression shape(QStringLiteral("^\\d{4}-\\d{2}$"));
    if (!shape.match(month).hasMatch()) {
        ExportResult result;
        result.error = QStringLiteral("not a month");
        return result;
    }
    return exportFrom(dbPath, ownerUid, hidden, destPath, month, [&month](const Db::Database& db, ExportResult& result) {
        const QDate first(month.left(4).toInt(), month.mid(5).toInt(), 1);
        QString inMonth;
        QVariantList values;
        if (first.isValid() && first.year() >= 2000) {
            inMonth = QStringLiteral("ts >= ? AND ts < ?");
            values = {first.startOfDay(QTimeZone::UTC).toMSecsSinceEpoch(),
                      first.addMonths(1).startOfDay(QTimeZone::UTC).toMSecsSinceEpoch()};
        } else {
            inMonth = ZaloOfflineStore::backupMonthSql(QStringLiteral("ts")) + QStringLiteral(" = ?");
            values = {month};
        }
        const QString from = QStringLiteral(" FROM src.messages WHERE ") + inMonth + QStringLiteral(" AND ")
            + visible(QStringLiteral("conv_id"));
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        QVariant expired;
        if (!copyRows(db, QStringLiteral("messages"),
                      allColumns(QStringLiteral("messages")) + from
                          + QStringLiteral(" AND (coalesce(expire_on, 0) <= 0 OR expire_on > ?)"),
                      values + QVariantList{now}, nullptr)
            || !scalar(db, QStringLiteral("SELECT count(*)") + from + QStringLiteral(" AND expire_on > 0 AND expire_on <= ?"),
                       values + QVariantList{now}, &expired)
            || !copyRows(db, QStringLiteral("reaction_events"),
                         allColumns(QStringLiteral("reaction_events"))
                             + QStringLiteral(" FROM src.reaction_events WHERE msg_id IN (SELECT id FROM main.messages)"),
                         {}, &result.reactions)
            || !applyRecalls(db, QStringLiteral("src"))) {
            return false;
        }
        result.expired = expired.toInt();
        QVariant messages;
        if (!scalar(db, QStringLiteral("SELECT count(*) FROM main.messages;"), {}, &messages)) return false;
        result.messages = messages.toInt();
        return true;
    });
}

ExportResult exportAux(const QString& dbPath, const QString& ownerUid, const QSet<QString>& hidden, const QString& destPath) {
    return exportFrom(dbPath, ownerUid, hidden, destPath, QLatin1String(ZaloOfflineStore::kBackupAuxMonth),
                      [](const Db::Database& db, ExportResult& result) {
        QString conversations = allColumns(QStringLiteral("conversations"));
        conversations.replace(QStringLiteral("last_message"), QStringLiteral("''"));
        conversations.replace(QStringLiteral("sender_prefix"), QStringLiteral("''"));
        const auto copy = [&db](const QString& table, const QString& columns, const QString& chat, int* count) {
            return copyRows(db, table, columns + QStringLiteral(" FROM src.") + table + QStringLiteral(" WHERE ") + visible(chat),
                            {}, count);
        };
        return copy(QStringLiteral("conversations"), conversations, QStringLiteral("id"), &result.conversations)
            && copy(QStringLiteral("profiles"), allColumns(QStringLiteral("profiles")), QStringLiteral("id"), &result.profiles)
            && copy(QStringLiteral("read_points"), allColumns(QStringLiteral("read_points")), QStringLiteral("conv_id"),
                    &result.readPoints)
            && copy(QStringLiteral("message_tombstones"), allColumns(QStringLiteral("message_tombstones")),
                    QStringLiteral("conv_id"), &result.tombstones);
    });
}

AssembleResult assemble(const QStringList& segments, const QSet<QString>& hidden, const QString& destPath) {
    AssembleResult result;
    Db::Database out = createSegment(destPath, hidden);
    if (!out.isOpen()
        || !run(out, QStringLiteral("CREATE INDEX idx_messages_conv_cli ON messages(conv_id, cli_msg_id) "
                                    "WHERE cli_msg_id <> '';"))) {
        result.error = QStringLiteral("cannot create the assembled database");
        return result;
    }
    for (qsizetype i = 0; i < segments.size(); ++i) {
        const bool attached = QFileInfo::exists(segments[i]) && attach(out, segments[i], QStringLiteral("seg"));
        bool ok = attached && out.transaction();
        if (ok) {
            ok = mergeSegment(out) && out.commit();
            if (!ok) out.rollback();
        }
        if (attached) ok = run(out, QStringLiteral("DETACH DATABASE seg;")) && ok;
        if (!ok) {
            result.error = QStringLiteral("segment %1 was rejected").arg(i);
            return result;
        }
    }
    QVariant messages;
    if (!out.transaction() || !applyRecalls(out, QStringLiteral("main"))
        || !run(out, QStringLiteral("DELETE FROM messages WHERE expire_on > 0 AND expire_on <= ?;"),
                {QDateTime::currentMSecsSinceEpoch()})
        || !run(out, QStringLiteral("DELETE FROM reaction_events WHERE msg_id NOT IN (SELECT id FROM messages);"))
        || !scalar(out, QStringLiteral("SELECT count(*) FROM messages;"), {}, &messages) || !out.commit()) {
        result.error = out.lastErrorText();
        return result;
    }
    result.messages = messages.toInt();
    result.ok = true;
    return result;
}

bool clearDirty(const QString& dbPath, const QString& month, qint64 gen, int removed) {
    const Db::Database db = openLive(dbPath, true);
    if (!db.isOpen() || gen <= 0) return false;
    Db::Query q(db);
    q.prepare(QStringLiteral("DELETE FROM backup_dirty WHERE month = ?1 AND gen = ?2;"));
    q.bindText(1, month);
    q.bindInt64(2, gen);
    if (!q.exec()) return false;
    if (q.numRowsAffected() > 0) return true;
    run(db, QStringLiteral("UPDATE backup_dirty SET removed = max(removed - ?, 0) WHERE month = ?;"), {removed, month});
    return false;
}

bool markThreads(const QString& dbPath, const QSet<QString>& convIds, bool nowHidden) {
    Db::Database db = openLive(dbPath, true);
    if (!db.isOpen() || !run(db, QStringLiteral("CREATE TEMP TABLE changed (id TEXT PRIMARY KEY);"))) return false;
    for (const QString& id : convIds) {
        if (!run(db, QStringLiteral("INSERT INTO temp.changed VALUES (?);"), {id})) return false;
    }
    if (!run(db, QStringLiteral("BEGIN IMMEDIATE;"))) return false;
    const QString upsert = QStringLiteral(
        " ON CONFLICT(month) DO UPDATE SET gen = gen + 1, removed = removed + excluded.removed;");
    const QString tracked = QStringLiteral("EXISTS (SELECT 1 FROM meta WHERE key = 'backup_owner')");
    const bool ok = run(db, QStringLiteral("INSERT INTO backup_dirty (month, gen, urgent, removed) SELECT %1, "
                                           "(random() & 1099511627775) + 1, 0, %2 FROM messages "
                                           "WHERE conv_id IN (SELECT id FROM temp.changed) AND %3 GROUP BY 1")
                                .arg(ZaloOfflineStore::backupMonthSql(QStringLiteral("ts")),
                                     nowHidden ? QStringLiteral("count(*)") : QStringLiteral("0"), tracked)
                                + upsert)
        && run(db, QStringLiteral("INSERT INTO backup_dirty (month, gen, urgent, removed) SELECT '%1', "
                                  "(random() & 1099511627775) + 1, 0, 0 WHERE %2")
                       .arg(QLatin1String(ZaloOfflineStore::kBackupAuxMonth), tracked)
                       + upsert)
        && db.commit();
    if (!ok) db.rollback();
    return ok;
}

bool addTombstones(const QString& dbPath, const QString& ownerUid, const QJsonArray& rows) {
    Db::Database db = openLive(dbPath, true);
    if (!db.isOpen() || !run(db, QStringLiteral("BEGIN IMMEDIATE;"))) return false;
    bool ok = true;
    for (const QJsonValue& value : rows) {
        const QJsonArray row = value.toArray();
        ok = ok && run(db, QStringLiteral("INSERT OR IGNORE INTO message_tombstones (conv_id, msg_id, kind, actor, text, ts) "
                                          "SELECT ?, ?, ?, ?, ?, ? WHERE EXISTS "
                                          "(SELECT 1 FROM meta WHERE key = 'owner_uid' AND value = ?);"),
                       {row.at(0).toString(), row.at(1).toString(), row.at(2).toString(), row.at(3).toString(),
                        row.at(4).toString(), row.at(5).toInteger(), ownerUid});
    }
    if (ok && db.commit()) return true;
    db.rollback();
    return false;
}

QStringList deletedChats(const QString& dbPath) {
    QStringList ids;
    const Db::Database db = openLive(dbPath, false);
    if (!db.isOpen()) return ids;
    Db::Query q(db);
    if (!q.exec(QStringLiteral("SELECT conv_id FROM backup_deleted_chats;"))) return ids;
    while (q.next()) ids << q.textAt(0);
    return ids;
}

bool forgetDeletedChats(const QString& dbPath, const QStringList& convIds) {
    const Db::Database db = openLive(dbPath, true);
    if (!db.isOpen()) return false;
    for (const QString& id : convIds) {
        if (!run(db, QStringLiteral("DELETE FROM backup_deleted_chats WHERE conv_id = ?;"), {id})) return false;
    }
    return true;
}

}
