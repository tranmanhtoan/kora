#include "record_media.h"

#include "record_scaler.h"

#include <algorithm>

#include <mferror.h>

namespace Zalos::Core::Platform::Record {

namespace {

using Microsoft::WRL::ComPtr;

constexpr auto kVideoStream = static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM);
constexpr auto kAudioStream = static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM);

QByteArray soundOf(IMFSample* sample) {
    ComPtr<IMFMediaBuffer> buffer;
    BYTE* data = nullptr;
    DWORD length = 0;
    if (FAILED(sample->ConvertToContiguousBuffer(&buffer)) || FAILED(buffer->Lock(&data, nullptr, &length))) return {};
    const QByteArray pcm(reinterpret_cast<const char*>(data), static_cast<qsizetype>(length));
    buffer->Unlock();
    return pcm;
}

struct Layout {
    qsizetype rows{0};
    qsizetype stride{0};
};

Layout layoutOf(IMFSourceReader* reader) {
    ComPtr<IMFMediaType> type;
    UINT32 width = 0;
    UINT32 height = 0;
    if (FAILED(reader->GetCurrentMediaType(kVideoStream, &type))) return {};
    MFGetAttributeSize(type.Get(), MF_MT_FRAME_SIZE, &width, &height);
    return {height, static_cast<LONG>(MFGetAttributeUINT32(type.Get(), MF_MT_DEFAULT_STRIDE, width))};
}

Sample memoryCopy(IMFSample* sample, const Layout& layout, QSize size) {
    ComPtr<IMFMediaBuffer> buffer;
    ComPtr<IMF2DBuffer> flat;
    BYTE* data = nullptr;
    LONG pitch = 0;
    if (FAILED(sample->ConvertToContiguousBuffer(&buffer))) return {};
    const bool surface = SUCCEEDED(buffer.As(&flat)) && SUCCEEDED(flat->Lock2D(&data, &pitch));
    if (!surface && FAILED(buffer->Lock(&data, nullptr, nullptr))) return {};
    const qsizetype stride = surface ? pitch : layout.stride;
    const Sample copy = nv12Sample(data, data + stride * layout.rows, stride, size);
    if (surface) flat->Unlock2D();
    else buffer->Unlock();
    return copy;
}

Sample surfaceCopy(IMFSample* sample, SurfacePool& pool, ID3D11DeviceContext* context, QSize size) {
    ComPtr<IMFMediaBuffer> buffer;
    ComPtr<IMFDXGIBuffer> surface;
    ComPtr<ID3D11Texture2D> source;
    UINT from = 0;
    if (FAILED(sample->GetBufferByIndex(0, &buffer)) || FAILED(buffer.As(&surface))
        || FAILED(surface->GetResource(IID_PPV_ARGS(&source))) || FAILED(surface->GetSubresourceIndex(&from))) {
        return {};
    }
    ComPtr<ID3D11Texture2D> target;
    UINT slice = 0;
    Sample copy = pool.take(target, slice);
    for (int wait = 0; !copy && wait < 1000; ++wait) {
        Sleep(2);
        copy = pool.take(target, slice);
    }
    if (!copy) return {};
    const D3D11_BOX box{0, 0, 0, static_cast<UINT>(size.width()), static_cast<UINT>(size.height()), 1};
    context->CopySubresourceRegion(target.Get(), slice, 0, 0, 0, source.Get(), from, &box);
    return copy;
}

bool cut(const QString& input, const QString& output, qint64 from, qint64 to, const Movie& movie, ID3D11Device* device) {
    ComPtr<IMFDXGIDeviceManager> manager;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IMFAttributes> options;
    if (FAILED(media()->attributes(&options, 2))) return false;
    if (device) {
        manager = deviceManager(device);
        if (!manager) return false;
        device->GetImmediateContext(&context);
        options->SetUnknown(MF_SOURCE_READER_D3D_MANAGER, manager.Get());
        options->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, TRUE);
    }
    const ComPtr<IMFSourceReader> reader = openReader(input, options.Get());
    if (!reader
        || FAILED(reader->SetCurrentMediaType(kVideoStream, nullptr, mediaType(MFMediaType_Video, MFVideoFormat_NV12).Get()))
        || (movie.audio && FAILED(reader->SetCurrentMediaType(
                               kAudioStream, nullptr, soundType(MFAudioFormat_PCM, kSampleRate * kFrameBytes).Get())))) {
        return false;
    }
    PROPVARIANT position{};
    position.vt = VT_I8;
    position.hVal.QuadPart = from;
    if (FAILED(reader->SetCurrentPosition(GUID_NULL, position))) return false;

    const int fps = std::clamp(movie.fps, kSoftwareFps, kHardwareFps);
    SurfacePool pool;
    Mp4Writer writer;
    if ((manager && !pool.open(manager.Get(), movie.size, fps))
        || !writer.open(output, {.size = movie.size,
                                 .fps = fps,
                                 .audio = movie.audio,
                                 .pixels = Pixels::Nv12,
                                 .hardware = manager.Get(),
                                 .live = false})) {
        return false;
    }
    Layout layout = layoutOf(reader.Get());
    bool videoDone = false;
    bool soundDone = !movie.audio;
    LONGLONG videoAt = 0;
    LONGLONG soundAt = 0;
    while (!videoDone || !soundDone) {
        const bool takeVideo = !videoDone && (soundDone || videoAt <= soundAt);
        DWORD flags = 0;
        LONGLONG at = 0;
        ComPtr<IMFSample> sample;
        if (FAILED(reader->ReadSample(takeVideo ? kVideoStream : kAudioStream, 0, nullptr, &flags, &at, &sample))) return false;
        if ((flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) && takeVideo) layout = layoutOf(reader.Get());
        if ((flags & MF_SOURCE_READERF_ENDOFSTREAM) || (sample && at >= to)) {
            (takeVideo ? videoDone : soundDone) = true;
            continue;
        }
        if (!sample) continue;
        (takeVideo ? videoAt : soundAt) = at;
        if (takeVideo) {
            Sample copy = device ? surfaceCopy(sample.Get(), pool, context.Get(), movie.size)
                                 : memoryCopy(sample.Get(), layout, movie.size);
            if (!writer.video(std::max<qint64>(0, at - from), std::move(copy))) return false;
            continue;
        }
        const QByteArray pcm = soundOf(sample.Get());
        const qint64 samples = pcm.size() / kFrameBytes;
        const qint64 first = std::clamp<qint64>((from - at) * kSampleRate / kSecond, 0, samples);
        const qint64 last = std::clamp<qint64>((to - at) * kSampleRate / kSecond, 0, samples);
        if (last <= first) continue;
        if (!writer.audio(std::max<qint64>(0, at - from), pcm.mid(first * kFrameBytes, (last - first) * kFrameBytes))) {
            return false;
        }
    }
    return writer.finish(to - from);
}

}

bool trim(const QString& input, const QString& output, qint64 from, qint64 to) {
    const std::optional<Movie> movie = probe(input);
    if (!movie || movie->size.isEmpty()) return false;
    to = std::min(to, movie->duration);
    if (from < 0 || to <= from) return false;
    const ComPtr<ID3D11Device> device = createDevice(nullptr);
    return (device && cut(input, output, from, to, *movie, device.Get()))
        || cut(input, output, from, to, *movie, nullptr);
}

}
