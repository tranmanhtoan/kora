#pragma once

#include <QJsonObject>
#include <QJsonValue>
#include <QString>

namespace Zalos::Core::Network::ProtocolDrift {

enum Kind { String = 1, Number = 2, Object = 4, Array = 8 };
inline constexpr int Id = String | Number;

void report(const QString& source, const QString& field);
bool expect(const QString& source, const QString& field, const QJsonValue& value, int kinds);
void checkLogin(const QJsonObject& outer, bool decrypted, const QJsonObject& inner);
void checkReply(const QString& path, const QJsonValue& data);
void resetForTesting();

}
