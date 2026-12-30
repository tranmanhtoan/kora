#pragma once

#include <QQuickItem>
#include <QString>
#include <QtQml/qqmlregistration.h>

namespace Zalos::Core::Platform {

class NativeWebViewItem : public QQuickItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(ZNativeWebView)

    Q_PROPERTY(bool supported READ supported CONSTANT)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged FINAL)
    Q_PROPERTY(bool occluded READ occluded WRITE setOccluded NOTIFY occludedChanged FINAL)
    Q_PROPERTY(QString url READ url WRITE setUrl NOTIFY urlChanged FINAL)
    Q_PROPERTY(QString currentUrl READ currentUrl NOTIFY currentUrlChanged FINAL)
    Q_PROPERTY(QString title READ title NOTIFY titleChanged FINAL)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged FINAL)
    Q_PROPERTY(qreal loadProgress READ loadProgress NOTIFY loadProgressChanged FINAL)
    Q_PROPERTY(QString profileId READ profileId WRITE setProfileId NOTIFY profileIdChanged FINAL)
    Q_PROPERTY(QString userAgent READ userAgent WRITE setUserAgent NOTIFY userAgentChanged FINAL)
    Q_PROPERTY(bool canGoBack READ canGoBack NOTIFY navigationStateChanged FINAL)
    Q_PROPERTY(bool canGoForward READ canGoForward NOTIFY navigationStateChanged FINAL)

public:
    explicit NativeWebViewItem(QQuickItem* parent = nullptr);
    ~NativeWebViewItem() override;

    static bool platformSupported();
    bool supported() const { return platformSupported(); }

    bool active() const { return m_active; }
    void setActive(bool active);

    bool occluded() const { return m_occluded; }
    void setOccluded(bool occluded);

    QString url() const { return m_url; }
    void setUrl(const QString& url);

    QString currentUrl() const { return m_currentUrl; }
    QString title() const { return m_title; }
    bool loading() const { return m_loading; }
    qreal loadProgress() const { return m_loadProgress; }

    QString profileId() const { return m_profileId; }
    void setProfileId(const QString& profileId);

    QString userAgent() const { return m_userAgent; }
    void setUserAgent(const QString& userAgent);

    bool canGoBack() const { return m_canGoBack; }
    bool canGoForward() const { return m_canGoForward; }

    Q_INVOKABLE void reload();
    Q_INVOKABLE void goBack();
    Q_INVOKABLE void goForward();
    Q_INVOKABLE void clearSessionData();
    Q_INVOKABLE void evaluateJavaScript(const QString& script);

    // Internal callbacks invoked by the platform backend on the GUI thread.
    void handleNativeTitleChanged(const QString& title);
    void handleNativeUrlChanged(const QString& url);
    void handleNativeLoadingChanged(bool loading);
    void handleNativeProgressChanged(qreal progress);
    void handleNativeNavStateChanged(bool canBack, bool canForward);
    void handleNativeNotification(const QString& title, const QString& body);
    void handleNativeLoadFailed(const QString& errorMessage);

signals:
    void activeChanged();
    void occludedChanged();
    void urlChanged();
    void currentUrlChanged();
    void titleChanged();
    void loadingChanged();
    void loadProgressChanged();
    void profileIdChanged();
    void userAgentChanged();
    void navigationStateChanged();
    void webNotificationReceived(const QString& title, const QString& body);
    void initializationFailed(const QString& errorMessage);
    void loadFailed(const QString& errorMessage);

protected:
    void geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) override;
    void itemChange(ItemChange change, const ItemChangeData& value) override;
    void updatePolish() override;

private:
    void ensureNativeCreated();
    void connectWindowSignals(QQuickWindow* win);
    bool effectivelyVisible() const;

    // Platform-specific implementation hooks.
    void createNative();
    void destroyNative();
    void syncNativeGeometryAndVisibility();
    void loadNativeUrl(const QString& url);
    void reloadNative();
    void goBackNative();
    void goForwardNative();
    void clearNativeSessionData();
    void evalNativeJs(const QString& script);

    bool m_active{false};
    bool m_occluded{false};
    QString m_url;
    QString m_currentUrl;
    QString m_title;
    bool m_loading{false};
    qreal m_loadProgress{0.0};
    QString m_profileId{QStringLiteral("default")};
    QString m_userAgent;
    bool m_canGoBack{false};
    bool m_canGoForward{false};

    QQuickWindow* m_connectedWindow{nullptr};
    void* m_native{nullptr};
};

} // namespace Zalos::Core::Platform
