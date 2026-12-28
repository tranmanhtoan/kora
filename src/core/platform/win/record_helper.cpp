#include "record_helper.h"

#include "platform/helper_process.h"
#include "record_capture.h"
#include "record_media.h"
#include "record_scaler.h"
#include "record_sound.h"

#include <QFile>
#include <QFileInfo>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <utility>

#include <windows.h>
#include <roapi.h>

namespace Zalos::Core::Platform::Record {

namespace {

constexpr qint64 kMillisecond = kSecond / 1000;
constexpr qint64 kIdle = kSecond / 10;
constexpr qint64 kSoundDelay = kSecond / 10;
constexpr int kHardwareWidth = 160;
constexpr int kHardwareHeight = 128;

void fail(HelperChannel& channel, const QString& code) {
    channel.write({{QStringLiteral("event"), QStringLiteral("error")}, {QStringLiteral("code"), code}});
}

class Take {
public:
    static std::unique_ptr<Take> start(HelperChannel& channel, const Devices& devices, const QCborMap& request) {
        auto take = std::unique_ptr<Take>(new Take(channel));
        take->m_screen = devices.screen(request);
        if (!take->m_screen) {
            fail(channel, QStringLiteral("source"));
            return nullptr;
        }
        if (request[QStringLiteral("system")].toBool()) take->m_sounds[0] = devices.system();
        if (request[QStringLiteral("mic")].toBool()) take->m_sounds[1] = devices.microphone();
        const bool audio = take->m_sounds[0] || take->m_sounds[1];
        if (audio) take->m_mixer.emplace(take->m_sounds.size());
        take->m_path = request[QStringLiteral("output")].toString();
        take->m_output = outputSize(take->m_screen->size());
        if (!take->openWriter(request, audio)) {
            QFile::remove(take->m_path);
            fail(channel, QStringLiteral("encoder"));
            return nullptr;
        }
        take->m_limit = request[QStringLiteral("maxSeconds")].toInteger() * kSecond;
        take->m_start = take->m_resumedAt = take->m_due = clockTime();
        channel.write({{QStringLiteral("event"), QStringLiteral("started")},
                       {QStringLiteral("width"), take->m_output.width()},
                       {QStringLiteral("height"), take->m_output.height()},
                       {QStringLiteral("system"), take->m_sounds[0] != nullptr},
                       {QStringLiteral("mic"), take->m_sounds[1] != nullptr},
                       {QStringLiteral("fps"), static_cast<qint64>(kSecond / take->m_interval)},
                       {QStringLiteral("encoder"), take->m_writer->encoder()}});
        return take;
    }

    qint64 due() const { return m_due; }

    bool tick() {
        const qint64 now = clockTime();
        m_due += m_interval;
        if (m_due < now) m_due = now + m_interval;
        listen();
        const Screen::Grab grab = m_screen->grab(m_frame);
        if (grab == Screen::Grab::Gone) {
            finish(true, false);
            return false;
        }
        if (grab == Screen::Grab::Fresh) m_fresh = true;
        if (m_pausedAt) {
            m_due = now + kIdle;
            return true;
        }
        const qint64 at = recorded(now);
        if (m_limit > 0 && at >= m_limit) {
            finish(true, true);
            return false;
        }
        if (!writePicture(at) || !writeSound(at - kSoundDelay)) return broken();
        if (at - m_reportedAt >= kSecond / 2) {
            m_reportedAt = at;
            m_channel.write({{QStringLiteral("event"), QStringLiteral("progress")},
                             {QStringLiteral("ms"), at / kMillisecond},
                             {QStringLiteral("bytes"), QFileInfo(m_path).size()}});
        }
        return true;
    }

    void pause() {
        if (m_pausedAt) return;
        listen();
        m_pausedAt = clockTime();
    }

    void resume() {
        if (!m_pausedAt) return;
        listen();
        m_resumedAt = m_due = clockTime();
        m_paused += m_resumedAt - *m_pausedAt;
        m_pausedAt.reset();
        m_pictureAt = -kSecond;
    }

    void finish(bool keep, bool limit) {
        const qint64 end = recorded(clockTime());
        bool saved = false;
        if (keep) {
            listen();
            saved = writeSound(end) && m_writer->finish(end);
        }
        m_writer.reset();
        if (!saved) QFile::remove(m_path);
        if (keep && !saved) {
            fail(m_channel, QStringLiteral("write"));
            return;
        }
        m_channel.write({{QStringLiteral("event"), QStringLiteral("stopped")},
                         {QStringLiteral("cancelled"), !keep},
                         {QStringLiteral("path"), m_path},
                         {QStringLiteral("durationMs"), end / kMillisecond},
                         {QStringLiteral("bytes"), QFileInfo(m_path).size()},
                         {QStringLiteral("width"), m_output.width()},
                         {QStringLiteral("height"), m_output.height()},
                         {QStringLiteral("limit"), limit}});
    }

private:
    explicit Take(HelperChannel& channel) : m_channel(channel) {}

    bool openWriter(const QCborMap& request, bool audio) {
        const auto attempt = [&](const char* path, int preferred, const auto& make) {
            const int fps = static_cast<int>(std::clamp<qint64>(request[QStringLiteral("fps")].toInteger(preferred), 1, 60));
            std::unique_ptr<Scaler> scaler = make(fps);
            if (!scaler) return false;
            m_writer.emplace();
            if (!m_writer->open(m_path, {.size = m_output,
                                         .fps = fps,
                                         .audio = audio,
                                         .pixels = scaler->pixels(),
                                         .hardware = scaler->manager()})) {
                m_writer.reset();
                return false;
            }
            m_scaler = std::move(scaler);
            m_interval = kSecond / fps;
            std::fprintf(stderr, "screen recording: %s, %dx%d at %d fps, %s\n", path, m_output.width(), m_output.height(),
                         fps, qUtf8Printable(m_writer->encoder()));
            return true;
        };
        ID3D11Device* device = m_screen->device();
        const bool processor = device && request[QStringLiteral("processor")].toBool(true);
        const bool hardware = processor && request[QStringLiteral("hardware")].toBool(true)
            && m_output.width() >= kHardwareWidth && m_output.height() >= kHardwareHeight;
        const auto video = [&](bool readBack) {
            return [&, readBack](int fps) { return videoScaler(device, m_screen->size(), m_output, fps, readBack); };
        };
        return (hardware && attempt("hardware encoder", kHardwareFps, video(false)))
            || (processor && attempt("software encoder", kSoftwareFps, video(true)))
            || attempt("processor", kSoftwareFps, [&](int) { return plainScaler(m_output); });
    }

    qint64 recorded(qint64 time) const {
        return (m_pausedAt ? std::min(time, *m_pausedAt) : time) - m_start - m_paused;
    }

    void listen() {
        for (size_t track = 0; track < m_sounds.size(); ++track) {
            if (!m_sounds[track]) continue;
            m_packets.clear();
            m_sounds[track]->read(m_packets);
            for (const Packet& packet : m_packets) {
                const bool known = packet.at >= 0;
                if (known && packet.at < m_resumedAt) continue;
                if (m_pausedAt && (!known || packet.at >= *m_pausedAt)) continue;
                m_mixer->add(track, known ? recorded(packet.at) * kSampleRate / kSecond : -1, packet.pcm);
            }
        }
    }

    bool writeSound(qint64 upTo) {
        if (!m_mixer) return true;
        const qint64 from = m_mixer->taken();
        const QByteArray pcm = m_mixer->take(upTo * kSampleRate / kSecond);
        return pcm.isEmpty() || m_writer->audio(from * kSecond / kSampleRate, pcm);
    }

    bool writePicture(qint64 at) {
        if (m_writer->behind()) return true;
        if (m_fresh) {
            Sample picture = m_scaler->draw(m_frame);
            if (!picture) return true;
            m_fresh = false;
            qint64 stamp = m_frame.at > m_resumedAt ? recorded(m_frame.at) : at;
            if (!m_pictured) stamp = 0;
            m_pictured = true;
            m_pictureAt = at;
            return m_writer->video(stamp, std::move(picture));
        }
        if (!m_pictured || at - m_pictureAt < kSecond) return true;
        Sample picture = m_scaler->again();
        if (!picture) return true;
        m_pictureAt = at;
        return m_writer->video(at, std::move(picture));
    }

    bool broken() {
        m_writer.reset();
        QFile::remove(m_path);
        fail(m_channel, QStringLiteral("write"));
        return false;
    }

    HelperChannel& m_channel;
    std::unique_ptr<Screen> m_screen;
    std::unique_ptr<Scaler> m_scaler;
    std::array<std::unique_ptr<Sound>, 2> m_sounds;
    std::optional<Mixer> m_mixer;
    std::optional<Mp4Writer> m_writer;
    std::vector<Packet> m_packets;
    Frame m_frame;
    QString m_path;
    QSize m_output;
    std::optional<qint64> m_pausedAt;
    qint64 m_start{0};
    qint64 m_resumedAt{0};
    qint64 m_paused{0};
    qint64 m_due{0};
    qint64 m_interval{0};
    qint64 m_limit{0};
    qint64 m_pictureAt{0};
    qint64 m_reportedAt{0};
    bool m_fresh{false};
    bool m_pictured{false};
};

void trimFile(HelperChannel& channel, const QCborMap& command) {
    const QString output = command[QStringLiteral("output")].toString();
    if (!trim(command[QStringLiteral("input")].toString(), output,
              command[QStringLiteral("startMs")].toInteger() * kMillisecond,
              command[QStringLiteral("endMs")].toInteger() * kMillisecond)) {
        QFile::remove(output);
        fail(channel, QStringLiteral("trim"));
        return;
    }
    const std::optional<Movie> movie = probe(output);
    channel.write({{QStringLiteral("event"), QStringLiteral("trimmed")},
                   {QStringLiteral("path"), output},
                   {QStringLiteral("durationMs"), movie ? movie->duration / kMillisecond : 0},
                   {QStringLiteral("bytes"), QFileInfo(output).size()}});
}

}

qint64 clockTime() {
    static const qint64 frequency = [] {
        LARGE_INTEGER value{};
        QueryPerformanceFrequency(&value);
        return value.QuadPart;
    }();
    LARGE_INTEGER count{};
    QueryPerformanceCounter(&count);
    return count.QuadPart / frequency * kSecond + count.QuadPart % frequency * kSecond / frequency;
}

QSize outputSize(QSize source) {
    const QSize bound = source.width() >= source.height() ? QSize(1920, 1080) : QSize(1080, 1920);
    if (source.width() > bound.width() || source.height() > bound.height()) source.scale(bound, Qt::KeepAspectRatio);
    return {std::max(64, source.width() & ~1), std::max(64, source.height() & ~1)};
}

int serve(HelperChannel& channel, const Devices& devices) {
    std::setvbuf(stdin, nullptr, _IONBF, 0);
    const HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    const HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    std::unique_ptr<Take> take;
    for (;;) {
        DWORD waiting = 0;
        if (!PeekNamedPipe(input, nullptr, 0, nullptr, &waiting, nullptr)) break;
        if (waiting > 0) {
            const std::optional<QCborMap> command = channel.read();
            if (!command) break;
            const QString name = (*command)[QStringLiteral("cmd")].toString();
            if (name == QLatin1String("start") && !take) {
                take = Take::start(channel, devices, *command);
            } else if (name == QLatin1String("pause") && take) {
                take->pause();
            } else if (name == QLatin1String("resume") && take) {
                take->resume();
            } else if ((name == QLatin1String("stop") || name == QLatin1String("cancel")) && take) {
                take->finish(name == QLatin1String("stop"), false);
                take.reset();
            } else if (name == QLatin1String("trim")) {
                trimFile(channel, *command);
            }
            continue;
        }
        const qint64 now = clockTime();
        if (take && now >= take->due()) {
            if (!take->tick()) take.reset();
            continue;
        }
        LARGE_INTEGER wait{};
        wait.QuadPart = -(take ? std::min(take->due() - now, kIdle) : kIdle);
        SetWaitableTimer(timer, &wait, 0, nullptr, nullptr, FALSE);
        WaitForSingleObject(timer, INFINITE);
    }
    if (take) take->finish(true, false);
    CloseHandle(timer);
    return EXIT_SUCCESS;
}

int recordHelper(int, char*[], HelperChannel& channel) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    if (FAILED(RoInitialize(RO_INIT_MULTITHREADED))) return EXIT_FAILURE;
    return serve(channel, {openScreen, openSystemSound, openMicrophone});
}

}
