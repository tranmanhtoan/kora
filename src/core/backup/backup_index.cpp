#include "backup_index.h"

#include "backup_state.h"
#include "segment.h"
#include "../offline/media_archive.h"

#include <QFile>
#include <QFileInfo>
#include <QVariant>

namespace Zalos::Core::Backup {

namespace {

bool run(const Db::Database& db, const QString& sql, const QVariantList& values = {}) {
    Db::Query q(db);
    if (!q.prepare(sql)) return false;
    for (const QVariant& value : values) q.addBindValue(value);
    return q.exec();
}

class Attached {
public:
    Attached(const Db::Database& db, const QString& path, const QString& alias)
        : m_db(db), m_alias(alias), m_ok(!path.isEmpty() && run(db, QStringLiteral("ATTACH DATABASE ? AS %1;").arg(alias), {path})) {}
    ~Attached() {
        if (m_ok) run(m_db, QStringLiteral("DETACH DATABASE %1;").arg(m_alias));
    }
    Attached(const Attached&) = delete;
    Attached& operator=(const Attached&) = delete;
    explicit operator bool() const { return m_ok; }

private:
    const Db::Database& m_db;
    QString m_alias;
    bool m_ok;
};

QSet<QString> firstColumn(Db::Query& q) {
    QSet<QString> out;
    if (!q.exec()) return out;
    while (q.next()) out.insert(q.textAt(0));
    return out;
}

bool fillExcluded(const Db::Database& db, const QSet<QString>& excluded) {
    if (!run(db, QStringLiteral("DELETE FROM temp.excluded;"))) return false;
    for (const QString& id : excluded) {
        if (!run(db, QStringLiteral("INSERT INTO temp.excluded VALUES (?);"), {id})) return false;
    }
    return true;
}

bool forEach(const Db::Database& db, const QString& sql, const QSet<QString>& hashes, const QVariantList& first = {}) {
    if (hashes.isEmpty()) return true;
    if (!db.isOpen() || !run(db, QStringLiteral("SAVEPOINT each;"))) return false;
    bool ok = true;
    for (const QString& hash : hashes) ok = ok && run(db, sql, first + QVariantList{hash});
    if (!ok) run(db, QStringLiteral("ROLLBACK TO each;"));
    return run(db, QStringLiteral("RELEASE each;")) && ok;
}

const QString kQuoteByCli = QStringLiteral(
    "FROM seg.message_tombstones t JOIN main.clis c ON c.conv = t.conv_id AND c.msg = t.msg_id "
    "JOIN main.refs r ON r.conv = c.conv AND r.msg = c.cli");

}

BackupIndex::BackupIndex(const QString& path) {
    if (!makePrivateDir(QFileInfo(path).path())) return;
    m_db = Db::Database::open(path, Db::OpenMode::ReadWriteCreate);
    if (!m_db.isOpen()) return;
    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    if (!m_db.execScript(QStringLiteral(
            "PRAGMA secure_delete = ON;"
            "CREATE TABLE IF NOT EXISTS objects (name TEXT PRIMARY KEY, expire INTEGER);"
            "CREATE TABLE IF NOT EXISTS refs (object TEXT, conv TEXT, msg TEXT, own INTEGER, PRIMARY KEY (conv, msg, object)) WITHOUT ROWID;"
            "CREATE INDEX IF NOT EXISTS refs_object ON refs(object);"
            "CREATE TABLE IF NOT EXISTS clis (object TEXT, conv TEXT, msg TEXT, cli TEXT);"
            "CREATE INDEX IF NOT EXISTS clis_msg ON clis(conv, msg);"
            "CREATE INDEX IF NOT EXISTS clis_object ON clis(object);"
            "CREATE TABLE IF NOT EXISTS applied (object TEXT, conv TEXT, msg TEXT, kind TEXT, "
            "PRIMARY KEY (object, conv, msg, kind)) WITHOUT ROWID;"
            "CREATE TABLE IF NOT EXISTS media_refs (conv TEXT, msg TEXT, hash TEXT, cli TEXT, sender TEXT, expire INTEGER, "
            "PRIMARY KEY (conv, msg, hash)) WITHOUT ROWID;"
            "CREATE INDEX IF NOT EXISTS media_refs_hash ON media_refs(hash);"
            "CREATE TABLE IF NOT EXISTS media_released (hash TEXT PRIMARY KEY, tried INTEGER NOT NULL DEFAULT 0);"
            "CREATE TABLE IF NOT EXISTS media_present (hash TEXT PRIMARY KEY);"
            "CREATE TEMP TABLE excluded (id TEXT PRIMARY KEY);"
            "CREATE TEMP TABLE recalled (conv TEXT, msg TEXT, PRIMARY KEY (conv, msg)) WITHOUT ROWID;"))) {
        m_db.close();
        return;
    }
    Db::Query version(m_db);
    if (!version.exec(QStringLiteral("PRAGMA user_version;")) || !version.next()) {
        m_db.close();
        return;
    }
    const bool withoutMedia = version.int64At(0) < 1;
    version.finish();
    if (withoutMedia
        && !m_db.execScript(QStringLiteral("DELETE FROM objects; DELETE FROM refs; DELETE FROM clis; DELETE FROM applied;"
                                           "PRAGMA user_version = 1;"))) {
        m_db.close();
    }
}

bool BackupIndex::contains(const QString& object) const {
    Db::Query q(m_db);
    q.prepare(QStringLiteral("SELECT 1 FROM objects WHERE name = ?1;"));
    q.bindText(1, object);
    return q.exec() && q.next();
}

bool BackupIndex::add(const QString& object, const QString& segmentPath, const QString& tombstonesPath) {
    const Attached content(m_db, segmentPath, QStringLiteral("content"));
    const Attached tombstones(m_db, tombstonesPath, QStringLiteral("seg"));
    if (!content || !m_db.transaction()) return false;
    bool ok = run(m_db, QStringLiteral("INSERT OR REPLACE INTO objects SELECT ?, coalesce(min(expire_on), 0) "
                                       "FROM content.messages WHERE expire_on > 0;"), {object});
    for (const char* table : {"refs", "clis", "applied"}) {
        ok = ok && run(m_db, QStringLiteral("DELETE FROM main.%1 WHERE object = ?;").arg(QLatin1String(table)), {object});
    }
    for (const char* select : {"conv_id, id, 1 FROM content.messages",
                               "conv_id, quote_msg_id, 0 FROM content.messages WHERE quote_msg_id NOT IN ('', '0')",
                               "id, '', 0 FROM content.conversations", "id, '', 0 FROM content.profiles",
                               "conv_id, '', 0 FROM content.read_points", "conv_id, '', 0 FROM content.message_tombstones"}) {
        ok = ok && run(m_db, QStringLiteral("INSERT OR IGNORE INTO refs (object, conv, msg, own) SELECT ?, %1;")
                                 .arg(QLatin1String(select)), {object});
    }
    ok = ok && run(m_db, QStringLiteral("INSERT INTO clis SELECT ?, conv_id, id, cli_msg_id FROM content.messages "
                                        "WHERE cli_msg_id <> '';"), {object});
    if (tombstones) {
        const QString columns = QStringLiteral("INSERT OR IGNORE INTO applied SELECT r.object, t.conv_id, t.msg_id, t.kind ");
        ok = ok
            && run(m_db, columns + QStringLiteral("FROM seg.message_tombstones t JOIN main.refs r ON r.conv = t.conv_id "
                                                  "AND r.msg = t.msg_id WHERE r.object = ?;"), {object})
            && run(m_db, columns + kQuoteByCli + QStringLiteral(" WHERE r.object = ?;"), {object});
    }
    ok = ok && addMedia();
    if (ok && m_db.commit()) return true;
    m_db.rollback();
    return false;
}

bool BackupIndex::addMedia() {
    Db::Query read(m_db);
    Db::Query insert(m_db);
    if (!read.exec(QStringLiteral(
            "SELECT conv_id, id, coalesce(cli_msg_id, ''), coalesce(sender_id, ''), coalesce(expire_on, 0), "
            "coalesce(media_url, ''), coalesce(href, '') FROM content.messages "
            "WHERE message_type IN ('image', 'video', 'voice', 'file') AND coalesce(is_recalled, 0) = 0;"))
        || !insert.prepare(QStringLiteral(
            "INSERT OR REPLACE INTO media_refs (conv, msg, hash, cli, sender, expire) VALUES (?1, ?2, ?3, ?4, ?5, ?6);")))
        return false;
    while (read.next()) {
        for (const QString& url : {read.textAt(5), read.textAt(6)}) {
            if (!url.startsWith(QLatin1String("http"))) continue;
            insert.bindText(1, read.textAt(0));
            insert.bindText(2, read.textAt(1));
            insert.bindText(3, Offline::MediaArchive::urlHashOf(url));
            insert.bindText(4, read.textAt(2));
            insert.bindText(5, read.textAt(3));
            insert.bindInt64(6, read.int64At(4));
            if (!insert.exec()) return false;
        }
    }
    return read.lastErrorText().isEmpty()
        && run(m_db, QStringLiteral("INSERT OR IGNORE INTO temp.recalled SELECT conv_id, id FROM content.messages "
                                    "WHERE is_recalled = 1;"));
}

bool BackupIndex::releaseMedia(const QString& tombstonesPath, const QSet<QString>& excluded, qint64 now) {
    const Attached tombstones(m_db, tombstonesPath, QStringLiteral("seg"));
    if (!tombstones || !fillExcluded(m_db, excluded) || !m_db.transaction()) return false;
    const bool ok = run(m_db, QStringLiteral("CREATE TEMP TABLE gone (conv TEXT, msg TEXT, hash TEXT, cli TEXT, sender TEXT);"))
        && run(m_db, QStringLiteral(
                   "INSERT INTO temp.gone SELECT conv, msg, hash, cli, sender FROM main.media_refs r "
                   "WHERE conv IN (SELECT id FROM temp.excluded) OR (expire > 0 AND expire <= ?) "
                   "OR (conv, msg) IN (SELECT conv, msg FROM temp.recalled) "
                   "OR EXISTS (SELECT 1 FROM seg.message_tombstones t WHERE t.conv_id = r.conv AND t.msg_id = r.msg "
                   "AND t.actor = r.sender);"), {now})
        && run(m_db, QStringLiteral(
                   "INSERT INTO temp.gone SELECT r.conv, r.msg, r.hash, r.cli, r.sender FROM temp.gone g "
                   "JOIN main.media_refs r ON r.hash = g.hash AND r.conv = g.conv AND r.cli = g.cli AND r.sender = g.sender "
                   "WHERE g.cli <> '';"))
        && run(m_db, QStringLiteral("DELETE FROM main.media_refs WHERE (conv, msg, hash) IN "
                                    "(SELECT conv, msg, hash FROM temp.gone);"))
        && run(m_db, QStringLiteral("INSERT OR IGNORE INTO main.media_released (hash) SELECT hash FROM temp.gone;"))
        && run(m_db, QStringLiteral("DELETE FROM main.media_released WHERE hash IN (SELECT hash FROM main.media_refs);"))
        && run(m_db, QStringLiteral("DELETE FROM main.media_present WHERE hash IN (SELECT hash FROM main.media_released);"))
        && run(m_db, QStringLiteral("DROP TABLE temp.gone;"));
    if (ok && m_db.commit()) return true;
    m_db.rollback();
    return false;
}

QSet<QString> BackupIndex::mediaHashes() const {
    Db::Query q(m_db);
    q.prepare(QStringLiteral("SELECT DISTINCT hash FROM media_refs;"));
    return firstColumn(q);
}

QSet<QString> BackupIndex::releasedMedia(qint64 triedBefore) const {
    Db::Query q(m_db);
    q.prepare(QStringLiteral("SELECT hash FROM media_released WHERE tried <= ?1 "
                             "AND hash NOT IN (SELECT hash FROM media_refs);"));
    q.bindInt64(1, triedBefore);
    return firstColumn(q);
}

bool BackupIndex::postponeReleased(const QSet<QString>& hashes, qint64 now) {
    return forEach(m_db, QStringLiteral("UPDATE media_released SET tried = ? WHERE hash = ?;"), hashes, {now});
}

bool BackupIndex::forgetReleased(const QSet<QString>& hashes) {
    return forEach(m_db, QStringLiteral("DELETE FROM media_released WHERE hash = ?;"), hashes);
}

QSet<QString> BackupIndex::presentMedia() const {
    Db::Query q(m_db);
    q.prepare(QStringLiteral("SELECT hash FROM media_present;"));
    return firstColumn(q);
}

bool BackupIndex::updatePresent(const QSet<QString>& found, const QSet<QString>& lost) {
    if (!m_db.transaction()) return false;
    if (forEach(m_db, QStringLiteral("INSERT OR IGNORE INTO media_present (hash) VALUES (?);"), found)
        && forEach(m_db, QStringLiteral("DELETE FROM media_present WHERE hash = ?;"), lost) && m_db.commit())
        return true;
    m_db.rollback();
    return false;
}

bool BackupIndex::clearMedia() {
    return run(m_db, QStringLiteral("DELETE FROM media_refs;")) && run(m_db, QStringLiteral("DELETE FROM media_released;"))
        && run(m_db, QStringLiteral("DELETE FROM media_present;"));
}

bool BackupIndex::stale(const QString& tombstonesPath, const QSet<QString>& excluded, qint64 now, QSet<QString>* objects) {
    const Attached tombstones(m_db, tombstonesPath, QStringLiteral("seg"));
    if (!tombstones || !fillExcluded(m_db, excluded)) return false;
    const QString pending = QStringLiteral(
        " WHERE NOT EXISTS (SELECT 1 FROM main.applied a WHERE a.object = r.object AND a.conv = t.conv_id "
        "AND a.msg = t.msg_id AND a.kind = t.kind)");
    Db::Query q(m_db);
    q.prepare(QStringLiteral("SELECT r.object FROM seg.message_tombstones t JOIN main.refs r ON r.conv = t.conv_id "
                             "AND r.msg = t.msg_id")
              + pending + QStringLiteral(" UNION SELECT r.object ") + kQuoteByCli + pending
              + QStringLiteral(" UNION SELECT object FROM main.refs WHERE conv IN (SELECT id FROM temp.excluded) "
                               "UNION SELECT name FROM main.objects WHERE expire > 0 AND expire <= ?1;"));
    q.bindInt64(1, now);
    if (!q.exec()) return false;
    while (q.next()) objects->insert(q.textAt(0));
    return q.lastErrorText().isEmpty();
}

bool BackupIndex::writeQuoteStubs(const QString& tombstonesPath, const QString& basePath, const QString& stubsPath) {
    if (!assemble({}, {}, stubsPath).ok) return false;
    const Attached stubs(m_db, stubsPath, QStringLiteral("stubs"));
    const Attached tombstones(m_db, tombstonesPath, QStringLiteral("seg"));
    const Attached base(m_db, basePath, QStringLiteral("base"));
    return stubs && tombstones && base
        && run(m_db, QStringLiteral(
                   "INSERT OR IGNORE INTO stubs.messages (id, conv_id, cli_msg_id, text, is_recalled, sender_id, ts) "
                   "SELECT t.msg_id, t.conv_id, c.cli, t.text, 1, '', 0 FROM seg.message_tombstones t "
                   "JOIN main.clis c ON c.conv = t.conv_id AND c.msg = t.msg_id "
                   "WHERE EXISTS (SELECT 1 FROM base.messages m WHERE m.conv_id = t.conv_id AND m.quote_msg_id = c.cli) "
                   "AND NOT EXISTS (SELECT 1 FROM base.messages m WHERE m.id = t.msg_id);"));
}

QSet<QString> BackupIndex::objectsWith(const QString& convId) const {
    QSet<QString> objects;
    Db::Query q(m_db);
    q.prepare(QStringLiteral("SELECT DISTINCT object FROM refs WHERE conv = ?1;"));
    q.bindText(1, convId);
    if (!q.exec()) return objects;
    while (q.next()) objects.insert(q.textAt(0));
    return objects;
}

bool BackupIndex::covers(const QString& object, const QString& other) const {
    Db::Query q(m_db);
    q.prepare(QStringLiteral("SELECT 1 FROM refs o WHERE o.object = ?1 AND o.own = 1 AND NOT EXISTS (SELECT 1 FROM refs r "
                             "WHERE r.object = ?2 AND r.own = 1 AND r.conv = o.conv AND r.msg = o.msg) LIMIT 1;"));
    q.bindText(1, other);
    q.bindText(2, object);
    return q.exec() && !q.next() && q.lastErrorText().isEmpty();
}

bool BackupIndex::keepOnly(const QSet<QString>& objects) {
    QSet<QString> gone;
    {
        Db::Query q(m_db);
        if (!q.exec(QStringLiteral("SELECT name FROM objects;"))) return false;
        while (q.next()) {
            if (!objects.contains(q.textAt(0))) gone.insert(q.textAt(0));
        }
    }
    if (gone.isEmpty()) return true;
    if (!m_db.transaction()) return false;
    bool ok = true;
    for (const QString& object : std::as_const(gone)) {
        ok = ok && run(m_db, QStringLiteral("DELETE FROM objects WHERE name = ?;"), {object})
            && run(m_db, QStringLiteral("DELETE FROM refs WHERE object = ?;"), {object})
            && run(m_db, QStringLiteral("DELETE FROM clis WHERE object = ?;"), {object})
            && run(m_db, QStringLiteral("DELETE FROM applied WHERE object = ?;"), {object});
    }
    if (ok && m_db.commit()) return true;
    m_db.rollback();
    return false;
}

int BackupIndex::messageCount() const {
    Db::Query q(m_db);
    return q.exec(QStringLiteral("SELECT count(*) FROM (SELECT DISTINCT conv, msg FROM refs WHERE own = 1);")) && q.next()
               ? static_cast<int>(q.int64At(0))
               : 0;
}

qint64 BackupIndex::nextExpiry() const {
    Db::Query q(m_db);
    return q.exec(QStringLiteral("SELECT coalesce(min(expire), 0) FROM objects WHERE expire > 0;")) && q.next() ? q.int64At(0) : 0;
}

}
