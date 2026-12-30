#include "../native_webview.h"

#include <QCoreApplication>
#include <QDir>
#include <QLibrary>
#include <QPointer>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QUuid>
#include <windows.h>
#include <wrl/client.h>
#include <WebView2.h>

namespace Zalos::Core::Platform {
namespace {
using Microsoft::WRL::ComPtr;
template<class T> inline const GUID iid{};
#include "webview2_ids.h"

// MinGW provides ComPtr but not WRL::Callback.
template<class Interface, class F, class... Args>
class Handler final : public Interface {
    LONG refs = 1;
    F fn;
public:
    explicit Handler(F f) : fn(std::move(f)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void **out) override {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (id != IID_IUnknown && id != iid<Interface>) return E_NOINTERFACE;
        *out = static_cast<Interface*>(this);
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&refs); }
    ULONG STDMETHODCALLTYPE Release() override {
        const auto left = InterlockedDecrement(&refs);
        if (!left) delete this;
        return left;
    }
    HRESULT STDMETHODCALLTYPE Invoke(Args... args) override {
        fn(args...);
        return S_OK;
    }
};

template<class I, class F, class... Args>
ComPtr<I> makeHandler(F f, HRESULT (STDMETHODCALLTYPE I::*)(Args...)) {
    ComPtr<I> result;
    result.Attach(new Handler<I, F, Args...>(std::move(f)));
    return result;
}
template<class I, class F>
ComPtr<I> callback(F f) { return makeHandler<I>(std::move(f), &I::Invoke); }

QFunctionPointer resolve(const char *name) {
    static QLibrary loader(QCoreApplication::applicationDirPath() + QStringLiteral("/WebView2Loader.dll"));
    return loader.resolve(name);
}

QString takeString(LPWSTR value) {
    const auto result = QString::fromWCharArray(value);
    CoTaskMemFree(value);
    return result;
}

// Each activation gets a separate lifetime. Pending COM callbacks from a
// hibernated tab must never attach their controller to its replacement.
struct Session : QObject {
    const HRESULT apartment = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    ComPtr<ICoreWebView2Controller> controller;
    ComPtr<ICoreWebView2> view;
    NativeWebViewItem *item;

    explicit Session(NativeWebViewItem *owner) : item(owner) {}
    ~Session() override {
        if (controller) controller->Close();
        view.Reset();
        controller.Reset();
        if (SUCCEEDED(apartment)) CoUninitialize();
    }

    void clearFailed(HRESULT hr) {
        QMetaObject::invokeMethod(this, [this, hr] {
            item->handleNativeLoadFailed(QStringLiteral("Không thể xóa phiên Teams Web (0x%1)")
                .arg(quint32(hr), 8, 16, QLatin1Char('0')));
        }, Qt::QueuedConnection);
    }

    void fail(HRESULT hr) {
        QMetaObject::invokeMethod(this, [this, hr] {
            item->handleNativeLoadingChanged(false);
            item->initializationFailed(QStringLiteral("WebView2 (0x%1)").arg(quint32(hr), 8, 16, QLatin1Char('0')));
        }, Qt::QueuedConnection);
    }

    void observe() {
        QPointer<Session> s(this);
        EventRegistrationToken token{};
        view->add_NavigationStarting(callback<ICoreWebView2NavigationStartingEventHandler>(
            [s](auto, auto) {
                if (!s) return;
                s->item->handleNativeProgressChanged(0.1);
                s->item->handleNativeLoadingChanged(true);
            }).Get(), &token);
        view->add_NavigationCompleted(callback<ICoreWebView2NavigationCompletedEventHandler>(
            [s](auto, auto args) {
                if (!s) return;
                s->item->handleNativeProgressChanged(1);
                s->item->handleNativeLoadingChanged(false);
                BOOL success = FALSE;
                COREWEBVIEW2_WEB_ERROR_STATUS error{};
                args->get_IsSuccess(&success);
                args->get_WebErrorStatus(&error);
                if (!success && error != COREWEBVIEW2_WEB_ERROR_STATUS_OPERATION_CANCELED)
                    s->item->handleNativeLoadFailed(QStringLiteral("Teams Web (%1)").arg(int(error)));
            }).Get(), &token);
        view->add_DocumentTitleChanged(callback<ICoreWebView2DocumentTitleChangedEventHandler>(
            [s](auto sender, auto) {
                LPWSTR title = nullptr;
                if (s && SUCCEEDED(sender->get_DocumentTitle(&title)))
                    s->item->handleNativeTitleChanged(takeString(title));
            }).Get(), &token);
        view->add_SourceChanged(callback<ICoreWebView2SourceChangedEventHandler>(
            [s](auto sender, auto) {
                LPWSTR url = nullptr;
                if (s && SUCCEEDED(sender->get_Source(&url)))
                    s->item->handleNativeUrlChanged(takeString(url));
            }).Get(), &token);
        view->add_HistoryChanged(callback<ICoreWebView2HistoryChangedEventHandler>(
            [s](auto sender, auto) {
                if (!s) return;
                BOOL back = FALSE, forward = FALSE;
                sender->get_CanGoBack(&back);
                sender->get_CanGoForward(&forward);
                s->item->handleNativeNavStateChanged(back, forward);
            }).Get(), &token);
    }
};
} // namespace

bool NativeWebViewItem::platformSupported() {
    static const bool available = [] {
        const auto version = reinterpret_cast<decltype(&GetAvailableCoreWebView2BrowserVersionString)>(
            resolve("GetAvailableCoreWebView2BrowserVersionString"));
        LPWSTR value = nullptr;
        const bool ok = version && SUCCEEDED(version(nullptr, &value)) && value && *value;
        CoTaskMemFree(value);
        return ok;
    }();
    return available;
}

void NativeWebViewItem::createNative() {
    if (m_native || !window()) return;
    QPointer<Session> s(new Session(this));
    m_native = s.data();
    if (FAILED(s->apartment)) return s->fail(s->apartment);
    const auto create = reinterpret_cast<decltype(&CreateCoreWebView2EnvironmentWithOptions)>(
        resolve("CreateCoreWebView2EnvironmentWithOptions"));
    if (!create) return s->fail(E_NOINTERFACE);
    const auto path = QDir::toNativeSeparators(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
        + QStringLiteral("/WebView2/") + QString::fromLatin1(m_profileId.toUtf8().toHex())).toStdWString();
    connect(window(), &QWindow::screenChanged, s.data(), [this] { polish(); });
    const HWND parent = reinterpret_cast<HWND>(window()->winId());
    handleNativeLoadingChanged(true);
    auto ready = callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
        [s, this](HRESULT hr, ICoreWebView2Controller *controller) {
            if (!s) {
                if (controller) controller->Close();
                return;
            }
            if (FAILED(hr) || !controller) return s->fail(hr);
            s->controller = controller;
            hr = controller->get_CoreWebView2(s->view.GetAddressOf());
            if (FAILED(hr) || !s->view) return s->fail(hr);
            s->observe();
            syncNativeGeometryAndVisibility();
            loadNativeUrl(m_url);
        });
    auto env = callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
        [s, parent, ready](HRESULT hr, ICoreWebView2Environment *environment) {
            if (!s) return;
            if (FAILED(hr) || !environment) return s->fail(hr);
            hr = environment->CreateCoreWebView2Controller(parent, ready.Get());
            if (FAILED(hr)) s->fail(hr);
        });
    const HRESULT hr = create(nullptr, path.c_str(), nullptr, env.Get());
    if (FAILED(hr)) s->fail(hr);
}

void NativeWebViewItem::destroyNative() {
    auto *s = static_cast<Session*>(m_native);
    m_native = nullptr;
    delete s;
}

void NativeWebViewItem::syncNativeGeometryAndVisibility() {
    auto *s = static_cast<Session*>(m_native);
    if (!s || !s->controller) return;
    const bool show = effectivelyVisible();
    if (show) {
        const auto r = mapRectToScene(boundingRect());
        const auto scale = window()->devicePixelRatio();
        s->controller->put_Bounds({qRound(r.left()*scale), qRound(r.top()*scale),
                                   qRound(r.right()*scale), qRound(r.bottom()*scale)});
    }
    s->controller->put_IsVisible(show);
}

void NativeWebViewItem::loadNativeUrl(const QString& url) {
    auto *s = static_cast<Session*>(m_native);
    if (!s || !s->view || url.isEmpty()) return;
    const HRESULT hr = s->view->Navigate(url.toStdWString().c_str());
    if (FAILED(hr)) s->fail(hr);
}

void NativeWebViewItem::reloadNative() {
    if (auto *s = static_cast<Session*>(m_native); s && s->view) s->view->Reload();
}
void NativeWebViewItem::goBackNative() {
    if (auto *s = static_cast<Session*>(m_native); s && s->view) s->view->GoBack();
}
void NativeWebViewItem::goForwardNative() {
    if (auto *s = static_cast<Session*>(m_native); s && s->view) s->view->GoForward();
}
void NativeWebViewItem::evalNativeJs(const QString& script) {
    if (auto *s = static_cast<Session*>(m_native); s && s->view)
        s->view->ExecuteScript(script.toStdWString().c_str(), nullptr);
}

void NativeWebViewItem::clearNativeSessionData() {
    QPointer<Session> s(static_cast<Session*>(m_native));
    if (!s) return;
    if (!s->view) return s->clearFailed(E_PENDING);
    ComPtr<ICoreWebView2_13> v13;
    ComPtr<ICoreWebView2Profile> profile;
    ComPtr<ICoreWebView2Profile2> profile2;
    HRESULT hr = s->view->QueryInterface(iid<ICoreWebView2_13>, reinterpret_cast<void**>(v13.GetAddressOf()));
    if (SUCCEEDED(hr)) hr = v13->get_Profile(profile.GetAddressOf());
    if (SUCCEEDED(hr)) hr = profile->QueryInterface(iid<ICoreWebView2Profile2>,
                                                    reinterpret_cast<void**>(profile2.GetAddressOf()));
    if (FAILED(hr)) return s->clearFailed(hr);
    auto done = callback<ICoreWebView2ClearBrowsingDataCompletedHandler>([s, this](HRESULT result) {
        if (!s) return;
        if (FAILED(result)) return s->clearFailed(result);
        loadNativeUrl(m_url);
    });
    hr = profile2->ClearBrowsingDataAll(done.Get());
    if (FAILED(hr)) s->clearFailed(hr);
}
} // namespace Zalos::Core::Platform
