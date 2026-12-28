#pragma once

#include <QJsonArray>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

namespace Zalos::Core::Backup {

struct DirtyMark {
    QString month;
    qint64 gen{0};
    bool urgent{false};
    int removed{0};
};

struct ExportResult {
    bool ok{false};
    QString error;
    QString epoch;
    qint64 gen{0};
    int removed{0};
    int expired{0};
    int messages{0};
    int reactions{0};
    int conversations{0};
    int profiles{0};
    int readPoints{0};
    int tombstones{0};
};

struct AssembleResult {
    bool ok{false};
    QString error;
    int messages{0};
};

QVector<DirtyMark> dirtyMarks(const QString& dbPath);
ExportResult exportMonth(const QString& dbPath, const QString& ownerUid, const QString& month, const QSet<QString>& hidden,
                         const QString& destPath);
ExportResult exportAux(const QString& dbPath, const QString& ownerUid, const QSet<QString>& hidden, const QString& destPath);
AssembleResult assemble(const QStringList& segments, const QSet<QString>& hidden, const QString& destPath);
bool clearDirty(const QString& dbPath, const QString& month, qint64 gen, int removed = 0);
bool markThreads(const QString& dbPath, const QSet<QString>& convIds, bool nowHidden);
QStringList deletedChats(const QString& dbPath);
bool forgetDeletedChats(const QString& dbPath, const QStringList& convIds);
bool addTombstones(const QString& dbPath, const QString& ownerUid, const QJsonArray& rows);

}
