#include "ai_assistant.h"

#include "network/secret_store.h"
#include "platform/app_settings.h"
#include "search/semantic_search.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>

#include <algorithm>
#include <functional>

namespace Zalos::Core::Ai {

namespace {

constexpr int kApiKeyEnvelopeBytes = 512;
constexpr int kRequestTimeoutMs = 45000;
constexpr int kScanTimeoutMs = 2200;

QString secretNameForProvider(const QString& provider) {
    return QStringLiteral("kora_ai_key_") + provider;
}

QByteArray packSecretString(const QString& text) {
    const QByteArray utf8 = text.toUtf8();
    const int maxPayload = kApiKeyEnvelopeBytes - 2;
    const int len = std::min<int>(utf8.size(), maxPayload);
    QByteArray out(kApiKeyEnvelopeBytes, '\0');
    out[0] = static_cast<char>((len >> 8) & 0xFF);
    out[1] = static_cast<char>(len & 0xFF);
    if (len > 0) {
        std::copy_n(utf8.constData(), len, out.data() + 2);
    }
    return out;
}

QString unpackSecretString(const QByteArray& raw) {
    if (raw.size() != kApiKeyEnvelopeBytes) return {};
    const int len = (static_cast<unsigned char>(raw[0]) << 8) | static_cast<unsigned char>(raw[1]);
    if (len <= 0 || len > kApiKeyEnvelopeBytes - 2) return {};
    return QString::fromUtf8(raw.constData() + 2, len);
}

QString normalizeProvider(const QString& p) {
    const QString low = p.trimmed().toLower();
    if (low == QLatin1String("openai") || low == QLatin1String("anthropic") || low == QLatin1String("gemini")
        || low == QLatin1String("ollama") || low == QLatin1String("opencode") || low == QLatin1String("custom")) {
        return low;
    }
    return QStringLiteral("openai");
}

QString deriveModelsUrl(const QString& chatEndpoint) {
    QUrl url(chatEndpoint.trimmed());
    if (!url.isValid() || url.scheme().isEmpty()) return {};
    QString path = url.path();
    if (path.endsWith(QLatin1String("/chat/completions"))) {
        path.chop(QStringLiteral("/chat/completions").size());
        path.append(QLatin1String("/models"));
    } else if (path.endsWith(QLatin1String("/completions"))) {
        path.chop(QStringLiteral("/completions").size());
        path.append(QLatin1String("/models"));
    } else if (!path.endsWith(QLatin1String("/models"))) {
        if (!path.endsWith(QLatin1Char('/'))) path.append(QLatin1Char('/'));
        path.append(QLatin1String("models"));
    }
    url.setPath(path);
    return url.toString();
}

QString extractOpenAiContent(const QJsonObject& root) {
    const QJsonArray choices = root.value(QStringLiteral("choices")).toArray();
    if (choices.isEmpty()) return {};
    const QJsonObject msg = choices.first().toObject().value(QStringLiteral("message")).toObject();
    const QJsonValue content = msg.value(QStringLiteral("content"));
    if (content.isString()) return content.toString().trimmed();
    if (content.isArray()) {
        QStringList parts;
        for (const QJsonValue& item : content.toArray()) {
            if (item.isObject() && item.toObject().value(QStringLiteral("type")).toString() == QLatin1String("text")) {
                parts.append(item.toObject().value(QStringLiteral("text")).toString());
            }
        }
        return parts.join(QLatin1Char('\n')).trimmed();
    }
    return {};
}

QString extractAnthropicContent(const QJsonObject& root) {
    const QJsonArray content = root.value(QStringLiteral("content")).toArray();
    QStringList parts;
    for (const QJsonValue& item : content) {
        const QJsonObject obj = item.toObject();
        if (obj.value(QStringLiteral("type")).toString() == QLatin1String("text")) {
            parts.append(obj.value(QStringLiteral("text")).toString());
        }
    }
    return parts.join(QLatin1Char('\n')).trimmed();
}

QString extractGeminiContent(const QJsonObject& root) {
    const QJsonArray candidates = root.value(QStringLiteral("candidates")).toArray();
    if (candidates.isEmpty()) return {};
    const QJsonArray parts = candidates.first()
                                 .toObject()
                                 .value(QStringLiteral("content"))
                                 .toObject()
                                 .value(QStringLiteral("parts"))
                                 .toArray();
    QStringList out;
    for (const QJsonValue& p : parts) {
        const QString t = p.toObject().value(QStringLiteral("text")).toString();
        if (!t.isEmpty()) out.append(t);
    }
    return out.join(QLatin1Char('\n')).trimmed();
}

QString extractErrorMessage(const QByteArray& body, const QString& fallback) {
    const QJsonDocument doc = QJsonDocument::fromJson(body);
    if (doc.isObject()) {
        const QJsonObject obj = doc.object();
        const QJsonValue err = obj.value(QStringLiteral("error"));
        if (err.isObject()) {
            const QString msg = err.toObject().value(QStringLiteral("message")).toString();
            if (!msg.isEmpty()) return msg;
        } else if (err.isString() && !err.toString().isEmpty()) {
            return err.toString();
        }
        const QString msg = obj.value(QStringLiteral("message")).toString();
        if (!msg.isEmpty()) return msg;
    }
    return fallback;
}

QString stripAnsiAndOpenCodeHeader(const QString& raw) {
    static const QRegularExpression ansiRe(QStringLiteral(R"(\x1B\[[0-9;?]*[ -/]*[@-~])"));
    QString s = raw;
    s.remove(ansiRe);
    const QStringList lines = s.split(QLatin1Char('\n'));
    QStringList out;
    bool skippedHeader = false;
    for (const QString& line : lines) {
        const QString trimmed = line.trimmed();
        if (!skippedHeader && trimmed.isEmpty()) continue;
        if (!skippedHeader && trimmed.startsWith(QLatin1String("> ")) && trimmed.contains(QChar(0x00B7))) {
            skippedHeader = true;
            continue;
        }
        skippedHeader = true;
        out.append(line);
    }
    return out.join(QLatin1Char('\n')).trimmed();
}

} // namespace

AiAssistantController* AiAssistantController::instance() {
    if (!s_instance) new AiAssistantController();
    return s_instance;
}

AiAssistantController::AiAssistantController(QObject* parent)
    : QObject(parent)
    , m_nam(new QNetworkAccessManager(this)) {
    s_instance = this;
    loadSettings();
}

AiAssistantController::~AiAssistantController() {
    cancel();
    if (s_instance == this) s_instance = nullptr;
}

void AiAssistantController::loadSettings() {
    Platform::AppSettings::Scope settings;
    m_provider = normalizeProvider(settings.value("ai/provider", QStringLiteral("openai")).toString());
    const QString defaultModel = presetModelsForProvider(m_provider).value(0, QStringLiteral("gpt-4o-mini"));
    m_model = settings.value("ai/model_" + m_provider, defaultModel).toString();
    m_endpointUrl = settings.value("ai/endpoint_" + m_provider, defaultEndpointForProvider(m_provider)).toString();
    // Migrate retired OpenCode free model IDs automatically
    if (m_provider == QLatin1String("opencode")) {
        if (m_model == QLatin1String("minimax-m2.1-free") || m_model == QLatin1String("glm-4.7-free")) {
            m_model = defaultModel;
            settings.setValue("ai/model_opencode", m_model);
        }
        if (m_endpointUrl == QLatin1String("https://opencode.ai/zen/v1/chat/completions")
            && !findOpenCodeExecutable().isEmpty() && m_apiKey.isEmpty()) {
            m_endpointUrl = QStringLiteral("cli://opencode");
            settings.setValue("ai/endpoint_opencode", m_endpointUrl);
        }
    }
    m_systemPrompt = settings.value("ai/systemPrompt", QString()).toString();
    loadApiKeyForProvider(m_provider);
}

void AiAssistantController::loadApiKeyForProvider(const QString& provider) {
    m_apiKey.clear();
    QByteArray secret;
    if (Network::SecretStore::load(secretNameForProvider(provider), kApiKeyEnvelopeBytes, &secret)
        == Network::SecretStore::Status::Ok) {
        m_apiKey = unpackSecretString(secret);
    }
}

bool AiAssistantController::storeApiKeyForProvider(const QString& provider, const QString& key) {
    const QString label = QStringLiteral("Kora AI Assistant API Key (") + provider + QLatin1Char(')');
    return Network::SecretStore::store(secretNameForProvider(provider), label, packSecretString(key), true)
           == Network::SecretStore::Status::Ok;
}

void AiAssistantController::removeApiKeyForProvider(const QString& provider) {
    Network::SecretStore::remove(secretNameForProvider(provider));
}

QString AiAssistantController::maskedApiKey() const {
    if (m_apiKey.isEmpty()) return {};
    if (m_apiKey.size() <= 8) return QStringLiteral("••••••••");
    return m_apiKey.left(4) + QStringLiteral("••••") + m_apiKey.right(4);
}

bool AiAssistantController::requiresApiKey() const {
    if (m_provider == QLatin1String("ollama")) return false;
    if (m_provider == QLatin1String("opencode")) return false;
    if (m_provider == QLatin1String("custom")) {
        const QString u = m_endpointUrl.trimmed().toLower();
        if (u.startsWith(QLatin1String("http://127.0.0.1")) || u.startsWith(QLatin1String("http://localhost"))) {
            return false;
        }
    }
    return true;
}

QStringList AiAssistantController::presetModelsForProvider(const QString& provider) const {
    const QString p = normalizeProvider(provider);
    if (p == QLatin1String("openai")) {
        return {QStringLiteral("gpt-4o-mini"), QStringLiteral("gpt-4.1-mini"), QStringLiteral("gpt-4o")};
    }
    if (p == QLatin1String("anthropic")) {
        return {QStringLiteral("claude-3-5-haiku-latest"), QStringLiteral("claude-sonnet-4-20250514")};
    }
    if (p == QLatin1String("gemini")) {
        return {QStringLiteral("gemini-2.5-flash"), QStringLiteral("gemini-2.5-pro"), QStringLiteral("gemini-2.0-flash")};
    }
    if (p == QLatin1String("ollama")) {
        return {QStringLiteral("qwen2.5:7b"), QStringLiteral("llama3.2:latest"), QStringLiteral("gemma3:4b")};
    }
    if (p == QLatin1String("opencode")) {
        if (!findOpenCodeExecutable().isEmpty()) {
            return {QStringLiteral("opencode/mimo-v2.6-flash-free"),
                    QStringLiteral("opencode/deepseek-v4.1-flash-free"),
                    QStringLiteral("opencode/big-pickle")};
        }
        return {QStringLiteral("mimo-v2.6-flash-free"),
                QStringLiteral("deepseek-v4.1-flash-free"),
                QStringLiteral("big-pickle")};
    }
    return {QStringLiteral("local-model")};
}

QString AiAssistantController::defaultEndpointForProvider(const QString& provider) const {
    const QString p = normalizeProvider(provider);
    if (p == QLatin1String("openai")) return QStringLiteral("https://api.openai.com/v1/chat/completions");
    if (p == QLatin1String("anthropic")) return QStringLiteral("https://api.anthropic.com/v1/messages");
    if (p == QLatin1String("gemini")) return QStringLiteral("https://generativelanguage.googleapis.com/v1beta");
    if (p == QLatin1String("ollama")) return QStringLiteral("http://127.0.0.1:11434/v1/chat/completions");
    if (p == QLatin1String("opencode")) {
        return !findOpenCodeExecutable().isEmpty()
                   ? QStringLiteral("cli://opencode")
                   : QStringLiteral("https://opencode.ai/zen/v1/chat/completions");
    }
    return QStringLiteral("http://127.0.0.1:1234/v1/chat/completions");
}

void AiAssistantController::setProvider(const QString& provider) {
    const QString clean = normalizeProvider(provider);
    if (m_provider == clean) return;
    m_provider = clean;

    Platform::AppSettings::Scope settings;
    settings.setValue("ai/provider", m_provider);
    const QString defaultModel = presetModelsForProvider(m_provider).value(0);
    m_model = settings.value("ai/model_" + m_provider, defaultModel).toString();
    m_endpointUrl = settings.value("ai/endpoint_" + m_provider, defaultEndpointForProvider(m_provider)).toString();
    loadApiKeyForProvider(m_provider);
    if (m_provider == QLatin1String("opencode")) {
        if (m_model == QLatin1String("minimax-m2.1-free") || m_model == QLatin1String("glm-4.7-free")) {
            m_model = defaultModel;
            settings.setValue("ai/model_opencode", m_model);
        }
        if (m_endpointUrl == QLatin1String("https://opencode.ai/zen/v1/chat/completions")
            && !findOpenCodeExecutable().isEmpty() && m_apiKey.isEmpty()) {
            m_endpointUrl = QStringLiteral("cli://opencode");
            settings.setValue("ai/endpoint_opencode", m_endpointUrl);
        }
    }

    m_testStatus.clear();
    emit configChanged();
    emit testStatusChanged();
}

void AiAssistantController::setModel(const QString& model) {
    const QString clean = model.trimmed();
    if (clean.isEmpty() || m_model == clean) return;
    m_model = clean;
    Platform::AppSettings::Scope settings;
    settings.setValue("ai/model_" + m_provider, m_model);
    emit configChanged();
}

void AiAssistantController::setEndpointUrl(const QString& url) {
    const QString clean = url.trimmed();
    if (m_endpointUrl == clean) return;
    m_endpointUrl = clean.isEmpty() ? defaultEndpointForProvider(m_provider) : clean;
    Platform::AppSettings::Scope settings;
    settings.setValue("ai/endpoint_" + m_provider, m_endpointUrl);
    emit configChanged();
}

void AiAssistantController::setSystemPrompt(const QString& prompt) {
    const QString clean = prompt.trimmed();
    if (m_systemPrompt == clean) return;
    m_systemPrompt = clean;
    Platform::AppSettings::Scope settings;
    settings.setValue("ai/systemPrompt", m_systemPrompt);
    emit configChanged();
}

void AiAssistantController::setApiKey(const QString& key) {
    const QString clean = key.trimmed();
    if (clean.isEmpty()) return;
    if (storeApiKeyForProvider(m_provider, clean)) {
        m_apiKey = clean;
        m_testStatus.clear();
        emit configChanged();
        emit testStatusChanged();
    }
}

void AiAssistantController::clearApiKey() {
    removeApiKeyForProvider(m_provider);
    m_apiKey.clear();
    m_testStatus.clear();
    emit configChanged();
    emit testStatusChanged();
}

void AiAssistantController::applyDiscoveredModel(const QString& provider, const QString& model, const QString& endpointUrl) {
    setProvider(provider);
    if (!endpointUrl.trimmed().isEmpty()) {
        setEndpointUrl(endpointUrl.trimmed());
    }
    if (!model.trimmed().isEmpty()) {
        setModel(model.trimmed());
    }
}

QString AiAssistantController::findOpenCodeExecutable() {
    const QString inPath = QStandardPaths::findExecutable(QStringLiteral("opencode"));
    if (!inPath.isEmpty()) return inPath;
    const QStringList candidates = {
        QDir::homePath() + QStringLiteral("/.opencode/bin/opencode"),
        QStringLiteral("/opt/homebrew/bin/opencode"),
        QStringLiteral("/usr/local/bin/opencode"),
    };
    for (const QString& c : candidates) {
        const QFileInfo fi(c);
        if (fi.exists() && fi.isExecutable()) return c;
    }
    return {};
}

void AiAssistantController::appendDiscoveredModel(const QVariantMap& entry) {
    const QString key = entry.value(QStringLiteral("provider")).toString() + QLatin1Char('|')
                        + entry.value(QStringLiteral("endpoint")).toString() + QLatin1Char('|')
                        + entry.value(QStringLiteral("model")).toString();
    for (const QVariant& existing : m_discoveredModels) {
        const QVariantMap m = existing.toMap();
        const QString ek = m.value(QStringLiteral("provider")).toString() + QLatin1Char('|')
                           + m.value(QStringLiteral("endpoint")).toString() + QLatin1Char('|')
                           + m.value(QStringLiteral("model")).toString();
        if (ek == key) return;
    }
    m_discoveredModels.append(entry);
    emit discoveredModelsChanged();
}

void AiAssistantController::finishOneScanProbe(int scanId) {
    if (scanId != m_scanId) return;
    if (m_pendingProbes > 0) --m_pendingProbes;
    if (m_pendingProbes <= 0) {
        m_scanning = false;
        const int count = m_discoveredModels.size();
        m_scanSummary = count > 0
                            ? QStringLiteral("Tìm thấy %1 model khả dụng").arg(count)
                            : QStringLiteral("Chưa phát hiện Ollama/LM Studio/OpenCode đang chạy");
        emit discoveredModelsChanged();
    }
}

void AiAssistantController::scanAvailableModels() {
    ++m_scanId;
    const int currentScan = m_scanId;
    m_discoveredModels.clear();
    m_scanning = true;
    m_scanSummary = QStringLiteral("Đang quét Ollama, LM Studio, OpenCode & model miễn phí...");
    m_pendingProbes = 0;
    emit discoveredModelsChanged();

    auto startHttpProbe = [this, currentScan](const QString& urlStr,
                                              const QString& authHeader,
                                              std::function<void(const QByteArray&)> onOk) {
        ++m_pendingProbes;
        QNetworkRequest req{QUrl(urlStr)};
        req.setTransferTimeout(kScanTimeoutMs);
        req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Kora/1.0"));
        if (!authHeader.isEmpty()) {
            req.setRawHeader("Authorization", authHeader.toUtf8());
        }
        QNetworkReply* reply = m_nam->get(req);
        connect(reply, &QNetworkReply::finished, this, [this, reply, currentScan, onOk = std::move(onOk)]() {
            const QByteArray body = reply->readAll();
            const bool ok = (reply->error() == QNetworkReply::NoError);
            reply->deleteLater();
            if (currentScan == m_scanId && ok) {
                onOk(body);
            }
            finishOneScanProbe(currentScan);
        });
    };

    // 1. Ollama local (127.0.0.1:11434/api/tags)
    startHttpProbe(QStringLiteral("http://127.0.0.1:11434/api/tags"), QString(), [this](const QByteArray& body) {
        const QJsonObject root = QJsonDocument::fromJson(body).object();
        const QJsonArray models = root.value(QStringLiteral("models")).toArray();
        for (const QJsonValue& v : models) {
            const QString name = v.toObject().value(QStringLiteral("name")).toString().trimmed();
            if (name.isEmpty()) continue;
            appendDiscoveredModel({
                {QStringLiteral("provider"), QStringLiteral("ollama")},
                {QStringLiteral("model"), name},
                {QStringLiteral("endpoint"), QStringLiteral("http://127.0.0.1:11434/v1/chat/completions")},
                {QStringLiteral("source"), QStringLiteral("Ollama")},
                {QStringLiteral("badge"), QStringLiteral("LOCAL")},
                {QStringLiteral("free"), true},
            });
        }
    });

    // 2. LM Studio local (127.0.0.1:1234/v1/models)
    startHttpProbe(QStringLiteral("http://127.0.0.1:1234/v1/models"), QString(), [this](const QByteArray& body) {
        const QJsonArray data = QJsonDocument::fromJson(body).object().value(QStringLiteral("data")).toArray();
        for (const QJsonValue& v : data) {
            const QString id = v.toObject().value(QStringLiteral("id")).toString().trimmed();
            if (id.isEmpty()) continue;
            appendDiscoveredModel({
                {QStringLiteral("provider"), QStringLiteral("custom")},
                {QStringLiteral("model"), id},
                {QStringLiteral("endpoint"), QStringLiteral("http://127.0.0.1:1234/v1/chat/completions")},
                {QStringLiteral("source"), QStringLiteral("LM Studio")},
                {QStringLiteral("badge"), QStringLiteral("LOCAL")},
                {QStringLiteral("free"), true},
            });
        }
    });

    // 3. llama.cpp / LocalAI server (127.0.0.1:8080/v1/models)
    startHttpProbe(QStringLiteral("http://127.0.0.1:8080/v1/models"), QString(), [this](const QByteArray& body) {
        const QJsonArray data = QJsonDocument::fromJson(body).object().value(QStringLiteral("data")).toArray();
        for (const QJsonValue& v : data) {
            const QString id = v.toObject().value(QStringLiteral("id")).toString().trimmed();
            if (id.isEmpty()) continue;
            appendDiscoveredModel({
                {QStringLiteral("provider"), QStringLiteral("custom")},
                {QStringLiteral("model"), id},
                {QStringLiteral("endpoint"), QStringLiteral("http://127.0.0.1:8080/v1/chat/completions")},
                {QStringLiteral("source"), QStringLiteral("Local Server")},
                {QStringLiteral("badge"), QStringLiteral("LOCAL")},
                {QStringLiteral("free"), true},
            });
        }
    });

    // 4. OpenCode Zen free chat models (https://opencode.ai/zen/v1/models)
    startHttpProbe(QStringLiteral("https://opencode.ai/zen/v1/models"), QString(), [this](const QByteArray& body) {
        const QJsonArray data = QJsonDocument::fromJson(body).object().value(QStringLiteral("data")).toArray();
        const bool hasCli = !findOpenCodeExecutable().isEmpty();
        for (const QJsonValue& v : data) {
            const QJsonObject obj = v.toObject();
            const QString id = obj.value(QStringLiteral("id")).toString().trimmed();
            if (id.isEmpty()) continue;
            if (obj.value(QStringLiteral("type")).toString() != QLatin1String("chat")) continue;
            const QJsonObject textCost = obj.value(QStringLiteral("cost")).toObject().value(QStringLiteral("text")).toObject();
            const double inPrice = textCost.value(QStringLiteral("input")).toObject().value(QStringLiteral("price")).toDouble(-1.0);
            const double outPrice = textCost.value(QStringLiteral("output")).toObject().value(QStringLiteral("price")).toDouble(-1.0);
            if (inPrice != 0.0 || outPrice != 0.0) continue;
            if (!obj.value(QStringLiteral("api")).toObject().contains(QStringLiteral("chat-completions"))) continue;
            appendDiscoveredModel({
                {QStringLiteral("provider"), QStringLiteral("opencode")},
                {QStringLiteral("model"), hasCli ? (QStringLiteral("opencode/") + id) : id},
                {QStringLiteral("endpoint"), hasCli ? QStringLiteral("cli://opencode") : QStringLiteral("https://opencode.ai/zen/v1/chat/completions")},
                {QStringLiteral("source"), hasCli ? QStringLiteral("OpenCode CLI") : QStringLiteral("OpenCode Zen")},
                {QStringLiteral("badge"), QStringLiteral("FREE")},
                {QStringLiteral("free"), true},
            });
        }
    });

    // 5. Local OpenCode CLI (`opencode models`) if installed
    const QString opencodeBin = findOpenCodeExecutable();
    if (!opencodeBin.isEmpty()) {
        ++m_pendingProbes;
        const QString baseData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        const QString ocDataDir = baseData + QStringLiteral("/opencode-data");
        const QString ocCwdDir = baseData + QStringLiteral("/opencode-cwd");
        QDir().mkpath(ocDataDir);
        QDir().mkpath(ocCwdDir);

        auto* proc = new QProcess(this);
        proc->setProgram(opencodeBin);
        proc->setArguments({QStringLiteral("models")});
        proc->setWorkingDirectory(ocCwdDir);
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("XDG_DATA_HOME"), ocDataDir);
        const QString curPath = env.value(QStringLiteral("PATH"));
        if (!curPath.contains(QLatin1String("/opt/homebrew/bin"))) {
            env.insert(QStringLiteral("PATH"), QStringLiteral("/opt/homebrew/bin:/usr/local/bin:") + curPath);
        }
        proc->setProcessEnvironment(env);
        auto* killer = new QTimer(proc);
        killer->setSingleShot(true);
        connect(killer, &QTimer::timeout, proc, [proc]() {
            if (proc->state() != QProcess::NotRunning) proc->kill();
        });
        connect(proc, &QProcess::finished, this, [this, proc, currentScan](int exitCode, QProcess::ExitStatus) {
            if (currentScan == m_scanId && exitCode == 0) {
                const QString out = QString::fromUtf8(proc->readAllStandardOutput());
                const QStringList lines = out.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
                int added = 0;
                for (const QString& rawLine : lines) {
                    const QString line = rawLine.trimmed();
                    if (line.isEmpty() || !line.contains(QLatin1Char('/')) || line.contains(QLatin1Char(' '))) continue;
                    const bool isFree = line.contains(QLatin1String("free"), Qt::CaseInsensitive)
                                        || line.startsWith(QLatin1String("opencode/"), Qt::CaseInsensitive);
                    if (!isFree && added >= 8) continue;
                    appendDiscoveredModel({
                        {QStringLiteral("provider"), QStringLiteral("opencode")},
                        {QStringLiteral("model"), line},
                        {QStringLiteral("endpoint"), QStringLiteral("cli://opencode")},
                        {QStringLiteral("source"), QStringLiteral("OpenCode CLI")},
                        {QStringLiteral("badge"), isFree ? QStringLiteral("FREE·CLI") : QStringLiteral("CLI")},
                        {QStringLiteral("free"), isFree},
                    });
                    if (++added >= 12) break;
                }
            }
            proc->deleteLater();
            finishOneScanProbe(currentScan);
        });
        connect(proc, &QProcess::errorOccurred, this, [this, proc, currentScan](QProcess::ProcessError) {
            proc->deleteLater();
            finishOneScanProbe(currentScan);
        });
        killer->start(6000);
        proc->start();
        proc->closeWriteChannel();
    }

    // 6. Custom OpenAI-compatible endpoint /models if configured and distinct from above
    if (m_provider == QLatin1String("custom") && !m_endpointUrl.isEmpty()) {
        const QString customModelsUrl = deriveModelsUrl(m_endpointUrl);
        if (!customModelsUrl.isEmpty()
            && !customModelsUrl.startsWith(QLatin1String("http://127.0.0.1:1234"))
            && !customModelsUrl.startsWith(QLatin1String("http://127.0.0.1:8080"))) {
            const QString auth = m_apiKey.isEmpty() ? QString() : (QStringLiteral("Bearer ") + m_apiKey);
            const QString endpointCopy = m_endpointUrl;
            startHttpProbe(customModelsUrl, auth, [this, endpointCopy](const QByteArray& body) {
                const QJsonArray data = QJsonDocument::fromJson(body).object().value(QStringLiteral("data")).toArray();
                int count = 0;
                for (const QJsonValue& v : data) {
                    const QString id = v.toObject().value(QStringLiteral("id")).toString().trimmed();
                    if (id.isEmpty()) continue;
                    appendDiscoveredModel({
                        {QStringLiteral("provider"), QStringLiteral("custom")},
                        {QStringLiteral("model"), id},
                        {QStringLiteral("endpoint"), endpointCopy},
                        {QStringLiteral("source"), QStringLiteral("Custom")},
                        {QStringLiteral("badge"), id.contains(QLatin1String("free"), Qt::CaseInsensitive) ? QStringLiteral("FREE") : QStringLiteral("API")},
                        {QStringLiteral("free"), id.contains(QLatin1String("free"), Qt::CaseInsensitive)},
                    });
                    if (++count >= 15) break;
                }
            });
        }
    }

    if (m_pendingProbes == 0) {
        finishOneScanProbe(currentScan);
    }
}

void AiAssistantController::cancel() {
    if (m_activeReply) {
        m_activeReply->abort();
        m_activeReply->deleteLater();
        m_activeReply.clear();
    }
    if (m_activeProcess) {
        if (m_activeProcess->state() != QProcess::NotRunning) {
            m_activeProcess->kill();
        }
        m_activeProcess->deleteLater();
        m_activeProcess.clear();
    }
    if (m_busy) {
        m_busy = false;
        m_activeTask.clear();
        emit stateChanged();
    }
}

void AiAssistantController::clearResults() {
    m_lastError.clear();
    m_lastResult.clear();
    m_suggestions.clear();
    emit stateChanged();
}

QString AiAssistantController::buildConversationTranscript(const QString& conversationId, int limit) const {
    if (conversationId.isEmpty()) return {};
    const QVariantList msgs = Search::SemanticSearchEngine::instance()->getMessages(conversationId, limit, 0);
    if (msgs.isEmpty()) return {};

    // getMessages returns newest-first; reverse to chronological order
    QStringList lines;
    lines.reserve(msgs.size());
    for (int i = msgs.size() - 1; i >= 0; --i) {
        const QVariantMap m = msgs[i].toMap();
        const QString text = m.value(QStringLiteral("text")).toString().trimmed();
        if (text.isEmpty()) continue;
        const bool isSelf = m.value(QStringLiteral("isSelf")).toBool();
        const QString sender = isSelf ? QStringLiteral("Tôi")
                                      : m.value(QStringLiteral("senderName")).toString().trimmed();
        lines.append((sender.isEmpty() ? QStringLiteral("Khách") : sender) + QStringLiteral(": ") + text);
    }
    return lines.join(QLatin1Char('\n'));
}

void AiAssistantController::testConnection() {
    m_testStatus = QStringLiteral("Đang kiểm tra kết nối...");
    emit testStatusChanged();
    runCompletion(QStringLiteral("test"),
                  QStringLiteral("Reply with only the word OK."),
                  QStringLiteral("Ping"),
                  false);
}

void AiAssistantController::suggestReplies(const QString& conversationId,
                                           const QString& tone,
                                           const QString& currentDraft) {
    const QString transcript = buildConversationTranscript(conversationId, 20);
    if (transcript.isEmpty() && currentDraft.trimmed().isEmpty()) {
        m_lastError = QStringLiteral("Chưa có tin nhắn gần đây trong hội thoại này.");
        emit stateChanged();
        return;
    }

    QString toneDesc = QStringLiteral("tự nhiên, thân thiện, gần gũi");
    if (tone == QLatin1String("professional")) {
        toneDesc = QStringLiteral("lịch sự, chuyên nghiệp, rõ ràng");
    } else if (tone == QLatin1String("concise")) {
        toneDesc = QStringLiteral("ngắn gọn, đi thẳng vào vấn đề");
    } else if (tone == QLatin1String("sales")) {
        toneDesc = QStringLiteral("tư vấn bán hàng/CSKH nhiệt tình, khéo léo, chốt bước tiếp theo");
    }

    QString sys = QStringLiteral(
        "Bạn là trợ lý soạn tin nhắn thông minh trong ứng dụng chat Kora. "
        "Hãy đề xuất đúng 3 câu trả lời khác nhau phù hợp nhất để người dùng ('Tôi') gửi tiếp theo. "
        "Giọng điệu: %1. Dùng cùng ngôn ngữ với cuộc trò chuyện (mặc định tiếng Việt). "
        "CHỈ trả về một mảng JSON gồm đúng 3 chuỗi, không thêm giải thích hay markdown. Ví dụ: [\"Câu 1\", \"Câu 2\", \"Câu 3\"]")
                      .arg(toneDesc);
    if (!m_systemPrompt.isEmpty()) {
        sys += QStringLiteral("\nHướng dẫn bổ sung từ người dùng: ") + m_systemPrompt;
    }

    QString userPrompt = QStringLiteral("Hội thoại gần đây:\n") + transcript;
    if (!currentDraft.trimmed().isEmpty()) {
        userPrompt += QStringLiteral("\n\nÝ nháp hiện tại của tôi: ") + currentDraft.trimmed();
    }

    runCompletion(QStringLiteral("suggest"), sys, userPrompt, true);
}

void AiAssistantController::rewriteDraft(const QString& draftText, const QString& mode) {
    const QString clean = draftText.trimmed();
    if (clean.isEmpty()) {
        m_lastError = QStringLiteral("Hãy nhập nội dung nháp trong ô chat trước khi viết lại.");
        emit stateChanged();
        return;
    }

    QString taskDesc = QStringLiteral("Chỉnh sửa cho tự nhiên, mượt mà và đúng chính tả, giữ nguyên ý chính");
    if (mode == QLatin1String("professional")) {
        taskDesc = QStringLiteral("Viết lại theo phong cách lịch sự, chuyên nghiệp");
    } else if (mode == QLatin1String("shorter")) {
        taskDesc = QStringLiteral("Rút gọn thật súc tích, giữ đúng ý chính");
    } else if (mode == QLatin1String("translate_en")) {
        taskDesc = QStringLiteral("Dịch sang tiếng Anh tự nhiên phù hợp ngữ cảnh chat");
    } else if (mode == QLatin1String("translate_vi")) {
        taskDesc = QStringLiteral("Dịch sang tiếng Việt tự nhiên phù hợp ngữ cảnh chat");
    }

    QString sys = QStringLiteral(
        "Bạn là trợ lý biên tập tin nhắn trong Kora. %1. "
        "Chỉ trả về đúng nội dung tin nhắn đã chỉnh sửa, không thêm lời dẫn hay dấu ngoặc kép bao ngoài.")
                      .arg(taskDesc);
    if (!m_systemPrompt.isEmpty()) {
        sys += QStringLiteral("\nHướng dẫn bổ sung: ") + m_systemPrompt;
    }

    runCompletion(QStringLiteral("rewrite"), sys, clean, false);
}

void AiAssistantController::summarizeConversation(const QString& conversationId, int messageCount) {
    const QString transcript = buildConversationTranscript(conversationId, std::clamp(messageCount, 10, 80));
    if (transcript.isEmpty()) {
        m_lastError = QStringLiteral("Không có tin nhắn văn bản để tóm tắt.");
        emit stateChanged();
        return;
    }

    const QString sys = QStringLiteral(
        "Bạn là trợ lý tóm tắt hội thoại trong Kora. "
        "Hãy tóm tắt ngắn gọn bằng tiếng Việt (hoặc ngôn ngữ chính của hội thoại) gồm:\n"
        "• Ý chính đã trao đổi (2–4 gạch đầu dòng)\n"
        "• Việc cần làm / câu hỏi đang chờ phản hồi (nếu có)\n"
        "Giữ súc tích, dễ đọc trong 5 giây.");

    runCompletion(QStringLiteral("summarize"), sys, transcript, false);
}

void AiAssistantController::runCompletion(const QString& taskName,
                                          const QString& systemInstruction,
                                          const QString& userPrompt,
                                          bool parseSuggestions) {
    cancel();

    if (requiresApiKey() && m_apiKey.isEmpty()) {
        handleCompletionError(taskName,
                              QStringLiteral("Chưa nhập API Key cho %1. Mở Cài đặt → AI & MCP để cấu hình.").arg(m_provider));
        return;
    }

    m_busy = true;
    m_activeTask = taskName;
    m_lastError.clear();
    if (parseSuggestions) {
        m_suggestions.clear();
    } else if (taskName != QLatin1String("test")) {
        m_lastResult.clear();
    }
    emit stateChanged();

    // OpenCode CLI mode
    if (m_provider == QLatin1String("opencode") && m_endpointUrl.startsWith(QLatin1String("cli://opencode"))) {
        const QString combined = systemInstruction + QStringLiteral("\n\n") + userPrompt;
        runOpenCodeCli(taskName, combined, parseSuggestions);
        return;
    }

    QNetworkRequest req;
    req.setTransferTimeout(kRequestTimeoutMs);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Kora/1.0"));

    QByteArray payload;
    const QString endpoint = m_endpointUrl.isEmpty() ? defaultEndpointForProvider(m_provider) : m_endpointUrl;

    if (m_provider == QLatin1String("anthropic")) {
        req.setUrl(QUrl(endpoint));
        req.setRawHeader("x-api-key", m_apiKey.toUtf8());
        req.setRawHeader("anthropic-version", "2023-06-01");

        QJsonObject userMsg;
        userMsg[QStringLiteral("role")] = QStringLiteral("user");
        userMsg[QStringLiteral("content")] = userPrompt;

        QJsonObject body;
        body[QStringLiteral("model")] = m_model;
        body[QStringLiteral("max_tokens")] = 700;
        body[QStringLiteral("system")] = systemInstruction;
        body[QStringLiteral("messages")] = QJsonArray{userMsg};
        payload = QJsonDocument(body).toJson(QJsonDocument::Compact);
    } else if (m_provider == QLatin1String("gemini")) {
        QString base = endpoint;
        if (base.endsWith(QLatin1Char('/'))) base.chop(1);
        QUrl url(QStringLiteral("%1/models/%2:generateContent").arg(base, m_model));
        QUrlQuery q;
        q.addQueryItem(QStringLiteral("key"), m_apiKey);
        url.setQuery(q);
        req.setUrl(url);

        QJsonObject sysPart;
        sysPart[QStringLiteral("text")] = systemInstruction;
        QJsonObject sysInstr;
        sysInstr[QStringLiteral("parts")] = QJsonArray{sysPart};

        QJsonObject userPart;
        userPart[QStringLiteral("text")] = userPrompt;
        QJsonObject contentObj;
        contentObj[QStringLiteral("role")] = QStringLiteral("user");
        contentObj[QStringLiteral("parts")] = QJsonArray{userPart};

        QJsonObject body;
        body[QStringLiteral("systemInstruction")] = sysInstr;
        body[QStringLiteral("contents")] = QJsonArray{contentObj};
        payload = QJsonDocument(body).toJson(QJsonDocument::Compact);
    } else {
        // OpenAI, Ollama (/v1/chat/completions), OpenCode Zen, and Custom OpenAI-compatible
        req.setUrl(QUrl(endpoint));
        if (!m_apiKey.isEmpty()) {
            req.setRawHeader("Authorization", (QStringLiteral("Bearer ") + m_apiKey).toUtf8());
        }

        QJsonObject sysMsg;
        sysMsg[QStringLiteral("role")] = QStringLiteral("system");
        sysMsg[QStringLiteral("content")] = systemInstruction;

        QJsonObject userMsg;
        userMsg[QStringLiteral("role")] = QStringLiteral("user");
        userMsg[QStringLiteral("content")] = userPrompt;

        QJsonObject body;
        body[QStringLiteral("model")] = m_model;
        body[QStringLiteral("temperature")] = 0.5;
        body[QStringLiteral("messages")] = QJsonArray{sysMsg, userMsg};
        payload = QJsonDocument(body).toJson(QJsonDocument::Compact);
    }

    QNetworkReply* reply = m_nam->post(req, payload);
    m_activeReply = reply;

    connect(reply, &QNetworkReply::finished, this, [this, reply, taskName, parseSuggestions]() {
        const bool wasActive = (m_activeReply == reply);
        if (wasActive) m_activeReply.clear();

        const QByteArray raw = reply->readAll();
        const QNetworkReply::NetworkError netErr = reply->error();
        const QString errStr = reply->errorString();
        reply->deleteLater();

        if (!wasActive || netErr == QNetworkReply::OperationCanceledError) {
            return;
        }

        if (netErr != QNetworkReply::NoError) {
            handleCompletionError(taskName, extractErrorMessage(raw, errStr));
            return;
        }

        const QJsonDocument doc = QJsonDocument::fromJson(raw);
        if (!doc.isObject()) {
            handleCompletionError(taskName, QStringLiteral("Phản hồi không hợp lệ từ nhà cung cấp AI."));
            return;
        }

        QString text;
        if (m_provider == QLatin1String("anthropic")) {
            text = extractAnthropicContent(doc.object());
        } else if (m_provider == QLatin1String("gemini")) {
            text = extractGeminiContent(doc.object());
        } else {
            text = extractOpenAiContent(doc.object());
        }

        if (text.isEmpty()) {
            handleCompletionError(taskName, extractErrorMessage(raw, QStringLiteral("Model trả về nội dung rỗng.")));
            return;
        }
        handleCompletionSuccess(taskName, text, parseSuggestions);
    });
}

void AiAssistantController::runOpenCodeCli(const QString& taskName,
                                           const QString& fullPrompt,
                                           bool parseSuggestions) {
    const QString bin = findOpenCodeExecutable();
    if (bin.isEmpty()) {
        handleCompletionError(taskName, QStringLiteral("Không tìm thấy lệnh `opencode` trên máy."));
        return;
    }

    const QString baseData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    const QString ocDataDir = baseData + QStringLiteral("/opencode-data");
    const QString ocCwdDir = baseData + QStringLiteral("/opencode-cwd");
    QDir().mkpath(ocDataDir);
    QDir().mkpath(ocCwdDir);

    auto* proc = new QProcess(this);
    m_activeProcess = proc;
    proc->setProgram(bin);
    proc->setWorkingDirectory(ocCwdDir);

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("XDG_DATA_HOME"), ocDataDir);
    const QString curPath = env.value(QStringLiteral("PATH"));
    if (!curPath.contains(QLatin1String("/opt/homebrew/bin"))) {
        env.insert(QStringLiteral("PATH"), QStringLiteral("/opt/homebrew/bin:/usr/local/bin:") + curPath);
    }
    proc->setProcessEnvironment(env);

    QStringList args{QStringLiteral("run")};
    if (!m_model.isEmpty()) {
        const QString cliModel = m_model.contains(QLatin1Char('/'))
                                     ? m_model
                                     : (QStringLiteral("opencode/") + m_model);
        args << QStringLiteral("-m") << cliModel;
    }
    args << fullPrompt;
    proc->setArguments(args);

    auto* timer = new QTimer(proc);
    timer->setSingleShot(true);
    connect(timer, &QTimer::timeout, proc, [this, proc, taskName]() {
        if (m_activeProcess != proc) return;
        m_activeProcess.clear();
        if (proc->state() != QProcess::NotRunning) proc->kill();
        proc->deleteLater();
        handleCompletionError(taskName, QStringLiteral("OpenCode phản hồi quá thời gian (timeout). Hãy thử model nhanh như mimo-v2.6-flash-free."));
    });

    connect(proc, &QProcess::finished, this, [this, proc, taskName, parseSuggestions](int exitCode, QProcess::ExitStatus) {
        const bool wasActive = (m_activeProcess == proc);
        if (wasActive) m_activeProcess.clear();

        const QString stdOut = stripAnsiAndOpenCodeHeader(QString::fromUtf8(proc->readAllStandardOutput()));
        const QString stdErr = stripAnsiAndOpenCodeHeader(QString::fromUtf8(proc->readAllStandardError()));
        proc->deleteLater();

        if (!wasActive) return;

        if (exitCode != 0 || stdOut.isEmpty()) {
            handleCompletionError(taskName, stdErr.isEmpty() ? QStringLiteral("OpenCode CLI không trả về kết quả.") : stdErr.left(240));
            return;
        }
        handleCompletionSuccess(taskName, stdOut, parseSuggestions);
    });

    connect(proc, &QProcess::errorOccurred, this, [this, proc, taskName](QProcess::ProcessError) {
        if (m_activeProcess != proc) return;
        m_activeProcess.clear();
        const QString err = proc->errorString();
        proc->deleteLater();
        handleCompletionError(taskName, err);
    });

    timer->start(kRequestTimeoutMs);
    proc->start();
    proc->closeWriteChannel();
}

void AiAssistantController::handleCompletionSuccess(const QString& taskName,
                                                    const QString& text,
                                                    bool parseSuggestions) {
    m_busy = false;
    m_activeTask.clear();
    m_lastError.clear();

    if (taskName == QLatin1String("test")) {
        m_testStatus = QStringLiteral("Kết nối thành công · %1 (%2)").arg(m_model, m_provider);
        emit testStatusChanged();
        emit stateChanged();
        return;
    }

    if (parseSuggestions) {
        m_suggestions = parseSuggestionList(text);
        emit stateChanged();
        emit suggestionsReady(m_suggestions);
    } else {
        m_lastResult = text;
        emit stateChanged();
        emit resultReady(m_lastResult);
    }
}

void AiAssistantController::handleCompletionError(const QString& taskName, const QString& error) {
    m_busy = false;
    m_activeTask.clear();
    m_lastError = error;
    if (taskName == QLatin1String("test")) {
        m_testStatus = QStringLiteral("Lỗi: ") + error;
        emit testStatusChanged();
    }
    emit stateChanged();
}

QStringList AiAssistantController::parseSuggestionList(const QString& raw) {
    QString cleaned = raw.trimmed();
    // Strip markdown code fences if present
    if (cleaned.startsWith(QLatin1String("```"))) {
        const int firstNl = cleaned.indexOf(QLatin1Char('\n'));
        if (firstNl > 0) cleaned = cleaned.mid(firstNl + 1);
        if (cleaned.endsWith(QLatin1String("```"))) cleaned.chop(3);
        cleaned = cleaned.trimmed();
    }

    // Try JSON array directly or embedded [...]
    const int openBracket = cleaned.indexOf(QLatin1Char('['));
    const int closeBracket = cleaned.lastIndexOf(QLatin1Char(']'));
    if (openBracket >= 0 && closeBracket > openBracket) {
        const QJsonDocument doc = QJsonDocument::fromJson(cleaned.mid(openBracket, closeBracket - openBracket + 1).toUtf8());
        if (doc.isArray()) {
            QStringList out;
            for (const QJsonValue& v : doc.array()) {
                const QString s = v.toString().trimmed();
                if (!s.isEmpty()) out.append(s);
            }
            if (!out.isEmpty()) return out;
        }
    }

    // Fallback: split numbered or bulleted lines
    QStringList out;
    static const QRegularExpression prefixRe(QStringLiteral(R"(^\s*(?:[-*•]|\d+[.)])\s*)"));
    for (const QString& line : cleaned.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        QString s = line;
        s.remove(prefixRe);
        s = s.trimmed();
        if (s.startsWith(QLatin1Char('"')) && s.endsWith(QLatin1Char('"')) && s.size() > 2) {
            s = s.mid(1, s.size() - 2).trimmed();
        }
        if (!s.isEmpty()) out.append(s);
        if (out.size() >= 3) break;
    }
    if (out.isEmpty() && !cleaned.isEmpty()) {
        out.append(cleaned);
    }
    return out;
}

QString stripAnsiAndOpenCodeHeader(const QString& raw) {
    static const QRegularExpression ansiRe(QStringLiteral(R"(\x1B\[[0-9;?]*[ -/]*[@-~])"));
    QString s = raw;
    s.remove(ansiRe);
    const QStringList lines = s.split(QLatin1Char('\n'));
    QStringList out;
    bool skippedHeader = false;
    for (const QString& line : lines) {
        const QString trimmed = line.trimmed();
        if (!skippedHeader && trimmed.isEmpty()) continue;
        if (!skippedHeader && trimmed.startsWith(QLatin1String("> ")) && trimmed.contains(QChar(0x00B7))) {
            skippedHeader = true;
            continue;
        }
        skippedHeader = true;
        out.append(line);
    }
    return out.join(QLatin1Char('\n')).trimmed();
}

} // namespace Zalos::Core::Ai
