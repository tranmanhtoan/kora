#include "system_tray.h"

#include <QBuffer>
#include <QGuiApplication>

#import <AppKit/AppKit.h>

@interface KoraStatusItemTarget : NSObject {
@public
    Zalos::Core::Platform::SystemTrayController* controller;
}
- (void)statusItemClicked:(id)sender;
- (void)menuItemTriggered:(NSMenuItem*)sender;
@end

@implementation KoraStatusItemTarget
- (void)statusItemClicked:(id)sender {
    Q_UNUSED(sender);
    if (!controller) return;
    NSEvent* ev = [NSApp currentEvent];
    if (ev && (ev.type == NSEventTypeRightMouseUp || (ev.modifierFlags & NSEventModifierFlagControl))) {
        return;
    }
    controller->activateFromHost();
}
- (void)menuItemTriggered:(NSMenuItem*)sender {
    if (!controller) return;
    controller->triggerMenuItem(static_cast<int>(sender.tag));
}
@end

namespace Zalos::Core::Platform {

namespace {

NSStatusItem* g_statusItem = nil;
KoraStatusItemTarget* g_target = nil;

NSImage* imageToNSImage(const QImage& img) {
    if (img.isNull()) return nil;
    QByteArray png;
    QBuffer buf(&png);
    buf.open(QIODevice::WriteOnly);
    img.save(&buf, "PNG");
    NSData* data = [NSData dataWithBytes:png.constData() length:static_cast<NSUInteger>(png.size())];
    NSImage* nsImg = [[NSImage alloc] initWithData:data];
    if (nsImg) {
        [nsImg setSize:NSMakeSize(18, 18)];
    }
    return nsImg;
}

NSMenu* buildMenu(SystemTrayController* controller, KoraStatusItemTarget* target) {
    NSMenu* menu = [[NSMenu alloc] initWithTitle:@""];
    const QVariantList items = controller->menuSnapshot();
    for (const QVariant& v : items) {
        const QVariantMap m = v.toMap();
        if (!m.value(QStringLiteral("visible"), true).toBool()) continue;
        if (m.value(QStringLiteral("type")).toString() == QLatin1String("separator")) {
            [menu addItem:[NSMenuItem separatorItem]];
            continue;
        }
        const QString label = m.value(QStringLiteral("label")).toString();
        NSString* title = [NSString stringWithUTF8String:label.toUtf8().constData()];
        NSMenuItem* item = [[NSMenuItem alloc] initWithTitle:title action:@selector(menuItemTriggered:) keyEquivalent:@""];
        item.target = target;
        item.tag = m.value(QStringLiteral("id")).toInt();
        item.enabled = m.value(QStringLiteral("enabled"), true).toBool();
        if (m.value(QStringLiteral("toggleState")).toInt() == 1) {
            item.state = NSControlStateValueOn;
        }
        [menu addItem:item];
    }
    return menu;
}

}

void SystemTrayController::registerDbusTypes() {}
void SystemTrayController::registerWithWatcher() {}

bool SystemTrayController::isSystemTrayAvailable() { return true; }

void SystemTrayController::seedAvailabilitySync() {
    setAvailable(true);
}

void SystemTrayController::setupMacTray() {
    @autoreleasepool {
        if (g_statusItem) return;
        g_target = [[KoraStatusItemTarget alloc] init];
        g_target->controller = this;
        g_statusItem = [[NSStatusBar systemStatusBar] statusItemWithLength:NSSquareStatusItemLength];
        if (g_statusItem.button) {
            g_statusItem.button.image = imageToNSImage(m_badgeImage);
            g_statusItem.button.toolTip = [NSString stringWithUTF8String:m_toolTip.toUtf8().constData()];
        }
        g_statusItem.menu = buildMenu(this, g_target);
        m_registered = true;
        setAvailable(true);
    }
}

void SystemTrayController::syncMacTray() {
    @autoreleasepool {
        if (!g_statusItem) return;
        if (g_statusItem.button) {
            g_statusItem.button.image = imageToNSImage(m_badgeImage);
            g_statusItem.button.toolTip = [NSString stringWithUTF8String:m_toolTip.toUtf8().constData()];
        }
        g_statusItem.menu = buildMenu(this, g_target);
    }
}

void SystemTrayController::shutdown() {
    @autoreleasepool {
        if (g_statusItem) {
            [[NSStatusBar systemStatusBar] removeStatusItem:g_statusItem];
            g_statusItem = nil;
        }
        if (g_target) {
            g_target->controller = nullptr;
            g_target = nil;
        }
        m_registered = false;
    }
}

void SystemTrayController::showMessage(const QString&, const QString&) {}

}
