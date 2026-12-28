#include "semantic_search.h"

#include "db/sqlite_db.h"
#include "platform/app_settings.h"

#include <QCryptographicHash>
#include <QEventLoop>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QUrl>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace Zalos::Core::Search {

namespace {

constexpr int kRrfK = 60;

QString sanitizeFtsQuery(const QString& raw) {
    QString cleaned;
    cleaned.reserve(raw.size() + 8);
    QStringList tokens;
    QString cur;
    for (const QChar ch : raw) {
        if (ch.isLetterOrNumber()) {
            cur.append(ch);
        } else if (!cur.isEmpty()) {
            tokens.append(cur);
            cur.clear();
        }
    }
    if (!cur.isEmpty()) tokens.append(cur);
    for (int i = 0; i < tokens.size(); ++i) {
        if (i > 0) cleaned.append(QLatin1String(" AND "));
        cleaned.append(QLatin1Char('"'));
        cleaned.append(tokens[i]);
        cleaned.append(QLatin1String("\"*"));
    }
    return cleaned;
}

QByteArray packVector(const QVector<float>& vec) {
    QByteArray out(static_cast<qsizetype>(vec.size() * sizeof(float)), Qt::Uninitialized);
    if (!vec.isEmpty()) {
        std::memcpy(out.data(), vec.constData(), static_cast<size_t>(out.size()));
    }
    return out;
}

float cosineNormalized(const QVector<float>& a, const QByteArray& bBlob) {
    if (a.isEmpty() || bBlob.size() != static_cast<qsizetype>(a.size() * sizeof(float))) return -1.0f;
    const auto* b = reinterpret_cast<const float*>(bBlob.constData());
    float dot = 0.0f;
    for (int i = 0; i < a.size(); ++i) {
        dot += a[i] * b[i];
    }
    return dot;
}

void l2Normalize(QVector<float>& vec) {
    double sumSq = 0.0;
    for (float v : vec) sumSq += double(v) * double(v);
    const double norm = std::sqrt(sumSq);
    if (norm > 1e-12) {
        for (float& v : vec) v = static_cast<float>(v / norm);
    }
}

QString hashText(const QString& text) {
    return QString::fromLatin1(QCryptographicHash::hash(text.toUtf8(), QCryptographicHash::Sha256).toHex().left(16));
}

} // namespace

SemanticSearchEngine* SemanticSearchEngine::instance() {
    if (!s_instance) new SemanticSearchEngine();
    return s_instance;
}

SemanticSearchEngine::SemanticSearchEngine(QObject* parent) : QObject(parent) {
    s_instance = this;
    loadSettings();
}

SemanticSearchEngine::~SemanticSearchEngine() {
    stopIndexing();
    if (s_instance == this) s_instance = nullptr;
}

void SemanticSearchEngine::loadSettings() {
    Platform::AppSettings::Scope settings;
    m_providerMode = settings.value("search/providerMode", QStringLiteral("fts_only")).toString();
    m_endpointUrl = settings.value("search/endpointUrl", QStringLiteral("http://127.0.0.1:11434/api/embeddings")).toString();
    m_modelName = settings.value("search/modelName", QStringLiteral("nomic-embed-text")).toString();
    m_apiKey = settings.value("search/apiKey", QString()).toString();
}

void SemanticSearchEngine::setDatabasePath(const QString& dbPath) {
    if (m_dbPath == dbPath) return;
    m_dbPath = dbPath;
    if (!m_dbPath.isEmpty()) {
        ensureEmbeddingTable();
        refreshCounts();
    }
}

void SemanticSearchEngine::setProviderMode(const QString& mode) {
    const QString clean = (mode == QLatin1String("ollama") || mode == QLatin1String("openai_compat"))
                              ? mode
                              : QStringLiteral("fts_only");
    if (m_providerMode == clean) return;
    m_providerMode = clean;
    Platform::AppSettings::Scope().setValue("search/providerMode", m_providerMode);
    emit configChanged();
}

void SemanticSearchEngine::setEndpointUrl(const QString& url) {
    const QString trimmed = url.trimmed();
    if (m_endpointUrl == trimmed) return;
    m_endpointUrl = trimmed;
    Platform::AppSettings::Scope().setValue("search/endpointUrl", m_endpointUrl);
    emit configChanged();
}

void SemanticSearchEngine::setModelName(const QString& model) {
    const QString trimmed = model.trimmed();
    if (m_modelName == trimmed) return;
    m_modelName = trimmed;
    Platform::AppSettings::Scope().setValue("search/modelName", m_modelName);
    emit configChanged();
}

void SemanticSearchEngine::setApiKey(const QString& key) {
    if (m_apiKey == key) return;
    m_apiKey = key;
    Platform::AppSettings::Scope().setValue("search/apiKey", m_apiKey);
    emit configChanged();
}

void SemanticSearchEngine::ensureEmbeddingTable() const {
    if (m_dbPath.isEmpty()) return;
    auto db = Db::Database::open(m_dbPath, Db::OpenMode::ReadWrite, 3000);
    if (!db.isOpen()) return;
    db.exec(QStringLiteral(
        "CREATE TABLE IF NOT EXISTS kora_embeddings ("
        "msg_id TEXT PRIMARY KEY, "
        "conv_id TEXT, "
        "text_hash TEXT, "
        "model_id TEXT, "
        "dim INTEGER, "
        "vec BLOB, "
        "updated_at INTEGER"
        ");"));
    db.exec(QStringLiteral("CREATE INDEX IF NOT EXISTS idx_kora_embeddings_conv ON kora_embeddings(conv_id);"));
}

void SemanticSearchEngine::refreshCounts() {
    if (m_dbPath.isEmpty()) return;
    auto db = Db::Database::open(m_dbPath, Db::OpenMode::ReadOnly, 2000);
    if (!db.isOpen()) return;
    int total = 0;
    int indexed = 0;
    {
        Db::Query q(db);
        if (q.exec(QStringLiteral("SELECT COUNT(*) FROM messages WHERE text IS NOT NULL AND text <> '' AND is_recalled = 0;")) && q.next()) {
            total = static_cast<int>(q.int64At(0));
        }
    }
    {
        Db::Query q(db);
        if (q.exec(QStringLiteral("SELECT COUNT(*) FROM kora_embeddings;")) && q.next()) {
            indexed = static_cast<int>(q.int64At(0));
        }
    }
    m_totalCount = total;
    m_indexedCount = indexed;
    emit indexStateChanged();
}

QVariantList SemanticSearchEngine::listConversations(int limit, bool unreadOnly) const {
    QVariantList result;
    if (m_dbPath.isEmpty()) return result;
    auto db = Db::Database::open(m_dbPath, Db::OpenMode::ReadOnly, 2000);
    if (!db.isOpen()) return result;

    const int capped = std::clamp(limit, 1, 200);
    Db::Query q(db);
    const QString sql = unreadOnly
        ? QStringLiteral("SELECT id, name, last_message, timestamp_str, unread_count, is_pinned, is_muted, is_group, avatar_url, last_ts "
                         "FROM conversations WHERE unread_count > 0 ORDER BY is_pinned DESC, last_ts DESC LIMIT :lim;")
        : QStringLiteral("SELECT id, name, last_message, timestamp_str, unread_count, is_pinned, is_muted, is_group, avatar_url, last_ts "
                         "FROM conversations ORDER BY is_pinned DESC, last_ts DESC LIMIT :lim;");
    if (!q.prepare(sql)) return result;
    q.bindValue(QStringLiteral(":lim"), capped);
    if (!q.exec()) return result;

    while (q.next()) {
        QVariantMap row;
        row[QStringLiteral("id")] = q.textAt(0);
        row[QStringLiteral("name")] = q.textAt(1);
        row[QStringLiteral("lastMessage")] = q.textAt(2);
        row[QStringLiteral("timestamp")] = q.textAt(3);
        row[QStringLiteral("unreadCount")] = static_cast<int>(q.int64At(4));
        row[QStringLiteral("isPinned")] = q.int64At(5) != 0;
        row[QStringLiteral("isMuted")] = q.int64At(6) != 0;
        row[QStringLiteral("isGroup")] = q.int64At(7) != 0;
        row[QStringLiteral("avatar")] = q.textAt(8);
        row[QStringLiteral("lastTs")] = q.int64At(9);
        result.append(row);
    }
    return result;
}

QVariantList SemanticSearchEngine::getMessages(const QString& conversationId, int limit, qint64 beforeTs) const {
    QVariantList result;
    if (m_dbPath.isEmpty() || conversationId.isEmpty()) return result;
    auto db = Db::Database::open(m_dbPath, Db::OpenMode::ReadOnly, 2000);
    if (!db.isOpen()) return result;

    const int capped = std::clamp(limit, 1, 200);
    Db::Query q(db);
    if (beforeTs > 0) {
        if (!q.prepare(QStringLiteral(
                "SELECT id, conv_id, sender_name, text, time_str, is_mine, message_type, ts "
                "FROM messages WHERE conv_id = :cid AND is_recalled = 0 AND ts < :bts "
                "ORDER BY ts DESC LIMIT :lim;"))) {
            return result;
        }
        q.bindValue(QStringLiteral(":cid"), conversationId);
        q.bindValue(QStringLiteral(":bts"), beforeTs);
        q.bindValue(QStringLiteral(":lim"), capped);
    } else {
        if (!q.prepare(QStringLiteral(
                "SELECT id, conv_id, sender_name, text, time_str, is_mine, message_type, ts "
                "FROM messages WHERE conv_id = :cid AND is_recalled = 0 "
                "ORDER BY ts DESC LIMIT :lim;"))) {
            return result;
        }
        q.bindValue(QStringLiteral(":cid"), conversationId);
        q.bindValue(QStringLiteral(":lim"), capped);
    }
    if (!q.exec()) return result;

    while (q.next()) {
        QVariantMap row;
        row[QStringLiteral("id")] = q.textAt(0);
        row[QStringLiteral("convId")] = q.textAt(1);
        row[QStringLiteral("senderName")] = q.textAt(2);
        row[QStringLiteral("text")] = q.textAt(3);
        row[QStringLiteral("time")] = q.textAt(4);
        row[QStringLiteral("isMine")] = q.int64At(5) != 0;
        row[QStringLiteral("messageType")] = q.textAt(6);
        row[QStringLiteral("ts")] = q.int64At(7);
        result.append(row);
    }
    return result;
}

QVariantList SemanticSearchEngine::searchFts(const QString& query, int limit) const {
    QVariantList result;
    if (m_dbPath.isEmpty()) return result;
    const QString fts = sanitizeFtsQuery(query);
    if (fts.isEmpty()) return result;

    auto db = Db::Database::open(m_dbPath, Db::OpenMode::ReadOnly, 2000);
    if (!db.isOpen()) return result;

    Db::Query q(db);
    if (!q.prepare(QStringLiteral(
            "SELECT m.id, m.conv_id, COALESCE(c.name, m.conv_id), m.sender_name, m.text, m.ts "
            "FROM messages_fts f "
            "JOIN messages m ON m.rowid = f.rowid "
            "LEFT JOIN conversations c ON c.id = m.conv_id "
            "WHERE messages_fts MATCH :q AND m.is_recalled = 0 "
            "ORDER BY bm25(messages_fts), m.ts DESC LIMIT :lim;"))) {
        // Fallback LIKE search if FTS table is unavailable
        Db::Query fallback(db);
        if (!fallback.prepare(QStringLiteral(
                "SELECT m.id, m.conv_id, COALESCE(c.name, m.conv_id), m.sender_name, m.text, m.ts "
                "FROM messages m LEFT JOIN conversations c ON c.id = m.conv_id "
                "WHERE m.text LIKE :pat AND m.is_recalled = 0 ORDER BY m.ts DESC LIMIT :lim;"))) {
            return result;
        }
        fallback.bindValue(QStringLiteral(":pat"), QStringLiteral("%") + query + QStringLiteral("%"));
        fallback.bindValue(QStringLiteral(":lim"), limit);
        if (!fallback.exec()) return result;
        while (fallback.next()) {
            QVariantMap row;
            row[QStringLiteral("msgId")] = fallback.textAt(0);
            row[QStringLiteral("convId")] = fallback.textAt(1);
            row[QStringLiteral("convName")] = fallback.textAt(2);
            row[QStringLiteral("senderName")] = fallback.textAt(3);
            row[QStringLiteral("text")] = fallback.textAt(4);
            row[QStringLiteral("ts")] = fallback.int64At(5);
            row[QStringLiteral("matchType")] = QStringLiteral("fts");
            result.append(row);
        }
        return result;
    }

    q.bindValue(QStringLiteral(":q"), fts);
    q.bindValue(QStringLiteral(":lim"), limit);
    if (!q.exec()) return result;

    while (q.next()) {
        QVariantMap row;
        row[QStringLiteral("msgId")] = q.textAt(0);
        row[QStringLiteral("convId")] = q.textAt(1);
        row[QStringLiteral("convName")] = q.textAt(2);
        row[QStringLiteral("senderName")] = q.textAt(3);
        row[QStringLiteral("text")] = q.textAt(4);
        row[QStringLiteral("ts")] = q.int64At(5);
        row[QStringLiteral("matchType")] = QStringLiteral("fts");
        result.append(row);
    }
    return result;
}

QVector<float> SemanticSearchEngine::computeEmbeddingSync(const QString& text, QString* errorOut) const {
    QVector<float> out;
    if (m_providerMode == QLatin1String("fts_only") || m_endpointUrl.isEmpty()) {
        return out;
    }

    QNetworkAccessManager nam;
    QNetworkRequest req{QUrl(m_endpointUrl)};
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    if (!m_apiKey.isEmpty()) {
        req.setRawHeader("Authorization", QByteArray("Bearer ") + m_apiKey.toUtf8());
    }

    QJsonObject payload;
    payload[QStringLiteral("model")] = m_modelName;
    if (m_providerMode == QLatin1String("ollama")) {
        payload[QStringLiteral("prompt")] = text;
    } else {
        payload[QStringLiteral("input")] = text;
    }

    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    timeout.setInterval(8000);

    QNetworkReply* reply = nam.post(req, QJsonDocument(payload).toJson(QJsonDocument::Compact));
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    timeout.start();
    loop.exec();

    if (!reply->isFinished()) {
        reply->abort();
        if (errorOut) *errorOut = QStringLiteral("Embedding request timed out");
        reply->deleteLater();
        return out;
    }

    const QByteArray body = reply->readAll();
    const auto err = reply->error();
    const QString errStr = reply->errorString();
    reply->deleteLater();

    if (err != QNetworkReply::NoError) {
        if (errorOut) *errorOut = errStr;
        return out;
    }

    const QJsonObject root = QJsonDocument::fromJson(body).object();
    QJsonArray arr;
    if (root.contains(QStringLiteral("embedding"))) {
        arr = root.value(QStringLiteral("embedding")).toArray();
    } else if (root.contains(QStringLiteral("data"))) {
        const QJsonArray data = root.value(QStringLiteral("data")).toArray();
        if (!data.isEmpty()) {
            arr = data.first().toObject().value(QStringLiteral("embedding")).toArray();
        }
    }

    out.reserve(arr.size());
    for (const QJsonValue& v : arr) {
        out.append(static_cast<float>(v.toDouble()));
    }
    l2Normalize(out);
    return out;
}

QVariantList SemanticSearchEngine::searchVector(const QVector<float>& queryVec, int limit) const {
    QVariantList result;
    if (m_dbPath.isEmpty() || queryVec.isEmpty()) return result;
    auto db = Db::Database::open(m_dbPath, Db::OpenMode::ReadOnly, 2000);
    if (!db.isOpen()) return result;

    struct ScoredHit {
        float sim;
        QString msgId;
        QString convId;
        QString convName;
        QString senderName;
        QString text;
        qint64 ts;
    };
    QVector<ScoredHit> hits;

    Db::Query q(db);
    if (!q.prepare(QStringLiteral(
            "SELECT e.msg_id, e.vec, m.conv_id, COALESCE(c.name, m.conv_id), m.sender_name, m.text, m.ts "
            "FROM kora_embeddings e "
            "JOIN messages m ON m.id = e.msg_id "
            "LEFT JOIN conversations c ON c.id = m.conv_id "
            "WHERE e.dim = :dim AND m.is_recalled = 0;"))) {
        return result;
    }
    q.bindValue(QStringLiteral(":dim"), queryVec.size());
    if (!q.exec()) return result;

    while (q.next()) {
        const float sim = cosineNormalized(queryVec, q.value(1).toByteArray());
        if (sim > 0.25f) {
            hits.append(ScoredHit{
                sim,
                q.textAt(0),
                q.textAt(2),
                q.textAt(3),
                q.textAt(4),
                q.textAt(5),
                q.int64At(6)
            });
        }
    }

    std::sort(hits.begin(), hits.end(), [](const ScoredHit& a, const ScoredHit& b) {
        return a.sim > b.sim;
    });

    const int n = std::min(static_cast<int>(hits.size()), limit);
    for (int i = 0; i < n; ++i) {
        QVariantMap row;
        row[QStringLiteral("msgId")] = hits[i].msgId;
        row[QStringLiteral("convId")] = hits[i].convId;
        row[QStringLiteral("convName")] = hits[i].convName;
        row[QStringLiteral("senderName")] = hits[i].senderName;
        row[QStringLiteral("text")] = hits[i].text;
        row[QStringLiteral("ts")] = hits[i].ts;
        row[QStringLiteral("score")] = hits[i].sim;
        row[QStringLiteral("matchType")] = QStringLiteral("semantic");
        result.append(row);
    }
    return result;
}

QVariantList SemanticSearchEngine::search(const QString& query, const QString& mode, int limit) const {
    const QString trimmed = query.trimmed();
    if (trimmed.isEmpty() || m_dbPath.isEmpty()) return {};
    const int capped = std::clamp(limit, 1, 100);

    const bool useFts = (mode != QLatin1String("semantic"));
    const bool useVec = (mode != QLatin1String("fts") && m_providerMode != QLatin1String("fts_only"));

    const QVariantList ftsHits = useFts ? searchFts(trimmed, capped * 2) : QVariantList{};
    QVariantList vecHits;
    if (useVec) {
        const QVector<float> qVec = computeEmbeddingSync(trimmed);
        if (!qVec.isEmpty()) {
            vecHits = searchVector(qVec, capped * 2);
        }
    }

    if (vecHits.isEmpty()) {
        return ftsHits.mid(0, capped);
    }
    if (ftsHits.isEmpty()) {
        return vecHits.mid(0, capped);
    }

    // Reciprocal Rank Fusion (RRF)
    struct Fused {
        double score{0.0};
        bool fromFts{false};
        bool fromVec{false};
        QVariantMap item;
    };
    QHash<QString, Fused> fused;

    for (int i = 0; i < ftsHits.size(); ++i) {
        const QVariantMap m = ftsHits[i].toMap();
        const QString id = m.value(QStringLiteral("msgId")).toString();
        auto& entry = fused[id];
        entry.score += 1.0 / double(kRrfK + i + 1);
        entry.fromFts = true;
        if (entry.item.isEmpty()) entry.item = m;
    }
    for (int i = 0; i < vecHits.size(); ++i) {
        const QVariantMap m = vecHits[i].toMap();
        const QString id = m.value(QStringLiteral("msgId")).toString();
        auto& entry = fused[id];
        entry.score += 1.0 / double(kRrfK + i + 1);
        entry.fromVec = true;
        if (entry.item.isEmpty()) entry.item = m;
    }

    QVector<Fused> ranked;
    ranked.reserve(fused.size());
    for (auto it = fused.begin(); it != fused.end(); ++it) {
        Fused f = it.value();
        f.item[QStringLiteral("score")] = f.score;
        f.item[QStringLiteral("matchType")] = (f.fromFts && f.fromVec)
            ? QStringLiteral("hybrid")
            : (f.fromVec ? QStringLiteral("semantic") : QStringLiteral("fts"));
        ranked.append(std::move(f));
    }

    std::sort(ranked.begin(), ranked.end(), [](const Fused& a, const Fused& b) {
        return a.score > b.score;
    });

    QVariantList out;
    const int n = std::min(static_cast<int>(ranked.size()), capped);
    for (int i = 0; i < n; ++i) {
        out.append(ranked[i].item);
    }
    return out;
}

void SemanticSearchEngine::stopIndexing() {
    m_stopRequested.store(true);
    if (m_worker.joinable()) {
        m_worker.join();
    }
    m_indexing.store(false);
}

void SemanticSearchEngine::reindexNow() {
    if (m_indexing.load() || m_dbPath.isEmpty()) return;
    if (m_providerMode == QLatin1String("fts_only")) {
        m_lastStatus = QStringLiteral("FTS5 ready (enable Ollama or OpenAI-compatible embeddings for vector indexing).");
        refreshCounts();
        return;
    }

    stopIndexing();
    m_stopRequested.store(false);
    m_indexing.store(true);
    m_lastStatus = QStringLiteral("Indexing messages...");
    emit indexStateChanged();

    const QString dbPath = m_dbPath;
    const QString modelName = m_modelName;
    m_worker = std::thread([this, dbPath, modelName]() {
        ensureEmbeddingTable();
        auto db = Db::Database::open(dbPath, Db::OpenMode::ReadWrite, 5000);
        if (!db.isOpen()) {
            m_indexing.store(false);
            QMetaObject::invokeMethod(this, [this]() {
                m_lastStatus = QStringLiteral("Failed to open local database.");
                emit indexStateChanged();
            }, Qt::QueuedConnection);
            return;
        }

        struct PendingMsg { QString id; QString convId; QString text; };
        QVector<PendingMsg> batch;
        {
            Db::Query q(db);
            if (q.prepare(QStringLiteral(
                    "SELECT m.id, m.conv_id, m.text FROM messages m "
                    "LEFT JOIN kora_embeddings e ON e.msg_id = m.id AND e.model_id = :model "
                    "WHERE m.text IS NOT NULL AND length(m.text) >= 4 AND m.is_recalled = 0 AND e.msg_id IS NULL "
                    "ORDER BY m.ts DESC LIMIT 500;"))) {
                q.bindValue(QStringLiteral(":model"), modelName);
                if (q.exec()) {
                    while (q.next()) {
                        batch.append(PendingMsg{q.textAt(0), q.textAt(1), q.textAt(2)});
                    }
                }
            }
        }

        int done = 0;
        QString lastErr;
        for (const auto& item : batch) {
            if (m_stopRequested.load()) break;
            QString err;
            const QVector<float> vec = computeEmbeddingSync(item.text, &err);
            if (vec.isEmpty()) {
                lastErr = err;
                break;
            }
            Db::Query ins(db);
            if (ins.prepare(QStringLiteral(
                    "INSERT OR REPLACE INTO kora_embeddings(msg_id, conv_id, text_hash, model_id, dim, vec, updated_at) "
                    "VALUES(:id, :cid, :h, :m, :d, :v, strftime('%s','now'));"))) {
                ins.bindValue(QStringLiteral(":id"), item.id);
                ins.bindValue(QStringLiteral(":cid"), item.convId);
                ins.bindValue(QStringLiteral(":h"), hashText(item.text));
                ins.bindValue(QStringLiteral(":m"), modelName);
                ins.bindValue(QStringLiteral(":d"), vec.size());
                ins.bindValue(QStringLiteral(":v"), packVector(vec));
                if (ins.exec()) ++done;
            }
        }

        m_indexing.store(false);
        QMetaObject::invokeMethod(this, [this, done, lastErr]() {
            m_lastStatus = lastErr.isEmpty()
                ? QStringLiteral("Indexed %1 new messages.").arg(done)
                : QStringLiteral("Indexing stopped: %1").arg(lastErr);
            refreshCounts();
        }, Qt::QueuedConnection);
    });
}

} // namespace Zalos::Core::Search
