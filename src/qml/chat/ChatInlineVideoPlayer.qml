pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtMultimedia
import Zalos

Rectangle {
    id: root
    objectName: "inlineVideoPlayer"
    radius: Theme.corner(8)
    bottomLeftRadius: root.bubbleless ? Theme.corner(8) : 0
    bottomRightRadius: root.bubbleless ? Theme.corner(8) : 0
    color: "#111111"
    clip: true

    property string videoUrl: ""
    property string thumbUrl: ""
    property bool inViewport: true
    property bool bubbleless: true
    property bool expandable: true

    signal expandRequested()
    signal menuRequested(Item item, real mx, real my)
    signal videoSizeKnown(real vw, real vh)

    property MediaPlayer videoPlayer: null
    property string loadedUrl: ""
    property string videoLowerUrl: ""
    property bool videoRemoteSource: false
    property bool videoFetching: false
    property bool videoFetchError: false
    property bool controlsPinned: true
    readonly property ZVideoView videoView: videoOut.item as ZVideoView
    readonly property bool videoHasRect: root.videoView !== null && root.videoView.hasVideoRect
    readonly property real nativeW: root.videoView ? root.videoView.videoWidth : 0
    readonly property real nativeH: root.videoView ? root.videoView.videoHeight : 0
    readonly property bool videoPlaying: !!root.videoPlayer && root.videoPlayer.playbackState === MediaPlayer.PlayingState
    readonly property bool videoLoading: root.videoFetching
                                         || (!!root.videoPlayer && (root.videoPlayer.mediaStatus === MediaPlayer.LoadingMedia
                                                                    || root.videoPlayer.mediaStatus === MediaPlayer.BufferingMedia))
    readonly property bool videoFailed: !ZaloClient.multimediaAvailable
                                        || root.videoFetchError
                                        || (!!root.videoPlayer && root.videoPlayer.error !== MediaPlayer.NoError)
    readonly property bool videoEnded: !!root.videoPlayer && root.videoPlayer.mediaStatus === MediaPlayer.EndOfMedia
    readonly property real videoPosition: root.videoPlayer ? root.videoPlayer.position : 0
    readonly property real videoDuration: root.videoPlayer ? root.videoPlayer.duration : 0
    readonly property bool videoSeekable: !!root.videoPlayer && root.videoPlayer.seekable
    readonly property bool videoMuted: ImageViewerState.videoMuted || ImageViewerState.videoVolume <= 0.001
    readonly property bool controlsVisible: root.controlsPinned || hover.hovered || !root.videoPlaying
                                            || root.videoLoading || root.videoFailed
                                            || root.videoEnded
                                            || seekSlider.pressed || volumeSlider.pressed

    function ensurePlayer(): MediaPlayer {
        if (!root.videoPlayer) root.videoPlayer = videoPlayerComponent.createObject(root) as MediaPlayer;
        return root.videoPlayer;
    }

    function formatDuration(ms: real): string {
        if (!ms || ms < 0) return "00:00";
        const totalSec = Math.floor(ms / 1000);
        const m = Math.floor(totalSec / 60);
        const s = totalSec % 60;
        return (m < 10 ? "0" : "") + m + ":" + (s < 10 ? "0" : "") + s;
    }

    function reportVideoSize(): void {
        if (root.nativeW > 0 && root.nativeH > 0) root.videoSizeKnown(root.nativeW, root.nativeH);
    }

    function loadSource(sourceUrl: string, force: bool): void {
        if (!ZaloClient.multimediaAvailable || sourceUrl === "") return;
        if (!force && sourceUrl === root.loadedUrl) return;
        root.videoLowerUrl = TextUtils.fold(sourceUrl);
        root.videoRemoteSource = TextUtils.startsWith(root.videoLowerUrl, "http://");
        const isHttps = TextUtils.startsWith(root.videoLowerUrl, "https://");
        root.videoRemoteSource = root.videoRemoteSource || isHttps;
        root.loadedUrl = sourceUrl;
        root.videoFetchError = false;
        if (root.videoRemoteSource) {
            root.videoFetching = true;
            ZaloClient.prepareVideoPlayback(sourceUrl);
            return;
        }
        root.videoFetching = false;
        const p = root.ensurePlayer();
        if (!p) return;
        p.source = sourceUrl;
        p.play();
    }

    function retryVideo(): void {
        if (root.videoPlayer) {
            root.videoPlayer.stop();
            root.videoPlayer.source = "";
        }
        root.loadSource(root.videoUrl, true);
    }

    function togglePlayback(): void {
        if (root.videoFailed || !root.videoPlayer) return;
        if (root.videoPlayer.mediaStatus === MediaPlayer.EndOfMedia) {
            root.videoPlayer.position = 0;
            root.videoPlayer.play();
        } else if (root.videoPlayer.playbackState === MediaPlayer.PlayingState) {
            root.videoPlayer.pause();
        } else {
            root.videoPlayer.play();
        }
        root.controlsPinned = true;
        hideTimer.restart();
    }

    function expandToViewer(): void {
        if (!root.expandable) return;
        ImageViewerState.setPendingVideoResume(root.videoUrl, root.videoPosition);
        root.expandRequested();
    }

    function pauseIfHidden(): void {
        if ((!root.inViewport || !UiWindow.showing) && root.videoPlayer
                && root.videoPlayer.playbackState === MediaPlayer.PlayingState) {
            root.videoPlayer.pause();
        }
    }

    onVideoUrlChanged: root.loadSource(root.videoUrl, false)
    onNativeWChanged: root.reportVideoSize()
    onNativeHChanged: root.reportVideoSize()
    onInViewportChanged: root.pauseIfHidden()

    Connections {
        target: UiWindow
        function onShowingChanged(): void { root.pauseIfHidden(); }
    }

    Connections {
        target: ZaloClient
        function onVideoPlaybackReady(originalUrl: string, localFileUrl: string, error: string): void {
            if (originalUrl !== root.videoUrl) return;
            root.videoFetching = false;
            if (error !== "" || localFileUrl === "") {
                root.videoFetchError = true;
                return;
            }
            root.videoFetchError = false;
            const p = root.ensurePlayer();
            if (!p) return;
            p.source = localFileUrl;
            p.play();
        }
    }

    Component.onCompleted: {
        root.loadSource(root.videoUrl, false);
        hideTimer.restart();
    }

    Component.onDestruction: {
        if (root.videoPlayer) {
            root.videoPlayer.stop();
            root.videoPlayer.source = "";
            root.videoPlayer.destroy();
            root.videoPlayer = null;
        }
    }

    Timer {
        id: hideTimer
        interval: 2500
        onTriggered: root.controlsPinned = false
    }

    HoverHandler {
        id: hover
        onHoveredChanged: {
            if (hover.hovered) {
                root.controlsPinned = true;
                hideTimer.restart();
            }
        }
    }

    Image {
        visible: !root.videoHasRect && !root.videoFailed && root.thumbUrl !== ""
        anchors.fill: parent
        source: visible ? MediaSource.toSource(root.thumbUrl) : ""
        asynchronous: true
        cache: false
        fillMode: Image.PreserveAspectFit
        smooth: true
    }

    Loader {
        id: videoOut
        anchors.fill: parent
        active: ZaloClient.multimediaAvailable
        source: active ? "../common/ZVideoView.qml" : ""
    }

    Component {
        id: videoPlayerComponent
        MediaPlayer {
            audioOutput: AudioOutput {
                muted: ImageViewerState.videoMuted || ImageViewerState.videoVolume <= 0.001
                volume: ImageViewerState.videoVolume * ImageViewerState.videoVolume
            }
            videoOutput: videoOut.item ? (videoOut.item as ZVideoView).output : null
        }
    }

    MouseArea {
        id: surfaceMouse
        objectName: "inlineVideoSurfaceMouse"
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        cursorShape: Qt.PointingHandCursor
        onClicked: function(mouse: MouseEvent): void {
            if (mouse.button === Qt.RightButton) {
                root.menuRequested(surfaceMouse, mouse.x, mouse.y);
            } else {
                root.togglePlayback();
            }
        }
        onDoubleClicked: function(mouse: MouseEvent): void {
            if (mouse.button === Qt.LeftButton) root.expandToViewer();
        }
    }

    Rectangle {
        visible: !root.videoPlaying && !root.videoLoading && !root.videoFailed
        anchors.centerIn: parent
        width: Theme.dp(44)
        height: Theme.dp(44)
        radius: width / 2
        color: "#8C000000"
        ZIcon { anchors.centerIn: parent; name: "play"; size: 24; color: "#FFFFFF" }
    }

    ZBusyIndicator {
        anchors.centerIn: parent
        width: Theme.dp(26)
        height: Theme.dp(26)
        visible: root.videoLoading
        running: visible && root.inViewport && UiWindow.showing
    }

    ColumnLayout {
        anchors.centerIn: parent
        width: Math.max(Theme.dp(100), root.width - Theme.dp(24))
        visible: root.videoFailed
        spacing: Theme.dp(6)
        ZText {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: ZaloClient.multimediaAvailable
                  ? I18n.t("Không phát được video", "Couldn't play video")
                  : I18n.t("Máy này chưa phát được video", "Video playback isn't available")
            color: "#E5E7EB"
            font.pixelSize: Theme.fontCaption
        }
        RowLayout {
            Layout.alignment: Qt.AlignHCenter
            spacing: Theme.dp(6)
            ZButton {
                visible: ZaloClient.multimediaAvailable
                variant: "primary"
                text: I18n.t("Thử lại", "Retry")
                onClicked: root.retryVideo()
            }
            ZButton {
                visible: root.expandable
                variant: "secondary"
                text: I18n.t("Mở lớn", "Expand")
                onClicked: root.expandToViewer()
            }
        }
    }

    Rectangle {
        id: expandBtn
        objectName: "inlineVideoExpandBtn"
        visible: root.controlsVisible && root.expandable
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: Theme.dp(8)
        width: Theme.dp(28)
        height: Theme.dp(28)
        radius: width / 2
        color: expandMouse.containsMouse ? "#CC000000" : "#8C000000"
        ZIcon { anchors.centerIn: parent; name: "open_in_full"; size: 15; color: "#FFFFFF" }
        MouseArea {
            id: expandMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: root.expandToViewer()
            ZTip {
                shown: expandMouse.containsMouse
                openDelay: 400
                text: I18n.t("Mở toàn màn hình", "Open fullscreen")
            }
        }
    }

    Rectangle {
        id: controlBar
        objectName: "inlineVideoControls"
        visible: root.controlsVisible && !root.videoFailed
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Theme.dp(34)
        color: "#B8000000"
        MouseArea { anchors.fill: parent }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: Theme.dp(6)
            anchors.rightMargin: Theme.dp(8)
            spacing: Theme.dp(6)

            Rectangle {
                Layout.preferredWidth: Theme.dp(24)
                Layout.preferredHeight: Theme.dp(24)
                radius: width / 2
                color: playBtnMouse.containsMouse ? "#2EFFFFFF" : ThemeManager.hoverClearColor
                ZIcon {
                    anchors.centerIn: parent
                    name: root.videoPlaying ? "pause" : "play"
                    size: 16
                    color: "#FFFFFF"
                }
                MouseArea {
                    id: playBtnMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.togglePlayback()
                }
            }

            ZSlider {
                id: seekSlider
                Layout.fillWidth: true
                Layout.minimumWidth: Theme.dp(36)
                from: 0
                to: Math.max(1, root.videoDuration)
                value: pressed ? value : root.videoPosition
                onMoved: {
                    if (root.videoSeekable) root.videoPlayer.position = value;
                }
                background: Rectangle {
                    id: seekTrack
                    x: seekSlider.leftPadding
                    y: seekSlider.topPadding + seekSlider.availableHeight / 2 - height / 2
                    implicitWidth: Theme.dp(60)
                    implicitHeight: Theme.dp(3)
                    width: seekSlider.availableWidth
                    height: implicitHeight
                    radius: height / 2
                    color: "#40FFFFFF"
                    Rectangle {
                        width: seekSlider.visualPosition * seekTrack.width
                        height: seekTrack.height
                        color: Theme.zaloBlue
                        radius: height / 2
                    }
                }
                handle: Rectangle {
                    x: seekSlider.leftPadding + seekSlider.visualPosition * (seekSlider.availableWidth - width)
                    y: seekSlider.topPadding + seekSlider.availableHeight / 2 - height / 2
                    implicitWidth: Theme.dp(10)
                    implicitHeight: Theme.dp(10)
                    radius: width / 2
                    color: "#FFFFFF"
                }
            }

            ZText {
                visible: root.width >= Theme.dp(250)
                text: root.formatDuration(root.videoPosition)
                color: "#E5E7EB"
                font.pixelSize: Theme.fontCaption
            }

            Rectangle {
                Layout.preferredWidth: Theme.dp(24)
                Layout.preferredHeight: Theme.dp(24)
                radius: width / 2
                color: muteBtnMouse.containsMouse ? "#2EFFFFFF" : ThemeManager.hoverClearColor
                ZIcon {
                    anchors.centerIn: parent
                    name: root.videoMuted ? "volume_off" : "volume"
                    size: 16
                    color: "#FFFFFF"
                }
                MouseArea {
                    id: muteBtnMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: ImageViewerState.toggleVideoMute()
                }
            }

            ZSlider {
                id: volumeSlider
                objectName: "inlineVideoVolumeSlider"
                visible: root.width >= Theme.dp(220)
                Layout.preferredWidth: Theme.dp(56)
                from: 0.0
                to: 1.0
                stepSize: 0.05
                value: root.videoMuted ? 0.0 : ImageViewerState.videoVolume
                onMoved: ImageViewerState.setVideoVolume(value)
                background: Rectangle {
                    id: volTrack
                    x: volumeSlider.leftPadding
                    y: volumeSlider.topPadding + volumeSlider.availableHeight / 2 - height / 2
                    implicitWidth: Theme.dp(56)
                    implicitHeight: Theme.dp(3)
                    width: volumeSlider.availableWidth
                    height: implicitHeight
                    radius: height / 2
                    color: "#40FFFFFF"
                    Rectangle {
                        width: volumeSlider.visualPosition * volTrack.width
                        height: volTrack.height
                        color: Theme.zaloBlue
                        radius: height / 2
                    }
                }
                handle: Rectangle {
                    x: volumeSlider.leftPadding + volumeSlider.visualPosition * (volumeSlider.availableWidth - width)
                    y: volumeSlider.topPadding + volumeSlider.availableHeight / 2 - height / 2
                    implicitWidth: Theme.dp(10)
                    implicitHeight: Theme.dp(10)
                    radius: width / 2
                    color: "#FFFFFF"
                }
            }
        }
    }
}
