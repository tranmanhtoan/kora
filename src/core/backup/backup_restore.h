#pragma once

#include "backup_objects.h"

#include <QSet>

namespace Zalos::Core::Backup {

struct RestoreResult {
    Status status;
    QStringList slices;
    int messages{0};
    int damaged{0};
    int machines{0};
    QSet<QString> damagedObjects;
    QSet<QString> intactObjects;
};

inline constexpr int kRestoreSliceRows = 1000;

RestoreResult prepareRestore(const Vault& vault, const QSet<QString>& hidden, const std::function<void(double)>& progress,
                             int sliceRows = kRestoreSliceRows);

}
