#pragma once

#include <QByteArray>
#include <QImage>
#include <QSize>
#include <QString>

#include <memory>
#include <optional>

#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>

namespace Zalos::Core::Platform::Record {

constexpr qint64 kSecond = 10'000'000;
constexpr int kSampleRate = 48000;
constexpr int kChannels = 2;
constexpr int kFrameBytes = kChannels * 2;
constexpr int kHardwareFps = 30;
constexpr int kSoftwareFps = 15;
constexpr int kBitrate = 1'200'000;

struct MediaApi {
    decltype(&::MFStartup) startup;
    decltype(&::MFCreateAttributes) attributes;
    decltype(&::MFCreateMediaType) mediaType;
    decltype(&::MFCreateSample) sample;
    decltype(&::MFCreateMemoryBuffer) buffer;
    decltype(&::MFCreateSinkWriterFromURL) sinkWriter;
    decltype(&::MFCreateSourceReaderFromURL) sourceReader;
    decltype(&::MFCreateDXGIDeviceManager) deviceManager;
    decltype(&::MFCreateVideoSampleAllocatorEx) sampleAllocator;
};

const MediaApi* media();

using Sample = Microsoft::WRL::ComPtr<IMFSample>;

enum class Pixels { Rgb, Nv12 };

struct Format {
    QSize size;
    int fps{kSoftwareFps};
    bool audio{false};
    Pixels pixels{Pixels::Rgb};
    IMFDXGIDeviceManager* hardware{nullptr};
    int bitrate{kBitrate};
    bool live{true};
};

struct Movie {
    QSize size;
    int fps{0};
    int channels{0};
    qint64 duration{0};
    bool h264{false};
    bool audio{false};
    bool aac{false};
};

Microsoft::WRL::ComPtr<IMFMediaType> mediaType(const GUID& major, const GUID& subtype);
Microsoft::WRL::ComPtr<IMFMediaType> videoType(const GUID& subtype, QSize size, int fps);
Microsoft::WRL::ComPtr<IMFMediaType> soundType(const GUID& subtype, UINT32 bytesPerSecond);
void setBt709(IMFMediaType* type);
Sample memorySample(qsizetype size, BYTE** data, Microsoft::WRL::ComPtr<IMFMediaBuffer>& buffer);
Sample bufferSample(IMFMediaBuffer* buffer);
Sample imageSample(const QImage& image);
Sample nv12Sample(const BYTE* luma, const BYTE* chroma, qsizetype pitch, QSize size);
Microsoft::WRL::ComPtr<IMFSourceReader> openReader(const QString& path, IMFAttributes* options);

class Mp4Writer {
public:
    Mp4Writer();
    ~Mp4Writer();

    bool open(const QString& path, const Format& format);
    bool video(qint64 at, Sample picture);
    bool audio(qint64 at, const QByteArray& pcm);
    bool finish(qint64 end);
    bool behind() const;
    QString encoder() const;

private:
    struct State;
    std::unique_ptr<State> m_state;
};

std::optional<Movie> probe(const QString& path);
bool trim(const QString& input, const QString& output, qint64 from, qint64 to);

}
