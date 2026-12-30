#include "native_webview.h"

namespace Zalos::Core::Platform {

bool NativeWebViewItem::platformSupported() {
    return false;
}

void NativeWebViewItem::createNative() {}
void NativeWebViewItem::destroyNative() {}
void NativeWebViewItem::syncNativeGeometryAndVisibility() {}
void NativeWebViewItem::loadNativeUrl(const QString&) {}
void NativeWebViewItem::reloadNative() {}
void NativeWebViewItem::goBackNative() {}
void NativeWebViewItem::goForwardNative() {}
void NativeWebViewItem::clearNativeSessionData() {}
void NativeWebViewItem::evalNativeJs(const QString&) {}

} // namespace Zalos::Core::Platform
