pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Effects
import QtQuick.Templates as T
import QtQuick.Layouts
import Zalos

T.ApplicationWindow {
    id: mainWindow
    visible: !ZaloClient.launchHidden
    width: 1200
    height: 720
    minimumWidth: Theme.dp(360)
    minimumHeight: Theme.dp(420)
    title: Accounts.title !== "" ? Accounts.title + " - Noza" : "Noza"
    color: ThemeManager.backgroundColor
    font.family: Theme.fontFamily

    readonly property bool isCompactMode: width < Theme.dp(720)
    readonly property bool isChatFocused: isCompactMode && PlatformManager.isZaloActive
                                          && ZaloClient.currentNavigationTab === "messages"
                                          && ZaloClient.currentConversationId !== ""
    property bool shortcutsHelpOpen: false
    property bool accountManagerOpen: false
    readonly property bool anyModalOpen: mainWindow.shortcutsHelpOpen
                                      || mainWindow.accountManagerOpen
                                      || ZaloClient.ui.showUserProfileModal
                                      || ZaloClient.ui.showMyDocsProfileModal
                                      || ZaloClient.pollDialogId > 0
                                      || ZaloClient.ui.showSettingsModal
                                      || ZaloClient.ui.showAddFriendModal
                                      || ZaloClient.ui.showCreateGroupModal
                                      || ZaloClient.ui.groupCallPickerId !== ""
                                      || ZaloClient.ui.labelMembersId > 0
                                      || ZaloClient.ui.showForwardModal
                                      || ZaloClient.ui.showCreatePollModal
                                      || ZaloClient.groupAdmin.manageOpen
                                      || ZaloClient.groupAdmin.joinOpen
                                      || ZaloClient.labels.manageOpen
                                      || ZaloClient.broadcast.isOpen
                                      || ZaloClient.ui.showBusinessToolsModal
                                      || ZaloClient.ui.showBankAccountsModal
                                      || ZaloClient.showSyncPrompt
                                      || ZaloClient.screenshot.previewOpen
                                      || PdfOpener.open
                                      || ScreenRecorder.chooserOpen
                                      || ScreenRecorder.reviewOpen
    readonly property bool teamsWebSelected: PlatformManager.activePlatform === "teams"
                                             && PlatformManager.teams.webMode
    readonly property bool webViewOccluded: mainWindow.anyModalOpen
                                            || commandPalette.open
                                            || ImageViewerState.open
                                            || PdfOpener.open
                                            || ZaloClient.appLock.locked
                                            || mcpApprovalDialog.visible
    onTeamsWebSelectedChanged: {
        if (mainWindow.teamsWebSelected && !PlatformManager.teams.webActive) {
            PlatformManager.teams.setWebActive(true);
        }
    }
    onAnyModalOpenChanged: if (mainWindow.anyModalOpen) UiWindow.dismissMenusRequested()
    Connections {
        target: ImageViewerState
        function onOpenChanged(): void {
            if (ImageViewerState.open) UiWindow.dismissMenusRequested();
        }
    }
    readonly property CallOverlay callOverlay: callOverlayLoader.item as CallOverlay
    readonly property real callBarInset: callOverlay && !callOverlay.minimized ? callOverlay.controlBarHeight : 0
    function paneHasFocus(pane: Item): bool {
        let item = mainWindow.activeFocusItem;
        while (item) {
            if (item === pane) return true;
            item = item.parent;
        }
        return false;
    }
    function hideForCapture(): void {
        if (mainWindow.visibility === Window.FullScreen
                || mainWindow.visibility === Window.Maximized
                || mainWindow.visibility === Window.Windowed) {
            mainWindow.preScreenshotVisibility = mainWindow.visibility;
        } else {
            mainWindow.preScreenshotVisibility = mainWindow.lastShownVisibility;
        }
        mainWindow.hide();
    }
    function restoreAfterCapture(): void {
        let target = mainWindow.preScreenshotVisibility;
        mainWindow.preScreenshotVisibility = Window.AutomaticVisibility;
        if (target === Window.AutomaticVisibility) {
            if (!mainWindow.visible
                    || mainWindow.visibility === Window.Hidden
                    || mainWindow.visibility === Window.Minimized) {
                target = mainWindow.lastShownVisibility;
            }
        }
        if (target === Window.FullScreen) {
            if (!mainWindow.visible || mainWindow.visibility !== Window.FullScreen)
                mainWindow.showFullScreen();
        } else if (target === Window.Maximized) {
            if (!mainWindow.visible || mainWindow.visibility !== Window.Maximized)
                mainWindow.showMaximized();
        } else if (target !== Window.AutomaticVisibility) {
            if (!mainWindow.visible || mainWindow.visibility !== Window.Windowed)
                mainWindow.showNormal();
        }
        mainWindow.raise();
        mainWindow.requestActivate();
    }
    function cyclePane(): void {
        const chat = chatAreaLoader.item as ChatArea;
        if (!chat) return;
        if (mainWindow.paneHasFocus(chatAreaLoader)) sidebar.focusConversationList();
        else chat.focusComposer();
    }
    function closeTopModal(): void {
        if (ZaloClient.screenshot.previewOpen) ZaloClient.screenshot.closePreview();
        else if (ScreenRecorder.chooserOpen) ScreenRecorder.cancel();
        else if (ScreenRecorder.reviewOpen) ScreenRecorder.discard();
        else if (ZaloClient.showSyncPrompt) ZaloClient.dismissSyncPrompt(false);
        else if (mainWindow.shortcutsHelpOpen) mainWindow.shortcutsHelpOpen = false;
        else if (mainWindow.accountManagerOpen) mainWindow.accountManagerOpen = false;
        else if (ZaloClient.ui.showUserProfileModal) {
            if (!(profileOverlay.item && (profileOverlay.item as UserProfileModal).cancelEditing())) ZaloClient.closeUserProfile();
        }
        else if (ZaloClient.ui.showMyDocsProfileModal) ZaloClient.ui.showMyDocsProfileModal = false;
        else if (ZaloClient.pollDialogId > 0) {
            if (pollOverlay.item) (pollOverlay.item as PollVoteDialog).requestClose();
            else ZaloClient.closePollDialog();
        }
        else if (ZaloClient.ui.labelMembersId > 0) ZaloClient.ui.closeLabelMembers();
        else if (ZaloClient.ui.showBankAccountsModal) ZaloClient.ui.closeBankAccounts();
        else if (ZaloClient.ui.showBusinessToolsModal) ZaloClient.ui.closeBusinessTools();
        else if (ZaloClient.labels.manageOpen) ZaloClient.labels.manageOpen = false;
        else if (ZaloClient.broadcast.isOpen) ZaloClient.broadcast.close();
        else if (ZaloClient.groupAdmin.joinOpen) ZaloClient.groupAdmin.closeJoin();
        else if (ZaloClient.groupAdmin.manageOpen) ZaloClient.groupAdmin.closeManage();
        else if (ZaloClient.ui.groupCallPickerId !== "") ZaloClient.ui.closeGroupCallPicker();
        else if (ZaloClient.ui.showCreatePollModal) ZaloClient.ui.closeCreatePollModal();
        else if (ZaloClient.ui.showForwardModal) ZaloClient.ui.closeForwardModal();
        else if (ZaloClient.ui.showCreateGroupModal) ZaloClient.ui.closeCreateGroup();
        else if (ZaloClient.ui.showAddFriendModal) ZaloClient.ui.closeAddFriend();
        else if (ZaloClient.ui.showSettingsModal) ZaloClient.ui.closeSettings();
    }
    function handleGlobalEscape(): void {
        if (mcpApprovalDialog.visible) {
            McpServer.rejectPending(McpServer.pendingRequestId);
        } else if (commandPalette.open) {
            commandPalette.dismiss();
        } else if (ImageViewerState.open) {
            if (imageViewerOverlay.item) (imageViewerOverlay.item as ImageViewer).handleEscape();
            else ImageViewerState.close();
        } else if (PdfOpener.open) {
            if (pdfViewerOverlay.item) (pdfViewerOverlay.item as PdfViewer).handleEscape();
            else PdfOpener.close();
        } else {
            mainWindow.closeTopModal();
        }
    }
    readonly property bool wheelZoomSuppressed: ImageViewerState.open || PdfOpener.open || ZaloClient.appLock.locked || ZaloClient.screenshot.previewOpen
    function showScaleNotice(pct: int): void {
        noticeText.text = I18n.t("Tỉ lệ giao diện: %1%", "Interface scale: %1%").arg(pct);
        noticeBox.visible = true;
        noticeTimer.interval = 1400;
        noticeTimer.restart();
    }
    function applyZoomStep(delta: int): void {
        if (mainWindow.wheelZoomSuppressed) return;
        const pct = delta === 0 ? ZaloClient.resetInterfaceScale() : ZaloClient.stepInterfaceScale(delta);
        mainWindow.showScaleNotice(pct);
    }
    readonly property bool inActiveCall: !!(ZaloClient.calls.phase !== "" && ZaloClient.calls.phase !== "ended")
    property bool forceQuit: false
    property int preHideVisibility: Window.AutomaticVisibility
    property int preScreenshotVisibility: Window.AutomaticVisibility
    property int lastShownVisibility: Window.Windowed
    property var startupGeometry: null
    property bool geometryRestored: false

    flags: ZaloClient.customWindowFrameActive ? (Qt.Window | Qt.FramelessWindowHint) : Qt.Window

    header: WindowTitleBar {
        window: mainWindow
        visible: ZaloClient.customWindowFrameActive && mainWindow.visibility !== Window.FullScreen
        height: visible ? implicitHeight : 0
    }

    WindowResizeFrame {
        parent: T.Overlay.overlay
        window: mainWindow
        visible: ZaloClient.customWindowFrameActive
    }

    Binding {
        target: UiWindow
        property: "anyModalOpen"
        value: mainWindow.anyModalOpen || commandPalette.open || mcpApprovalDialog.visible
    }
    Binding {
        target: UiWindow
        property: "isChatFocused"
        value: mainWindow.isChatFocused
    }

    Component.onCompleted: {
        UiWindow.window = mainWindow
        ZaloClient.screenshot.registerWindow(mainWindow)
        I18n.setLanguage(ZaloClient.appLanguage)
        mainWindow.startupGeometry = ZaloClient.windowGeometry()
        if (VariantRoles.roleNumber(mainWindow.startupGeometry, "width") >= mainWindow.minimumWidth)
            mainWindow.width = Math.round(VariantRoles.roleNumber(mainWindow.startupGeometry, "width"))
        if (VariantRoles.roleNumber(mainWindow.startupGeometry, "height") >= mainWindow.minimumHeight)
            mainWindow.height = Math.round(VariantRoles.roleNumber(mainWindow.startupGeometry, "height"))
        if (VariantRoles.roleBool(mainWindow.startupGeometry, "hasPosition")) {
            mainWindow.x = Math.round(VariantRoles.roleNumber(mainWindow.startupGeometry, "x"))
            mainWindow.y = Math.round(VariantRoles.roleNumber(mainWindow.startupGeometry, "y"))
        }
        if (VariantRoles.roleBool(mainWindow.startupGeometry, "maximized"))
            mainWindow.visibility = Window.Maximized
        mainWindow.startupGeometry = null
        mainWindow.geometryRestored = true
        ZaloClient.notifyWindowVisibility(mainWindow.visible && mainWindow.visibility !== Window.Hidden)
        mainWindow.ensureLoginWindowHeight()
    }

    function ensureLoginWindowHeight(): void {
        if (!loginLoader.active || !loginLoader.item) return;
        if (mainWindow.visibility !== Window.Windowed && mainWindow.visibility !== Window.AutomaticVisibility) return;
        var needed = (loginLoader.item as LoginView).requiredContentHeight || 0;
        var avail = Screen.desktopAvailableHeight > 0 ? Screen.desktopAvailableHeight - 40 : needed;
        var target = Math.min(needed, avail);
        if (target > mainWindow.height) {
            mainWindow.height = target;
        }
    }

    function recordGeometry(): void {
        if (!mainWindow.geometryRestored) return;
        if (mainWindow.visibility === Window.Maximized) {
            ZaloClient.saveWindowGeometry(mainWindow.x, mainWindow.y, mainWindow.width, mainWindow.height, true)
        } else if (mainWindow.visibility === Window.Windowed || mainWindow.visibility === Window.AutomaticVisibility) {
            ZaloClient.saveWindowGeometry(mainWindow.x, mainWindow.y, mainWindow.width, mainWindow.height, false)
        }
    }

    onXChanged: geomSaveTimer.restart()
    onYChanged: geomSaveTimer.restart()
    onWidthChanged: geomSaveTimer.restart()
    onHeightChanged: geomSaveTimer.restart()
    onVisibilityChanged: {
        recordGeometry()
        const shown = mainWindow.visibility
        if (shown === Window.Windowed || shown === Window.Maximized || shown === Window.FullScreen)
            lastShownVisibility = shown
        ZaloClient.notifyWindowVisibility(mainWindow.visible && mainWindow.visibility !== Window.Hidden)
    }
    onVisibleChanged: {
        ZaloClient.notifyWindowVisibility(mainWindow.visible && mainWindow.visibility !== Window.Hidden)
    }

    Timer {
        id: geomSaveTimer
        interval: 400
        repeat: false
        onTriggered: mainWindow.recordGeometry()
    }

    Connections {
        target: ZaloClient
        function onAppLanguageChanged(): void {
            if (I18n.currentLanguage !== ZaloClient.appLanguage) I18n.setLanguage(ZaloClient.appLanguage);
        }
        function onRequestHideForScreenshot(): void { mainWindow.hideForCapture(); }
        function onHideWindowRequested(): void {
            mainWindow.minimizeOrHideForCall();
        }
        function onRequestRestoreAfterScreenshot(): void { mainWindow.restoreAfterCapture(); }
    }
    Connections {
        target: ScreenRecorder
        function onHideWindowRequested(): void { mainWindow.hideForCapture(); }
        function onRestoreWindowRequested(): void { mainWindow.restoreAfterCapture(); }
    }
    Connections {
        target: I18n
        function onLanguageChanged(lang: string): void {
            if (ZaloClient.appLanguage !== lang) ZaloClient.setAppLanguage(lang);
        }
    }

    function hideToTray(): void {
        mainWindow.recordGeometry();
        if (mainWindow.visibility === Window.Maximized || mainWindow.visibility === Window.FullScreen) {
            mainWindow.preHideVisibility = mainWindow.visibility;
        } else {
            mainWindow.preHideVisibility = Window.AutomaticVisibility;
        }
        mainWindow.hide();
    }

    function minimizeOrHideForCall(): void {
        if (ZaloClient.trayAvailable) {
            mainWindow.hideToTray();
        } else {
            mainWindow.recordGeometry();
            if (callOverlay) callOverlay.minimized = true;
            mainWindow.showMinimized();
        }
    }

    function toggleVisibility(): void {
        if (mainWindow.visible && mainWindow.visibility !== Window.Minimized) {
            mainWindow.hideToTray();
        } else {
            mainWindow.showAndActivate();
        }
    }

    onClosing: function(close: CloseEvent) {
        if (mainWindow.forceQuit) return;
        mainWindow.recordGeometry();
        if (Accounts.several && !ZaloClient.isLoggedIn && !ZaloClient.isLoggingIn && !mainWindow.inActiveCall) return;
        if (mainWindow.inActiveCall) {
            close.accepted = false;
            mainWindow.minimizeOrHideForCall();
        } else if (ZaloClient.closeToTray && ZaloClient.trayAvailable) {
            close.accepted = false;
            mainWindow.hideToTray();
        }
    }

    function showAndActivate(): void {
        if (!mainWindow.visible && mainWindow.preHideVisibility === Window.FullScreen) {
            mainWindow.showFullScreen();
        } else if (!mainWindow.visible && mainWindow.preHideVisibility === Window.Maximized) {
            mainWindow.showMaximized();
        } else if (mainWindow.visibility === Window.Minimized) {
            if (mainWindow.lastShownVisibility === Window.FullScreen)
                mainWindow.showFullScreen();
            else if (mainWindow.lastShownVisibility === Window.Maximized)
                mainWindow.showMaximized();
            else
                mainWindow.showNormal();
        } else if (!mainWindow.visible) {
            mainWindow.show();
        }
        mainWindow.preHideVisibility = Window.AutomaticVisibility;
        mainWindow.raise();
        mainWindow.requestActivate();
    }

    Rectangle {
        id: startupSplash
        anchors.fill: parent
        color: ThemeManager.backgroundColor
        visible: ZaloClient.isRestoringSession && !ZaloClient.isLoggedIn && !ZaloClient.isOfflineMode
        z: 999

        ColumnLayout {
            anchors.centerIn: parent
            spacing: 16

            Image {
                Layout.alignment: Qt.AlignHCenter
                source: "qrc:/Zalos/assets/icons/noza.svg"
                sourceSize.width: Math.ceil(80 * Screen.devicePixelRatio)
                sourceSize.height: Math.ceil(80 * Screen.devicePixelRatio)
                width: 80
                height: 80
                smooth: true

                SequentialAnimation on scale {
                    running: startupSplash.visible && mainWindow.visible && mainWindow.visibility !== Window.Minimized
                    loops: Animation.Infinite
                    PropertyAnimation { to: 1.05; duration: 800; easing.type: Easing.InOutQuad }
                    PropertyAnimation { to: 1.0; duration: 800; easing.type: Easing.InOutQuad }
                }
            }

            ZWordmark {
                Layout.alignment: Qt.AlignHCenter
            }

            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                spacing: 8

                Row {
                    spacing: 4
                    Repeater {
                        model: 3
                        Rectangle {
                            id: splashDot
                            required property int index
                            width: 6
                            height: 6
                            radius: 3
                            color: Theme.zaloBlue
                            SequentialAnimation on y {
                                running: startupSplash.visible && mainWindow.visible && mainWindow.visibility !== Window.Minimized
                                loops: Animation.Infinite
                                PauseAnimation { duration: splashDot.index * 140 }
                                PropertyAnimation { to: -5; duration: 280; easing.type: Easing.OutQuad }
                                PropertyAnimation { to: 0; duration: 280; easing.type: Easing.InQuad }
                                PauseAnimation { duration: (2 - splashDot.index) * 140 }
                            }
                        }
                    }
                }

                ZText {
                    text: ZaloClient.loginStatusMessage !== "" ? ZaloClient.loginStatusMessage
                                                                 : I18n.t("Đang kết nối tới máy chủ...", "Connecting to server...")
                    color: ThemeManager.secondaryTextColor
                }
            }

            ZText {
                Layout.alignment: Qt.AlignHCenter
                visible: ZaloClient.hasLoginError
                text: I18n.t("Đăng nhập bằng tài khoản khác", "Sign in with another account")
                font.underline: switchAccountMouse.containsMouse
                color: Theme.zaloBlue
                MouseArea {
                    id: switchAccountMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: ZaloClient.logout()
                }
            }
        }
    }

    Loader {
        active: !RiskNotice.accepted && !ZaloClient.isLoggedIn && !ZaloClient.isOfflineMode
        anchors.fill: parent
        source: active ? Qt.resolvedUrl("auth/RiskNoticeView.qml") : ""
    }

    Loader {
        id: loginLoader
        active: RiskNotice.accepted && !ZaloClient.isLoggedIn && !ZaloClient.isRestoringSession && !ZaloClient.isOfflineMode
        anchors.fill: parent
        source: active ? Qt.resolvedUrl("auth/LoginView.qml") : ""
        onLoaded: mainWindow.ensureLoginWindowHeight()
    }

    RowLayout {
        id: mainWorkspace
        visible: ZaloClient.isLoggedIn || ZaloClient.isOfflineMode
        anchors.fill: parent
        spacing: 0
        property real modalBackdropBlur: mainWindow.anyModalOpen ? 0.30 : 0.0
        Behavior on modalBackdropBlur {
            enabled: !Theme.reducedMotion
            NumberAnimation { duration: Theme.animNormal; easing.type: Easing.OutCubic }
        }
        layer.enabled: modalBackdropBlur > 0.005
        layer.smooth: true
        layer.effect: MultiEffect {
            blurEnabled: true
            blurMax: 16
            blur: mainWorkspace.modalBackdropBlur
            autoPaddingEnabled: false
        }

        NavigationRail {
            id: navigationRail
            objectName: "navigationRail"
            portraitWindow: mainWindow.height > mainWindow.width
            onShortcutsRequested: mainWindow.shortcutsHelpOpen = true
            onAccountsRequested: mainWindow.accountManagerOpen = true
            onLogoutRequested: {
                clearMediaOnLogoutCheck.checked = false;
                logoutConfirmDialog.open();
            }
            visible: !mainWindow.isChatFocused
            Layout.preferredWidth: mainWindow.isCompactMode ? Theme.dp(52) : Theme.railWidth
            z: 10
            Layout.minimumWidth: mainWindow.isCompactMode ? Theme.dp(52) : Theme.railWidth
            Layout.maximumWidth: mainWindow.isCompactMode ? Theme.dp(52) : Theme.railWidth
            Layout.fillHeight: true
        }

        RowLayout {
            visible: PlatformManager.isZaloActive && ZaloClient.currentNavigationTab === "messages"
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            Sidebar {
                id: sidebar
                visible: !mainWindow.isCompactMode || ZaloClient.currentConversationId === ""
                onFocusChatRequested: if (chatAreaLoader.item) (chatAreaLoader.item as ChatArea).focusComposer()
                Layout.preferredWidth: mainWindow.isCompactMode
                                       ? -1
                                       : Theme.sidebarWidthIn(mainWindow.width)
                Layout.fillWidth: mainWindow.isCompactMode
                Layout.minimumWidth: mainWindow.isCompactMode ? Theme.dp(200) : Theme.dp(260)
                Layout.maximumWidth: mainWindow.isCompactMode ? -1 : Theme.sidebarMaxWidth
                Layout.fillHeight: true
            }

            Loader {
                active: !mainWindow.isCompactMode && ZaloClient.currentConversationId === ""
                visible: active
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumWidth: Theme.dp(260)
                source: active ? Qt.resolvedUrl("auth/WelcomeArea.qml") : ""
            }

            Loader {
                id: chatAreaLoader
                active: ZaloClient.currentConversationId !== ""
                visible: active
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumWidth: Theme.dp(260)
                source: active ? Qt.resolvedUrl("chat/ChatArea.qml") : ""
            }
            Connections {
                target: chatAreaLoader.item as ChatArea
                ignoreUnknownSignals: true
                function onFocusSidebarRequested(): void { sidebar.focusConversationList(); }
            }
        }

        Loader {
            active: PlatformManager.isZaloActive && ZaloClient.currentNavigationTab === "contacts"
            visible: active
            Layout.fillWidth: true
            Layout.fillHeight: true
            source: active ? Qt.resolvedUrl("sidebar/ContactsView.qml") : ""
        }

        Loader {
            active: PlatformManager.isZaloActive && ZaloClient.currentNavigationTab === "kiki"
            visible: active
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumWidth: 0
            source: active ? Qt.resolvedUrl("modals/KikiView.qml") : ""
        }

        Loader {
            active: !PlatformManager.isZaloActive && !mainWindow.teamsWebSelected
            visible: active
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumWidth: 0
            source: active ? Qt.resolvedUrl("platforms/PlatformWorkspace.qml") : ""
        }

        Loader {
            id: teamsWebLoader
            active: PlatformManager.teams.enabled && PlatformManager.teams.webMode
                    && (PlatformManager.teams.webActive || mainWindow.teamsWebSelected)
            visible: active && mainWindow.teamsWebSelected
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumWidth: 0
            source: active ? Qt.resolvedUrl("platforms/TeamsWebWorkspace.qml") : ""
        }
        Binding {
            target: teamsWebLoader.item
            property: "occluded"
            value: mainWindow.webViewOccluded
            when: teamsWebLoader.item !== null
        }
    }

    readonly property bool shortcutsLive: PlatformManager.isZaloActive
                                       && (ZaloClient.isLoggedIn || ZaloClient.isOfflineMode)
                                       && !ZaloClient.appLock.locked
                                       && !mainWindow.anyModalOpen

    Shortcut {
        sequence: "Ctrl+K"
        enabled: !ZaloClient.appLock.locked
        onActivated: commandPalette.open ? commandPalette.dismiss() : commandPalette.show()
    }
    Shortcut {
        sequence: StandardKey.Preferences
        enabled: !ZaloClient.appLock.locked
        onActivated: ZaloClient.openSettings("general")
    }
    Shortcut {
        sequence: "Esc"
        enabled: !ZaloClient.appLock.locked
                 && !(ZaloClient.calls.screenPickerOpen && ZaloClient.calls.phase === "connected")
                 && !ZaloClient.screenshot.previewOpen
                 && (mcpApprovalDialog.visible
                     || commandPalette.open
                     || ImageViewerState.open
                     || PdfOpener.open
                     || mainWindow.anyModalOpen)
        onActivated: mainWindow.handleGlobalEscape()
    }

    Shortcut {
        sequences: ZaloClient.shortcuts.keySequences("privacy.antiPeeking")
        enabled: mainWindow.shortcutsLive
        onActivated: ZaloClient.setAntiPeeking(!ZaloClient.antiPeeking)
    }
    Shortcut {
        sequences: ZaloClient.shortcuts.keySequences("chat.next")
        enabled: mainWindow.shortcutsLive
        onActivated: ZaloClient.selectAdjacentConversation(1)
    }
    Shortcut {
        sequences: ZaloClient.shortcuts.keySequences("chat.previous")
        enabled: mainWindow.shortcutsLive
        onActivated: ZaloClient.selectAdjacentConversation(-1)
    }
    Shortcut {
        sequences: ZaloClient.shortcuts.keySequences("chat.nextPane")
        enabled: mainWindow.shortcutsLive && chatAreaLoader.active
        onActivated: mainWindow.cyclePane()
    }
    Shortcut {
        sequences: ZaloClient.shortcuts.keySequences("chat.previousPane")
        enabled: mainWindow.shortcutsLive && chatAreaLoader.active
        onActivated: mainWindow.cyclePane()
    }
    Repeater {
        model: 5
        delegate: Item {
            id: pinnedShortcut
            required property int index
            Shortcut {
                sequences: ZaloClient.shortcuts.keySequences("chat.pinned" + (pinnedShortcut.index + 1))
                enabled: mainWindow.shortcutsLive
                onActivated: ZaloClient.openPinnedConversation(pinnedShortcut.index + 1)
            }
        }
    }
    Shortcut {
        sequences: ZaloClient.shortcuts.keySequences("composer.voice")
        enabled: mainWindow.shortcutsLive && ZaloClient.currentConversationId !== ""
        onActivated: {
            if (ZaloClient.voiceRecorder.recording) ZaloClient.voiceRecorder.stop();
            else ZaloClient.voiceRecorder.start();
        }
    }
    Shortcut {
        sequences: ZaloClient.shortcuts.keySequences("app.lock")
        enabled: ZaloClient.appLock.hasPasscode && !ZaloClient.appLock.locked
        onActivated: ZaloClient.appLock.lock()
    }
    Shortcut {
        sequences: ZaloClient.shortcuts.keySequences("app.hide")
        onActivated: {
            if (ZaloClient.trayAvailable) mainWindow.hideToTray();
            else mainWindow.showMinimized();
        }
    }
    Shortcut {
        sequences: ZaloClient.shortcuts.keySequences("app.screenshot")
        enabled: mainWindow.shortcutsLive
        onActivated: ZaloClient.requestScreenshot(false)
    }
    Shortcut {
        sequences: ZaloClient.shortcuts.keySequences("app.screenshotWindow")
        enabled: mainWindow.shortcutsLive
        onActivated: ZaloClient.screenshot.captureZalosWindow()
    }
    Shortcut {
        sequences: ZaloClient.shortcuts.keySequences("app.shortcuts")
        enabled: !ZaloClient.appLock.locked && (mainWindow.shortcutsLive || mainWindow.shortcutsHelpOpen)
        onActivated: mainWindow.shortcutsHelpOpen = !mainWindow.shortcutsHelpOpen
    }
    Shortcut {
        sequences: ZaloClient.shortcuts.keySequences("app.quit")
        onActivated: {
            Accounts.setOpen(false);
            mainWindow.forceQuit = true;
            Qt.quit();
        }
    }
    Shortcut {
        sequences: ZaloClient.shortcuts.keySequences("app.zoomIn")
        enabled: !mainWindow.wheelZoomSuppressed
        onActivated: mainWindow.applyZoomStep(1)
    }
    Shortcut {
        sequences: ZaloClient.shortcuts.keySequences("app.zoomOut")
        enabled: !mainWindow.wheelZoomSuppressed
        onActivated: mainWindow.applyZoomStep(-1)
    }
    Shortcut {
        sequences: ZaloClient.shortcuts.keySequences("app.zoomReset")
        enabled: !mainWindow.wheelZoomSuppressed
        onActivated: mainWindow.applyZoomStep(0)
    }

    Connections {
        target: ZaloClient
        function onNotice(message: string): void {
            noticeText.text = message;
            noticeBox.visible = true;
            noticeTimer.interval = 4000;
            noticeTimer.restart();
        }
        function onInterfaceZoomRequested(delta: int): void {
            mainWindow.applyZoomStep(delta);
        }
        function onFriendRequestArrived(uid: string, name: string, avatar: string, message: string): void {
            friendToast.senderName = name;
            friendToast.requestMessage = message;
            friendToast.visible = true;
            friendToastTimer.restart();
        }
    }

    Rectangle {
        id: friendToast
        objectName: "friendRequestToast"
        property string senderName: ""
        property string requestMessage: ""
        visible: false
        z: 2502
        anchors.right: mainWindow.contentItem.right
        anchors.rightMargin: Theme.dp(16)
        anchors.top: mainWindow.contentItem.top
        anchors.topMargin: Theme.dp(16)
        width: Math.min(mainWindow.contentItem.width - Theme.dp(32), Theme.dp(360))
        height: friendToastRow.implicitHeight + Theme.dp(18)
        radius: Theme.radiusMedium
        color: ThemeManager.surfaceColor
        border.color: Theme.zaloBlue
        border.width: 1

        RowLayout {
            id: friendToastRow
            anchors.fill: parent
            anchors.leftMargin: Theme.dp(12)
            anchors.rightMargin: Theme.dp(10)
            spacing: Theme.dp(10)

            ZIcon {
                name: "user_add"
                size: 20
                color: Theme.zaloBlueTonalText
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.dp(2)
                ZText {
                    Layout.fillWidth: true
                    text: friendToast.senderName !== ""
                          ? I18n.t("%1 đã gửi lời mời kết bạn", "%1 sent you a friend request").arg(friendToast.senderName)
                          : I18n.t("Có lời mời kết bạn mới", "New friend request")
                    font.pixelSize: Theme.fontSmall
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }
                ZText {
                    visible: friendToast.requestMessage !== ""
                    Layout.fillWidth: true
                    text: friendToast.requestMessage
                    font.pixelSize: Theme.fontCaption
                    color: ThemeManager.secondaryTextColor
                    elide: Text.ElideRight
                }
            }
            ZButton {
                objectName: "friendToastViewButton"
                variant: "tonal"
                text: I18n.t("Xem", "View")
                onClicked: {
                    friendToast.visible = false;
                    friendToastTimer.stop();
                    ZaloClient.openFriendRequests();
                }
            }
            ZIconButton {
                iconName: "close"
                width: Theme.dp(24)
                height: Theme.dp(24)
                iconSize: 14
                tooltip: I18n.t("Đóng", "Close")
                onClicked: {
                    friendToast.visible = false;
                    friendToastTimer.stop();
                }
            }
        }
        Timer {
            id: friendToastTimer
            interval: 6000
            onTriggered: friendToast.visible = false
        }
    }

    ZSurface {
        id: undoDeleteBar
        objectName: "undoDeleteBar"
        visible: ZaloClient.pendingDeleteConversation !== ""
        z: 2501
        anchors.horizontalCenter: mainWindow.contentItem.horizontalCenter
        anchors.bottom: mainWindow.contentItem.bottom
        anchors.bottomMargin: Theme.dp(24) + mainWindow.callBarInset + (noticeBox.visible ? noticeBox.height + Theme.dp(8) : 0)
        width: Math.min(mainWindow.contentItem.width - Theme.dp(32), undoRow.implicitWidth + Theme.dp(24))
        height: Theme.dp(44)
        radius: Theme.corner(8)

        RowLayout {
            id: undoRow
            anchors.fill: parent
            anchors.leftMargin: Theme.dp(16)
            anchors.rightMargin: Theme.dp(8)
            spacing: Theme.dp(12)
            ZText {
                Layout.fillWidth: true
                text: ZaloClient.pendingDeleteCount > 1
                      ? I18n.t("Đã xóa %1 hội thoại", "%1 conversations deleted").arg(ZaloClient.pendingDeleteCount)
                      : I18n.t("Đã xóa hội thoại", "Conversation deleted")
                elide: Text.ElideRight
            }
            ZButton {
                objectName: "undoDeleteButton"
                variant: "tonal"
                text: I18n.t("Hoàn tác", "Undo")
                onClicked: ZaloClient.undoDeleteConversation()
            }
        }
    }

    ZSurface {
        id: undoRecallBar
        objectName: "undoRecallBar"
        visible: ZaloClient.pendingRecallMessage !== ""
        property int secondsLeft: 3
        Timer {
            interval: 1000
            repeat: true
            running: undoRecallBar.visible && undoRecallBar.secondsLeft > 1
            onTriggered: undoRecallBar.secondsLeft = undoRecallBar.secondsLeft - 1
        }
        Connections {
            target: ZaloClient
            function onPendingRecallChanged(): void { undoRecallBar.secondsLeft = 3; }
        }
        z: 2501
        anchors.horizontalCenter: mainWindow.contentItem.horizontalCenter
        anchors.bottom: mainWindow.contentItem.bottom
        anchors.bottomMargin: Theme.dp(24) + mainWindow.callBarInset
                              + (undoDeleteBar.visible ? undoDeleteBar.height + Theme.dp(8) : 0)
                              + (noticeBox.visible ? noticeBox.height + Theme.dp(8) : 0)
        width: Math.min(mainWindow.contentItem.width - Theme.dp(32), undoRecallRow.implicitWidth + Theme.dp(24))
        height: Theme.dp(44)
        radius: Theme.corner(8)

        RowLayout {
            id: undoRecallRow
            anchors.fill: parent
            anchors.leftMargin: Theme.dp(16)
            anchors.rightMargin: Theme.dp(8)
            spacing: Theme.dp(12)
            ZText {
                Layout.fillWidth: true
                text: I18n.t("Tin nhắn sẽ được thu hồi sau %1 giây", "Message will be recalled in %1 s").arg(undoRecallBar.secondsLeft)
                elide: Text.ElideRight
            }
            ZButton {
                objectName: "undoRecallButton"
                variant: "tonal"
                text: I18n.t("Hoàn tác", "Undo")
                onClicked: ZaloClient.undoRecallMessage()
            }
        }
    }

    ZSurface {
        id: noticeBox
        objectName: "noticeBox"
        visible: false
        z: 2500
        anchors.horizontalCenter: mainWindow.contentItem.horizontalCenter
        anchors.bottom: mainWindow.contentItem.bottom
        anchors.bottomMargin: Theme.dp(24) + mainWindow.callBarInset
        width: Math.min(mainWindow.contentItem.width - Theme.dp(32), noticeText.implicitWidth + Theme.dp(32))
        height: noticeText.implicitHeight + Theme.dp(20)
        radius: Theme.corner(8)

        ZText {
            id: noticeText
            objectName: "noticeText"
            anchors.centerIn: parent
            width: Math.min(implicitWidth, noticeBox.width - Theme.dp(32))
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
            font.pixelSize: Theme.fontSmall
        }
        Timer {
            id: noticeTimer
            interval: 4000
            onTriggered: noticeBox.visible = false
        }
    }

    SettingsCloudBackupHost {}

    component LazyOverlay: Loader {
        anchors.fill: parent
        z: 900
    }
    LazyOverlay { active: ZaloClient.ui.showSettingsModal; source: active ? Qt.resolvedUrl("settings/SettingsModal.qml") : "" }
    LazyOverlay { id: profileOverlay; z: 920; active: ZaloClient.ui.showUserProfileModal; source: active ? Qt.resolvedUrl("modals/UserProfileModal.qml") : "" }
    LazyOverlay { id: myDocsProfileOverlay; z: 920; active: ZaloClient.ui.showMyDocsProfileModal; source: active ? Qt.resolvedUrl("modals/MyDocsProfileModal.qml") : "" }
    LazyOverlay { active: ZaloClient.ui.showAddFriendModal; source: active ? Qt.resolvedUrl("modals/AddFriendModal.qml") : "" }
    LazyOverlay { active: ZaloClient.ui.showCreateGroupModal; source: active ? Qt.resolvedUrl("modals/CreateGroupModal.qml") : "" }
    LazyOverlay { z: 905; active: ZaloClient.ui.labelMembersId > 0; source: active ? Qt.resolvedUrl("modals/LabelMembersModal.qml") : "" }
    LazyOverlay { active: ZaloClient.ui.showForwardModal; source: active ? Qt.resolvedUrl("modals/ForwardMessageModal.qml") : "" }
    LazyOverlay { active: ZaloClient.broadcast.isOpen; source: active ? Qt.resolvedUrl("modals/BroadcastModal.qml") : "" }
    LazyOverlay { active: ZaloClient.ui.showCreatePollModal; source: active ? Qt.resolvedUrl("modals/CreatePollModal.qml") : "" }
    LazyOverlay { active: ZaloClient.ui.groupCallPickerId !== ""; source: active ? Qt.resolvedUrl("modals/GroupCallPickerModal.qml") : "" }
    LazyOverlay { id: pollOverlay; z: 905; active: ZaloClient.pollDialogId > 0; source: active ? Qt.resolvedUrl("modals/PollVoteDialog.qml") : "" }
    LazyOverlay { active: ZaloClient.groupAdmin.manageOpen; source: active ? Qt.resolvedUrl("modals/GroupManageModal.qml") : "" }
    LazyOverlay { active: ZaloClient.groupAdmin.joinOpen; source: active ? Qt.resolvedUrl("modals/GroupJoinModal.qml") : "" }
    LazyOverlay { active: ZaloClient.labels.manageOpen; source: active ? Qt.resolvedUrl("modals/LabelManageModal.qml") : "" }
    LazyOverlay { active: ZaloClient.ui.showBusinessToolsModal; source: active ? Qt.resolvedUrl("modals/BusinessToolsModal.qml") : "" }
    LazyOverlay { active: ZaloClient.ui.showBankAccountsModal; source: active ? Qt.resolvedUrl("modals/BankAccountsModal.qml") : "" }
    LazyOverlay {
        id: accountManagerLoader
        active: mainWindow.accountManagerOpen
        source: active ? Qt.resolvedUrl("accounts/AccountManager.qml") : ""
    }
    Connections {
        target: accountManagerLoader.item
        ignoreUnknownSignals: true
        function onCloseRequested(): void { mainWindow.accountManagerOpen = false; }
    }
    LazyOverlay {
        id: shortcutsHelpLoader
        z: 930
        active: mainWindow.shortcutsHelpOpen
        source: active ? Qt.resolvedUrl("settings/ShortcutsDialog.qml") : ""
    }
    Connections {
        target: UiWindow
        function onShortcutsRequested(): void { mainWindow.shortcutsHelpOpen = true; }
    }
    Connections {
        target: shortcutsHelpLoader.item
        ignoreUnknownSignals: true
        function onCloseRequested(): void { mainWindow.shortcutsHelpOpen = false; }
    }

    Loader {
        id: appLinkPopupLoader
        active: false
        source: Qt.resolvedUrl("modals/AppLinkPopup.qml")
    }
    Connections {
        target: appLinkPopupLoader.item
        ignoreUnknownSignals: true
        function onClosed(): void { appLinkPopupLoader.active = false; }
    }
    Loader {
        id: hiddenPinPopupLoader
        active: false
        source: Qt.resolvedUrl("chat/HiddenPinPopup.qml")
    }
    Connections {
        target: hiddenPinPopupLoader.item
        ignoreUnknownSignals: true
        function onClosed(): void { hiddenPinPopupLoader.active = false; }
    }
    Connections {
        target: ZaloClient
        function onAppOnlyLinkRequested(url: string, title: string, thumb: string): void {
            appLinkPopupLoader.active = true;
            (appLinkPopupLoader.item as AppLinkPopup).show(url, title, thumb);
        }
        function onHiddenFlowRequested(flow: string, convId: string, convName: string, bypass: bool): void {
            hiddenPinPopupLoader.active = true;
            (hiddenPinPopupLoader.item as HiddenPinPopup).start(flow, convId, convName, bypass);
        }
    }

    LazyOverlay {
        id: imageViewerOverlay
        z: 1500
        active: ImageViewerState.open
        source: active ? Qt.resolvedUrl("chat/ImageViewer.qml") : ""
        onActiveChanged: if (!active) ZaloClient.requestMemoryTrim()
        onStatusChanged: {
            if (status === Loader.Error) {
                ImageViewerState.close();
                ZaloClient.showNotice(I18n.t("Không thể mở trình xem ảnh/video.", "Unable to open media viewer."));
            }
        }
    }

    LazyOverlay {
        id: pdfViewerOverlay
        z: 1500
        active: PdfOpener.open
        source: active ? Qt.resolvedUrl("chat/PdfViewer.qml") : ""
        onActiveChanged: if (!active) ZaloClient.requestMemoryTrim()
        onStatusChanged: {
            if (status === Loader.Error) PdfOpener.close();
        }
    }

    LazyOverlay {
        z: 1550
        active: ZaloClient.screenshot.previewOpen
        source: active ? Qt.resolvedUrl("modals/ScreenshotPreviewModal.qml") : ""
        onActiveChanged: if (!active) ZaloClient.requestMemoryTrim()
    }

    LazyOverlay {
        z: 1540
        active: ScreenRecorder.chooserOpen
        source: active ? Qt.resolvedUrl("modals/ScreenRecordChooser.qml") : ""
    }

    LazyOverlay {
        z: 1540
        active: ScreenRecorder.reviewOpen && !ZaloClient.appLock.locked
        source: active ? Qt.resolvedUrl("modals/ScreenRecordReview.qml") : ""
        onActiveChanged: if (!active) ZaloClient.requestMemoryTrim()
    }

    Instantiator {
        active: ScreenRecorder.barOpen
        delegate: ScreenRecordBar {}
    }

    LazyOverlay {
        id: callOverlayLoader
        z: 2000
        active: !!(ZaloClient.calls.phase !== "")
        source: active ? Qt.resolvedUrl("call/CallOverlay.qml") : ""
    }

    LazyOverlay {
        z: 950
        active: ZaloClient.showSyncPrompt && !ZaloClient.appLock.locked
        source: active ? Qt.resolvedUrl("modals/SyncPromptDialog.qml") : ""
    }

    Connections {
        target: ZaloClient.appLock
        function onLockedChanged(): void {
            if (!ZaloClient.appLock.locked) return;
            mainWindow.accountManagerOpen = false;
            if (appLinkPopupLoader.item) (appLinkPopupLoader.item as AppLinkPopup).close();
            if (hiddenPinPopupLoader.item) (hiddenPinPopupLoader.item as HiddenPinPopup).close();
            ZaloClient.screenshot.closePreview();
        }
    }

    LazyOverlay {
        z: 3000
        active: ZaloClient.appLock.locked
        source: active ? Qt.resolvedUrl("auth/LockScreen.qml") : ""
    }

    ZPopup {
        objectName: "closingOthersPopup"
        parent: T.Overlay.overlay
        anchors.centerIn: T.Overlay.overlay
        visible: Accounts.closingOthers
        modal: true
        focus: true
        closePolicy: T.Popup.NoAutoClose
        padding: Theme.spacingLarge

        contentItem: RowLayout {
            spacing: Theme.spacingMedium
            ZBusyIndicator {}
            ZText {
                Layout.maximumWidth: Theme.dp(280)
                wrapMode: Text.Wrap
                text: I18n.t("Đang chờ các tài khoản khác đóng để cập nhật…",
                             "Waiting for the other accounts to close before updating…")
            }
        }
    }

    ZConfirmDialog {
        id: logoutConfirmDialog
        objectName: "logoutConfirmDialog"
        maxWidth: 380
        danger: true
        title: I18n.t("Đăng xuất khỏi Noza?", "Sign out of Noza?")
        okText: I18n.t("Đăng xuất", "Log out")
        ZText {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: I18n.t("Noza sẽ xóa lịch sử tin nhắn tạm trên máy. Bạn có thể giữ lại các ảnh, video và tệp đã tự lưu để không bị mất khi đăng nhập lại.",
                         "Noza will clear temporary message history on this device. You can keep auto-saved photos, videos and files so nothing is lost when you sign back in.")
        }
        ZCheckBox {
            id: clearMediaOnLogoutCheck
            objectName: "clearMediaOnLogoutCheck"
            Layout.fillWidth: true
            checked: false
            text: I18n.t("Xóa ảnh, video và tệp đã tự lưu trên máy", "Delete auto-saved photos, videos and files on this computer")
            onToggled: function(v: bool) { clearMediaOnLogoutCheck.checked = v; }
        }
        onAccepted: ZaloClient.logout(clearMediaOnLogoutCheck.checked)
    }

    Connections {
        target: ZaloClient.ui
        function onLogoutConfirmRequested(): void {
            ZaloClient.ui.closeSettings();
            clearMediaOnLogoutCheck.checked = false;
            logoutConfirmDialog.open();
        }
    }

    NotificationPopupHost {
        id: notificationPopupHost
    }

    CommandPalette {
        id: commandPalette
    }

    McpApprovalDialog {
        id: mcpApprovalDialog
    }
}
