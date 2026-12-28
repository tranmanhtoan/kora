#pragma once

#include "segment.h"

#include <QByteArray>
#include <QHash>
#include <QMap>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

#include <optional>

namespace Zalos::Core::Backup {

struct ObjectRef {
    QString object;
    int rows{0};
    int expired{0};
    qint64 gen{0};
    QString epoch;
};

struct MonthEntry {
    std::optional<ObjectRef> current;
    QVector<ObjectRef> bases;
};

struct MediaList {
    QString object;
    QString digest;
};

inline constexpr int kManifestVersion = 2;

struct Manifest {
    QString machine;
    qint64 seq{0};
    QString nonce;
    qint64 time{0};
    QMap<QString, MonthEntry> months;
    std::optional<MediaList> media;
    int version{kManifestVersion};
};

enum class ManifestParse { Ok, Invalid, Newer };

QByteArray encodeManifest(const Manifest& manifest);
ManifestParse parseManifest(const QByteArray& json, Manifest* manifest);

QString machinePrefix(const QString& machine);
QString manifestName(const QString& machine);
QString machineOfManifest(const QString& name);
QSet<QString> objectsOf(const Manifest& manifest);

struct WriterMarks {
    qint64 lastSeq{0};
    QString lastNonce;
    qint64 pendingSeq{0};
    QString pendingNonce;
};

bool writtenByThisMachine(const std::optional<Manifest>& remote, const WriterMarks& writer);
bool demoteCurrent(MonthEntry& entry);
bool demoteOtherEpochs(Manifest& manifest, const QString& epoch);
QStringList monthsToExport(const Manifest& manifest, const QVector<DirtyMark>& marks, const QStringList& localMonths,
                           const QSet<QString>& held);
bool lostTooMuch(const ObjectRef& before, int rows, int removed, int expired);
QStringList garbage(const QStringList& listing, const Manifest& manifest, const QSet<QString>& journal);

struct Schedule {
    static constexpr qint64 kQuietMs = 5 * 60 * 1000;
    static constexpr qint64 kMaxWaitMs = 30 * 60 * 1000;
    static constexpr qint64 kUrgentMs = 60 * 1000;

    QHash<QString, qint64> seen;
    qint64 firstChange{0};
    qint64 lastChange{0};
    qint64 urgentSince{0};

    void observe(const QVector<DirtyMark>& marks, qint64 now);
    void finished(const QVector<DirtyMark>& marksAtStart);
    qint64 dueAt() const;
};

qint64 backoffMs(int failures);

}
