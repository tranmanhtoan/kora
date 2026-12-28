#include "ocr_helper.h"

#include "ocr_engine.h"
#include "platform/helper_process.h"

#include <QCoreApplication>
#include <QImageReader>

#include <cstdlib>

namespace Zalos::Core::Ocr {

namespace {

constexpr int kDecodeLimitMegabytes = 256;

QImage requestedPicture(const QCborMap& request) {
    const QString path = request[QStringLiteral("path")].toString();
    if (!path.isEmpty()) return loadPicture(path);
    const QByteArray pixels = request[QStringLiteral("pixels")].toByteArray();
    return QImage(reinterpret_cast<const uchar*>(pixels.constData()), int(request[QStringLiteral("width")].toInteger()),
                  int(request[QStringLiteral("height")].toInteger()),
                  qsizetype(request[QStringLiteral("stride")].toInteger()),
                  QImage::Format(request[QStringLiteral("format")].toInteger()))
        .copy();
}

QString answer(const QCborMap& request, std::unique_ptr<Engine>& engine, Page& page) {
    const QImage picture = requestedPicture(request);
    if (picture.isNull()) return QStringLiteral("bad_picture");
    if (!engine) {
        if (!runtimeAvailable()) return QStringLiteral("no_runtime");
        const QString directory = modelDirectory();
        if (directory.isEmpty()) return QStringLiteral("no_model");
        engine = Engine::load(directory);
        if (!engine) return QStringLiteral("failed");
    }
    const auto result = engine->read(picture);
    if (!result) return QStringLiteral("failed");
    page = *result;
    return {};
}

}

int runHelper(int argc, char* argv[], Platform::HelperChannel& channel) {
    const QCoreApplication app(argc, argv);
    QImageReader::setAllocationLimit(kDecodeLimitMegabytes);
    std::unique_ptr<Engine> engine;
    while (const auto request = channel.read()) {
        Page page;
        const QString error = answer(*request, engine, page);
        QCborMap reply{{QStringLiteral("id"), (*request)[QStringLiteral("id")]}};
        if (error.isEmpty()) reply[QStringLiteral("page")] = toCbor(page);
        else reply[QStringLiteral("error")] = error;
        if (!channel.write(reply)) return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

}
