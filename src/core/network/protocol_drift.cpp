#include "protocol_drift.h"

#include <QDebug>
#include <QSet>

#include <algorithm>
#include <initializer_list>

namespace Zalos::Core::Network::ProtocolDrift {

namespace {

QSet<QString>& reported() {
    static QSet<QString> keys;
    return keys;
}

int kindOf(const QJsonValue& value) {
    switch (value.type()) {
    case QJsonValue::String: return String;
    case QJsonValue::Double: return Number;
    case QJsonValue::Object: return Object;
    case QJsonValue::Array: return Array;
    default: return 0;
    }
}

bool endsWithAny(const QString& path, std::initializer_list<const char*> endpoints) {
    return std::any_of(endpoints.begin(), endpoints.end(),
                       [&path](const char* endpoint) { return path.endsWith(QLatin1String(endpoint)); });
}

}

void report(const QString& source, const QString& field) {
    const QString key = source + QLatin1Char(' ') + field;
    if (reported().contains(key)) return;
    reported().insert(key);
    qWarning().noquote() << "protocol drift:" << source << "field" << field << "is missing or has the wrong type";
}

bool expect(const QString& source, const QString& field, const QJsonValue& value, int kinds) {
    if (kindOf(value) & kinds) return true;
    report(source, field);
    return false;
}

void checkLogin(const QJsonObject& outer, bool decrypted, const QJsonObject& inner) {
    const QString path = QStringLiteral("/api/login/getLoginInfo");
    if (outer.isEmpty() || outer.value("error_code").toInt(0) != 0) return;
    if (!expect(path, QStringLiteral("data"), outer.value("data"), String) || !decrypted) return;
    if (!expect(path, QStringLiteral("data.error_code"), inner.value("error_code"), Number)) return;
    if (inner.value("error_code").toInt() != 0) return;
    const QJsonObject info = inner.value("data").toObject();
    expect(path, QStringLiteral("data.data.zpw_enk"), info.value("zpw_enk"), String);
    expect(path, QStringLiteral("data.data.uid"), info.value("uid"), Id);
    expect(path, QStringLiteral("data.data.zpw_service_map_v3"), info.value("zpw_service_map_v3"), Object);
}

void checkReply(const QString& path, const QJsonValue& data) {
    if (endsWithAny(path, {"/api/message/sms", "/api/group/sendmsg", "/api/message/quote", "/api/group/quote",
                           "/api/group/mention", "/api/message/sticker", "/api/group/sticker", "/api/message/link",
                           "/api/group/sendlink"})) {
        if (expect(path, QStringLiteral("data"), data, Object))
            expect(path, QStringLiteral("data.msgId"), data.toObject().value("msgId"), Id);
        return;
    }
    if (endsWithAny(path, {"/api/cm/getrecentv2", "/api/cm/getoldv2"})) {
        if (data.isArray() || !expect(path, QStringLiteral("data"), data, Object | String)) return;
        if (data.isString()) return;
        const QJsonObject page = data.toObject();
        for (const char* key : {"groupMsgs", "msgs", "messages", "data"}) {
            if (page.contains(QLatin1String(key))) return;
        }
        report(path, QStringLiteral("data.groupMsgs"));
        return;
    }
    if (path.endsWith(QLatin1String("/api/preloadconvers/get-last-msgs"))) {
        if (!expect(path, QStringLiteral("data"), data, Object)) return;
        QJsonObject page = data.toObject();
        if (page.value("data").isObject()) page = page.value("data").toObject();
        expect(path, QStringLiteral("data.msgs"), page.value("msgs"), Array);
        expect(path, QStringLiteral("data.groupMsgs"), page.value("groupMsgs"), Array);
    }
}

void resetForTesting() {
    reported().clear();
}

}
