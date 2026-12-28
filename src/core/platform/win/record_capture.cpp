#include "record_capture.h"

#include "record_scaler.h"

#include <QRect>

#include <cwchar>

#include <windows.h>
#include <d3d11.h>
#include <roapi.h>
#include <winstring.h>
#include <windows.foundation.h>
#include <windows.graphics.capture.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <wrl/client.h>

namespace Zalos::Core::Platform::Record {

namespace {

using Microsoft::WRL::ComPtr;
namespace Capture = ABI::Windows::Graphics::Capture;
namespace Direct3D = ABI::Windows::Graphics::DirectX::Direct3D11;
using ABI::Windows::Graphics::SizeInt32;
using Access = ::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess;

constexpr auto kPixels = ABI::Windows::Graphics::DirectX::DirectXPixelFormat_B8G8R8A8UIntNormalized;
constexpr int kBuffers = 3;

template <typename T>
ComPtr<T> factory(const wchar_t* name) {
    HSTRING_HEADER header;
    HSTRING text = nullptr;
    ComPtr<T> result;
    if (SUCCEEDED(WindowsCreateStringReference(name, static_cast<UINT32>(std::wcslen(name)), &header, &text))) {
        RoGetActivationFactory(text, __uuidof(T), reinterpret_cast<void**>(result.ReleaseAndGetAddressOf()));
    }
    return result;
}

class CaptureScreen : public Screen {
public:
    ~CaptureScreen() override {
        ComPtr<ABI::Windows::Foundation::IClosable> closable;
        if (m_session && SUCCEEDED(m_session.As(&closable))) closable->Close();
        if (m_pool && SUCCEEDED(m_pool.As(&closable))) closable->Close();
    }

    bool open(const QCborMap& request) {
        m_window = reinterpret_cast<HWND>(static_cast<quintptr>(request[QStringLiteral("window")].toInteger()));
        const auto monitor =
            reinterpret_cast<HMONITOR>(static_cast<quintptr>(request[QStringLiteral("monitor")].toInteger()));
        m_device = createDevice(m_window ? MonitorFromWindow(m_window, MONITOR_DEFAULTTONEAREST) : monitor);
        const auto interop = factory<IGraphicsCaptureItemInterop>(L"Windows.Graphics.Capture.GraphicsCaptureItem");
        if (!interop || !share()) return false;
        const HRESULT made = m_window ? interop->CreateForWindow(m_window, IID_PPV_ARGS(&m_item))
                                      : interop->CreateForMonitor(monitor, IID_PPV_ARGS(&m_item));
        if (FAILED(made) || FAILED(m_item->get_Size(&m_poolSize))) return false;
        const auto pools = factory<Capture::IDirect3D11CaptureFramePoolStatics2>(
            L"Windows.Graphics.Capture.Direct3D11CaptureFramePool");
        if (!pools || FAILED(pools->CreateFreeThreaded(m_shared.Get(), kPixels, kBuffers, m_poolSize, &m_pool))
            || FAILED(m_pool->CreateCaptureSession(m_item.Get(), &m_session))) {
            return false;
        }
        ComPtr<Capture::IGraphicsCaptureSession2> cursor;
        if (SUCCEEDED(m_session.As(&cursor))) cursor->put_IsCursorCaptureEnabled(true);
        ComPtr<Capture::IGraphicsCaptureSession3> border;
        if (SUCCEEDED(m_session.As(&border))) border->put_IsBorderRequired(false);
        m_crop = QRect(request[QStringLiteral("x")].toInteger(), request[QStringLiteral("y")].toInteger(),
                       request[QStringLiteral("w")].toInteger(), request[QStringLiteral("h")].toInteger());
        return SUCCEEDED(m_session->StartCapture());
    }

    QSize size() const override {
        return m_crop.isEmpty() ? QSize(m_poolSize.Width, m_poolSize.Height) : m_crop.size();
    }

    ID3D11Device* device() const override { return m_device.Get(); }

    Grab grab(Frame& into) override {
        if ((m_window && !IsWindow(m_window)) || m_device->GetDeviceRemovedReason() != S_OK) return Grab::Gone;
        if (m_resized) {
            m_held.Reset();
            m_resized = false;
            m_pool->Recreate(m_shared.Get(), kPixels, kBuffers, m_poolSize);
        }
        ComPtr<Capture::IDirect3D11CaptureFrame> latest;
        ComPtr<Capture::IDirect3D11CaptureFrame> next;
        while (SUCCEEDED(m_pool->TryGetNextFrame(next.ReleaseAndGetAddressOf())) && next) latest = next;
        if (!latest) return Grab::Same;

        SizeInt32 content{};
        ABI::Windows::Foundation::TimeSpan time{};
        ComPtr<Direct3D::IDirect3DSurface> surface;
        ComPtr<Access> access;
        ComPtr<ID3D11Texture2D> texture;
        if (FAILED(latest->get_ContentSize(&content)) || FAILED(latest->get_SystemRelativeTime(&time))
            || FAILED(latest->get_Surface(&surface)) || FAILED(surface.As(&access))
            || FAILED(access->GetInterface(IID_PPV_ARGS(&texture)))) {
            return Grab::Gone;
        }
        D3D11_TEXTURE2D_DESC desc{};
        texture->GetDesc(&desc);
        QRect area(0, 0, qMin<int>(content.Width, desc.Width), qMin<int>(content.Height, desc.Height));
        if (!m_crop.isEmpty()) area &= m_crop;
        if (content.Width > 0 && content.Height > 0
            && (content.Width != m_poolSize.Width || content.Height != m_poolSize.Height)) {
            m_poolSize = content;
            m_resized = true;
        }
        if (area.isEmpty()) return Grab::Same;
        m_held = latest;
        m_texture = texture;
        into.texture = m_texture.Get();
        into.area = area;
        into.at = time.Duration;
        return Grab::Fresh;
    }

private:
    bool share() {
        ComPtr<IDXGIDevice> dxgi;
        ComPtr<IInspectable> shared;
        return m_device && SUCCEEDED(m_device.As(&dxgi))
            && SUCCEEDED(CreateDirect3D11DeviceFromDXGIDevice(dxgi.Get(), shared.ReleaseAndGetAddressOf()))
            && SUCCEEDED(shared.As(&m_shared));
    }

    HWND m_window{nullptr};
    QRect m_crop;
    SizeInt32 m_poolSize{};
    bool m_resized{false};
    ComPtr<ID3D11Device> m_device;
    ComPtr<ID3D11Texture2D> m_texture;
    ComPtr<Direct3D::IDirect3DDevice> m_shared;
    ComPtr<Capture::IGraphicsCaptureItem> m_item;
    ComPtr<Capture::IDirect3D11CaptureFramePool> m_pool;
    ComPtr<Capture::IGraphicsCaptureSession> m_session;
    ComPtr<Capture::IDirect3D11CaptureFrame> m_held;
};

}

std::unique_ptr<Screen> openScreen(const QCborMap& request) {
    auto screen = std::make_unique<CaptureScreen>();
    if (!screen->open(request)) return nullptr;
    return screen;
}

}
