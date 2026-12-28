#pragma once

#include "bank_catalog.h"
#include "json_view.h"
#include "media_caption.h"
#include "../models/message_model.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>
#include <QVariant>

#include <algorithm>
#include <functional>
#include <optional>

namespace Zalos::Core::Network {

struct MessageContext {
    QString myUid;
    QString language;
    std::function<std::optional<QString>(const QString& uid)> userName = [](const QString&) { return std::optional<QString>(); };
    std::function<QString(const QString& uid)> alias = [](const QString&) { return QString(); };
    std::function<QString(const QString& uid)> displayName = [](const QString&) { return QString(); };
    std::function<QString(const Models::MessageItem& item)> senderName = [](const Models::MessageItem& item) { return item.senderName; };
    std::function<QString(const QString& uid)> avatar = [](const QString&) { return QString(); };
    std::function<Models::MessageItem(const QString& threadId, const QString& msgId)> message =
        [](const QString&, const QString&) { return Models::MessageItem(); };
    std::function<QVariantMap(const QString& stickerId)> sticker = [](const QString&) { return QVariantMap(); };
    std::function<QVariantList()> banks = [] { return QVariantList(); };
    std::function<QVariantMap(qint64 pollId)> poll = [](qint64) { return QVariantMap(); };
};

Models::MessageItem decodeMessage(const MessageContext& context, const QJsonObject& msg, bool isGroup, QString* threadId,
                                  QString* preview);

void reportMessageDrift(const QJsonObject& msg, bool isGroup, const QString& myUid);

namespace Detail {

bool isGroupCallEndedText(const QString& text);
bool isGroupCallStartTitle(const QString& title);
void applyGroupCallCard(Models::MessageItem& item, QString& label, bool ended, bool english,
                        const QString& callId = QString(), const QString& hostId = QString(), bool video = false);
bool isProtocolName(const QString& text);
QString displayServerText(const QString& text);
QString localizedServerNotice(const QString& text, bool english);
bool isFriendSystemNoticeText(const QString& text);
bool isPinSystemNoticeText(const QString& text);
QJsonObject parseNestedJsonObject(const QJsonValue& raw);
qint64 groupTopicPollId(const QJsonObject& data);
void storeDeclaredMediaSize(Models::MessageItem* item, const QJsonObject& params, const char* wKey, const char* hKey);
QString quoteTypeOf(const QJsonObject& quote);
bool isJsonLiteral(const QString& s);
bool isWebUrl(const QString& s);
bool isVideoUrl(const QString& s);
bool isImageUrlOrName(const QString& s);
QString cleanQuoteText(const QString& raw);
QString quoteCaption(const QString& raw);
QString firstNonEmpty(std::initializer_list<QString> values);
void applyRecalled(Models::MessageItem* item, const QString& text, const QString& kind, bool dropExtra = false);
void mergeSeenUids(QStringList* into, const QJsonArray& from);
void mergeSeenUids(QStringList* into, const QStringList& from);

QString linkHrefOf(const QJsonObject& obj, const QJsonObject& params);
QString pollTemplateText(const QString& raw);

struct ReactionDef {
    const char* key;
    const char* icon;
    int rType;
    const char* emoji;
};
constexpr ReactionDef kReactions[] = {
    {"heart", "/-heart", 5, "❤️"},  {"like", "/-strong", 3, "👍"}, {"haha", ":>", 0, "😆"},
    {"wow", ":o", 32, "😮"},        {"cry", ":-((", 2, "😢"},      {"angry", ":-h", 20, "😡"},
    {"kiss", ":-*", 8, "😘"},       {"tears_of_joy", ":')", 7, "😂"}, {"rose", "/-rose", 120, "🌹"},
    {"broken_heart", "/-break", 65, "💔"}, {"dislike", "/-weak", 4, "👎"}, {"love", ";xx", 29, "😍"},
    {"ok", "/-ok", 68, "👌"},       {"pray", "_()_", 73, "🙇"},    {"thanks", "/-thanks", 70, "🙏"},
    {"shit", "/-shit", 66, "💩"},   {"confused", ";-/", 51, "😖"}, {"wink", ";-)", 45, "😉"},
    {"fade", "/-fade", 121, "🥀"},  {"sun", "/-li", 67, "⚡"},     {"birthday", "/-bd", 126, "🎂"},
    {"bomb", "/-bome", 127, "💣"},  {"peace", "/-v", 69, "✌️"},    {"punch", "/-punch", 71, "👊"},
    {"share", "/-share", 72, "🤝"}, {"no", "/-no", 131, "🙅"},     {"bad", "/-bad", 132, "😒"},
    {"love_you", "/-loveu", 133, "🫶"}, {"sad", "--b", 1, "😓"},   {"very_sad", ":((", 16, "😭"},
    {"cool", "x-)", 21, "😄"},      {"nerd", "8-)", 22, "🤓"},     {"big_smile", ";-d", 23, "🤪"},
    {"sunglasses", "b-)", 26, "😎"}, {"neutral", ":--|", 30, "😑"}, {"sad_face", "p-(", 35, "😩"},
    {"bye", ":-bye", 36, "🙋"},     {"sleepy", "|-)", 38, "🥱"},   {"wipe", ":wipe", 39, "😅"},
    {"dig", ":-dig", 42, "🤨"},     {"anguish", "&-(", 44, "😠"},  {"handclap", ":handclap", 46, "👏"},
    {"angry_face", ">-|", 47, "🙄"}, {"f_chair", ":-f", 48, "😪"}, {"l_chair", ":-l", 49, "😔"},
    {"r_chair", ":-r", 50, "😕"},   {"silent", ";-x", 52, "🤬"},   {"surprise", ":-o", 53, "🤯"},
    {"embarrassed", ";-s", 54, "🤢"}, {"afraid", ";-a", 60, "🥳"}, {"sad2", ":-<", 61, "🥺"},
    {"big_laugh", ":))", 62, "🤣"}, {"rich", "$-)", 63, "🤩"},     {"beer", "/-beer", 99, "🍺"},
};

inline QString reactionEmoji(const QString& icon) {
    for (const auto& r : kReactions) {
        if (icon == QLatin1String(r.icon)) return QString::fromUtf8(r.emoji);
    }
    for (const QChar ch : icon) {
        if (ch.unicode() > 127) return icon;
    }
    return QStringLiteral("•");
}

inline QString pickString(const QJsonObject& obj, std::initializer_list<const char*> keys) {
    for (const char* key : keys) {
        const QString v = obj.value(QLatin1String(key)).toString().trimmed();
        if (!v.isEmpty()) return v;
    }
    return {};
}

inline QString captionOf(const QJsonObject& attach) {
    static const QRegularExpression placeholder(QStringLiteral("^\\[[^\\]]{1,24}\\]$"));
    QStringList mediaUrls;
    for (const char* key : {"href", "thumb", "thumbUrl", "hd", "hdUrl", "oriUrl", "normalUrl", "url"}) {
        const QString u = attach.value(QLatin1String(key)).toString().trimmed();
        if (!u.isEmpty()) mediaUrls.append(u);
    }
    for (const char* key : {"title", "description", "caption"}) {
        const QString candidate = attach.value(QLatin1String(key)).toString().trimmed();
        if (candidate.isEmpty() || placeholder.match(candidate).hasMatch()) continue;
        const QString clean = Zalos::Core::Network::sanitizeMediaCaption(candidate, mediaUrls);
        if (!clean.isEmpty()) return clean;
    }
    return {};
}

inline QString parseReactionSnapshot(const QJsonObject& msg) {
    QJsonValue reactsVal = msg.value(QLatin1String("reacts"));
    if (reactsVal.isUndefined() || reactsVal.isNull()) {
        reactsVal = msg.value(QLatin1String("reactions"));
    }
    if (reactsVal.isUndefined() || reactsVal.isNull()) return {};

    QJsonObject rootObj;
    if (reactsVal.isObject()) {
        rootObj = reactsVal.toObject();
        if (rootObj.contains(QLatin1String("reactions"))) {
            reactsVal = rootObj.value(QLatin1String("reactions"));
        }
    }

    QMap<QString, int> counts;
    QStringList order;

    if (reactsVal.isObject()) {
        const QJsonObject users = reactsVal.toObject();
        for (auto it = users.constBegin(); it != users.constEnd(); ++it) {
            if (!it.value().isObject()) continue;
            const QJsonObject types = it.value().toObject();
            for (auto tit = types.constBegin(); tit != types.constEnd(); ++tit) {
                bool ok = false;
                const int rType = tit.key().toInt(&ok);
                if (!ok || rType < 0) continue;
                const int n = tit.value().toVariant().toInt();
                if (n <= 0) continue;
                QString icon;
                for (const auto& def : kReactions) {
                    if (def.rType == rType) { icon = QString::fromLatin1(def.icon); break; }
                }
                const QString emoji = reactionEmoji(icon);
                if (!counts.contains(emoji)) order.append(emoji);
                counts[emoji] += n;
            }
        }
    } else if (reactsVal.isArray()) {
        const QJsonArray arr = reactsVal.toArray();
        for (const QJsonValue& item : arr) {
            if (item.isString()) {
                const QString emoji = reactionEmoji(item.toString());
                if (!counts.contains(emoji)) order.append(emoji);
                counts[emoji] += 1;
            } else if (item.isObject()) {
                const QJsonObject o = item.toObject();
                const QString icon = o.value(QLatin1String("rIcon")).toString();
                const int n = o.value(QLatin1String("count")).toInt(1);
                if (!icon.isEmpty() && n > 0) {
                    const QString emoji = reactionEmoji(icon);
                    if (!counts.contains(emoji)) order.append(emoji);
                    counts[emoji] += n;
                }
            }
        }
    }

    if (counts.isEmpty()) return {};

    std::stable_sort(order.begin(), order.end(), [&counts](const QString& a, const QString& b) {
        return counts.value(a) > counts.value(b);
    });

    int total = 0;
    for (int n : std::as_const(counts)) total += n;
    return order.mid(0, 3).join(QString()) + (total > 1 ? QLatin1Char(' ') + QString::number(total) : QString());
}

struct BankCardFields {
    int binBank{0};
    QString bankName;
    QString accountNumber;
    QString accountHolder;
};

inline void scanBankJson(const QJsonValue& v, BankCardFields* out, int depth = 0) {
    if (!out || depth > 6) return;
    if (v.isObject()) {
        const QJsonObject o = v.toObject();
        if (out->binBank <= 0) {
            for (const char* k : {"binBank", "bin", "bankBin"}) {
                const int b = o.value(QLatin1String(k)).toVariant().toInt();
                if (b >= 100000) { out->binBank = b; break; }
            }
        }
        if (out->bankName.isEmpty()) {
            for (const char* k : {"bankName", "shortName", "short_name"}) {
                const QString s = o.value(QLatin1String(k)).toString().trimmed();
                if (!s.isEmpty()) { out->bankName = s; break; }
            }
        }
        if (out->accountNumber.isEmpty()) {
            for (const char* k : {"numAccBank", "accountNumber", "bank_number", "accNum", "accountNo"}) {
                const QString s = o.value(QLatin1String(k)).toVariant().toString().trimmed();
                if (!s.isEmpty()) { out->accountNumber = s; break; }
            }
        }
        if (out->accountHolder.isEmpty()) {
            for (const char* k : {"nameAccBank", "accountHolder", "holder_name", "holderName", "accountName",
                                  "bank_account_name", "account_holder_name", "accName", "ownerName"}) {
                const QString s = o.value(QLatin1String(k)).toString().trimmed();
                if (!s.isEmpty() && s != QLatin1String("---")) { out->accountHolder = s; break; }
            }
        }
        for (auto it = o.constBegin(); it != o.constEnd(); ++it) {
            if (it.value().isObject() || it.value().isArray()) {
                scanBankJson(it.value(), out, depth + 1);
            } else if (it.key() == QLatin1String("zinstant_data") && it.value().isString()) {
                const QJsonDocument sub = QJsonDocument::fromJson(it.value().toString().toUtf8());
                if (!sub.isNull()) scanBankJson(sub.isObject() ? QJsonValue(sub.object()) : QJsonValue(sub.array()), out, depth + 1);
            }
        }
    } else if (v.isArray()) {
        for (const QJsonValue& item : v.toArray()) scanBankJson(item, out, depth + 1);
    }
}

inline BankCardFields extractBankCardFields(const QJsonValue& root, const QString& fallbackText = QString()) {
    BankCardFields out;
    scanBankJson(root, &out);
    if (out.bankName.isEmpty() && out.binBank > 0) {
        out.bankName = BankCatalog::shortNameForBin(out.binBank);
    }
    if (out.accountNumber.isEmpty() && !fallbackText.isEmpty()) {
        static const QRegularExpression accRe(QStringLiteral(R"(\b\d{6,20}\b)"));
        const QRegularExpressionMatch m = accRe.match(fallbackText);
        if (m.hasMatch()) out.accountNumber = m.captured(0);
    }
    return out;
}

}

}
