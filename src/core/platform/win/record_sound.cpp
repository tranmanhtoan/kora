#include "record_sound.h"

#include "record_media.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>

#include <windows.h>
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

namespace Zalos::Core::Platform::Record {

namespace {

using Microsoft::WRL::ComPtr;

constexpr qint64 kTolerance = kSampleRate / 50;

class DeviceSound : public Sound {
public:
    explicit DeviceSound(EDataFlow flow) : m_flow(flow) {}
    ~DeviceSound() override { close(); }

    bool start() {
        return SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&m_devices)))
            && open();
    }

    void read(std::vector<Packet>& into) override {
        if (m_client && !drain(into)) close();
        const auto now = std::chrono::steady_clock::now();
        if (now < m_checkAt) return;
        m_checkAt = now + std::chrono::milliseconds(500);
        if (!m_client || identity(defaultDevice().Get()) != m_id) open();
    }

private:
    ComPtr<IMMDevice> defaultDevice() const {
        ComPtr<IMMDevice> device;
        m_devices->GetDefaultAudioEndpoint(m_flow, eConsole, &device);
        return device;
    }

    static QString identity(IMMDevice* device) {
        LPWSTR text = nullptr;
        if (!device || FAILED(device->GetId(&text))) return {};
        const QString id = QString::fromWCharArray(text);
        CoTaskMemFree(text);
        return id;
    }

    bool open() {
        close();
        const ComPtr<IMMDevice> device = defaultDevice();
        m_id = identity(device.Get());
        if (!device || FAILED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                                               reinterpret_cast<void**>(m_client.ReleaseAndGetAddressOf())))) {
            return false;
        }
        m_channels = m_flow == eRender ? kChannels : 1;
        const WORD block = static_cast<WORD>(m_channels * 2);
        WAVEFORMATEX format{WAVE_FORMAT_PCM, static_cast<WORD>(m_channels), kSampleRate,
                            static_cast<DWORD>(kSampleRate * block), block, 16, 0};
        const DWORD flags = AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY
            | (m_flow == eRender ? AUDCLNT_STREAMFLAGS_LOOPBACK : 0);
        if (FAILED(m_client->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, kSecond, 0, &format, nullptr))
            || FAILED(m_client->GetService(IID_PPV_ARGS(m_capture.ReleaseAndGetAddressOf())))
            || FAILED(m_client->Start())) {
            close();
            return false;
        }
        return true;
    }

    void close() {
        if (m_client) m_client->Stop();
        m_capture.Reset();
        m_client.Reset();
    }

    bool drain(std::vector<Packet>& into) {
        for (;;) {
            UINT32 waiting = 0;
            if (FAILED(m_capture->GetNextPacketSize(&waiting))) return false;
            if (waiting == 0) return true;
            BYTE* data = nullptr;
            UINT32 frames = 0;
            DWORD flags = 0;
            UINT64 time = 0;
            if (FAILED(m_capture->GetBuffer(&data, &frames, &flags, nullptr, &time))) return false;
            Packet packet;
            if (!(flags & AUDCLNT_BUFFERFLAGS_TIMESTAMP_ERROR)) packet.at = static_cast<qint64>(time);
            packet.pcm = QByteArray(static_cast<qsizetype>(frames) * kFrameBytes, '\0');
            if (!(flags & AUDCLNT_BUFFERFLAGS_SILENT)) {
                auto* out = reinterpret_cast<qint16*>(packet.pcm.data());
                const auto* in = reinterpret_cast<const qint16*>(data);
                if (m_channels == kChannels) std::memcpy(out, in, static_cast<size_t>(packet.pcm.size()));
                else for (UINT32 i = 0; i < frames; ++i) out[2 * i] = out[2 * i + 1] = in[i];
            }
            into.push_back(std::move(packet));
            m_capture->ReleaseBuffer(frames);
        }
    }

    ComPtr<IMMDeviceEnumerator> m_devices;
    ComPtr<IAudioClient> m_client;
    ComPtr<IAudioCaptureClient> m_capture;
    std::chrono::steady_clock::time_point m_checkAt;
    QString m_id;
    EDataFlow m_flow;
    int m_channels{kChannels};
};

std::unique_ptr<Sound> openSound(EDataFlow flow) {
    auto sound = std::make_unique<DeviceSound>(flow);
    if (!sound->start()) return nullptr;
    return sound;
}

}

std::unique_ptr<Sound> openSystemSound() { return openSound(eRender); }

std::unique_ptr<Sound> openMicrophone() { return openSound(eCapture); }

void Mixer::add(size_t track, qint64 frame, const QByteArray& pcm) {
    const qint64 frames = pcm.size() / kFrameBytes;
    qint64& next = m_next[track];
    if (frame < 0 || std::abs(frame - next) <= kTolerance) frame = next;
    const qint64 skip = std::max<qint64>(0, std::max(m_taken, next) - frame);
    next = std::max(next, frame + frames);
    if (skip >= frames) return;
    const auto start = static_cast<size_t>(frame + skip - m_taken) * kChannels;
    const auto count = static_cast<size_t>(frames - skip) * kChannels;
    if (m_sum.size() < start + count) m_sum.resize(start + count);
    const auto* samples = reinterpret_cast<const qint16*>(pcm.constData()) + skip * kChannels;
    for (size_t i = 0; i < count; ++i) m_sum[start + i] += samples[i];
}

QByteArray Mixer::take(qint64 upTo) {
    if (upTo <= m_taken) return {};
    const auto count = static_cast<size_t>(upTo - m_taken) * kChannels;
    QByteArray pcm(static_cast<qsizetype>(count * 2), '\0');
    auto* out = reinterpret_cast<qint16*>(pcm.data());
    const size_t ready = std::min(count, m_sum.size());
    for (size_t i = 0; i < ready; ++i) out[i] = static_cast<qint16>(std::clamp<qint32>(m_sum[i], INT16_MIN, INT16_MAX));
    m_sum.erase(m_sum.begin(), m_sum.begin() + static_cast<qsizetype>(ready));
    m_taken = upTo;
    return pcm;
}

}
