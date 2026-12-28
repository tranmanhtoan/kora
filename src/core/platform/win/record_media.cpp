#include "record_media.h"

#include <QDir>
#include <QLibrary>

#include <algorithm>
#include <cstring>

#include <mferror.h>
#include <codecapi.h>
#include <strmif.h>

namespace Zalos::Core::Platform::Record {

namespace {

using Microsoft::WRL::ComPtr;

constexpr UINT32 kAacBytesPerSecond = 16000;

template <typename T>
void resolve(T& target, const char* library, const char* name) {
    target = reinterpret_cast<T>(QLibrary::resolve(QString::fromLatin1(library), name));
}

const wchar_t* wide(const QString& text) {
    return reinterpret_cast<const wchar_t*>(text.utf16());
}

ComPtr<IMFTransform> videoEncoder(IMFSinkWriter* writer, DWORD stream) {
    ComPtr<IMFSinkWriterEx> transforms;
    if (FAILED(writer->QueryInterface(__uuidof(IMFSinkWriterEx), reinterpret_cast<void**>(transforms.GetAddressOf())))) return {};
    GUID category{};
    ComPtr<IMFTransform> transform;
    for (DWORD i = 0; SUCCEEDED(transforms->GetTransformForStream(stream, i, &category, transform.ReleaseAndGetAddressOf())); ++i) {
        if (category == MFT_CATEGORY_VIDEO_ENCODER) return transform;
    }
    return {};
}

}

const MediaApi* media() {
    static const std::optional<MediaApi> loaded = []() -> std::optional<MediaApi> {
        MediaApi api{};
        resolve(api.startup, "mfplat", "MFStartup");
        resolve(api.attributes, "mfplat", "MFCreateAttributes");
        resolve(api.mediaType, "mfplat", "MFCreateMediaType");
        resolve(api.sample, "mfplat", "MFCreateSample");
        resolve(api.buffer, "mfplat", "MFCreateMemoryBuffer");
        resolve(api.sinkWriter, "mfreadwrite", "MFCreateSinkWriterFromURL");
        resolve(api.sourceReader, "mfreadwrite", "MFCreateSourceReaderFromURL");
        resolve(api.deviceManager, "mfplat", "MFCreateDXGIDeviceManager");
        resolve(api.sampleAllocator, "mfplat", "MFCreateVideoSampleAllocatorEx");
        if (!api.startup || !api.attributes || !api.mediaType || !api.sample || !api.buffer || !api.sinkWriter
            || !api.sourceReader || !api.deviceManager || !api.sampleAllocator) {
            return std::nullopt;
        }
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (FAILED(api.startup(MF_VERSION, MFSTARTUP_LITE))) return std::nullopt;
        return api;
    }();
    return loaded ? &*loaded : nullptr;
}

ComPtr<IMFMediaType> mediaType(const GUID& major, const GUID& subtype) {
    ComPtr<IMFMediaType> type;
    media()->mediaType(&type);
    type->SetGUID(MF_MT_MAJOR_TYPE, major);
    type->SetGUID(MF_MT_SUBTYPE, subtype);
    return type;
}

ComPtr<IMFMediaType> soundType(const GUID& subtype, UINT32 bytesPerSecond) {
    ComPtr<IMFMediaType> type = mediaType(MFMediaType_Audio, subtype);
    type->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
    type->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, kSampleRate);
    type->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, kChannels);
    type->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, bytesPerSecond);
    return type;
}

ComPtr<IMFMediaType> videoType(const GUID& subtype, QSize size, int fps) {
    ComPtr<IMFMediaType> type = mediaType(MFMediaType_Video, subtype);
    type->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    MFSetAttributeSize(type.Get(), MF_MT_FRAME_SIZE, static_cast<UINT32>(size.width()), static_cast<UINT32>(size.height()));
    MFSetAttributeRatio(type.Get(), MF_MT_FRAME_RATE, static_cast<UINT32>(fps), 1);
    MFSetAttributeRatio(type.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
    return type;
}

void setBt709(IMFMediaType* type) {
    type->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709);
    type->SetUINT32(MF_MT_VIDEO_PRIMARIES, MFVideoPrimaries_BT709);
    type->SetUINT32(MF_MT_TRANSFER_FUNCTION, MFVideoTransFunc_709);
    type->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235);
}

Sample bufferSample(IMFMediaBuffer* buffer) {
    Sample sample;
    if (!buffer || FAILED(media()->sample(&sample)) || FAILED(sample->AddBuffer(buffer))) return {};
    return sample;
}

Sample memorySample(qsizetype size, BYTE** data, ComPtr<IMFMediaBuffer>& buffer) {
    if (FAILED(media()->buffer(static_cast<DWORD>(size), buffer.ReleaseAndGetAddressOf()))
        || FAILED(buffer->Lock(data, nullptr, nullptr))) {
        return {};
    }
    buffer->SetCurrentLength(static_cast<DWORD>(size));
    return bufferSample(buffer.Get());
}

Sample imageSample(const QImage& image) {
    ComPtr<IMFMediaBuffer> buffer;
    BYTE* data = nullptr;
    Sample sample = memorySample(image.sizeInBytes(), &data, buffer);
    if (!sample) return {};
    std::memcpy(data, image.constBits(), static_cast<size_t>(image.sizeInBytes()));
    buffer->Unlock();
    return sample;
}

Sample nv12Sample(const BYTE* luma, const BYTE* chroma, qsizetype pitch, QSize size) {
    const qsizetype width = size.width();
    const qsizetype height = size.height();
    ComPtr<IMFMediaBuffer> buffer;
    BYTE* data = nullptr;
    Sample sample = memorySample(width * height * 3 / 2, &data, buffer);
    if (!sample) return {};
    for (qsizetype y = 0; y < height; ++y) std::memcpy(data + y * width, luma + y * pitch, static_cast<size_t>(width));
    data += width * height;
    for (qsizetype y = 0; y < height / 2; ++y) std::memcpy(data + y * width, chroma + y * pitch, static_cast<size_t>(width));
    buffer->Unlock();
    return sample;
}

ComPtr<IMFSourceReader> openReader(const QString& path, IMFAttributes* options) {
    ComPtr<IMFSourceReader> reader;
    if (!media() || FAILED(media()->sourceReader(wide(QDir::toNativeSeparators(path)), options, &reader))) return {};
    return reader;
}

struct Mp4Writer::State {
    ComPtr<IMFSinkWriter> writer;
    ComPtr<ICodecAPI> codec;
    DWORD videoStream{0};
    DWORD audioStream{0};
    int fps{kSoftwareFps};
    Sample pending;
    qint64 pendingAt{0};
    qint64 keyAt{0};
    QString encoder;

    bool writePending(qint64 duration) {
        if (codec && pendingAt - keyAt >= 2 * kSecond) {
            VARIANT value{};
            value.vt = VT_UI4;
            value.ulVal = 1;
            codec->SetValue(&CODECAPI_AVEncVideoForceKeyFrame, &value);
            keyAt = pendingAt;
        }
        pending->SetSampleTime(pendingAt);
        pending->SetSampleDuration(duration);
        return SUCCEEDED(writer->WriteSample(videoStream, pending.Get()));
    }
};

Mp4Writer::Mp4Writer() = default;
Mp4Writer::~Mp4Writer() = default;

bool Mp4Writer::open(const QString& path, const Format& format) {
    const MediaApi* api = media();
    if (!api) return false;
    auto state = std::make_unique<State>();
    state->fps = format.fps;

    ComPtr<IMFAttributes> options;
    if (FAILED(api->attributes(&options, 3))) return false;
    if (format.live) options->SetUINT32(MF_SINK_WRITER_DISABLE_THROTTLING, TRUE);
    if (format.hardware) {
        options->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, TRUE);
        options->SetUnknown(MF_SINK_WRITER_D3D_MANAGER, format.hardware);
    }
    if (FAILED(api->sinkWriter(wide(QDir::toNativeSeparators(path)), nullptr, options.Get(), &state->writer))) return false;

    const ComPtr<IMFMediaType> h264 = videoType(MFVideoFormat_H264, format.size, format.fps);
    h264->SetUINT32(MF_MT_AVG_BITRATE, static_cast<UINT32>(format.bitrate));
    h264->SetUINT32(MF_MT_MPEG2_PROFILE, format.hardware ? eAVEncH264VProfile_High : eAVEncH264VProfile_Main);
    setBt709(h264.Get());
    const bool rgb = format.pixels == Pixels::Rgb;
    const ComPtr<IMFMediaType> pixels = videoType(rgb ? MFVideoFormat_RGB32 : MFVideoFormat_NV12, format.size, format.fps);
    pixels->SetUINT32(MF_MT_DEFAULT_STRIDE, static_cast<UINT32>(format.size.width() * (rgb ? 4 : 1)));
    if (!rgb) setBt709(pixels.Get());

    ComPtr<IMFAttributes> encoding;
    if (FAILED(api->attributes(&encoding, 4))) return false;
    encoding->SetUINT32(CODECAPI_AVEncMPVGOPSize, static_cast<UINT32>(format.fps * 2));
    if (format.hardware) {
        encoding->SetUINT32(CODECAPI_AVEncCommonRateControlMode, eAVEncCommonRateControlMode_UnconstrainedVBR);
        encoding->SetUINT32(CODECAPI_AVEncCommonMeanBitRate, static_cast<UINT32>(format.bitrate));
    } else {
        encoding->SetUINT32(CODECAPI_AVEncNumWorkerThreads, 2);
    }
    if (FAILED(state->writer->AddStream(h264.Get(), &state->videoStream))
        || FAILED(state->writer->SetInputMediaType(state->videoStream, pixels.Get(), encoding.Get()))) {
        return false;
    }

    if (format.audio) {
        const ComPtr<IMFMediaType> aac = soundType(MFAudioFormat_AAC, kAacBytesPerSecond);
        const ComPtr<IMFMediaType> pcm = soundType(MFAudioFormat_PCM, kSampleRate * kFrameBytes);
        pcm->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, kFrameBytes);
        if (FAILED(state->writer->AddStream(aac.Get(), &state->audioStream))
            || FAILED(state->writer->SetInputMediaType(state->audioStream, pcm.Get(), nullptr))) {
            return false;
        }
    }

    if (FAILED(state->writer->BeginWriting())) return false;
    if (const ComPtr<IMFTransform> encoder = videoEncoder(state->writer.Get(), state->videoStream)) {
        ComPtr<IMFAttributes> traits;
        wchar_t* name = nullptr;
        UINT32 length = 0;
        if (SUCCEEDED(encoder->GetAttributes(&traits))) {
            if (SUCCEEDED(traits->GetAllocatedString(MFT_FRIENDLY_NAME_Attribute, &name, &length))) {
                state->encoder = QString::fromWCharArray(name, static_cast<qsizetype>(length));
                CoTaskMemFree(name);
            }
        }
        UINT32 asynchronous = 0;
        if (traits) traits->GetUINT32(MF_TRANSFORM_ASYNC, &asynchronous);
        if (format.hardware && !asynchronous) return false;
    } else if (format.hardware) {
        return false;
    }
    state->writer->GetServiceForStream(state->videoStream, GUID_NULL, IID_ICodecAPI,
                                       reinterpret_cast<void**>(state->codec.ReleaseAndGetAddressOf()));
    m_state = std::move(state);
    return true;
}

bool Mp4Writer::video(qint64 at, Sample picture) {
    State& s = *m_state;
    if (!picture) return false;
    if (!s.pending) {
        s.pendingAt = at;
    } else if (at > s.pendingAt) {
        if (!s.writePending(at - s.pendingAt)) return false;
        s.pendingAt = at;
    }
    s.pending = std::move(picture);
    return true;
}

bool Mp4Writer::audio(qint64 at, const QByteArray& pcm) {
    ComPtr<IMFMediaBuffer> buffer;
    BYTE* data = nullptr;
    const Sample sample = memorySample(pcm.size(), &data, buffer);
    if (!sample) return false;
    std::memcpy(data, pcm.constData(), static_cast<size_t>(pcm.size()));
    buffer->Unlock();
    sample->SetSampleTime(at);
    sample->SetSampleDuration(pcm.size() / kFrameBytes * kSecond / kSampleRate);
    return SUCCEEDED(m_state->writer->WriteSample(m_state->audioStream, sample.Get()));
}

bool Mp4Writer::finish(qint64 end) {
    if (!m_state || !m_state->pending) return false;
    State& s = *m_state;
    const bool written = s.writePending(std::max(end - s.pendingAt, kSecond / s.fps));
    const bool finalized = SUCCEEDED(s.writer->Finalize());
    m_state.reset();
    return written && finalized;
}

bool Mp4Writer::behind() const {
    MF_SINK_WRITER_STATISTICS statistics{};
    statistics.cb = sizeof(statistics);
    return SUCCEEDED(m_state->writer->GetStatistics(m_state->videoStream, &statistics))
        && statistics.qwNumSamplesReceived > statistics.qwNumSamplesEncoded + static_cast<QWORD>(m_state->fps);
}

QString Mp4Writer::encoder() const { return m_state ? m_state->encoder : QString(); }

std::optional<Movie> probe(const QString& path) {
    const ComPtr<IMFSourceReader> reader = openReader(path, nullptr);
    if (!reader) return std::nullopt;
    Movie movie;
    ComPtr<IMFMediaType> type;
    for (DWORD stream = 0; SUCCEEDED(reader->GetNativeMediaType(stream, 0, type.ReleaseAndGetAddressOf())); ++stream) {
        GUID major{};
        GUID subtype{};
        type->GetGUID(MF_MT_MAJOR_TYPE, &major);
        type->GetGUID(MF_MT_SUBTYPE, &subtype);
        if (major == MFMediaType_Video) {
            UINT32 width = 0;
            UINT32 height = 0;
            UINT32 rate = 0;
            UINT32 scale = 0;
            MFGetAttributeSize(type.Get(), MF_MT_FRAME_SIZE, &width, &height);
            MFGetAttributeRatio(type.Get(), MF_MT_FRAME_RATE, &rate, &scale);
            movie.size = QSize(static_cast<int>(width), static_cast<int>(height));
            movie.fps = scale ? static_cast<int>((rate + scale / 2) / scale) : 0;
            movie.h264 = subtype == MFVideoFormat_H264;
        } else if (major == MFMediaType_Audio) {
            movie.audio = true;
            movie.aac = subtype == MFAudioFormat_AAC;
            movie.channels = static_cast<int>(MFGetAttributeUINT32(type.Get(), MF_MT_AUDIO_NUM_CHANNELS, 0));
        }
    }
    PROPVARIANT value{};
    if (SUCCEEDED(reader->GetPresentationAttribute(static_cast<DWORD>(MF_SOURCE_READER_MEDIASOURCE), MF_PD_DURATION, &value))) {
        movie.duration = static_cast<qint64>(value.uhVal.QuadPart);
    }
    return movie;
}

}
