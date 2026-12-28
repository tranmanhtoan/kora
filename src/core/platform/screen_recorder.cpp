#include "screen_recorder.h"

#include "platform/helper_process.h"
#include "platform/policy.h"

#ifdef Q_OS_WIN
#include "platform/win/record_desktop.h"
#include "platform/win/region_selector.h"
#endif

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QOperatingSystemVersion>
#include <QScreen>
#include <QStandardPaths>

#include <utility>

namespace Zalos::Core::Platform {

namespace {

constexpr int kCountdownSeconds = 3;
constexpr int kMaxSeconds = 300;
constexpr int kHideDelayMs = 400;
constexpr int kBorderPollMs = 100;
constexpr int kMinTrimMs = 1000;
constexpr int kReleaseDelayMs = 2000;

bool canRecord() {
#ifdef Q_OS_WIN
    return Policy::allowed(PolicyKey::kScreenRecordingAllowed)
        && QOperatingSystemVersion::current() >= QOperatingSystemVersion(QOperatingSystemVersion::Windows, 10, 0, 19041);
#else
    return false;
#endif
}

QCborMap command(const QString& name) {
    return {{QStringLiteral("cmd"), name}};
}

}

ScreenRecorder::ScreenRecorder(QObject* parent) : QObject(parent), m_supported(canRecord()) {
    s_instance = this;
    m_folder = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/record");
    QDir(m_folder).removeRecursively();
    m_countdownTimer.setInterval(1000);
    connect(&m_countdownTimer, &QTimer::timeout, this, &ScreenRecorder::countDown);
    m_borderTimer.setInterval(kBorderPollMs);
    connect(&m_borderTimer, &QTimer::timeout, this, &ScreenRecorder::trackBorder);
}

ScreenRecorder::~ScreenRecorder() {
    s_instance = nullptr;
}

QString ScreenRecorder::L(const QString& vi, const QString& en) const {
    return m_language == QLatin1String("en") ? en : vi;
}

void ScreenRecorder::setSystemSound(bool on) {
    if (m_systemSound == on) return;
    m_systemSound = on;
    emit systemSoundChanged();
}

void ScreenRecorder::setMicrophone(bool on) {
    if (m_microphone == on) return;
    m_microphone = on;
    emit microphoneChanged();
}

QString ScreenRecorder::videoUrl() const {
    return m_file.isEmpty() ? QString() : QUrl::fromLocalFile(m_file).toString();
}

void ScreenRecorder::setSupportedForTesting(bool supported) {
    if (m_supported == supported) return;
    m_supported = supported;
    emit supportedChanged();
}

void ScreenRecorder::setBackendForTesting(std::function<void(const QCborMap&)> send, const QVariantList& monitors,
                                          const QVariantList& windows) {
    m_backend = std::move(send);
    m_monitors = monitors;
    m_windows = windows;
    emit sourcesChanged();
}

void ScreenRecorder::setLocked(bool locked) {
    m_locked = locked;
    if (!locked) return;
    if (recording()) stop();
    else if (m_state == State::Choosing || m_state == State::Picking || m_state == State::Countdown) cancel();
}

void ScreenRecorder::open() {
    if (!m_supported || m_locked || m_state != State::Idle) return;
    refreshSources();
    setSystemSound(true);
    setMicrophone(false);
    setState(State::Choosing);
}

void ScreenRecorder::refreshSources() {
#ifdef Q_OS_WIN
    if (m_backend) return;
    m_monitors.clear();
    m_windows.clear();
    m_monitorAreas.clear();
    int number = 0;
    for (const Record::Monitor& monitor : Record::monitors()) {
        m_monitorAreas.insert(monitor.handle, monitor.area);
        QString title = L(QStringLiteral("Màn hình %1"), QStringLiteral("Screen %1")).arg(++number);
        if (monitor.primary) title += L(QStringLiteral(" (chính)"), QStringLiteral(" (main)"));
        m_monitors << QVariantMap{
            {QStringLiteral("handle"), static_cast<double>(monitor.handle)},
            {QStringLiteral("title"), title},
            {QStringLiteral("detail"), QStringLiteral("%1 × %2").arg(monitor.area.width()).arg(monitor.area.height())}};
    }
    for (const Record::Window& window : Record::windows()) {
        m_windows << QVariantMap{{QStringLiteral("handle"), static_cast<double>(window.handle)},
                                 {QStringLiteral("title"), window.title}};
    }
    emit sourcesChanged();
#endif
}

void ScreenRecorder::recordMonitor(double handle) {
    if (m_state != State::Choosing) return;
    const auto monitor = static_cast<qint64>(handle);
    m_request = command(QStringLiteral("start"));
    m_request.insert(QStringLiteral("monitor"), monitor);
    m_window = 0;
    m_area = m_monitorAreas.value(monitor);
    startCountdown();
}

void ScreenRecorder::recordWindow(double handle) {
    if (m_state != State::Choosing) return;
    m_window = static_cast<qint64>(handle);
    m_request = command(QStringLiteral("start"));
    m_request.insert(QStringLiteral("window"), m_window);
    m_area = {};
    startCountdown();
}

void ScreenRecorder::recordRegion() {
    if (m_state != State::Choosing) return;
    m_windowHidden = true;
    setState(State::Picking);
    emit hideWindowRequested();
    QTimer::singleShot(kHideDelayMs, this, &ScreenRecorder::selectRegion);
}

void ScreenRecorder::selectRegion() {
#ifdef Q_OS_WIN
    if (m_state != State::Picking || m_selector) return;
    const QList<RegionSelector::Shot> shots = RegionSelector::grabScreens();
    if (shots.isEmpty()) {
        emit noticeRequested(L(QStringLiteral("Không chụp được màn hình"), QStringLiteral("Couldn't capture the screen")));
        setState(State::Idle);
        return;
    }
    auto* selector = new RegionSelector(shots, this);
    connect(selector, &RegionSelector::areaSelected, this, &ScreenRecorder::recordArea);
    connect(selector, &RegionSelector::selected, selector, &QObject::deleteLater);
    connect(selector, &RegionSelector::cancelled, this, &ScreenRecorder::cancel);
    m_selector = selector;
#endif
}

void ScreenRecorder::recordArea(QScreen* screen, const QRect& pixels) {
#ifdef Q_OS_WIN
    if (m_state != State::Picking) return;
    const qint64 monitor = Record::monitorOf(screen);
    m_request = command(QStringLiteral("start"));
    m_request.insert(QStringLiteral("monitor"), monitor);
    m_request.insert(QStringLiteral("x"), pixels.x());
    m_request.insert(QStringLiteral("y"), pixels.y());
    m_request.insert(QStringLiteral("w"), pixels.width());
    m_request.insert(QStringLiteral("h"), pixels.height());
    m_window = 0;
    m_area = pixels.translated(m_monitorAreas.value(monitor).topLeft());
    startCountdown();
#else
    Q_UNUSED(screen)
    Q_UNUSED(pixels)
#endif
}

void ScreenRecorder::startCountdown() {
    m_countdown = kCountdownSeconds;
    m_seconds = 0;
    emit progressChanged();
    setState(State::Countdown);
    m_countdownTimer.start();
}

void ScreenRecorder::countDown() {
    --m_countdown;
    emit progressChanged();
    if (m_countdown > 0) return;
    m_countdownTimer.stop();
    startRecording();
}

void ScreenRecorder::startRecording() {
    if (!m_bar || !m_bar->isVisible()) {
        emit noticeRequested(L(QStringLiteral("Không hiện được thanh điều khiển nên chưa quay"),
                               QStringLiteral("The control bar couldn't be shown, so nothing was recorded")));
        setState(State::Idle);
        return;
    }
    QDir().mkpath(m_folder);
    m_file = newFile();
    m_source.clear();
    QCborMap request = m_request;
    request.insert(QStringLiteral("system"), m_systemSound);
    request.insert(QStringLiteral("mic"), m_microphone);
    request.insert(QStringLiteral("output"), m_file);
    request.insert(QStringLiteral("maxSeconds"), kMaxSeconds);
    setState(State::Recording);
    send(request);
}

void ScreenRecorder::pause() {
    if (m_state != State::Recording) return;
    setState(State::Paused);
    send(command(QStringLiteral("pause")));
}

void ScreenRecorder::resume() {
    if (m_state != State::Paused) return;
    setState(State::Recording);
    send(command(QStringLiteral("resume")));
}

void ScreenRecorder::stop() {
    if (m_state == State::Countdown) {
        cancel();
        return;
    }
    if (!recording()) return;
    setState(State::Finishing);
    send(command(QStringLiteral("stop")));
}

void ScreenRecorder::cancel() {
    if (m_state == State::Idle || reviewOpen()) return;
    if (recording() || finishing()) send(command(QStringLiteral("cancel")));
    if (m_selector) m_selector->deleteLater();
    m_file.clear();
    setState(State::Idle);
}

void ScreenRecorder::trim(int startMs, int endMs) {
    if (m_state != State::Review || startMs < 0 || endMs > m_durationMs || endMs - startMs < kMinTrimMs) return;
    m_trimStartMs = m_offsetMs + startMs;
    setState(State::Trimming);
    QCborMap request = command(QStringLiteral("trim"));
    request.insert(QStringLiteral("input"), m_source);
    request.insert(QStringLiteral("output"), newFile());
    request.insert(QStringLiteral("startMs"), m_trimStartMs);
    request.insert(QStringLiteral("endMs"), m_offsetMs + endMs);
    send(request);
}

void ScreenRecorder::undoTrim() {
    if (m_state != State::Review || !trimmed()) return;
    const QString cut = m_file;
    m_offsetMs = 0;
    showResult(m_source, m_sourceDurationMs, static_cast<double>(QFileInfo(m_source).size()));
    QTimer::singleShot(kReleaseDelayMs, this, [cut]() { QFile::remove(cut); });
}

QString ScreenRecorder::takeFile() {
    if (m_state != State::Review) return {};
    const QString file = m_file;
    leaveReview(trimmed() ? QStringList{m_source} : QStringList{});
    return file;
}

void ScreenRecorder::saveAs(const QUrl& target) {
    if (m_state != State::Review) return;
    const QString path = target.toLocalFile();
    QFile::remove(path);
    emit noticeRequested(QFile::copy(m_file, path)
                             ? L(QStringLiteral("Đã lưu video"), QStringLiteral("Video saved"))
                             : L(QStringLiteral("Không lưu được video"), QStringLiteral("Couldn't save the video")));
}

void ScreenRecorder::discard() {
    if (m_state != State::Review) return;
    leaveReview({m_file, m_source});
}

void ScreenRecorder::leaveReview(const QStringList& discarded) {
    m_file.clear();
    m_source.clear();
    emit resultChanged();
    setState(State::Idle);
    QTimer::singleShot(kReleaseDelayMs, this, [discarded]() {
        for (const QString& path : discarded) QFile::remove(path);
    });
}

void ScreenRecorder::attachBar(QQuickWindow* window) {
    m_bar = window;
#ifdef Q_OS_WIN
    if (window && QGuiApplication::platformName() == QLatin1String("windows")) Record::keepOutOfCapture(window);
#endif
}

void ScreenRecorder::handleEvent(const QCborMap& event) {
    const QString name = event[QStringLiteral("event")].toString();
    const bool live = recording() || finishing();
    if (name == QLatin1String("started")) {
        const bool system = event[QStringLiteral("system")].toBool();
        if (live && m_microphone && !event[QStringLiteral("mic")].toBool()) {
            emit noticeRequested(system
                ? L(QStringLiteral("Không mở được micro, video chỉ có tiếng máy tính"),
                    QStringLiteral("Couldn't open the microphone, the video only has the computer's sound"))
                : L(QStringLiteral("Không mở được micro, video không có tiếng"),
                    QStringLiteral("Couldn't open the microphone, the video has no sound")));
        } else if (live && m_systemSound && !system) {
            emit noticeRequested(L(QStringLiteral("Không có thiết bị phát nên không thu được tiếng máy tính"),
                                   QStringLiteral("No playback device, so the computer's sound isn't recorded")));
        }
    } else if (name == QLatin1String("progress") && live) {
        m_seconds = static_cast<int>(event[QStringLiteral("ms")].toInteger() / 1000);
        emit progressChanged();
    } else if (name == QLatin1String("stopped") && live && !event[QStringLiteral("cancelled")].toBool()) {
        if (event[QStringLiteral("limit")].toBool()) {
            emit noticeRequested(L(QStringLiteral("Đã đủ 5 phút nên dừng quay"),
                                   QStringLiteral("Recording stopped at 5 minutes")));
        }
        m_source = m_file;
        m_offsetMs = 0;
        m_sourceDurationMs = static_cast<int>(event[QStringLiteral("durationMs")].toInteger());
        showResult(m_file, m_sourceDurationMs, static_cast<double>(event[QStringLiteral("bytes")].toInteger()));
        setState(State::Review);
    } else if (name == QLatin1String("trimmed") && trimming()) {
        if (trimmed()) QFile::remove(m_file);
        m_offsetMs = m_trimStartMs;
        showResult(event[QStringLiteral("path")].toString(),
                   static_cast<int>(event[QStringLiteral("durationMs")].toInteger()),
                   static_cast<double>(event[QStringLiteral("bytes")].toInteger()));
        setState(State::Review);
    } else if (name == QLatin1String("error")) {
        const QString code = event[QStringLiteral("code")].toString();
        if (code == QLatin1String("trim") && trimming()) {
            emit noticeRequested(L(QStringLiteral("Không cắt được video"), QStringLiteral("Couldn't trim the video")));
            setState(State::Review);
        } else if (live) {
            emit noticeRequested(
                code == QLatin1String("source")
                    ? L(QStringLiteral("Không quay được cửa sổ hay màn hình này"),
                        QStringLiteral("This window or screen can't be recorded"))
                    : L(QStringLiteral("Không ghi được video"), QStringLiteral("Couldn't write the video")));
            m_file.clear();
            setState(State::Idle);
        }
    }
}

void ScreenRecorder::setState(State state) {
    if (m_state == state) return;
    m_state = state;
    if (state != State::Countdown) m_countdownTimer.stop();
    showBorder(state == State::Countdown || recording());
    if (state == State::Idle) releaseHelper();
    if (m_windowHidden && (state == State::Idle || state == State::Review)) {
        m_windowHidden = false;
        emit restoreWindowRequested();
    }
    emit stateChanged();
}

void ScreenRecorder::send(const QCborMap& message) {
    if (m_backend) {
        m_backend(message);
        return;
    }
    if (!m_helper) {
        m_helper = new HelperProcess(QStringLiteral("record"), this);
        connect(m_helper, &HelperProcess::received, this, &ScreenRecorder::handleEvent);
        connect(m_helper, &HelperProcess::finished, this, &ScreenRecorder::helperLost);
    }
    m_helper->send(message);
}

void ScreenRecorder::releaseHelper() {
    if (!m_helper) return;
    HelperProcess* helper = std::exchange(m_helper, nullptr);
    helper->disconnect(this);
    connect(helper, &HelperProcess::finished, helper, &QObject::deleteLater);
    helper->closeInput();
}

void ScreenRecorder::helperLost() {
    std::exchange(m_helper, nullptr)->deleteLater();
    if (recording() || finishing()) {
        emit noticeRequested(L(QStringLiteral("Việc quay bị dừng đột ngột"), QStringLiteral("Recording stopped unexpectedly")));
        m_file.clear();
        setState(State::Idle);
    } else if (trimming()) {
        emit noticeRequested(L(QStringLiteral("Không cắt được video"), QStringLiteral("Couldn't trim the video")));
        setState(State::Review);
    }
}

void ScreenRecorder::showResult(const QString& path, int durationMs, double bytes) {
    m_file = path;
    m_durationMs = durationMs;
    m_bytes = bytes;
    emit resultChanged();
}

void ScreenRecorder::showBorder(bool show) {
#ifdef Q_OS_WIN
    if (!show || QGuiApplication::platformName() != QLatin1String("windows")) {
        m_borderTimer.stop();
        m_border.reset();
        return;
    }
    if (!m_border) m_border = std::make_unique<Record::Border>();
    trackBorder();
    if (m_window) m_borderTimer.start();
#else
    Q_UNUSED(show)
#endif
}

void ScreenRecorder::trackBorder() {
#ifdef Q_OS_WIN
    if (m_border) m_border->show(m_window ? Record::windowRect(m_window) : m_area);
#endif
}

QString ScreenRecorder::newFile() const {
    return m_folder + QStringLiteral("/nola-screen-")
        + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss-zzz")) + QStringLiteral(".mp4");
}

}
