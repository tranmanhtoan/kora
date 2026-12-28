#pragma once

#include "cloud_store.h"

namespace Zalos::Core::Backup {

class OneDriveStore : public CloudStore {
public:
    OneDriveStore(std::shared_ptr<CloudSession> session, QByteArray proxy, QString account,
                  std::function<bool()> cancelled = {});

    StoreResult get(const QString& name, const QString& destPath) override;
    StoreResult remove(const QString& name) override;
    StoreResult list(const QString& prefix, QStringList* names) override;
    StoreResult driveType(QString* type);

protected:
    StoreResult upload(const QString& name, const QString& sourcePath, bool createOnly) override;
    StoreResult serverFailure(const WebResponse& response) const override;

private:
    QByteArray item(const QString& name) const;
    StoreResult createFolder();

    QString m_account;
};

}
