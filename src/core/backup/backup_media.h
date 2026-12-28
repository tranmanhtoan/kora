#pragma once

#include "backup_objects.h"

#include <QHash>
#include <QVector>

namespace Zalos::Core::Backup {

struct MediaFile {
    QString hash;
    QString path;
    qint64 size{0};
};

struct MediaPlan {
    QVector<MediaFile> uploads;
    int skipped{0};
};

struct MediaMessage {
    QString convId;
    QString msgId;
    QString cliMsgId;
    QString kind;
    QString fileName;
    qint64 ts{0};
};

QByteArray encodeMediaList(const QSet<QString>& hashes);
std::optional<QSet<QString>> parseMediaList(const QByteArray& json);

QVector<MediaFile> archivedMedia(const QString& indexPath, const QString& directory);
MediaPlan planUploads(const QVector<MediaFile>& files, const QSet<QString>& wanted, qint64 maxBytes);
QSet<QString> deletableMedia(const QSet<QString>& released, const QSet<QString>& usedHere,
                             const std::optional<QSet<QString>>& listedElsewhere);
QSet<QString> localMediaHashes(const QString& dbPath, const QSet<QString>& hidden);
QHash<QString, MediaMessage> messagesWithMedia(const QString& dbPath, const QString& indexPath,
                                               const QStringList& urls);

Status readMediaList(const Vault& vault, const QString& machine, const MediaList& list,
                     std::optional<QSet<QString>>* hashes);
Status sweepMedia(const Vault& vault, const QString& machine, const QSet<QString>& released, QSet<QString>* settled);

}
