#include <QDir>
#include <QSettings>
#include <QTemporaryDir>

#include <stdlib.h>

namespace {

struct IsolatedProfile {
    QTemporaryDir home{QDir::tempPath() + QStringLiteral("/nola-test-XXXXXX")};

    IsolatedProfile() {
        const QString base = home.path();
        QDir().mkpath(base + QStringLiteral("/AppData/Roaming"));
        QDir().mkpath(base + QStringLiteral("/AppData/Local"));
        _wputenv_s(L"USERPROFILE", reinterpret_cast<const wchar_t*>(QDir::toNativeSeparators(base).utf16()));
        QSettings::setDefaultFormat(QSettings::IniFormat);
    }
};

const IsolatedProfile isolatedProfile;

}
