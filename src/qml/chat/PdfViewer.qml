pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Zalos

Rectangle {
    id: root
    objectName: "pdfViewer"
    color: ThemeManager.chatBackgroundColor
    focus: true

    property bool searchOpen: false
    readonly property bool ready: pdf.status === PdfDocument.Ready
    readonly property bool narrow: width < Theme.dp(760)

    Component.onCompleted: forceActiveFocus()

    function openOutside(): void {
        const path = PdfOpener.path;
        PdfOpener.useOtherApp(path);
        ZaloClient.openExternalUrl(path);
        PdfOpener.close();
    }
    function save(): void {
        saveDialog.currentFile = ZaloClient.downloadFileUrl(PdfOpener.name);
        saveDialog.open();
    }
    function zoomAtCentre(factor: real): void {
        view.zoomBy(factor, view.width / 2, view.height / 2);
    }
    function scrollTo(y: real): void {
        flick.cancelFlick();
        flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, y));
    }
    function openSearch(): void {
        root.searchOpen = true;
        searchField.forceActiveFocus();
        searchField.selectAll();
    }
    function closeSearch(): void {
        root.searchOpen = false;
        searchField.clear();
        searchDelay.stop();
        pdf.search("", 0);
        root.forceActiveFocus();
    }
    function submitSearch(backwards: bool): void {
        InputMethodControl.commit();
        searchDelay.stop();
        if (pdf.search(searchField.text, view.currentPage)) return;
        if (backwards) pdf.previousHit();
        else pdf.nextHit();
    }
    function unlock(): void {
        InputMethodControl.commit();
        pdf.unlock(passwordField.text);
    }

    function handleEscape(): void {
        if (root.searchOpen) root.closeSearch();
        else PdfOpener.close();
    }
    Keys.onEscapePressed: root.handleEscape()
    Keys.onPressed: function(event: KeyEvent): void {
        const control = (event.modifiers & Qt.ControlModifier) !== 0;
        if (control && event.key === Qt.Key_F) root.openSearch();
        else if (control && (event.key === Qt.Key_Plus || event.key === Qt.Key_Equal)) root.zoomAtCentre(1.25);
        else if (control && event.key === Qt.Key_Minus) root.zoomAtCentre(0.8);
        else if (control && event.key === Qt.Key_0) view.fitWidth();
        else if (control && event.key === Qt.Key_C && Policy.allows("CopyTextAllowed")) pdf.copySelection();
        else if (control && event.key === Qt.Key_A) pdf.selectAll();
        else if (control && event.key === Qt.Key_S) root.save();
        else if (event.key === Qt.Key_PageUp) root.scrollTo(flick.contentY - flick.height * 0.9);
        else if (event.key === Qt.Key_PageDown) root.scrollTo(flick.contentY + flick.height * 0.9);
        else if (event.key === Qt.Key_Home) root.scrollTo(0);
        else if (event.key === Qt.Key_End) root.scrollTo(flick.contentHeight);
        else if (event.key === Qt.Key_Up) root.scrollTo(flick.contentY - Theme.dp(60));
        else if (event.key === Qt.Key_Down) root.scrollTo(flick.contentY + Theme.dp(60));
        else return;
        event.accepted = true;
    }

    PdfDocument {
        id: pdf
        source: PdfOpener.path
        onCopied: ZaloClient.showNotice(I18n.t("Đã sao chép", "Copied"))
        onStatusChanged: {
            if (pdf.status === PdfDocument.Ready) root.forceActiveFocus();
            else if (pdf.status === PdfDocument.Failed && pdf.failure === PdfDocument.NoEngine) root.openOutside();
        }
    }

    Connections {
        target: PdfOpener
        function onSaved(path: string, ok: bool): void {
            ZaloClient.showNotice(ok ? I18n.t("Đã lưu vào ", "Saved to ") + path
                                     : I18n.t("Không lưu được tệp", "Couldn't save the file"));
        }
    }

    ZFilePicker {
        id: saveDialog
        title: I18n.t("Lưu tệp", "Save file")
        fileMode: ZFilePicker.SaveFile
        onAccepted: PdfOpener.saveCopy(saveDialog.selectedFile)
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        hoverEnabled: true
        onWheel: function(wheel: WheelEvent): void { wheel.accepted = true; }
    }

    Rectangle {
        id: header
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: Theme.dp(52)
        color: ThemeManager.surfaceColor

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: Theme.dp(16)
            anchors.rightMargin: Theme.dp(10)
            spacing: Theme.dp(6)

            ZText {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: PdfOpener.name
                elide: Text.ElideMiddle
                font.pixelSize: Theme.fontBodyLarge
                font.weight: Font.DemiBold
            }
            ZText {
                objectName: "pdfPageLabel"
                visible: root.ready
                text: (view.currentPage + 1) + " / " + pdf.pageCount
                color: ThemeManager.secondaryTextColor
                Layout.rightMargin: Theme.dp(8)
            }
            ZIconButton {
                iconName: "zoom_out"
                tooltip: I18n.t("Thu nhỏ", "Zoom out")
                onClicked: root.zoomAtCentre(0.8)
            }
            ZText {
                visible: root.ready && !root.narrow
                Layout.preferredWidth: Theme.dp(44)
                horizontalAlignment: Text.AlignHCenter
                text: Math.round(view.zoom * 100) + "%"
                font.pixelSize: Theme.fontSmall
            }
            ZIconButton {
                iconName: "zoom_in"
                tooltip: I18n.t("Phóng to", "Zoom in")
                onClicked: root.zoomAtCentre(1.25)
            }
            ZIconButton {
                iconName: "open_in_full"
                tooltip: I18n.t("Vừa chiều ngang", "Fit width")
                onClicked: view.fitWidth()
            }
            ZIconButton {
                objectName: "pdfSearchButton"
                iconName: "search"
                tooltip: I18n.t("Tìm trong tệp (Ctrl+F)", "Find in file (Ctrl+F)")
                highlighted: root.searchOpen
                onClicked: {
                    if (root.searchOpen) root.closeSearch();
                    else root.openSearch();
                }
            }
            ZButton {
                visible: !root.narrow
                variant: "secondary"
                iconName: "download"
                text: I18n.t("Lưu", "Save")
                onClicked: root.save()
            }
            ZButton {
                visible: !root.narrow
                variant: "secondary"
                iconName: "open_external"
                text: I18n.t("Mở bằng ứng dụng khác", "Open with another app")
                onClicked: root.openOutside()
            }
            ZIconButton {
                visible: root.narrow
                iconName: "download"
                tooltip: I18n.t("Lưu", "Save")
                onClicked: root.save()
            }
            ZIconButton {
                visible: root.narrow
                iconName: "open_external"
                tooltip: I18n.t("Mở bằng ứng dụng khác", "Open with another app")
                onClicked: root.openOutside()
            }
            ZIconButton {
                objectName: "pdfCloseButton"
                iconName: "close"
                tooltip: I18n.t("Đóng", "Close")
                onClicked: PdfOpener.close()
            }
        }

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: ThemeManager.dividerColor
        }
    }

    Rectangle {
        id: searchBar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: header.bottom
        height: root.searchOpen ? Theme.dp(48) : 0
        visible: root.searchOpen
        color: ThemeManager.surfaceColor

        Timer {
            id: searchDelay
            interval: 250
            onTriggered: pdf.search(searchField.text, view.currentPage)
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: Theme.dp(16)
            anchors.rightMargin: Theme.dp(10)
            spacing: Theme.dp(8)

            ZTextField {
                id: searchField
                objectName: "pdfSearchField"
                Layout.fillWidth: true
                Layout.maximumWidth: Theme.dp(360)
                placeholderText: I18n.t("Tìm trong tệp", "Find in file")
                onTextChanged: if (root.searchOpen) searchDelay.restart()
                Keys.onReturnPressed: function(event: KeyEvent): void {
                    event.accepted = true;
                    root.submitSearch((event.modifiers & Qt.ShiftModifier) !== 0);
                }
                Keys.onEnterPressed: function(event: KeyEvent): void {
                    event.accepted = true;
                    root.submitSearch((event.modifiers & Qt.ShiftModifier) !== 0);
                }
            }
            ZText {
                objectName: "pdfSearchCount"
                visible: pdf.searchText !== ""
                text: pdf.hitCount > 0 ? pdf.currentHit + "/" + pdf.hitCount
                    : pdf.searching ? I18n.t("Đang tìm…", "Searching…") : I18n.t("Không tìm thấy", "No results")
                font.pixelSize: Theme.fontSmall
                color: ThemeManager.secondaryTextColor
            }
            ZIconButton {
                visible: pdf.hitCount > 1
                iconName: "arrow_up"
                tooltip: I18n.t("Kết quả trước", "Previous result")
                onClicked: pdf.previousHit()
            }
            ZIconButton {
                visible: pdf.hitCount > 1
                iconName: "arrow_down"
                tooltip: I18n.t("Kết quả sau", "Next result")
                onClicked: pdf.nextHit()
            }
            Item { Layout.fillWidth: true }
            ZIconButton {
                iconName: "close"
                tooltip: I18n.t("Đóng tìm kiếm", "Close search")
                onClicked: root.closeSearch()
            }
        }
    }

    Item {
        id: stage
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: searchBar.bottom
        anchors.bottom: parent.bottom

        PdfView {
            id: view
            objectName: "pdfPages"
            anchors.fill: parent
            document: pdf
            scrollX: flick.contentX
            scrollY: flick.contentY
            onScrollRequested: function(x: real, y: real): void {
                flick.cancelFlick();
                flick.contentX = x;
                flick.contentY = y;
            }
        }

        Flickable {
            id: flick
            anchors.fill: parent
            visible: root.ready
            contentWidth: view.contentWidth
            contentHeight: view.contentHeight
            boundsBehavior: Flickable.StopAtBounds
            T.ScrollBar.vertical: ZScrollBar { policy: T.ScrollBar.AsNeeded }
            T.ScrollBar.horizontal: ZScrollBar { policy: T.ScrollBar.AsNeeded }

            MouseArea {
                id: pointer
                property real dragX: 0
                property real dragY: 0
                width: Math.max(flick.width, flick.contentWidth)
                height: Math.max(flick.height, flick.contentHeight)
                cursorShape: Qt.IBeamCursor
                preventStealing: !InputActivity.touchActive
                onPressed: function(mouse: MouseEvent): void {
                    root.forceActiveFocus();
                    pointer.dragX = mouse.x - flick.contentX;
                    pointer.dragY = mouse.y - flick.contentY;
                    view.press(pointer.dragX, pointer.dragY, (mouse.modifiers & Qt.ShiftModifier) !== 0);
                }
                onPositionChanged: function(mouse: MouseEvent): void {
                    pointer.dragX = mouse.x - flick.contentX;
                    pointer.dragY = mouse.y - flick.contentY;
                    view.drag(pointer.dragX, pointer.dragY);
                }
                onReleased: view.release()
                onCanceled: view.release()
                onWheel: function(wheel: WheelEvent): void {
                    if (!(wheel.modifiers & Qt.ControlModifier)) {
                        wheel.accepted = false;
                        return;
                    }
                    view.zoomBy(Math.pow(1.2, wheel.angleDelta.y / 120), wheel.x - flick.contentX, wheel.y - flick.contentY);
                }
            }
        }

        Timer {
            interval: 30
            repeat: true
            running: pointer.pressed && (pointer.dragY < 0 || pointer.dragY > flick.height)
            onTriggered: {
                const past = pointer.dragY < 0 ? pointer.dragY : pointer.dragY - flick.height;
                root.scrollTo(flick.contentY + Math.max(-Theme.dp(60), Math.min(Theme.dp(60), past)));
                view.drag(pointer.dragX, pointer.dragY);
            }
        }

        ZBusyIndicator {
            anchors.centerIn: parent
            visible: pdf.status === PdfDocument.Loading
            running: visible
        }

        ColumnLayout {
            anchors.centerIn: parent
            width: Math.min(parent.width - Theme.dp(32), Theme.dp(320))
            visible: pdf.status === PdfDocument.NeedsPassword
            spacing: Theme.dp(10)

            ZIcon {
                Layout.alignment: Qt.AlignHCenter
                name: "lock"
                size: 32
                color: Theme.zaloBlue
            }
            ZText {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: I18n.t("Tệp này được đặt mật khẩu", "This file is password protected")
            }
            ZTextField {
                id: passwordField
                objectName: "pdfPasswordField"
                Layout.fillWidth: true
                echoMode: TextInput.Password
                placeholderText: I18n.t("Mật khẩu", "Password")
                onAccepted: root.unlock()
                onVisibleChanged: {
                    if (!passwordField.visible) return;
                    passwordField.selectAll();
                    passwordField.forceActiveFocus();
                }
            }
            ZText {
                Layout.fillWidth: true
                visible: pdf.passwordRejected
                horizontalAlignment: Text.AlignHCenter
                text: I18n.t("Mật khẩu không đúng", "Wrong password")
                color: Theme.badgeRed
            }
            ZButton {
                Layout.alignment: Qt.AlignHCenter
                text: I18n.t("Mở", "Open")
                enabled: passwordField.text !== ""
                onClicked: root.unlock()
            }
        }

        ZEmptyState {
            anchors.centerIn: parent
            width: Math.min(parent.width - Theme.dp(32), Theme.dp(360))
            visible: pdf.status === PdfDocument.Failed
            iconName: "file"
            title: I18n.t("Không xem được tệp này", "This file can't be shown")
            subtitle: I18n.t("Tệp có thể đã hỏng.", "The file may be damaged.")
            actionText: I18n.t("Mở bằng ứng dụng khác", "Open with another app")
            onActionTriggered: root.openOutside()
        }

        ZButton {
            objectName: "pdfReadPageButton"
            anchors.bottom: parent.bottom
            anchors.bottomMargin: Theme.dp(16)
            anchors.horizontalCenter: parent.horizontalCenter
            visible: view.pageReadable || pdf.reading
            enabled: !pdf.reading
            text: pdf.reading ? I18n.t("Đang đọc chữ…", "Reading text…")
                              : I18n.t("Đọc chữ trang này", "Read the text on this page")
            onClicked: pdf.readPage(view.currentPage)
        }
    }
}
