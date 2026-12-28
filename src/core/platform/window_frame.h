#pragma once

#include <QByteArray>
#include <QString>
#ifdef Q_OS_WIN
#include <QRect>
class QScreen;
class QWindow;
#endif

namespace Zalos::Core::Platform::WindowFrame {

bool isGtkDesktop(const QString& desktopEnv);
QByteArray platformFor(const QByteArray& userQpa, bool waylandSession, bool hasX11Display);
QByteArray waylandDecorationFor(const QByteArray& userDecoration, bool waylandSession, const QString& desktopEnv,
                                bool hasAdwaitaPlugin, bool customFrame);
void applyPlatform();
bool customFrameEnabled();
void setCustomFrameEnabled(bool on);
#ifdef Q_OS_WIN
int hitTest(const QPoint& pos, const QSize& size, int border, const QRect& maximizeButton, bool maximized);
void attachNativeFrame(QWindow* window);
int titleBarHeight(const QScreen* screen);
#endif

}
