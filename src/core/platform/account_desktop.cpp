#include "account_desktop.h"

#include "app_identity.h"

#include <QPainter>
#include <QPainterPath>

#ifdef Q_OS_WIN
#include <QDir>
#include <QGuiApplication>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QWindow>

#include <windows.h>
#include <propsys.h>
#include <shellapi.h>
#include <shlobj.h>
#include <wrl/client.h>
#endif

namespace Zalos::Core::Platform::AccountDesktop {

namespace {

constexpr int kPictureSize = 128;
constexpr qreal kRingWidth = 9;
constexpr qreal kRingGap = 4;

}

QImage drawPicture(const QImage& photo, const QString& initials, const QColor& color) {
    QImage picture(kPictureSize, kPictureSize, QImage::Format_ARGB32_Premultiplied);
    picture.fill(Qt::transparent);
    QPainter painter(&picture);
    painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    const QRectF bounds = picture.rect();
    const qreal half = kRingWidth / 2;
    painter.setPen(QPen(color, kRingWidth));
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(bounds.adjusted(half, half, -half, -half));

    const qreal inset = kRingWidth + kRingGap;
    const QRectF face = bounds.adjusted(inset, inset, -inset, -inset);
    if (!photo.isNull()) {
        QPainterPath circle;
        circle.addEllipse(face);
        painter.setClipPath(circle);
        const int side = qMin(photo.width(), photo.height());
        painter.drawImage(face, photo, QRectF((photo.width() - side) / 2.0, (photo.height() - side) / 2.0, side, side));
        return picture;
    }
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    painter.drawEllipse(face);
    QFont font = painter.font();
    font.setPixelSize(44);
    font.setWeight(QFont::DemiBold);
    painter.setFont(font);
    painter.setPen(Qt::white);
    painter.drawText(face, Qt::AlignCenter, initials);
    return picture;
}

QIcon windowIcon(const QImage& picture) {
    const QIcon base(QStringLiteral(":/Zalos/assets/icons/" ZALOS_APP_SLUG ".svg"));
    if (picture.isNull()) return base;
    QIcon icon;
    for (const int size : {16, 24, 32, 48, 64, 128}) {
        QPixmap pixmap = base.pixmap(QSize(size, size), 1.0);
        QPainter painter(&pixmap);
        painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        const qreal badge = size * 0.56;
        painter.drawImage(QRectF(0, size - badge, badge, badge), picture);
        painter.end();
        icon.addPixmap(pixmap);
    }
    return icon;
}

#ifdef Q_OS_WIN

namespace {

using Microsoft::WRL::ComPtr;

constexpr GUID kAppUserModel{0x9F4C2855, 0x9F79, 0x4B39, {0xA8, 0xD0, 0xE1, 0xD4, 0x2D, 0xE1, 0xD5, 0xF3}};
constexpr PROPERTYKEY kRelaunchCommand{kAppUserModel, 2};
constexpr PROPERTYKEY kRelaunchIcon{kAppUserModel, 3};
constexpr PROPERTYKEY kRelaunchName{kAppUserModel, 4};
constexpr PROPERTYKEY kAppId{kAppUserModel, 5};

QString programPath() { return QDir::toNativeSeparators(QCoreApplication::applicationFilePath()); }

QString appIdOf(const QString& id) { return QStringLiteral(ZALOS_APP_ID ".profile") + id; }

const wchar_t* wide(const QString& text) { return reinterpret_cast<const wchar_t*>(text.utf16()); }

void setText(IPropertyStore* store, const PROPERTYKEY& key, const QString& text) {
    PROPVARIANT value{};
    value.vt = VT_LPWSTR;
    value.pwszVal = const_cast<wchar_t*>(wide(text));
    store->SetValue(key, value);
}

}

bool canMakeShortcut() { return true; }

bool makeShortcut(const QStringList& arguments, const QString& title, const QString& iconPath) {
    static const QRegularExpression forbidden(QStringLiteral("[\\x00-\\x1f<>:\"/\\\\|?*]"));
    const QString desktop = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    const QString name = QString(title).remove(forbidden).trimmed();
    if (desktop.isEmpty() || name.isEmpty()) return false;
    const QString path = QDir::toNativeSeparators(desktop + QLatin1Char('/') + name + QStringLiteral(" - " ZALOS_APP_NAME ".lnk"));

    ComPtr<IShellLinkW> link;
    ComPtr<IPropertyStore> store;
    ComPtr<IPersistFile> file;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link)))) return false;
    if (FAILED(link.As(&store)) || FAILED(link.As(&file))) return false;
    const QString program = programPath();
    link->SetPath(wide(program));
    link->SetArguments(wide(arguments.join(QLatin1Char(' '))));
    link->SetWorkingDirectory(wide(QDir::toNativeSeparators(QCoreApplication::applicationDirPath())));
    link->SetIconLocation(wide(QFile::exists(iconPath) ? QDir::toNativeSeparators(iconPath) : program), 0);
    if (const QString id = arguments.last(); id != QLatin1String("1")) {
        setText(store.Get(), kAppId, appIdOf(id));
        store->Commit();
    }
    return SUCCEEDED(file->Save(wide(path), TRUE));
}

void separateOnTaskbar(QWindow* window, const QString& id, const QStringList& arguments, const QString& title, const QString& iconPath) {
    if (id.isEmpty() || QGuiApplication::platformName() != QLatin1String("windows")) return;
    ComPtr<IPropertyStore> store;
    if (FAILED(SHGetPropertyStoreForWindow(reinterpret_cast<HWND>(window->winId()), IID_PPV_ARGS(&store)))) return;
    setText(store.Get(), kAppId, appIdOf(id));
    setText(store.Get(), kRelaunchCommand, QStringLiteral("\"%1\" %2").arg(programPath(), arguments.join(QLatin1Char(' '))));
    setText(store.Get(), kRelaunchName, (title.isEmpty() ? QString() : title + QStringLiteral(" - ")) + QStringLiteral(ZALOS_APP_NAME));
    if (QFile::exists(iconPath)) setText(store.Get(), kRelaunchIcon, QDir::toNativeSeparators(iconPath) + QStringLiteral(",0"));
    store->Commit();
}

#else

bool canMakeShortcut() { return false; }
bool makeShortcut(const QStringList&, const QString&, const QString&) { return false; }
void separateOnTaskbar(QWindow*, const QString&, const QStringList&, const QString&, const QString&) {}

#endif

}
