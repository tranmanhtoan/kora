#include "native_webview.h"

#include <QQuickWindow>
#include <QtMath>

namespace Zalos::Core::Platform {

NativeWebViewItem::NativeWebViewItem(QQuickItem* parent)
    : QQuickItem(parent) {
    setFlag(ItemHasContents, false);
    connect(this, &QQuickItem::xChanged, this, &QQuickItem::polish);
    connect(this, &QQuickItem::yChanged, this, &QQuickItem::polish);
    connect(this, &QQuickItem::widthChanged, this, &QQuickItem::polish);
    connect(this, &QQuickItem::heightChanged, this, &QQuickItem::polish);
    connect(this, &QQuickItem::visibleChanged, this, [this]() {
        syncNativeGeometryAndVisibility();
    });
}

NativeWebViewItem::~NativeWebViewItem() {
    connectWindowSignals(nullptr);
    destroyNative();
}

void NativeWebViewItem::setActive(bool active) {
    if (m_active == active) return;
    m_active = active;
    emit activeChanged();

    if (m_active) {
        ensureNativeCreated();
        polish();
    } else {
        destroyNative();
        handleNativeLoadingChanged(false);
        handleNativeProgressChanged(0.0);
        handleNativeNavStateChanged(false, false);
    }
}

void NativeWebViewItem::setOccluded(bool occluded) {
    if (m_occluded == occluded) return;
    m_occluded = occluded;
    emit occludedChanged();
    syncNativeGeometryAndVisibility();
}

void NativeWebViewItem::setUrl(const QString& url) {
    const QString trimmed = url.trimmed();
    if (m_url == trimmed) return;
    m_url = trimmed;
    emit urlChanged();
    if (m_active && m_native && !m_url.isEmpty()) {
        loadNativeUrl(m_url);
    }
}

void NativeWebViewItem::setProfileId(const QString& profileId) {
    const QString normalized = profileId.trimmed().isEmpty() ? QStringLiteral("default") : profileId.trimmed();
    if (m_profileId == normalized) return;
    m_profileId = normalized;
    emit profileIdChanged();
}

void NativeWebViewItem::setUserAgent(const QString& userAgent) {
    if (m_userAgent == userAgent) return;
    m_userAgent = userAgent;
    emit userAgentChanged();
}

void NativeWebViewItem::reload() {
    if (!m_active) {
        setActive(true);
        return;
    }
    if (!m_native) {
        ensureNativeCreated();
        return;
    }
    reloadNative();
}

void NativeWebViewItem::goBack() {
    if (m_native) goBackNative();
}

void NativeWebViewItem::goForward() {
    if (m_native) goForwardNative();
}

void NativeWebViewItem::clearSessionData() {
    clearNativeSessionData();
}

void NativeWebViewItem::evaluateJavaScript(const QString& script) {
    if (m_native && !script.isEmpty()) {
        evalNativeJs(script);
    }
}

void NativeWebViewItem::handleNativeTitleChanged(const QString& title) {
    if (m_title == title) return;
    m_title = title;
    emit titleChanged();
}

void NativeWebViewItem::handleNativeUrlChanged(const QString& url) {
    if (m_currentUrl == url) return;
    m_currentUrl = url;
    emit currentUrlChanged();
}

void NativeWebViewItem::handleNativeLoadingChanged(bool loading) {
    if (m_loading == loading) return;
    m_loading = loading;
    emit loadingChanged();
}

void NativeWebViewItem::handleNativeProgressChanged(qreal progress) {
    const qreal clamped = qBound<qreal>(0.0, progress, 1.0);
    if (qFuzzyCompare(m_loadProgress + 1.0, clamped + 1.0)) return;
    m_loadProgress = clamped;
    emit loadProgressChanged();
}

void NativeWebViewItem::handleNativeNavStateChanged(bool canBack, bool canForward) {
    if (m_canGoBack == canBack && m_canGoForward == canForward) return;
    m_canGoBack = canBack;
    m_canGoForward = canForward;
    emit navigationStateChanged();
}

void NativeWebViewItem::handleNativeNotification(const QString& title, const QString& body) {
    emit webNotificationReceived(title, body);
}

void NativeWebViewItem::handleNativeLoadFailed(const QString& errorMessage) {
    emit loadFailed(errorMessage);
}

void NativeWebViewItem::geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    polish();
}

void NativeWebViewItem::itemChange(ItemChange change, const ItemChangeData& value) {
    QQuickItem::itemChange(change, value);
    if (change == ItemSceneChange) {
        connectWindowSignals(value.window);
        if (value.window && m_active) {
            ensureNativeCreated();
            polish();
        } else if (!value.window) {
            destroyNative();
        }
    } else if (change == ItemVisibleHasChanged) {
        syncNativeGeometryAndVisibility();
    }
}

void NativeWebViewItem::updatePolish() {
    if (m_active && window() && !m_native) {
        ensureNativeCreated();
    }
    syncNativeGeometryAndVisibility();
}

void NativeWebViewItem::ensureNativeCreated() {
    if (!platformSupported() || !m_active || !window()) return;
    if (!m_native) {
        createNative();
        if (m_native && !m_url.isEmpty()) {
            loadNativeUrl(m_url);
        }
    }
    syncNativeGeometryAndVisibility();
}

void NativeWebViewItem::connectWindowSignals(QQuickWindow* win) {
    if (m_connectedWindow == win) return;
    if (m_connectedWindow) {
        disconnect(m_connectedWindow, nullptr, this, nullptr);
    }
    m_connectedWindow = win;
    if (m_connectedWindow) {
        connect(m_connectedWindow, &QWindow::visibleChanged, this, [this]() {
            syncNativeGeometryAndVisibility();
        });
        connect(m_connectedWindow, &QWindow::widthChanged, this, &QQuickItem::polish);
        connect(m_connectedWindow, &QWindow::heightChanged, this, &QQuickItem::polish);
        connect(m_connectedWindow, &QObject::destroyed, this, [this]() {
            m_connectedWindow = nullptr;
            destroyNative();
        });
    }
}

bool NativeWebViewItem::effectivelyVisible() const {
    return m_active
        && !m_occluded
        && isVisible()
        && window() != nullptr
        && window()->isVisible()
        && width() > 1.0
        && height() > 1.0;
}

} // namespace Zalos::Core::Platform
