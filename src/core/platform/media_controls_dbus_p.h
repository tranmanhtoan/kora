#pragma once

#include "media_controls.h"

#include <QDBusAbstractAdaptor>
#include <QDBusObjectPath>

namespace Zalos::Core::Platform {

class MprisRootAdaptor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2")
    Q_PROPERTY(bool CanQuit READ canQuit FINAL)
    Q_PROPERTY(bool CanRaise READ canRaise FINAL)
    Q_PROPERTY(bool HasTrackList READ hasTrackList FINAL)
    Q_PROPERTY(QString Identity READ identity FINAL)
    Q_PROPERTY(QString DesktopEntry READ desktopEntry FINAL)
    Q_PROPERTY(QStringList SupportedUriSchemes READ supportedUriSchemes FINAL)
    Q_PROPERTY(QStringList SupportedMimeTypes READ supportedMimeTypes FINAL)

public:
    explicit MprisRootAdaptor(MediaControls* owner);

    bool canQuit() const { return false; }
    bool canRaise() const { return false; }
    bool hasTrackList() const { return false; }
    QString identity() const;
    QString desktopEntry() const;
    QStringList supportedUriSchemes() const { return {}; }
    QStringList supportedMimeTypes() const { return {}; }
};

class MprisPlayerAdaptor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2.Player")
    Q_PROPERTY(QString PlaybackStatus READ playbackStatus FINAL)
    Q_PROPERTY(QString LoopStatus READ loopStatus FINAL)
    Q_PROPERTY(double Rate READ rate FINAL)
    Q_PROPERTY(double MinimumRate READ rate FINAL)
    Q_PROPERTY(double MaximumRate READ rate FINAL)
    Q_PROPERTY(bool Shuffle READ shuffle FINAL)
    Q_PROPERTY(QVariantMap Metadata READ metadata FINAL)
    Q_PROPERTY(double Volume READ volume FINAL)
    Q_PROPERTY(qlonglong Position READ position FINAL)
    Q_PROPERTY(bool CanGoNext READ canGoNext FINAL)
    Q_PROPERTY(bool CanGoPrevious READ canGoPrevious FINAL)
    Q_PROPERTY(bool CanPlay READ canPlay FINAL)
    Q_PROPERTY(bool CanPause READ canPause FINAL)
    Q_PROPERTY(bool CanSeek READ canSeek FINAL)
    Q_PROPERTY(bool CanControl READ canControl FINAL)

public:
    explicit MprisPlayerAdaptor(MediaControls* owner);

    QString playbackStatus() const;
    QString loopStatus() const { return QStringLiteral("None"); }
    double rate() const { return 1.0; }
    bool shuffle() const { return false; }
    QVariantMap metadata() const;
    double volume() const { return 1.0; }
    qlonglong position() const;
    bool canGoNext() const { return false; }
    bool canGoPrevious() const { return false; }
    bool canPlay() const;
    bool canPause() const;
    bool canSeek() const;
    bool canControl() const { return true; }

public Q_SLOTS:
    void Play();
    void Pause();
    void PlayPause();
    void Stop();
    void Next() {}
    void Previous() {}
    void Seek(qlonglong offsetUs);
    void SetPosition(const QDBusObjectPath& trackId, qlonglong positionUs);
};

}
