#pragma once

#include "../db/sqlite_db.h"

#include <QSet>
#include <QString>

namespace Zalos::Core::Backup {

class BackupIndex {
public:
    explicit BackupIndex(const QString& path);

    bool isOpen() const { return m_db.isOpen(); }
    bool contains(const QString& object) const;
    bool add(const QString& object, const QString& segmentPath, const QString& tombstonesPath);
    bool stale(const QString& tombstonesPath, const QSet<QString>& excluded, qint64 now, QSet<QString>* objects);
    bool writeQuoteStubs(const QString& tombstonesPath, const QString& basePath, const QString& stubsPath);
    QSet<QString> objectsWith(const QString& convId) const;
    bool covers(const QString& object, const QString& other) const;
    bool keepOnly(const QSet<QString>& objects);
    bool releaseMedia(const QString& tombstonesPath, const QSet<QString>& excluded, qint64 now);
    QSet<QString> mediaHashes() const;
    QSet<QString> releasedMedia(qint64 triedBefore) const;
    bool postponeReleased(const QSet<QString>& hashes, qint64 now);
    bool forgetReleased(const QSet<QString>& hashes);
    QSet<QString> presentMedia() const;
    bool updatePresent(const QSet<QString>& found, const QSet<QString>& lost);
    bool clearMedia();
    int messageCount() const;
    qint64 nextExpiry() const;

private:
    bool addMedia();

    Db::Database m_db;
};

}
