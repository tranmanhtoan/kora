#include "core/platform/input_method_control.h"

#include <QGuiApplication>
#include <QInputMethod>

namespace Zalos::Core::Platform {

InputMethodControl::InputMethodControl(QObject* parent) : QObject(parent) {
    s_instance = this;
}

void InputMethodControl::commit() {
    auto* method = QGuiApplication::inputMethod();
    if (!method) return;
#ifdef Q_OS_WIN
    method->reset();
#else
    method->commit();
#endif
}

void InputMethodControl::reset() {
    if (auto* method = QGuiApplication::inputMethod()) method->reset();
}

}
