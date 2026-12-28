pragma ComponentBehavior: Bound
import QtQuick
import Zalos

Item {
    id: root
    objectName: "imageTextLayer"

    required property PictureText reader
    required property Item picture
    required property real paintedWidth
    required property real paintedHeight
    required property bool ready
    required property bool zoomed
    required property string url
    signal tableRequested()

    readonly property string wanted: root.ready ? root.url : ""
    readonly property bool current: root.ready && root.reader.source === root.url
    readonly property bool hasText: root.current && root.reader.wordCount > 0
    readonly property string status: {
        if (!root.current || root.reader.busy) return I18n.t("Đang đọc chữ…", "Reading the text…");
        if (root.reader.error !== "") return root.errorText(root.reader.error);
        if (root.reader.wordCount === 0) return I18n.t("Không thấy chữ trong ảnh này", "No text in this picture");
        return root.reader.selectedText === "" ? I18n.t("Kéo để chọn chữ", "Drag to select text") : "";
    }

    function errorText(code: string): string {
        if (code === "no_runtime" || code === "no_model")
            return I18n.t("Thiếu phần đọc chữ. Hãy cài lại ứng dụng.", "The text reader is missing. Reinstall the app.");
        if (code === "bad_picture")
            return I18n.t("Chưa mở được ảnh này. Hãy lưu ảnh về máy rồi thử lại.", "Couldn't open this picture. Save it to your computer and try again.");
        return I18n.t("Không đọc được chữ. Hãy thử lại.", "Couldn't read the text. Try again.");
    }
    function start(): void {
        if (root.wanted !== "") root.reader.read(root.wanted);
    }
    function selectAll(): void {
        root.reader.select(0, root.reader.wordCount - 1);
    }
    function copy(everything: bool): void {
        if (!root.hasText) return;
        const chosen = everything ? "" : root.reader.selectedText;
        ZaloClient.copyText(chosen !== "" ? chosen : root.reader.textFor(0, root.reader.wordCount - 1));
        ZaloClient.showNotice(I18n.t("Đã sao chép chữ", "Text copied"));
    }

    onWantedChanged: root.start()
    Component.onCompleted: root.start()

    Item {
        id: surface
        objectName: "imageTextSurface"
        parent: root.picture
        anchors.centerIn: parent
        width: root.paintedWidth
        height: root.paintedHeight
        z: 3
        visible: root.current
        readonly property real ratio: root.reader.pictureSize.width > 0 ? surface.width / root.reader.pictureSize.width : 0

        MouseArea {
            id: selectArea
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton
            hoverEnabled: true
            preventStealing: true
            property int anchorWord: -1
            property bool overWord: false
            property real pressX: 0
            property real pressY: 0
            cursorShape: selectArea.overWord || (selectArea.pressed && selectArea.anchorWord >= 0)
                         ? Qt.IBeamCursor : root.zoomed ? Qt.OpenHandCursor : Qt.ArrowCursor

            function wordUnder(x: real, y: real): int {
                return surface.ratio > 0 ? root.reader.wordAt(x / surface.ratio, y / surface.ratio) : -1;
            }

            onPressed: function(mouse: MouseEvent): void {
                selectArea.anchorWord = selectArea.wordUnder(mouse.x, mouse.y);
                selectArea.pressX = mouse.x;
                selectArea.pressY = mouse.y;
                root.reader.select(-1, -1);
                mouse.accepted = selectArea.anchorWord >= 0;
            }
            onPositionChanged: function(mouse: MouseEvent): void {
                if (!selectArea.pressed) {
                    selectArea.overWord = selectArea.wordUnder(mouse.x, mouse.y) >= 0;
                    return;
                }
                if (Math.abs(mouse.x - selectArea.pressX) + Math.abs(mouse.y - selectArea.pressY) < 4) return;
                root.reader.select(selectArea.anchorWord,
                                   root.reader.nearestWord(mouse.x / surface.ratio, mouse.y / surface.ratio));
            }
            onDoubleClicked: root.reader.select(selectArea.anchorWord, selectArea.anchorWord)
        }

        Repeater {
            model: root.reader.selection
            Rectangle {
                required property pictureBox modelData
                x: (modelData.x - modelData.width / 2) * surface.ratio
                y: (modelData.y - modelData.height / 2) * surface.ratio
                width: modelData.width * surface.ratio
                height: modelData.height * surface.ratio
                rotation: modelData.angle
                color: ThemeManager.accentColor
                opacity: 0.35
            }
        }
    }

    Rectangle {
        anchors.top: parent.top
        anchors.topMargin: Theme.dp(8)
        anchors.horizontalCenter: parent.horizontalCenter
        width: bar.implicitWidth + Theme.dp(28)
        height: Theme.dp(46)
        radius: height / 2
        color: "#D9000000"
        MouseArea { anchors.fill: parent }

        Row {
            id: bar
            anchors.centerIn: parent
            spacing: Theme.dp(8)

            ZBusyIndicator {
                anchors.verticalCenter: bar.verticalCenter
                visible: !root.current || root.reader.busy
                running: visible && UiWindow.showing
            }
            ZText {
                objectName: "imageTextStatus"
                anchors.verticalCenter: bar.verticalCenter
                visible: root.status !== ""
                text: root.status
                color: "#FFFFFF"
            }
            ZButton {
                anchors.verticalCenter: bar.verticalCenter
                visible: root.current && root.reader.error !== ""
                text: I18n.t("Thử lại", "Retry")
                onClicked: root.reader.read(root.url)
            }
            ZButton {
                objectName: "imageTextCopyAll"
                anchors.verticalCenter: bar.verticalCenter
                visible: root.hasText
                text: I18n.t("Chép tất cả", "Copy all")
                onClicked: root.copy(true)
            }
            ZButton {
                objectName: "imageTextCopyTable"
                anchors.verticalCenter: bar.verticalCenter
                visible: root.current && root.reader.tableCount > 0
                text: I18n.t("Chép bảng", "Copy table")
                onClicked: root.tableRequested()
            }
        }
    }
}
