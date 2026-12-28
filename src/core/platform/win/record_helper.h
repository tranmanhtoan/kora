#pragma once

#include <QByteArray>
#include <QCborMap>
#include <QImage>
#include <QRect>
#include <QSize>

#include <functional>
#include <memory>
#include <vector>

struct ID3D11Device;
struct ID3D11Texture2D;

namespace Zalos::Core::Platform {
class HelperChannel;
}

namespace Zalos::Core::Platform::Record {

struct Frame {
    QImage image;
    ID3D11Texture2D* texture{nullptr};
    QRect area;
    qint64 at{0};
};

class Screen {
public:
    enum class Grab { Fresh, Same, Gone };

    virtual ~Screen() = default;
    virtual QSize size() const = 0;
    virtual ID3D11Device* device() const { return nullptr; }
    virtual Grab grab(Frame& into) = 0;
};

struct Packet {
    qint64 at{-1};
    QByteArray pcm;
};

class Sound {
public:
    virtual ~Sound() = default;
    virtual void read(std::vector<Packet>& into) = 0;
};

struct Devices {
    std::function<std::unique_ptr<Screen>(const QCborMap& request)> screen;
    std::function<std::unique_ptr<Sound>()> system;
    std::function<std::unique_ptr<Sound>()> microphone;
};

qint64 clockTime();
QSize outputSize(QSize source);
int serve(HelperChannel& channel, const Devices& devices);
int recordHelper(int argc, char* argv[], HelperChannel& channel);

}
