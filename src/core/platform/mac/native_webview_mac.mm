#include "native_webview.h"
#include "app_identity.h"

#include <QDir>
#include <QFileInfo>
#include <QPointer>
#include <QQuickWindow>
#include <QStandardPaths>

#import <AppKit/AppKit.h>
#import <CommonCrypto/CommonDigest.h>
#import <WebKit/WebKit.h>

namespace {

NSString* toNSString(const QString& s) {
    return [NSString stringWithUTF8String:s.toUtf8().constData()];
}

QString fromNSString(NSString* s) {
    return s ? QString::fromUtf8(s.UTF8String) : QString();
}

NSUUID* uuidForProfile(const QString& profileId) {
    const QByteArray input = (QStringLiteral(ZALOS_APP_ID ".webview.") + profileId).toUtf8();
    unsigned char hash[CC_SHA256_DIGEST_LENGTH];
    CC_SHA256(input.constData(), static_cast<CC_LONG>(input.size()), hash);
    // Set UUID v5-style version & variant bits for deterministic WKWebsiteDataStore identifier.
    hash[6] = static_cast<unsigned char>((hash[6] & 0x0F) | 0x50);
    hash[8] = static_cast<unsigned char>((hash[8] & 0x3F) | 0x80);
    return [[NSUUID alloc] initWithUUIDBytes:hash];
}

bool isInAppAuthOrTeamsHost(NSString* host) {
    if (!host || host.length == 0) return false;
    NSString* lower = [host lowercaseString];
    NSArray<NSString*>* allowedSuffixes = @[
        @"teams.microsoft.com",
        @"teams.live.com",
        @"teams.cloud.microsoft",
        @"login.microsoftonline.com",
        @"login.microsoft.com",
        @"login.live.com",
        @"account.live.com",
        @"msauth.net",
        @"msftauth.net",
        @"microsoftonline-p.com",
        @"office.com",
        @"office365.com",
        @"sharepoint.com",
        @"skype.com",
        @"okta.com",
        @"oktapreview.com",
        @"duosecurity.com",
        @"auth0.com",
        @"onelogin.com",
        @"pingidentity.com",
        @"accounts.google.com"
    ];
    for (NSString* suffix in allowedSuffixes) {
        if ([lower isEqualToString:suffix] || [lower hasSuffix:[@"." stringByAppendingString:suffix]]) {
            return YES;
        }
    }
    return NO;
}

NSString* koraBridgeUserScriptSource() {
    return @R"JS(
(function() {
  if (window.__koraBridgeInstalled) return;
  window.__koraBridgeInstalled = true;
  function post(msg) {
    try {
      if (window.webkit && window.webkit.messageHandlers && window.webkit.messageHandlers.koraBridge) {
        window.webkit.messageHandlers.koraBridge.postMessage(msg);
      }
    } catch (e) {}
  }
  class KoraNotification extends EventTarget {
    constructor(title, options) {
      super();
      this.title = String(title || '');
      this.body = (options && options.body) ? String(options.body) : '';
      this.tag = (options && options.tag) ? String(options.tag) : '';
      this.icon = (options && options.icon) ? String(options.icon) : '';
      this.onclick = null;
      this.onclose = null;
      this.onerror = null;
      this.onshow = null;
      post({ type: 'notification', title: this.title, body: this.body });
      setTimeout(() => {
        if (typeof this.onshow === 'function') {
          try { this.onshow(new Event('show')); } catch (e) {}
        }
      }, 0);
    }
    close() {
      if (typeof this.onclose === 'function') {
        try { this.onclose(new Event('close')); } catch (e) {}
      }
    }
    static get permission() { return 'granted'; }
    static requestPermission(cb) {
      if (typeof cb === 'function') {
        try { cb('granted'); } catch (e) {}
      }
      return Promise.resolve('granted');
    }
  }
  try {
    Object.defineProperty(window, 'Notification', {
      value: KoraNotification,
      writable: true,
      configurable: true
    });
  } catch (e) {}
})();
)JS";
}

} // namespace

@interface NozaNativeWebView : WKWebView
@end

@implementation NozaNativeWebView

- (BOOL)performKeyEquivalent:(NSEvent*)event {
    if (event.type == NSEventTypeKeyDown) {
        const NSEventModifierFlags mods = event.modifierFlags & NSEventModifierFlagDeviceIndependentFlagsMask;
        NSResponder* first = self.window.firstResponder;
        BOOL isFocused = ([first isKindOfClass:[NSView class]] && [(NSView*)first isDescendantOf:self]);
        if (isFocused) {
            NSString* chars = [event.charactersIgnoringModifiers lowercaseString];
            if (mods == NSEventModifierFlagCommand) {
                if ([chars isEqualToString:@"c"]) return [NSApp sendAction:@selector(copy:) to:nil from:self];
                if ([chars isEqualToString:@"v"]) return [NSApp sendAction:@selector(paste:) to:nil from:self];
                if ([chars isEqualToString:@"x"]) return [NSApp sendAction:@selector(cut:) to:nil from:self];
                if ([chars isEqualToString:@"a"]) return [NSApp sendAction:@selector(selectAll:) to:nil from:self];
                if ([chars isEqualToString:@"z"]) return [NSApp sendAction:@selector(undo:) to:nil from:self];
            } else if (mods == (NSEventModifierFlagCommand | NSEventModifierFlagShift)) {
                if ([chars isEqualToString:@"z"]) return [NSApp sendAction:@selector(redo:) to:nil from:self];
            }
        }
    }
    return [super performKeyEquivalent:event];
}

@end

@interface KoraWebViewDelegate : NSObject <WKNavigationDelegate, WKUIDelegate, WKScriptMessageHandler, WKDownloadDelegate> {
@public
    QPointer<Zalos::Core::Platform::NativeWebViewItem> owner;
    BOOL observing;
}
@property (nonatomic, weak) WKWebView* webView;
- (void)attachToWebView:(WKWebView*)webView;
- (void)detachFromWebView;
@end

@implementation KoraWebViewDelegate

- (void)attachToWebView:(WKWebView*)webView {
    self.webView = webView;
    if (!observing && webView) {
        [webView addObserver:self forKeyPath:@"title" options:NSKeyValueObservingOptionNew context:nil];
        [webView addObserver:self forKeyPath:@"URL" options:NSKeyValueObservingOptionNew context:nil];
        [webView addObserver:self forKeyPath:@"loading" options:NSKeyValueObservingOptionNew context:nil];
        [webView addObserver:self forKeyPath:@"estimatedProgress" options:NSKeyValueObservingOptionNew context:nil];
        [webView addObserver:self forKeyPath:@"canGoBack" options:NSKeyValueObservingOptionNew context:nil];
        [webView addObserver:self forKeyPath:@"canGoForward" options:NSKeyValueObservingOptionNew context:nil];
        observing = YES;
    }
}

- (void)detachFromWebView {
    WKWebView* wv = self.webView;
    if (observing && wv) {
        @try {
            [wv removeObserver:self forKeyPath:@"title"];
            [wv removeObserver:self forKeyPath:@"URL"];
            [wv removeObserver:self forKeyPath:@"loading"];
            [wv removeObserver:self forKeyPath:@"estimatedProgress"];
            [wv removeObserver:self forKeyPath:@"canGoBack"];
            [wv removeObserver:self forKeyPath:@"canGoForward"];
        } @catch (NSException*) {
        }
        observing = NO;
    }
    if (wv) {
        [wv.configuration.userContentController removeScriptMessageHandlerForName:@"koraBridge"];
        wv.navigationDelegate = nil;
        wv.UIDelegate = nil;
    }
    self.webView = nil;
    owner.clear();
}

- (void)observeValueForKeyPath:(NSString*)keyPath
                      ofObject:(id)object
                        change:(NSDictionary<NSKeyValueChangeKey, id>*)change
                       context:(void*)context {
    Q_UNUSED(change);
    Q_UNUSED(context);
    if (!owner || ![object isKindOfClass:[WKWebView class]]) return;
    WKWebView* wv = (WKWebView*)object;
    if ([keyPath isEqualToString:@"title"]) {
        owner->handleNativeTitleChanged(fromNSString(wv.title));
    } else if ([keyPath isEqualToString:@"URL"]) {
        owner->handleNativeUrlChanged(fromNSString(wv.URL.absoluteString));
    } else if ([keyPath isEqualToString:@"loading"]) {
        owner->handleNativeLoadingChanged(wv.loading ? true : false);
    } else if ([keyPath isEqualToString:@"estimatedProgress"]) {
        owner->handleNativeProgressChanged(static_cast<qreal>(wv.estimatedProgress));
    } else if ([keyPath isEqualToString:@"canGoBack"] || [keyPath isEqualToString:@"canGoForward"]) {
        owner->handleNativeNavStateChanged(wv.canGoBack ? true : false, wv.canGoForward ? true : false);
    }
}

- (void)userContentController:(WKUserContentController*)userContentController
      didReceiveScriptMessage:(WKScriptMessage*)message {
    Q_UNUSED(userContentController);
    if (!owner || ![message.name isEqualToString:@"koraBridge"]) return;
    if (![message.body isKindOfClass:[NSDictionary class]]) return;
    NSDictionary* dict = (NSDictionary*)message.body;
    NSString* type = [dict[@"type"] isKindOfClass:[NSString class]] ? dict[@"type"] : nil;
    if ([type isEqualToString:@"notification"]) {
        NSString* title = [dict[@"title"] isKindOfClass:[NSString class]] ? dict[@"title"] : @"MS Teams";
        NSString* body = [dict[@"body"] isKindOfClass:[NSString class]] ? dict[@"body"] : @"";
        owner->handleNativeNotification(fromNSString(title), fromNSString(body));
    }
}

- (WKWebView*)webView:(WKWebView*)webView
createWebViewWithConfiguration:(WKWebViewConfiguration*)configuration
   forNavigationAction:(WKNavigationAction*)navigationAction
        windowFeatures:(WKWindowFeatures*)windowFeatures {
    Q_UNUSED(configuration);
    Q_UNUSED(windowFeatures);
    NSURL* targetUrl = navigationAction.request.URL;
    if (!targetUrl) return nil;
    if (isInAppAuthOrTeamsHost(targetUrl.host)) {
        [webView loadRequest:navigationAction.request];
    } else {
        [[NSWorkspace sharedWorkspace] openURL:targetUrl];
    }
    return nil;
}

- (void)webView:(WKWebView*)webView
decidePolicyForNavigationResponse:(WKNavigationResponse*)navigationResponse
decisionHandler:(void (^)(WKNavigationResponsePolicy))decisionHandler {
    Q_UNUSED(webView);
    if (!navigationResponse.canShowMIMEType) {
        decisionHandler(WKNavigationResponsePolicyDownload);
        return;
    }
    decisionHandler(WKNavigationResponsePolicyAllow);
}

- (void)webView:(WKWebView*)webView
navigationResponse:(WKNavigationResponse*)navigationResponse
didBecomeDownload:(WKDownload*)download {
    Q_UNUSED(webView);
    Q_UNUSED(navigationResponse);
    download.delegate = self;
}

- (void)webView:(WKWebView*)webView
navigationAction:(WKNavigationAction*)navigationAction
didBecomeDownload:(WKDownload*)download {
    Q_UNUSED(webView);
    Q_UNUSED(navigationAction);
    download.delegate = self;
}

- (void)download:(WKDownload*)download
decideDestinationUsingResponse:(NSURLResponse*)response
suggestedFilename:(NSString*)suggestedFilename
completionHandler:(void (^)(NSURL* _Nullable destination))completionHandler {
    Q_UNUSED(download);
    Q_UNUSED(response);
    QString downloadsDir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (downloadsDir.isEmpty()) downloadsDir = QDir::homePath();
    QDir().mkpath(downloadsDir);

    QString safeName = QFileInfo(fromNSString(suggestedFilename)).fileName();
    if (safeName.isEmpty()) safeName = QStringLiteral("teams_download");

    QString destPath = downloadsDir + QLatin1Char('/') + safeName;
    if (QFileInfo::exists(destPath)) {
        const QFileInfo fi(safeName);
        const QString base = fi.completeBaseName();
        const QString ext = fi.suffix();
        for (int i = 1; i < 1000; ++i) {
            const QString candidate = downloadsDir + QLatin1Char('/') + base
                                    + QStringLiteral(" (%1)").arg(i)
                                    + (ext.isEmpty() ? QString() : (QLatin1Char('.') + ext));
            if (!QFileInfo::exists(candidate)) {
                destPath = candidate;
                break;
            }
        }
    }
    completionHandler([NSURL fileURLWithPath:toNSString(destPath)]);
}

- (void)webView:(WKWebView*)webView
runOpenPanelWithParameters:(WKOpenPanelParameters*)parameters
initiatedByFrame:(WKFrameInfo*)frame
completionHandler:(void (^)(NSArray<NSURL*>* _Nullable URLs))completionHandler {
    Q_UNUSED(webView);
    Q_UNUSED(frame);
    NSOpenPanel* panel = [NSOpenPanel openPanel];
    panel.canChooseFiles = YES;
    panel.canChooseDirectories = parameters.allowsDirectories;
    panel.allowsMultipleSelection = parameters.allowsMultipleSelection;
    [panel beginWithCompletionHandler:^(NSModalResponse result) {
        if (result == NSModalResponseOK) {
            completionHandler(panel.URLs);
        } else {
            completionHandler(nil);
        }
    }];
}

- (void)webView:(WKWebView*)webView
runJavaScriptAlertPanelWithMessage:(NSString*)message
initiatedByFrame:(WKFrameInfo*)frame
completionHandler:(void (^)(void))completionHandler {
    Q_UNUSED(webView);
    Q_UNUSED(frame);
    NSAlert* alert = [[NSAlert alloc] init];
    alert.messageText = @"MS Teams";
    alert.informativeText = message ?: @"";
    [alert addButtonWithTitle:@"OK"];
    [alert runModal];
    completionHandler();
}

- (void)webView:(WKWebView*)webView
runJavaScriptConfirmPanelWithMessage:(NSString*)message
initiatedByFrame:(WKFrameInfo*)frame
completionHandler:(void (^)(BOOL result))completionHandler {
    Q_UNUSED(webView);
    Q_UNUSED(frame);
    NSAlert* alert = [[NSAlert alloc] init];
    alert.messageText = @"MS Teams";
    alert.informativeText = message ?: @"";
    [alert addButtonWithTitle:@"OK"];
    [alert addButtonWithTitle:@"Cancel"];
    const NSModalResponse resp = [alert runModal];
    completionHandler(resp == NSAlertFirstButtonReturn);
}

- (void)webView:(WKWebView*)webView
requestMediaCapturePermissionForOrigin:(WKSecurityOrigin*)origin
initiatedByFrame:(WKFrameInfo*)frame
type:(WKMediaCaptureType)type
decisionHandler:(void (^)(WKPermissionDecision decision))decisionHandler {
    Q_UNUSED(webView);
    Q_UNUSED(origin);
    Q_UNUSED(frame);
    Q_UNUSED(type);
    decisionHandler(WKPermissionDecisionPrompt);
}

- (void)webView:(WKWebView*)webView
didFailProvisionalNavigation:(WKNavigation*)navigation
      withError:(NSError*)error {
    Q_UNUSED(webView);
    Q_UNUSED(navigation);
    if (!owner || !error) return;
    if (error.code == NSURLErrorCancelled) return;
    owner->handleNativeLoadFailed(fromNSString(error.localizedDescription));
}

- (void)webView:(WKWebView*)webView
didFailNavigation:(WKNavigation*)navigation
      withError:(NSError*)error {
    Q_UNUSED(webView);
    Q_UNUSED(navigation);
    if (!owner || !error) return;
    if (error.code == NSURLErrorCancelled) return;
    owner->handleNativeLoadFailed(fromNSString(error.localizedDescription));
}

@end

namespace Zalos::Core::Platform {

namespace {

struct MacWebViewHolder {
    WKWebView* webView = nil;
    KoraWebViewDelegate* delegate = nil;
};

WKWebsiteDataStore* websiteDataStoreForProfile(const QString& profileId) {
    if (@available(macOS 14.0, *)) {
        return [WKWebsiteDataStore dataStoreForIdentifier:uuidForProfile(profileId)];
    }
    return [WKWebsiteDataStore defaultDataStore];
}

} // namespace

bool NativeWebViewItem::platformSupported() {
    return true;
}

void NativeWebViewItem::createNative() {
    if (m_native || !window()) return;

    NSView* parentView = (__bridge NSView*)reinterpret_cast<void*>(window()->winId());
    if (!parentView) return;

    @autoreleasepool {
        WKWebViewConfiguration* config = [[WKWebViewConfiguration alloc] init];
        config.websiteDataStore = websiteDataStoreForProfile(m_profileId);
        config.defaultWebpagePreferences.allowsContentJavaScript = YES;
        config.preferences.javaScriptCanOpenWindowsAutomatically = YES;
        config.mediaTypesRequiringUserActionForPlayback = WKAudiovisualMediaTypeNone;

        WKUserContentController* ucc = [[WKUserContentController alloc] init];
        WKUserScript* bridgeScript = [[WKUserScript alloc] initWithSource:koraBridgeUserScriptSource()
                                                            injectionTime:WKUserScriptInjectionTimeAtDocumentStart
                                                         forMainFrameOnly:YES];
        [ucc addUserScript:bridgeScript];

        KoraWebViewDelegate* delegate = [[KoraWebViewDelegate alloc] init];
        delegate->owner = this;
        [ucc addScriptMessageHandler:delegate name:@"koraBridge"];
        config.userContentController = ucc;

        WKWebView* webView = [[NozaNativeWebView alloc] initWithFrame:NSMakeRect(0, 0, 100, 100)
                                                        configuration:config];
        webView.navigationDelegate = delegate;
        webView.UIDelegate = delegate;
        webView.allowsBackForwardNavigationGestures = YES;
        if (!m_userAgent.isEmpty()) {
            webView.customUserAgent = toNSString(m_userAgent);
        } else {
            webView.customUserAgent =
                @"Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/605.1.15 "
                @"(KHTML, like Gecko) Version/18.3 Safari/605.1.15";
        }
        webView.hidden = YES;

        [delegate attachToWebView:webView];
        [parentView addSubview:webView];

        auto* holder = new MacWebViewHolder();
        holder->webView = webView;
        holder->delegate = delegate;
        m_native = holder;
    }
}

void NativeWebViewItem::destroyNative() {
    if (!m_native) return;
    auto* holder = static_cast<MacWebViewHolder*>(m_native);
    m_native = nullptr;

    @autoreleasepool {
        if (holder->delegate) {
            [holder->delegate detachFromWebView];
        }
        if (holder->webView) {
            [holder->webView stopLoading];
            [holder->webView removeFromSuperview];
        }
        holder->webView = nil;
        holder->delegate = nil;
    }
    delete holder;
}

void NativeWebViewItem::syncNativeGeometryAndVisibility() {
    if (!m_native) return;
    auto* holder = static_cast<MacWebViewHolder*>(m_native);
    if (!holder->webView) return;

    const bool show = effectivelyVisible();
    @autoreleasepool {
        if (!show) {
            if (!holder->webView.hidden) {
                holder->webView.hidden = YES;
            }
            return;
        }

        NSView* parentView = (__bridge NSView*)reinterpret_cast<void*>(window()->winId());
        if (!parentView) return;

        if (holder->webView.superview != parentView) {
            [holder->webView removeFromSuperview];
            [parentView addSubview:holder->webView];
        }

        const QPointF topLeft = mapToScene(QPointF(0.0, 0.0));
        const CGFloat x = static_cast<CGFloat>(topLeft.x());
        const CGFloat w = static_cast<CGFloat>(width());
        const CGFloat h = static_cast<CGFloat>(height());
        const CGFloat y = [parentView isFlipped]
            ? static_cast<CGFloat>(topLeft.y())
            : (parentView.bounds.size.height - static_cast<CGFloat>(topLeft.y()) - h);

        const NSRect targetFrame = NSMakeRect(x, y, w, h);
        if (!NSEqualRects(holder->webView.frame, targetFrame)) {
            holder->webView.frame = targetFrame;
        }
        if (holder->webView.hidden) {
            holder->webView.hidden = NO;
        }
    }
}

void NativeWebViewItem::loadNativeUrl(const QString& url) {
    if (!m_native || url.isEmpty()) return;
    auto* holder = static_cast<MacWebViewHolder*>(m_native);
    if (!holder->webView) return;

    @autoreleasepool {
        NSURL* nsUrl = [NSURL URLWithString:toNSString(url)];
        if (!nsUrl) return;
        NSURLRequest* request = [NSURLRequest requestWithURL:nsUrl];
        [holder->webView loadRequest:request];
    }
}

void NativeWebViewItem::reloadNative() {
    if (!m_native) return;
    auto* holder = static_cast<MacWebViewHolder*>(m_native);
    if (!holder->webView) return;
    @autoreleasepool {
        if (holder->webView.URL) {
            [holder->webView reload];
        } else if (!m_url.isEmpty()) {
            loadNativeUrl(m_url);
        }
    }
}

void NativeWebViewItem::goBackNative() {
    if (!m_native) return;
    auto* holder = static_cast<MacWebViewHolder*>(m_native);
    if (holder->webView && holder->webView.canGoBack) {
        @autoreleasepool {
            [holder->webView goBack];
        }
    }
}

void NativeWebViewItem::goForwardNative() {
    if (!m_native) return;
    auto* holder = static_cast<MacWebViewHolder*>(m_native);
    if (holder->webView && holder->webView.canGoForward) {
        @autoreleasepool {
            [holder->webView goForward];
        }
    }
}

void NativeWebViewItem::clearNativeSessionData() {
    QPointer<NativeWebViewItem> guard(this);
    const QString targetUrl = m_url;
    @autoreleasepool {
        WKWebsiteDataStore* store = websiteDataStoreForProfile(m_profileId);
        NSSet<NSString*>* allTypes = [WKWebsiteDataStore allWebsiteDataTypes];
        NSDate* epoch = [NSDate dateWithTimeIntervalSince1970:0];
        [store removeDataOfTypes:allTypes modifiedSince:epoch completionHandler:^{
            if (!guard) return;
            if (guard->m_native && !targetUrl.isEmpty()) {
                guard->loadNativeUrl(targetUrl);
            }
        }];
    }
}

void NativeWebViewItem::evalNativeJs(const QString& script) {
    if (!m_native || script.isEmpty()) return;
    auto* holder = static_cast<MacWebViewHolder*>(m_native);
    if (!holder->webView) return;
    @autoreleasepool {
        [holder->webView evaluateJavaScript:toNSString(script) completionHandler:nil];
    }
}

} // namespace Zalos::Core::Platform
