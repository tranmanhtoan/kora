#pragma once

#include <QByteArray>
#include <QMap>
#include <QString>

namespace Zalos::Core::Network::SecretStore {

enum class Status { Ok, Missing, Unavailable };

QMap<QString, QString> attributes(const QString& name);
Status load(const QString& name, int size, QByteArray* secret);
Status store(const QString& name, const QString& label, const QByteArray& secret, bool replace);
Status remove(const QString& name);

}
