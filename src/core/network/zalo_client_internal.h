#pragma once

#include "zalo_client.h"
#include "network/message_decoder.h"
#include "network/json_view.h"
#include <QCoreApplication>
#include <QJsonDocument>
#include <QThreadPool>

#include <algorithm>
#include <functional>


namespace Zalos::Core::Network::Detail {

inline void runOffThread(std::function<bool()> work, std::function<void(bool)> done) {
    QThreadPool::globalInstance()->start([work = std::move(work), done = std::move(done)]() {
        const bool ok = work();
        QObject* app = QCoreApplication::instance();
        if (!app) return;
        QMetaObject::invokeMethod(app, [done, ok]() { done(ok); }, Qt::QueuedConnection);
    });
}

constexpr int kQrLifetimeSeconds = 120;

template <typename Key, typename T>
void dropOldestIfFull(BoundedHash<Key, T>& c) {
    if (c.size() >= kMaxTrackedIds) c.removeOldest();
}
constexpr int kGroupInfoBatch = 50;
constexpr int kProfileInfoBatch = 100;

inline QJsonObject unwrapCloudHistoryPayload(const QJsonValue& raw, QJsonArray* msgsOut) {
    QJsonValue val = raw;
    if (val.isString()) {
        const QJsonDocument doc = QJsonDocument::fromJson(val.toString().toUtf8());
        if (doc.isObject()) val = doc.object();
        else if (doc.isArray()) val = doc.array();
    }
    if (val.isArray()) {
        for (const QJsonValue& v : val.toArray()) msgsOut->append(v);
        return {};
    }
    QJsonObject obj = val.toObject();
    if (obj.contains("data") && !obj.contains("groupMsgs") && !obj.contains("msgs") && !obj.contains("messages")) {
        const QJsonValue inner = obj.value("data");
        if (inner.isString()) {
            const QJsonDocument doc = QJsonDocument::fromJson(inner.toString().toUtf8());
            if (doc.isArray()) {
                for (const QJsonValue& v : doc.array()) msgsOut->append(v);
                return obj;
            }
            if (doc.isObject()) obj = doc.object();
        } else if (inner.isObject()) {
            obj = inner.toObject();
        }
    }
    for (const char* key : {"groupMsgs", "msgs", "messages", "data"}) {
        for (const QJsonValue& v : obj.value(QLatin1String(key)).toArray()) msgsOut->append(v);
    }
    return obj;
}

inline int leadingSpaces(const QString& text) {
    int lead = 0;
    while (lead < text.size() && text.at(lead).isSpace()) ++lead;
    return lead;
}

inline QJsonArray composerMentions(const QVariantList& mentionList, int lead, qsizetype length) {
    QJsonArray mentions;
    for (const QVariant& v : mentionList) {
        const QVariantMap m = v.toMap();
        const QString uid = m.value("uid").toString();
        const int pos = m.value("pos").toInt() - lead;
        const int len = m.value("len").toInt();
        if (uid.isEmpty() || pos < 0 || len <= 0 || pos + len > length) continue;
        mentions.append(QJsonObject{{"uid", uid}, {"pos", pos}, {"len", len}});
    }
    return mentions;
}

inline QString pickName(const QJsonObject& obj) {
    for (const char* key : {"displayName", "display_name", "zaloName", "zalo_name", "name", "username"}) {
        const QString v = obj.value(key).toString().trimmed();
        if (!v.isEmpty()) return v;
    }
    return {};
}

inline QString pickAvatar(const QJsonObject& obj) {
    for (const char* key : {"avatar", "avt", "avatarUrl", "fullAvt"}) {
        const QString v = obj.value(key).toString().trimmed();
        if (!v.isEmpty()) return v;
    }
    return {};
}

inline QString normalizeDisplayPhone(const QString& raw) {
    QString digits;
    digits.reserve(raw.size());
    for (const QChar ch : raw) {
        if (ch.isDigit()) digits.append(ch);
    }
    if (digits.startsWith(QLatin1String("84")) && digits.size() >= 11 && digits.size() <= 12
        && digits.at(2) != QLatin1Char('0')) {
        return QLatin1Char('0') + digits.mid(2);
    }
    return raw.trimmed();
}

inline QJsonObject pickOwnProfileObject(const QJsonValue& data) {
    const QJsonObject root = data.toObject();
    const QJsonObject candidates[] = {
        root.value("profile").toObject(),
        root.value("info").toObject(),
        root.value("user").toObject(),
        root,
    };
    for (const QJsonObject& obj : candidates) {
        if (!obj.isEmpty() && (!pickName(obj).isEmpty() || !pickAvatar(obj).isEmpty())) return obj;
    }
    return candidates[0].isEmpty() ? root : candidates[0];
}

inline bool isOfficialAccount(const QJsonObject& user) {
    const QJsonValue oa = user.value("oaInfo");
    if (oa.isObject() && !oa.toObject().isEmpty()) return true;
    const QString id = idOf(user.value("userId").isUndefined() ? user.value("uid") : user.value("userId"));
    if (id.startsWith('g')) return false;
    if (user.value("type").toVariant().toInt() >= 1) return true;
    return false;
}

struct MuteSnapshot {
    bool valid{false};
    QSet<QString> muted;
    QHash<QString, qint64> until;
};

struct MuteWindow {
    bool muted{false};
    qint64 untilMs{0};
};

inline qint64 normalizeMuteSec(qint64 ts) {
    return ts > 100000000000LL ? ts / 1000 : ts;
}

inline MuteWindow muteWindowFor(qint64 duration, qint64 muteMode, qint64 startTime, qint64 systemTime,
                                qint64 currentTime, qint64 localNowSec) {
    const bool infinite = duration < 0 || muteMode == 2 || muteMode == 3;
    if (infinite) return MuteWindow{true, 0};
    if (duration == 0) return MuteWindow{};
    const qint64 system = systemTime > 0 ? normalizeMuteSec(systemTime) : 0;
    const qint64 start = startTime > 0 ? normalizeMuteSec(startTime) : 0;
    const qint64 current = currentTime > 0 ? normalizeMuteSec(currentTime) : 0;
    qint64 until = 0;
    if (current > 0 && system > 0) until = localNowSec + (duration - (current - system));
    else if (start > 0) until = start + duration;
    else if (system > 0) until = system + duration;
    else until = localNowSec + duration;
    if (until <= localNowSec) return MuteWindow{};
    return MuteWindow{true, until * 1000};
}

inline qint64 jsonInt(const QJsonValue& v) {
    return v.toVariant().toLongLong();
}

inline QString normalizeMuteId(QString id) {
    id = id.trimmed();
    if (id.startsWith(QLatin1String("group_"))) return id.mid(6);
    if (id.size() > 1 && QStringLiteral("gGuU").contains(id.at(0))) {
        bool digits = true;
        for (qsizetype i = 1; i < id.size() && digits; ++i) digits = id.at(i).isDigit();
        if (digits) return id.mid(1);
    }
    return id;
}

inline QString muteEntryId(const QJsonObject& e) {
    for (const char* key : {"id", "toId", "toid", "grid", "groupId"}) {
        const QString id = normalizeMuteId(idOf(e.value(QLatin1String(key))));
        if (!id.isEmpty()) return id;
    }
    return {};
}

inline MuteSnapshot parseMuteSnapshot(const QJsonValue& value, qint64 localNowSec) {
    const QJsonObject obj = value.isString() ? QJsonDocument::fromJson(value.toString().toUtf8()).object() : value.toObject();
    MuteSnapshot out;
    if (jsonInt(obj.value("error_code")) != 0) return out;
    out.valid = obj.value("chatEntries").isArray() || obj.value("groupChatEntries").isArray();
    const qint64 topSystem = jsonInt(obj.value("systemTime"));
    const qint64 topCurrent = jsonInt(obj.value("currentTime"));
    for (const char* key : {"chatEntries", "groupChatEntries"}) {
        for (const QJsonValue& v : obj.value(key).toArray()) {
            const QJsonObject e = v.toObject();
            const QString id = muteEntryId(e);
            if (id.isEmpty()) continue;
            const qint64 entrySystem = jsonInt(e.value("systemTime"));
            const qint64 entryCurrent = jsonInt(e.value("currentTime"));
            const MuteWindow window = muteWindowFor(jsonInt(e.value("duration")), jsonInt(e.value("muteMode")),
                                                    jsonInt(e.value("startTime")),
                                                    entrySystem > 0 ? entrySystem : topSystem,
                                                    entryCurrent > 0 ? entryCurrent : topCurrent, localNowSec);
            if (!window.muted) continue;
            out.muted.insert(id);
            out.until.insert(id, window.untilMs);
        }
    }
    return out;
}

inline void collectJsonKeyPaths(const QJsonValue& value, const QString& prefix, QStringList* out, int depth = 0) {
    if (depth > 6 || out->size() >= 80) return;
    if (value.isObject()) {
        const QJsonObject obj = value.toObject();
        for (auto it = obj.begin(); it != obj.end(); ++it) {
            const QString path = prefix.isEmpty() ? it.key() : prefix + QLatin1Char('.') + it.key();
            const char* type = it.value().isString() ? "string" : it.value().isDouble() ? "number"
                               : it.value().isBool() ? "bool" : it.value().isObject() ? "object"
                               : it.value().isArray() ? "array" : "null";
            out->append(path + QLatin1Char(':') + QLatin1String(type));
            collectJsonKeyPaths(it.value(), path, out, depth + 1);
        }
    } else if (value.isArray() && !value.toArray().isEmpty()) {
        collectJsonKeyPaths(value.toArray().first(), prefix + QStringLiteral("[]"), out, depth + 1);
    }
}

inline QJsonObject embedBankCardInRaw(QJsonObject raw, const QString& msgId, const QString& cliMsgId,
                                        const QString& convId, qint64 ts, int binBank,
                                        const QString& bankName, const QString& accountNumber,
                                        const QString& accountHolder) {
    if (raw.isEmpty()) {
        raw.insert(QStringLiteral("msgId"), msgId);
        if (!cliMsgId.isEmpty()) raw.insert(QStringLiteral("cliMsgId"), cliMsgId);
        raw.insert(QStringLiteral("uidFrom"), QStringLiteral("0"));
        raw.insert(QStringLiteral("idTo"), convId);
        raw.insert(QStringLiteral("msgType"), QStringLiteral("chat.webcontent"));
        raw.insert(QStringLiteral("ts"), ts);
    }
    QJsonObject contentObj = raw.value(QStringLiteral("content")).toObject();
    const bool contentWasString = raw.value(QStringLiteral("content")).isString();
    if (contentObj.isEmpty() && contentWasString) {
        contentObj = QJsonDocument::fromJson(raw.value(QStringLiteral("content")).toString().toUtf8()).object();
    }
    contentObj.insert(QStringLiteral("action"), QStringLiteral("zinstant.bankcard"));
    contentObj.insert(QStringLiteral("zalosBankCard"), QJsonObject{
        {QStringLiteral("binBank"), binBank},
        {QStringLiteral("bankName"), bankName},
        {QStringLiteral("accountNumber"), accountNumber},
        {QStringLiteral("accountHolder"), accountHolder}
    });
    raw.insert(QStringLiteral("content"), contentWasString
        ? QJsonValue(QString::fromUtf8(QJsonDocument(contentObj).toJson(QJsonDocument::Compact)))
        : QJsonValue(contentObj));
    return raw;
}


}
