#pragma once

#include <QFileDevice>

namespace TestSupport {

#ifdef Q_OS_WIN
inline const QFileDevice::Permissions kReadableByOthers = QFileDevice::ReadGroup | QFileDevice::ReadOther;
inline const QFileDevice::Permissions kWritableByOthers =
    kReadableByOthers | QFileDevice::WriteGroup | QFileDevice::WriteOther;
#else
inline const QFileDevice::Permissions kReadableByOthers{};
inline const QFileDevice::Permissions kWritableByOthers{};
#endif

}
