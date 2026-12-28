#include "media_controls.h"

namespace Zalos::Core::Platform {

MediaControls::MediaControls(QObject* parent) : QObject(parent) {}
MediaControls::~MediaControls() = default;

bool MediaControls::start() { return false; }
void MediaControls::update(Status, const QString&, qint64, qint64) {}

}
