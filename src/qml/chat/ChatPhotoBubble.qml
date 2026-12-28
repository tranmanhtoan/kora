pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

Item {
    id: mediaBox
    required property string msgId
    required property MessageExtraView extra
    required property string messageType
    required property string href
    required property string mediaUrl
    required property bool mediaTooLarge
    required property real ts
    required property real maxBubble
    required property real listWidth
    required property bool inViewport
    required property bool bubbleless

    signal menuRequested(Item item, real mx, real my)
    signal viewerRequested()

    readonly property bool isVideo: mediaBox.messageType === "video"
    readonly property bool hasVideoSource: mediaBox.isVideo && mediaBox.href !== ""
    readonly property bool canPlayInline: mediaBox.isVideo && mediaBox.hasVideoSource && ZaloClient.multimediaAvailable
    readonly property bool inlinePlaying: mediaBox.canPlayInline && ImageViewerState.activeInlineVideoMsgId === mediaBox.msgId
    readonly property ChatInlineVideoPlayer inlinePlayer: inlineVideoLoader.item as ChatInlineVideoPlayer
    readonly property real declW: mediaBox.extra.mediaWidth
    readonly property real declH: mediaBox.extra.mediaHeight
    property real imgW: 0
    property real imgH: 0
    readonly property string sizeKey: mediaBox.mediaUrl
    onSizeKeyChanged: {
        imgW = 0;
        imgH = 0;
        captureSize();
    }
    function captureSize(): void {
        if (imgW > 0 || mediaImg.status !== Image.Ready) return;
        if (mediaImg.implicitImageWidth > 0 && mediaImg.implicitImageHeight > 0) {
            imgW = mediaImg.implicitImageWidth;
            imgH = mediaImg.implicitImageHeight;
        }
    }
    readonly property bool declared: declW > 0 && declH > 0
    readonly property real declFit: declared ? Math.min(maxW / declW, 380 / declH, 1.0) : 1.0
    readonly property bool useDeclared: declared
        && (imgW <= 0 || imgH <= 0 || Math.abs(declW / declH - imgW / imgH) <= 0.03 * (imgW / imgH))
    readonly property real srcW: useDeclared ? declW : (imgW > 0 ? imgW : 240)
    readonly property real srcH: useDeclared ? declH : (imgH > 0 ? imgH : 180)
    readonly property real maxW: Math.max(150, Math.min(mediaBox.maxBubble, mediaBox.listWidth - 110))
    readonly property real fit: Math.min(maxW / srcW, 380 / srcH, 1.0)
    implicitWidth: Math.max(120, Math.round(srcW * fit))
    implicitHeight: Math.max(48, Math.round(srcH * fit))

    ZRoundedImage {
        id: mediaImg
        anchors.fill: parent
        cache: false
        autoRetryRecent: mediaBox.ts > 0 && (TextUtils.nowMs() - mediaBox.ts) < 300000
        errorGlyph: false
        animate: mediaBox.inViewport
        source: mediaBox.mediaUrl
        instant: mediaBox.declared
        animatedSource: mediaBox.extra.animatedUrl
        fillMode: Image.PreserveAspectFit
        sourceSize.width: Math.min(640, Math.max(240, Math.ceil(mediaBox.declW * mediaBox.declFit)))
        sourceSize.height: Math.min(480, Math.max(180, Math.ceil(mediaBox.declH * mediaBox.declFit)))
        topOnly: !mediaBox.bubbleless
        onStatusChanged: {
            measureTimer.restart();
            if (mediaImg.status === Image.Error) ZaloClient.noteMediaFailure(mediaBox.mediaUrl);
        }
        Component.onCompleted: mediaBox.captureSize()
    }
    Timer {
        id: measureTimer
        interval: 0
        onTriggered: mediaBox.captureSize()
    }
    ColumnLayout {
        objectName: "mediaExpiredHint"
        visible: mediaImg.status === Image.Error && !mediaBox.hasVideoSource
        anchors.centerIn: parent
        spacing: 6
        ZIcon {
            Layout.alignment: Qt.AlignHCenter
            name: mediaBox.messageType === "video" ? "video" : "image"
            size: 24
            color: ThemeManager.secondaryTextColor
        }
        ZText {
            Layout.alignment: Qt.AlignHCenter
            text: mediaImg.status === Image.Error && mediaBox.mediaTooLarge
                  ? I18n.t("Ảnh quá lớn để hiển thị", "Photo too large to display")
                  : (mediaBox.messageType === "video" ? I18n.t("Không mở được video", "Couldn't open this video")
                                                      : I18n.t("Không mở được ảnh", "Couldn't open this photo"))
            font.pixelSize: Theme.fontSmall
        }
        ZText {
            Layout.alignment: Qt.AlignHCenter
            visible: !mediaBox.mediaTooLarge
            text: I18n.t("Nhấn để thử lại", "Click to retry")
            font.pixelSize: Theme.fontCaption
            color: ThemeManager.uiLinkColor
        }
    }
    Rectangle {
        anchors.fill: parent
        radius: Theme.corner(8)
        color: Theme.mediaHover
        visible: mediaMouse.containsMouse && !mediaBox.inlinePlaying
    }
    Rectangle {
        visible: !mediaBox.inlinePlaying && mediaBox.messageType === "video" && (mediaBox.hasVideoSource || mediaImg.status !== Image.Error)
        anchors.centerIn: parent
        width: Theme.dp(44)
        height: Theme.dp(44)
        radius: width / 2
        color: "#8C000000"
        ZIcon { anchors.centerIn: parent; name: "play"; size: 26; color: "#FFFFFF" }
    }
    MouseArea {
        id: mediaMouse
        objectName: "mediaClickArea"
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: function(mouse: MouseEvent): void {
            if (mouse.button === Qt.RightButton) {
                mediaBox.menuRequested(mediaMouse, mouse.x, mouse.y);
            } else if (mediaImg.status === Image.Error && !mediaBox.hasVideoSource
                       && !mediaBox.mediaTooLarge) {
                mediaImg.retry();
            } else if (mediaBox.canPlayInline) {
                ImageViewerState.activeInlineVideoMsgId = mediaBox.msgId;
            } else {
                mediaBox.viewerRequested();
            }
        }
        ZLazyTip {
            host: mediaMouse
            shown: mediaMouse.containsMouse && !mediaBox.inlinePlaying && mediaBox.messageType === "video"
            openDelay: 600
            text: I18n.t("Xem video", "Watch video")
        }
    }
    Rectangle {
        objectName: "inlineVideoExpandBtn"
        visible: mediaBox.canPlayInline && !mediaBox.inlinePlaying && (mediaMouse.containsMouse || expandBtnMouse.containsMouse)
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: Theme.dp(8)
        width: Theme.dp(28)
        height: Theme.dp(28)
        radius: width / 2
        color: expandBtnMouse.containsMouse ? "#CC000000" : "#8C000000"
        ZIcon { anchors.centerIn: parent; name: "open_in_full"; size: 15; color: "#FFFFFF" }
        MouseArea {
            id: expandBtnMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: mediaBox.viewerRequested()
            ZLazyTip {
                host: expandBtnMouse
                shown: expandBtnMouse.containsMouse
                openDelay: 400
                text: I18n.t("Mở toàn màn hình", "Open fullscreen")
            }
        }
    }
    Loader {
        id: inlineVideoLoader
        anchors.fill: parent
        active: mediaBox.inlinePlaying
        visible: active
        source: active ? Qt.resolvedUrl("ChatInlineVideoPlayer.qml") : ""
    }
    Binding {
        target: mediaBox.inlinePlayer
        property: "videoUrl"
        value: mediaBox.href
        when: mediaBox.inlinePlayer !== null
    }
    Binding {
        target: mediaBox.inlinePlayer
        property: "thumbUrl"
        value: mediaBox.mediaUrl
        when: mediaBox.inlinePlayer !== null
    }
    Binding {
        target: mediaBox.inlinePlayer
        property: "inViewport"
        value: mediaBox.inViewport
        when: mediaBox.inlinePlayer !== null
    }
    Binding {
        target: mediaBox.inlinePlayer
        property: "bubbleless"
        value: mediaBox.bubbleless
        when: mediaBox.inlinePlayer !== null
    }
    Connections {
        target: mediaBox.inlinePlayer
        ignoreUnknownSignals: true
        function onExpandRequested(): void { mediaBox.viewerRequested(); }
        function onMenuRequested(item: Item, mx: real, my: real): void { mediaBox.menuRequested(item, mx, my); }
        function onVideoSizeKnown(vw: real, vh: real): void {
            if (!mediaBox.declared && mediaBox.imgW <= 0 && vw > 0 && vh > 0) {
                mediaBox.imgW = vw;
                mediaBox.imgH = vh;
            }
        }
    }
}
