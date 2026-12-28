#pragma once

#include <QString>

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

struct OrtSession;

namespace Zalos::Core::Ocr {

inline constexpr auto kDetectorFile = "ppocrv5_det.onnx";
inline constexpr auto kRecognizerFile = "ppocrv5_vi_rec.onnx";
inline constexpr auto kDictionaryFile = "vi_dict.txt";

struct Tensor {
    std::vector<int64_t> shape;
    std::vector<float> values;
};

bool runtimeAvailable();
QString modelDirectory();

class Network {
public:
    static std::unique_ptr<Network> load(const QString& path);
    ~Network();

    std::optional<Tensor> run(Tensor& input) const;

private:
    explicit Network(OrtSession* session) : m_session(session) {}

    OrtSession* m_session;
    QByteArray m_inputName;
    QByteArray m_outputName;
};

}
