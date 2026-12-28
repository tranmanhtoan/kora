#pragma once

#include "record_media.h"

#include <QSize>

#include <memory>

#include <d3d11.h>

namespace Zalos::Core::Platform::Record {

struct Frame;

Microsoft::WRL::ComPtr<ID3D11Device> createDevice(HMONITOR monitor);
Microsoft::WRL::ComPtr<IMFDXGIDeviceManager> deviceManager(ID3D11Device* device);

class SurfacePool {
public:
    bool open(IMFDXGIDeviceManager* manager, QSize size, int fps);
    Sample take(Microsoft::WRL::ComPtr<ID3D11Texture2D>& texture, UINT& slice);

private:
    Microsoft::WRL::ComPtr<IMFVideoSampleAllocatorEx> m_allocator;
};

class Scaler {
public:
    virtual ~Scaler() = default;
    virtual Sample draw(const Frame& frame) = 0;
    virtual Sample again() = 0;
    virtual Pixels pixels() const = 0;
    virtual IMFDXGIDeviceManager* manager() const { return nullptr; }
};

std::unique_ptr<Scaler> videoScaler(ID3D11Device* device, QSize source, QSize output, int fps, bool readBack);
std::unique_ptr<Scaler> plainScaler(QSize output);

}
