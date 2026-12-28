#pragma once

#include <QColor>
#include <QIcon>
#include <QImage>
#include <QString>
#include <QStringList>

class QWindow;

namespace Zalos::Core::Platform::AccountDesktop {

QImage drawPicture(const QImage& photo, const QString& initials, const QColor& color);
QIcon windowIcon(const QImage& picture);

bool canMakeShortcut();
bool makeShortcut(const QStringList& arguments, const QString& title, const QString& iconPath);
void separateOnTaskbar(QWindow* window, const QString& id, const QStringList& arguments, const QString& title, const QString& iconPath);

}
