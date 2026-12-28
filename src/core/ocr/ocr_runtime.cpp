#include "ocr_runtime.h"

#include "app_identity.h"
#include "onnxruntime_c_api.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLibrary>
#include <QStandardPaths>
#include <QThread>

#include <algorithm>

namespace Zalos::Core::Ocr {

namespace {

constexpr uint32_t kApiVersion = 17;
constexpr int kMaxThreads = 4;

#ifdef Q_OS_WIN
QString runtimeFile() {
    return QCoreApplication::applicationDirPath() + QStringLiteral("/onnxruntime.dll");
}
#endif

const OrtApi* api() {
    static const OrtApi* const table = []() -> const OrtApi* {
        QLibrary library;
#ifdef Q_OS_WIN
        library.setFileName(runtimeFile());
#else
        library.setFileNameAndVersion(QStringLiteral("onnxruntime"), 1);
#endif
        const auto base = reinterpret_cast<decltype(&OrtGetApiBase)>(library.resolve("OrtGetApiBase"));
        return base ? base()->GetApi(kApiVersion) : nullptr;
    }();
    return table;
}

bool check(OrtStatus* status) {
    if (!status) return true;
    qWarning("onnxruntime: %s", api()->GetErrorMessage(status));
    api()->ReleaseStatus(status);
    return false;
}

OrtEnv* environment() {
    static OrtEnv* const env = [] {
        OrtEnv* created = nullptr;
        check(api()->CreateEnv(ORT_LOGGING_LEVEL_WARNING, "ocr", &created));
        return created;
    }();
    return env;
}

std::optional<Tensor> copyTensor(OrtValue* value) {
    OrtTensorTypeAndShapeInfo* info = nullptr;
    if (!check(api()->GetTensorTypeAndShape(value, &info))) return std::nullopt;
    Tensor tensor;
    size_t rank = 0;
    size_t count = 0;
    bool ok = check(api()->GetDimensionsCount(info, &rank));
    tensor.shape.resize(rank);
    ok = ok && check(api()->GetDimensions(info, tensor.shape.data(), rank))
         && check(api()->GetTensorShapeElementCount(info, &count));
    api()->ReleaseTensorTypeAndShapeInfo(info);
    void* data = nullptr;
    if (!ok || !check(api()->GetTensorMutableData(value, &data))) return std::nullopt;
    const float* values = static_cast<const float*>(data);
    tensor.values.assign(values, values + count);
    return tensor;
}

}

bool runtimeAvailable() {
#ifdef Q_OS_WIN
    return QFileInfo::exists(runtimeFile());
#else
    return api() != nullptr;
#endif
}

QString modelDirectory() {
    const QString appDir = QCoreApplication::applicationDirPath();
    QStringList candidates{
        appDir + QStringLiteral("/../share/" ZALOS_APP_SLUG "/ocr"),
        appDir + QStringLiteral("/assets/ocr"),
        appDir + QStringLiteral("/../assets/ocr"),
    };
    candidates << QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, QStringLiteral(ZALOS_APP_SLUG "/ocr"),
                                            QStandardPaths::LocateDirectory);
#ifdef ZALOS_SOURCE_DIR
    candidates << QStringLiteral(ZALOS_SOURCE_DIR "/assets/ocr");
#endif
    for (const QString& path : std::as_const(candidates)) {
        const QDir dir(path);
        if (dir.exists(kDetectorFile) && dir.exists(kRecognizerFile) && dir.exists(kDictionaryFile)) return path;
    }
    return {};
}

std::unique_ptr<Network> Network::load(const QString& path) {
    if (!api()) return nullptr;
    OrtSessionOptions* options = nullptr;
    if (!check(api()->CreateSessionOptions(&options))) return nullptr;
    OrtSession* session = nullptr;
    const bool ready =
        check(api()->SetIntraOpNumThreads(options, std::min(kMaxThreads, QThread::idealThreadCount())))
        && check(api()->DisableCpuMemArena(options))
        && check(api()->SetSessionGraphOptimizationLevel(options, ORT_ENABLE_ALL))
#ifdef Q_OS_WIN
        && check(api()->CreateSession(environment(), path.toStdWString().c_str(), options, &session));
#else
        && check(api()->CreateSession(environment(), QFile::encodeName(path).constData(), options, &session));
#endif
    api()->ReleaseSessionOptions(options);
    if (!ready) return nullptr;

    std::unique_ptr<Network> network(new Network(session));
    OrtAllocator* allocator = nullptr;
    char* input = nullptr;
    char* output = nullptr;
    if (!check(api()->GetAllocatorWithDefaultOptions(&allocator))
        || !check(api()->SessionGetInputName(session, 0, allocator, &input))
        || !check(api()->SessionGetOutputName(session, 0, allocator, &output))) {
        return nullptr;
    }
    network->m_inputName = input;
    network->m_outputName = output;
    check(api()->AllocatorFree(allocator, input));
    check(api()->AllocatorFree(allocator, output));
    return network;
}

Network::~Network() {
    api()->ReleaseSession(m_session);
}

std::optional<Tensor> Network::run(Tensor& input) const {
    OrtMemoryInfo* memory = nullptr;
    if (!check(api()->CreateCpuMemoryInfo(OrtArenaAllocator, OrtMemTypeDefault, &memory))) return std::nullopt;
    OrtValue* value = nullptr;
    OrtValue* result = nullptr;
    const char* inputName = m_inputName.constData();
    const char* outputName = m_outputName.constData();
    std::optional<Tensor> output;
    if (check(api()->CreateTensorWithDataAsOrtValue(memory, input.values.data(), input.values.size() * sizeof(float),
                                                    input.shape.data(), input.shape.size(),
                                                    ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, &value))
        && check(api()->Run(m_session, nullptr, &inputName, &value, 1, &outputName, 1, &result))) {
        output = copyTensor(result);
    }
    api()->ReleaseValue(result);
    api()->ReleaseValue(value);
    api()->ReleaseMemoryInfo(memory);
    return output;
}

}
