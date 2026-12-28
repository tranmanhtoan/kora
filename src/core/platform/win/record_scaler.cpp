#include "record_scaler.h"

#include "record_helper.h"

#include <cstring>

#include <d3d10.h>
#include <d3d11_1.h>
#include <dxgi.h>
#include <mferror.h>

namespace Zalos::Core::Platform::Record {

namespace {

using Microsoft::WRL::ComPtr;

constexpr DWORD kSurfaces = 16;

ComPtr<IDXGIAdapter1> adapterOf(HMONITOR monitor) {
    ComPtr<IDXGIFactory1> factory;
    if (!monitor || FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return {};
    ComPtr<IDXGIAdapter1> adapter;
    for (UINT a = 0; factory->EnumAdapters1(a, adapter.ReleaseAndGetAddressOf()) == S_OK; ++a) {
        ComPtr<IDXGIOutput> output;
        for (UINT o = 0; adapter->EnumOutputs(o, output.ReleaseAndGetAddressOf()) == S_OK; ++o) {
            DXGI_OUTPUT_DESC desc{};
            if (SUCCEEDED(output->GetDesc(&desc)) && desc.Monitor == monitor) return adapter;
        }
    }
    return {};
}

QImage fit(const QImage& frame, QSize output) {
    if (frame.size() == output) return frame;
    QImage picture = frame;
    if (frame.width() > output.width() + 1 || frame.height() > output.height() + 1) {
        picture = frame.scaled(output, Qt::KeepAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB32);
    }
    QImage canvas(output, QImage::Format_RGB32);
    canvas.fill(Qt::black);
    const QSize inner = picture.size().boundedTo(output);
    const int left = (output.width() - inner.width()) / 2;
    const int top = (output.height() - inner.height()) / 2;
    for (int y = 0; y < inner.height(); ++y) {
        std::memcpy(canvas.scanLine(top + y) + left * 4, picture.constScanLine(y), static_cast<size_t>(inner.width()) * 4);
    }
    return canvas;
}

Sample repeat(IMFSample* sample) {
    ComPtr<IMFMediaBuffer> buffer;
    if (!sample || FAILED(sample->GetBufferByIndex(0, &buffer))) return {};
    return bufferSample(buffer.Get());
}

ComPtr<ID3D11Texture2D> texture(ID3D11Device* device, QSize size, DXGI_FORMAT format, D3D11_USAGE usage) {
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = static_cast<UINT>(size.width());
    desc.Height = static_cast<UINT>(size.height());
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = format;
    desc.SampleDesc.Count = 1;
    desc.Usage = usage;
    if (usage == D3D11_USAGE_STAGING) desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    else desc.BindFlags = D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> result;
    device->CreateTexture2D(&desc, nullptr, &result);
    return result;
}

class VideoScaler : public Scaler {
public:
    bool open(ID3D11Device* device, QSize source, QSize output, int fps, bool readBack) {
        m_device = device;
        m_device->GetImmediateContext(&m_context);
        m_output = output;
        m_fps = fps;
        m_readBack = readBack;
        if (FAILED(m_device.As(&m_video)) || FAILED(m_context.As(&m_blitter)) || !prepare(source)) return false;
        if (readBack) {
            m_target = texture(device, output, DXGI_FORMAT_NV12, D3D11_USAGE_DEFAULT);
            m_staging = texture(device, output, DXGI_FORMAT_NV12, D3D11_USAGE_STAGING);
            return m_target && m_staging;
        }
        m_manager = deviceManager(device);
        return m_manager && m_pool.open(m_manager.Get(), output, fps);
    }

    Sample draw(const Frame& frame) override {
        if (!frame.texture) return {};
        D3D11_TEXTURE2D_DESC desc{};
        frame.texture->GetDesc(&desc);
        if (!prepare(QSize(static_cast<int>(desc.Width), static_cast<int>(desc.Height)))) return {};
        Sample sample;
        ComPtr<ID3D11Texture2D> target = m_target;
        UINT slice = 0;
        if (!m_readBack) {
            sample = m_pool.take(target, slice);
            if (!sample) return {};
        }
        if (!blit(frame.texture, frame.area, target.Get(), slice)) return {};
        if (m_readBack) sample = read();
        if (sample) m_last = sample;
        return sample;
    }

    Sample again() override {
        if (m_readBack) return repeat(m_last.Get());
        ComPtr<IMFMediaBuffer> buffer;
        ComPtr<IMFDXGIBuffer> surface;
        ComPtr<ID3D11Texture2D> last;
        UINT from = 0;
        if (!m_last || FAILED(m_last->GetBufferByIndex(0, &buffer)) || FAILED(buffer.As(&surface))
            || FAILED(surface->GetResource(IID_PPV_ARGS(&last))) || FAILED(surface->GetSubresourceIndex(&from))) {
            return {};
        }
        ComPtr<ID3D11Texture2D> target;
        UINT slice = 0;
        Sample sample = m_pool.take(target, slice);
        if (!sample) return {};
        m_context->CopySubresourceRegion(target.Get(), slice, 0, 0, 0, last.Get(), from, nullptr);
        m_last = sample;
        return sample;
    }

    Pixels pixels() const override { return Pixels::Nv12; }
    IMFDXGIDeviceManager* manager() const override { return m_manager.Get(); }

private:
    bool prepare(QSize source) {
        if (source == m_source && m_processor) return true;
        m_processor.Reset();
        D3D11_VIDEO_PROCESSOR_CONTENT_DESC content{};
        content.InputFrameFormat = D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE;
        content.InputFrameRate = {static_cast<UINT>(m_fps), 1};
        content.InputWidth = static_cast<UINT>(source.width());
        content.InputHeight = static_cast<UINT>(source.height());
        content.OutputFrameRate = content.InputFrameRate;
        content.OutputWidth = static_cast<UINT>(m_output.width());
        content.OutputHeight = static_cast<UINT>(m_output.height());
        content.Usage = D3D11_VIDEO_USAGE_OPTIMAL_SPEED;
        UINT input = 0;
        UINT output = 0;
        if (FAILED(m_video->CreateVideoProcessorEnumerator(&content, m_enumerator.ReleaseAndGetAddressOf()))
            || FAILED(m_enumerator->CheckVideoProcessorFormat(DXGI_FORMAT_B8G8R8A8_UNORM, &input))
            || FAILED(m_enumerator->CheckVideoProcessorFormat(DXGI_FORMAT_NV12, &output))
            || !(input & D3D11_VIDEO_PROCESSOR_FORMAT_SUPPORT_INPUT)
            || !(output & D3D11_VIDEO_PROCESSOR_FORMAT_SUPPORT_OUTPUT)
            || FAILED(m_video->CreateVideoProcessor(m_enumerator.Get(), 0, &m_processor))) {
            return false;
        }
        m_source = source;
        m_blitter->VideoProcessorSetStreamFrameFormat(m_processor.Get(), 0, D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE);
        m_blitter->VideoProcessorSetStreamAutoProcessingMode(m_processor.Get(), 0, FALSE);
        m_blitter->VideoProcessorSetStreamColorSpace1(m_processor.Get(), 0, DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709);
        m_blitter->VideoProcessorSetOutputColorSpace1(m_processor.Get(), DXGI_COLOR_SPACE_YCBCR_STUDIO_G22_LEFT_P709);
        D3D11_VIDEO_COLOR black{};
        black.RGBA.A = 1.0f;
        m_blitter->VideoProcessorSetOutputBackgroundColor(m_processor.Get(), FALSE, &black);
        return true;
    }

    bool blit(ID3D11Texture2D* source, const QRect& area, ID3D11Texture2D* target, UINT slice) {
        QSize inner = area.size();
        QRect from = area;
        if (inner.width() > m_output.width() + 1 || inner.height() > m_output.height() + 1) {
            inner.scale(m_output, Qt::KeepAspectRatio);
        } else {
            inner = inner.boundedTo(m_output);
            from.setSize(inner);
        }
        const int left = (m_output.width() - inner.width()) / 2 & ~1;
        const int top = (m_output.height() - inner.height()) / 2 & ~1;
        const RECT sourceRect{from.x(), from.y(), from.x() + from.width(), from.y() + from.height()};
        const RECT targetRect{left, top, left + inner.width(), top + inner.height()};
        const RECT whole{0, 0, m_output.width(), m_output.height()};

        D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC input{};
        input.ViewDimension = D3D11_VPIV_DIMENSION_TEXTURE2D;
        D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC output{};
        output.ViewDimension = D3D11_VPOV_DIMENSION_TEXTURE2DARRAY;
        output.Texture2DArray.FirstArraySlice = slice;
        output.Texture2DArray.ArraySize = 1;
        ComPtr<ID3D11VideoProcessorInputView> inputView;
        ComPtr<ID3D11VideoProcessorOutputView> outputView;
        if (FAILED(m_video->CreateVideoProcessorInputView(source, m_enumerator.Get(), &input, &inputView))
            || FAILED(m_video->CreateVideoProcessorOutputView(target, m_enumerator.Get(), &output, &outputView))) {
            return false;
        }
        m_blitter->VideoProcessorSetStreamSourceRect(m_processor.Get(), 0, TRUE, &sourceRect);
        m_blitter->VideoProcessorSetStreamDestRect(m_processor.Get(), 0, TRUE, &targetRect);
        m_blitter->VideoProcessorSetOutputTargetRect(m_processor.Get(), TRUE, &whole);
        D3D11_VIDEO_PROCESSOR_STREAM stream{};
        stream.Enable = TRUE;
        stream.pInputSurface = inputView.Get();
        return SUCCEEDED(m_blitter->VideoProcessorBlt(m_processor.Get(), outputView.Get(), 0, 1, &stream));
    }

    Sample read() {
        m_context->CopyResource(m_staging.Get(), m_target.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(m_context->Map(m_staging.Get(), 0, D3D11_MAP_READ, 0, &mapped))) return {};
        const auto* data = static_cast<const BYTE*>(mapped.pData);
        const Sample sample = nv12Sample(data, data + static_cast<size_t>(mapped.RowPitch) * m_output.height(),
                                         mapped.RowPitch, m_output);
        m_context->Unmap(m_staging.Get(), 0);
        return sample;
    }

    ComPtr<ID3D11Device> m_device;
    ComPtr<ID3D11DeviceContext> m_context;
    ComPtr<ID3D11VideoDevice> m_video;
    ComPtr<ID3D11VideoContext1> m_blitter;
    ComPtr<ID3D11VideoProcessorEnumerator> m_enumerator;
    ComPtr<ID3D11VideoProcessor> m_processor;
    ComPtr<IMFDXGIDeviceManager> m_manager;
    ComPtr<ID3D11Texture2D> m_target;
    ComPtr<ID3D11Texture2D> m_staging;
    SurfacePool m_pool;
    Sample m_last;
    QSize m_source;
    QSize m_output;
    int m_fps{0};
    bool m_readBack{false};
};

class PlainScaler : public Scaler {
public:
    explicit PlainScaler(QSize output) : m_output(output) {}

    Sample draw(const Frame& frame) override {
        if (frame.texture && !read(frame.texture, frame.area)) return {};
        m_last = imageSample(fit(frame.texture ? m_image : frame.image, m_output));
        return m_last;
    }

    Sample again() override { return repeat(m_last.Get()); }
    Pixels pixels() const override { return Pixels::Rgb; }

private:
    bool read(ID3D11Texture2D* source, const QRect& area) {
        ComPtr<ID3D11Device> device;
        ComPtr<ID3D11DeviceContext> context;
        source->GetDevice(&device);
        device->GetImmediateContext(&context);
        D3D11_TEXTURE2D_DESC desc{};
        if (m_staging) m_staging->GetDesc(&desc);
        if (!m_staging || static_cast<int>(desc.Width) != area.width() || static_cast<int>(desc.Height) != area.height()) {
            m_staging = texture(device.Get(), area.size(), DXGI_FORMAT_B8G8R8A8_UNORM, D3D11_USAGE_STAGING);
            if (!m_staging) return false;
        }
        const D3D11_BOX box{static_cast<UINT>(area.x()), static_cast<UINT>(area.y()), 0,
                            static_cast<UINT>(area.x() + area.width()), static_cast<UINT>(area.y() + area.height()), 1};
        context->CopySubresourceRegion(m_staging.Get(), 0, 0, 0, 0, source, 0, &box);
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(context->Map(m_staging.Get(), 0, D3D11_MAP_READ, 0, &mapped))) return false;
        if (m_image.size() != area.size()) m_image = QImage(area.size(), QImage::Format_RGB32);
        const auto* data = static_cast<const uchar*>(mapped.pData);
        for (int y = 0; y < area.height(); ++y) {
            std::memcpy(m_image.scanLine(y), data + static_cast<size_t>(y) * mapped.RowPitch,
                        static_cast<size_t>(area.width()) * 4);
        }
        context->Unmap(m_staging.Get(), 0);
        return true;
    }

    ComPtr<ID3D11Texture2D> m_staging;
    QImage m_image;
    Sample m_last;
    QSize m_output;
};

}

ComPtr<ID3D11Device> createDevice(HMONITOR monitor) {
    const ComPtr<IDXGIAdapter1> adapter = adapterOf(monitor);
    constexpr UINT kPlain = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    constexpr UINT kVideo = kPlain | D3D11_CREATE_DEVICE_VIDEO_SUPPORT;
    for (const D3D_DRIVER_TYPE type : {D3D_DRIVER_TYPE_UNKNOWN, D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP}) {
        if (type == D3D_DRIVER_TYPE_UNKNOWN && !adapter) continue;
        for (const UINT flags : {kVideo, kPlain}) {
            ComPtr<ID3D11Device> device;
            if (FAILED(D3D11CreateDevice(type == D3D_DRIVER_TYPE_UNKNOWN ? adapter.Get() : nullptr, type, nullptr, flags,
                                         nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, nullptr))) {
                continue;
            }
            ComPtr<ID3D10Multithread> threads;
            if (SUCCEEDED(device.As(&threads))) threads->SetMultithreadProtected(TRUE);
            ComPtr<IDXGIDevice> dxgi;
            if (SUCCEEDED(device.As(&dxgi))) dxgi->SetGPUThreadPriority(-4);
            return device;
        }
    }
    return {};
}

ComPtr<IMFDXGIDeviceManager> deviceManager(ID3D11Device* device) {
    ComPtr<IMFDXGIDeviceManager> manager;
    UINT token = 0;
    if (!media() || FAILED(media()->deviceManager(&token, &manager)) || FAILED(manager->ResetDevice(device, token))) {
        return {};
    }
    return manager;
}

bool SurfacePool::open(IMFDXGIDeviceManager* manager, QSize size, int fps) {
    ComPtr<IMFAttributes> attributes;
    if (!media() || FAILED(media()->sampleAllocator(IID_PPV_ARGS(&m_allocator)))
        || FAILED(m_allocator->SetDirectXManager(manager)) || FAILED(media()->attributes(&attributes, 2))) {
        return false;
    }
    attributes->SetUINT32(MF_SA_D3D11_BINDFLAGS, D3D11_BIND_RENDER_TARGET);
    attributes->SetUINT32(MF_SA_D3D11_USAGE, D3D11_USAGE_DEFAULT);
    const ComPtr<IMFMediaType> type = videoType(MFVideoFormat_NV12, size, fps);
    return SUCCEEDED(m_allocator->InitializeSampleAllocatorEx(4, kSurfaces, attributes.Get(), type.Get()));
}

Sample SurfacePool::take(ComPtr<ID3D11Texture2D>& texture, UINT& slice) {
    Sample sample;
    ComPtr<IMFMediaBuffer> buffer;
    ComPtr<IMFDXGIBuffer> surface;
    ComPtr<IMF2DBuffer> flat;
    DWORD length = 0;
    if (FAILED(m_allocator->AllocateSample(&sample)) || FAILED(sample->GetBufferByIndex(0, &buffer))
        || FAILED(buffer.As(&surface)) || FAILED(surface->GetResource(IID_PPV_ARGS(&texture)))
        || FAILED(surface->GetSubresourceIndex(&slice)) || FAILED(buffer.As(&flat))
        || FAILED(flat->GetContiguousLength(&length)) || FAILED(buffer->SetCurrentLength(length))) {
        return {};
    }
    return sample;
}

std::unique_ptr<Scaler> videoScaler(ID3D11Device* device, QSize source, QSize output, int fps, bool readBack) {
    auto scaler = std::make_unique<VideoScaler>();
    if (!scaler->open(device, source, output, fps, readBack)) return nullptr;
    return scaler;
}

std::unique_ptr<Scaler> plainScaler(QSize output) { return std::make_unique<PlainScaler>(output); }

}
