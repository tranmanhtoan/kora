#pragma once

#include "cloud_store.h"

#include <QHash>
#include <QJsonObject>
#include <QVector>

class QFile;

namespace Zalos::Core::Backup {

class DriveStore : public CloudStore {
public:
    DriveStore(std::shared_ptr<CloudSession> session, QByteArray proxy, QString account,
               std::function<bool()> cancelled = {});

    StoreResult get(const QString& name, const QString& destPath) override;
    StoreResult remove(const QString& name) override;
    StoreResult list(const QString& prefix, QStringList* names) override;
    StoreResult accountName(QString* name);

protected:
    StoreResult upload(const QString& name, const QString& sourcePath, bool createOnly) override;
    StoreResult serverFailure(const WebResponse& response) const override;

private:
    struct File {
        QString id;
        QString name;
        QString created;
    };

    StoreResult query(const QString& filter, QVector<File>* files);
    StoreResult findFolder(const QString& parent, const QString& name, bool create, QString* id);
    StoreResult accountFolder(bool create, QString* id);
    StoreResult lookup(const QString& name, QStringList* ids);
    StoreResult generateId(QString* id);
    StoreResult sendContent(const QByteArray& method, const QByteArray& path, const QJsonObject& metadata, QFile& data);
    StoreResult removeId(const QString& id);

    QString m_account;
    QString m_folder;
    QHash<QString, QStringList> m_ids;
};

}
