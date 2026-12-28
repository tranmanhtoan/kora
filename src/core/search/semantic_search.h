#pragma once

#include <QtQml/qqmlregistration.h>

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVector>

#include <atomic>
#include <thread>

namespace Zalos::Core::Search {

class SemanticSearchEngine : public QObject {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(QString providerMode READ providerMode WRITE setProviderMode NOTIFY configChanged FINAL)
    Q_PROPERTY(QString endpointUrl READ endpointUrl WRITE setEndpointUrl NOTIFY configChanged FINAL)
    Q_PROPERTY(QString modelName READ modelName WRITE setModelName NOTIFY configChanged FINAL)
    Q_PROPERTY(QString apiKey READ apiKey WRITE setApiKey NOTIFY configChanged FINAL)
    Q_PROPERTY(bool indexing READ indexing NOTIFY indexStateChanged FINAL)
    Q_PROPERTY(int indexedCount READ indexedCount NOTIFY indexStateChanged FINAL)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY indexStateChanged FINAL)
    Q_PROPERTY(QString lastStatus READ lastStatus NOTIFY indexStateChanged FINAL)

public:
    explicit SemanticSearchEngine(QObject* parent = nullptr);
    ~SemanticSearchEngine() override;

    static SemanticSearchEngine* instance();
    static inline SemanticSearchEngine* s_instance = nullptr;

    void setDatabasePath(const QString& dbPath);
    QString databasePath() const { return m_dbPath; }

    QString providerMode() const { return m_providerMode; }
    Q_INVOKABLE void setProviderMode(const QString& mode);

    QString endpointUrl() const { return m_endpointUrl; }
    Q_INVOKABLE void setEndpointUrl(const QString& url);

    QString modelName() const { return m_modelName; }
    Q_INVOKABLE void setModelName(const QString& model);

    QString apiKey() const { return m_apiKey; }
    Q_INVOKABLE void setApiKey(const QString& key);

    bool indexing() const { return m_indexing.load(); }
    int indexedCount() const { return m_indexedCount; }
    int totalCount() const { return m_totalCount; }
    QString lastStatus() const { return m_lastStatus; }

    // Decoupled read APIs shared by Command Palette (F3), UI Search (F8), and MCP Server (F9)
    Q_INVOKABLE QVariantList listConversations(int limit = 50, bool unreadOnly = false) const;
    Q_INVOKABLE QVariantList getMessages(const QString& conversationId, int limit = 30, qint64 beforeTs = 0) const;
    Q_INVOKABLE QVariantList search(const QString& query, const QString& mode = QStringLiteral("hybrid"), int limit = 20) const;

    Q_INVOKABLE void refreshCounts();
    Q_INVOKABLE void reindexNow();
    Q_INVOKABLE void stopIndexing();

signals:
    void configChanged();
    void indexStateChanged();

private:
    void loadSettings();
    void ensureEmbeddingTable() const;
    QVector<float> computeEmbeddingSync(const QString& text, QString* errorOut = nullptr) const;
    QVariantList searchFts(const QString& query, int limit) const;
    QVariantList searchVector(const QVector<float>& queryVec, int limit) const;

    QString m_dbPath;
    QString m_providerMode{QStringLiteral("fts_only")}; // fts_only | ollama | openai_compat
    QString m_endpointUrl{QStringLiteral("http://127.0.0.1:11434/api/embeddings")};
    QString m_modelName{QStringLiteral("nomic-embed-text")};
    QString m_apiKey;

    std::atomic<bool> m_indexing{false};
    std::atomic<bool> m_stopRequested{false};
    std::thread m_worker;
    int m_indexedCount{0};
    int m_totalCount{0};
    QString m_lastStatus;
};

} // namespace Zalos::Core::Search
