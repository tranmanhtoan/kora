#pragma once

#include "backup_plan.h"

#include <QJsonArray>

namespace Zalos::Core::Backup {

inline constexpr QLatin1StringView kStoreS3{"s3"};
inline constexpr QLatin1StringView kStoreFolder{"folder"};
inline constexpr QLatin1StringView kStoreDrive{"drive"};
inline constexpr QLatin1StringView kStoreOneDrive{"onedrive"};

struct StoreSettings {
    QString endpoint;
    QString region;
    QString bucket;
    QString prefix;
    QString accessKey;
    bool pathStyle{true};
    bool allowPlainHttp{false};
    QString kind{kStoreS3};
    QString folder;
    QString account;
    bool recycles{false};
};

struct AccountState {
    bool configured{false};
    StoreSettings store;
    QString machine;
    WriterMarks writer;
    QSet<QString> hidden;
    QSet<QString> purge;
    QSet<QString> keep;
    QSet<QString> damaged;
    qint64 lastSuccess{0};
    qint64 nextExpiry{0};
    int messages{0};
    bool collectPending{false};
    bool mediaPending{false};
    qint64 mediaChecked{0};
};

AccountState loadState(const QString& directory);
bool saveState(const QString& directory, const AccountState& state);
void takeNewMachine(AccountState& state);
QJsonArray keptTombstones(const QString& directory);
bool keepTombstones(const QString& directory, const QJsonArray& rows);
bool dropTombstones(const QString& directory, const QJsonArray& rows);
bool makePrivateDir(const QString& path);
bool emptyPrivateDir(const QString& path);

}
