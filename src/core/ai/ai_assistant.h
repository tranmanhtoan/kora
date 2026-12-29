#pragma once

#include <QtQml/qqmlregistration.h>

#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QVariantList>

class QNetworkAccessManager;
class QNetworkReply;
class QProcess;

namespace Zalos::Core::Ai {

class AiAssistantController : public QObject {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(QString provider READ provider WRITE setProvider NOTIFY configChanged FINAL)
    Q_PROPERTY(QString model READ model WRITE setModel NOTIFY configChanged FINAL)
    Q_PROPERTY(QString endpointUrl READ endpointUrl WRITE setEndpointUrl NOTIFY configChanged FINAL)
    Q_PROPERTY(QString systemPrompt READ systemPrompt WRITE setSystemPrompt NOTIFY configChanged FINAL)
    Q_PROPERTY(bool hasApiKey READ hasApiKey NOTIFY configChanged FINAL)
    Q_PROPERTY(QString maskedApiKey READ maskedApiKey NOTIFY configChanged FINAL)
    Q_PROPERTY(bool requiresApiKey READ requiresApiKey NOTIFY configChanged FINAL)

    Q_PROPERTY(bool busy READ busy NOTIFY stateChanged FINAL)
    Q_PROPERTY(QString activeTask READ activeTask NOTIFY stateChanged FINAL)
    Q_PROPERTY(QString lastError READ lastError NOTIFY stateChanged FINAL)
    Q_PROPERTY(QString lastResult READ lastResult NOTIFY stateChanged FINAL)
    Q_PROPERTY(QStringList suggestions READ suggestions NOTIFY stateChanged FINAL)
    Q_PROPERTY(QString testStatus READ testStatus NOTIFY testStatusChanged FINAL)

    Q_PROPERTY(bool scanning READ scanning NOTIFY discoveredModelsChanged FINAL)
    Q_PROPERTY(QVariantList discoveredModels READ discoveredModels NOTIFY discoveredModelsChanged FINAL)
    Q_PROPERTY(QString scanSummary READ scanSummary NOTIFY discoveredModelsChanged FINAL)

public:
    explicit AiAssistantController(QObject* parent = nullptr);
    ~AiAssistantController() override;

    static AiAssistantController* instance();
    static inline AiAssistantController* s_instance = nullptr;

    QString provider() const { return m_provider; }
    Q_INVOKABLE void setProvider(const QString& provider);

    QString model() const { return m_model; }
    Q_INVOKABLE void setModel(const QString& model);

    QString endpointUrl() const { return m_endpointUrl; }
    Q_INVOKABLE void setEndpointUrl(const QString& url);

    QString systemPrompt() const { return m_systemPrompt; }
    Q_INVOKABLE void setSystemPrompt(const QString& prompt);

    bool hasApiKey() const { return !m_apiKey.isEmpty(); }
    QString maskedApiKey() const;
    bool requiresApiKey() const;
    Q_INVOKABLE void setApiKey(const QString& key);
    Q_INVOKABLE void clearApiKey();

    bool busy() const { return m_busy; }
    QString activeTask() const { return m_activeTask; }
    QString lastError() const { return m_lastError; }
    QString lastResult() const { return m_lastResult; }
    QStringList suggestions() const { return m_suggestions; }
    QString testStatus() const { return m_testStatus; }

    bool scanning() const { return m_scanning; }
    QVariantList discoveredModels() const { return m_discoveredModels; }
    QString scanSummary() const { return m_scanSummary; }

    Q_INVOKABLE QStringList presetModelsForProvider(const QString& provider) const;
    Q_INVOKABLE QString defaultEndpointForProvider(const QString& provider) const;
    Q_INVOKABLE void applyDiscoveredModel(const QString& provider, const QString& model, const QString& endpointUrl);

    Q_INVOKABLE void scanAvailableModels();
    Q_INVOKABLE void testConnection();
    Q_INVOKABLE void suggestReplies(const QString& conversationId,
                                    const QString& tone = QStringLiteral("natural"),
                                    const QString& currentDraft = QString());
    Q_INVOKABLE void rewriteDraft(const QString& draftText,
                                  const QString& mode = QStringLiteral("polish"));
    Q_INVOKABLE void summarizeConversation(const QString& conversationId, int messageCount = 35);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void clearResults();

signals:
    void configChanged();
    void stateChanged();
    void testStatusChanged();
    void discoveredModelsChanged();
    void suggestionsReady(const QStringList& suggestions);
    void resultReady(const QString& result);

private:
    void loadSettings();
    void loadApiKeyForProvider(const QString& provider);
    bool storeApiKeyForProvider(const QString& provider, const QString& key);
    void removeApiKeyForProvider(const QString& provider);

    QString buildConversationTranscript(const QString& conversationId, int limit) const;
    void runCompletion(const QString& taskName,
                       const QString& systemInstruction,
                       const QString& userPrompt,
                       bool parseSuggestions);
    void runOpenCodeCli(const QString& taskName,
                        const QString& fullPrompt,
                        bool parseSuggestions);
    void handleCompletionSuccess(const QString& taskName,
                                 const QString& text,
                                 bool parseSuggestions);
    void handleCompletionError(const QString& taskName, const QString& error);

    static QStringList parseSuggestionList(const QString& raw);
    static QString findOpenCodeExecutable();
    void finishOneScanProbe(int scanId);
    void appendDiscoveredModel(const QVariantMap& entry);

    QNetworkAccessManager* m_nam{nullptr};
    QPointer<QNetworkReply> m_activeReply;
    QPointer<QProcess> m_activeProcess;

    QString m_provider{QStringLiteral("openai")}; // openai | anthropic | gemini | ollama | opencode | custom
    QString m_model{QStringLiteral("gpt-4o-mini")};
    QString m_endpointUrl;
    QString m_systemPrompt;
    QString m_apiKey;

    bool m_busy{false};
    QString m_activeTask;
    QString m_lastError;
    QString m_lastResult;
    QStringList m_suggestions;
    QString m_testStatus;

    bool m_scanning{false};
    int m_scanId{0};
    int m_pendingProbes{0};
    QVariantList m_discoveredModels;
    QString m_scanSummary;
};

} // namespace Zalos::Core::Ai
