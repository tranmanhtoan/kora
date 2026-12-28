#pragma once

#include "ocr_page.h"
#include "ocr_runtime.h"

#include <QImage>
#include <QStringList>

namespace Zalos::Core::Ocr {

QImage loadPicture(const QString& path);

class Engine {
public:
    static std::unique_ptr<Engine> load(const QString& directory);

    std::optional<Page> read(const QImage& picture) const;

private:
    std::optional<QList<Box>> detect(const QImage& picture) const;
    std::optional<QList<Box>> detectTile(const QImage& tile) const;
    std::optional<QList<Line>> recognise(const QImage& picture, const QList<Box>& boxes) const;

    std::unique_ptr<Network> m_detector;
    std::unique_ptr<Network> m_recognizer;
    QStringList m_charset;
};

}
