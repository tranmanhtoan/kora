#pragma once

#include <QCborMap>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QQuickWindow>
#include <QRect>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

#include <functional>
#include <memory>

class QScreen;

namespace Zalos::Core::Platform {

class HelperProcess;

namespace Record {
class Border;
}

class ScreenRecorder : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(bool supported READ supported NOTIFY supportedChanged FINAL)
    Q_PROPERTY(bool chooserOpen READ chooserOpen NOTIFY stateChanged FINAL)
    Q_PROPERTY(bool barOpen READ barOpen NOTIFY stateChanged FINAL)
    Q_PROPERTY(bool recording READ recording NOTIFY stateChanged FINAL)
    Q_PROPERTY(bool paused READ paused NOTIFY stateChanged FINAL)
    Q_PROPERTY(bool finishing READ finishing NOTIFY stateChanged FINAL)
    Q_PROPERTY(bool reviewOpen READ reviewOpen NOTIFY stateChanged FINAL)
    Q_PROPERTY(bool trimming READ trimming NOTIFY stateChanged FINAL)
    Q_PROPERTY(int countdown READ countdown NOTIFY progressChanged FINAL)
    Q_PROPERTY(int seconds READ seconds NOTIFY progressChanged FINAL)
    Q_PROPERTY(QVariantList monitors READ monitors NOTIFY sourcesChanged FINAL)
    Q_PROPERTY(QVariantList windows READ windows NOTIFY sourcesChanged FINAL)
    Q_PROPERTY(bool systemSound READ systemSound WRITE setSystemSound NOTIFY systemSoundChanged FINAL)
    Q_PROPERTY(bool microphone READ microphone WRITE setMicrophone NOTIFY microphoneChanged FINAL)
    Q_PROPERTY(QString videoUrl READ videoUrl NOTIFY resultChanged FINAL)
    Q_PROPERTY(int durationMs READ durationMs NOTIFY resultChanged FINAL)
    Q_PROPERTY(double bytes READ bytes NOTIFY resultChanged FINAL)
    Q_PROPERTY(bool trimmed READ trimmed NOTIFY resultChanged FINAL)

public:
    explicit ScreenRecorder(QObject* parent = nullptr);
    ~ScreenRecorder() override;

    static inline ScreenRecorder* s_instance = nullptr;

    bool supported() const { return m_supported; }
    bool chooserOpen() const { return m_state == State::Choosing; }
    bool barOpen() const { return m_state == State::Countdown || recording() || finishing(); }
    bool recording() const { return m_state == State::Recording || m_state == State::Paused; }
    bool paused() const { return m_state == State::Paused; }
    bool finishing() const { return m_state == State::Finishing; }
    bool reviewOpen() const { return m_state == State::Review || trimming(); }
    bool trimming() const { return m_state == State::Trimming; }
    int countdown() const { return m_countdown; }
    int seconds() const { return m_seconds; }
    QVariantList monitors() const { return m_monitors; }
    QVariantList windows() const { return m_windows; }
    bool systemSound() const { return m_systemSound; }
    void setSystemSound(bool on);
    bool microphone() const { return m_microphone; }
    void setMicrophone(bool on);
    QString videoUrl() const;
    int durationMs() const { return m_durationMs; }
    double bytes() const { return m_bytes; }
    bool trimmed() const { return m_file != m_source; }

    void setLanguage(const QString& language) { m_language = language; }
    void setLocked(bool locked);

    void setSupportedForTesting(bool supported);
    void setBackendForTesting(std::function<void(const QCborMap&)> send, const QVariantList& monitors,
                              const QVariantList& windows);

    Q_INVOKABLE void open();
    Q_INVOKABLE void recordMonitor(double handle);
    Q_INVOKABLE void recordWindow(double handle);
    Q_INVOKABLE void recordRegion();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void resume();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void trim(int startMs, int endMs);
    Q_INVOKABLE void undoTrim();
    Q_INVOKABLE QString takeFile();
    Q_INVOKABLE void saveAs(const QUrl& target);
    Q_INVOKABLE void discard();
    Q_INVOKABLE void attachBar(QQuickWindow* window);

public slots:
    void handleEvent(const QCborMap& event);

signals:
    void supportedChanged();
    void stateChanged();
    void progressChanged();
    void sourcesChanged();
    void systemSoundChanged();
    void microphoneChanged();
    void resultChanged();
    void noticeRequested(const QString& text);
    void hideWindowRequested();
    void restoreWindowRequested();

private:
    enum class State { Idle, Choosing, Picking, Countdown, Recording, Paused, Finishing, Review, Trimming };

    QString L(const QString& vi, const QString& en) const;
    void setState(State state);
    void refreshSources();
    void selectRegion();
    void recordArea(QScreen* screen, const QRect& pixels);
    void startCountdown();
    void countDown();
    void startRecording();
    void send(const QCborMap& message);
    void releaseHelper();
    void helperLost();
    void showResult(const QString& path, int durationMs, double bytes);
    void leaveReview(const QStringList& discarded);
    void showBorder(bool show);
    void trackBorder();
    QString newFile() const;

    QString m_folder;
    QString m_language;
    State m_state{State::Idle};
    bool m_supported{false};
    bool m_systemSound{true};
    bool m_microphone{false};
    bool m_locked{false};
    bool m_windowHidden{false};
    int m_countdown{0};
    int m_seconds{0};
    QVariantList m_monitors;
    QVariantList m_windows;
    QHash<qint64, QRect> m_monitorAreas;
    QCborMap m_request;
    qint64 m_window{0};
    QRect m_area;
    QString m_file;
    QString m_source;
    int m_durationMs{0};
    int m_sourceDurationMs{0};
    int m_offsetMs{0};
    int m_trimStartMs{0};
    double m_bytes{0};
    QTimer m_countdownTimer;
    QTimer m_borderTimer;
    QPointer<QQuickWindow> m_bar;
    QPointer<QObject> m_selector;
    HelperProcess* m_helper{nullptr};
    std::function<void(const QCborMap&)> m_backend;
#ifdef Q_OS_WIN
    std::unique_ptr<Record::Border> m_border;
#endif
};

}
