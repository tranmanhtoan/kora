pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Zalos

ZDialog {
    id: root
    objectName: "imageTableSheet"

    required property PictureText reader
    property int tableIndex: 0
    readonly property real charWidth: Theme.dp(8)
    readonly property real lineHeight: Theme.dp(32)

    parent: T.Overlay.overlay
    anchors.centerIn: T.Overlay.overlay
    width: parent ? Math.min(parent.width - Theme.dp(48), Math.max(Theme.dp(440), root.reader.shownTable.width * root.charWidth + Theme.dp(46))) : Theme.dp(440)
    title: I18n.t("Bảng trong ảnh", "Table in the picture")
    onTableIndexChanged: root.reader.showTable(root.tableIndex)
    Component.onCompleted: root.reader.showTable(root.tableIndex)

    ZText {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        text: I18n.t("Ô tô vàng có thể đọc sai. Hãy xem lại và sửa trước khi chép.", "Yellow cells may be wrong. Check and fix them before copying.")
        color: ThemeManager.secondaryTextColor
        font.pixelSize: Theme.fontSmall
    }

    Flickable {
        id: grid
        Layout.fillWidth: true
        Layout.preferredHeight: Math.min(contentHeight, root.parent ? root.parent.height - Theme.dp(240) : Theme.dp(400))
        contentWidth: root.reader.shownTable.width * root.charWidth + 1
        contentHeight: root.reader.shownTable.height * root.lineHeight + 1
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        T.ScrollBar.vertical: ZScrollBar {}
        T.ScrollBar.horizontal: ZScrollBar {}

        Repeater {
            model: root.reader.shownTable.cells
            Rectangle {
                id: box
                required property pictureCell modelData
                required property int index
                property bool edited: false
                readonly property bool doubtful: box.modelData.low && !box.edited
                x: box.modelData.left * root.charWidth
                y: box.modelData.top * root.lineHeight
                width: box.modelData.width * root.charWidth + 1
                height: box.modelData.height * root.lineHeight + 1
                color: box.doubtful ? "#FFE58F" : "transparent"
                border.width: 1
                border.color: ThemeManager.dividerColor

                TextEdit {
                    anchors.fill: parent
                    anchors.margins: Theme.dp(6)
                    clip: true
                    text: box.modelData.text
                    textFormat: TextEdit.PlainText
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSmall
                    color: box.doubtful ? Theme.textOnWarning : ThemeManager.textColor
                    selectionColor: ThemeManager.accentColor
                    selectedTextColor: ThemeManager.selectionTextColor
                    selectByMouse: true
                    horizontalAlignment: box.modelData.align === 2 ? TextEdit.AlignRight
                                         : box.modelData.align === 1 ? TextEdit.AlignHCenter : TextEdit.AlignLeft
                    onTextChanged: {
                        if (!box.edited && text === box.modelData.text) return;
                        box.edited = true;
                        root.reader.setCellText(root.tableIndex, box.index, text);
                    }
                }
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.dp(8)

        ZIconButton {
            visible: root.reader.tableCount > 1
            enabled: root.tableIndex > 0
            opacity: enabled ? 1.0 : 0.4
            iconName: "chevron_left"
            tooltip: I18n.t("Bảng trước", "Previous table")
            onClicked: root.tableIndex -= 1
        }
        ZText {
            visible: root.reader.tableCount > 1
            text: (root.tableIndex + 1) + " / " + root.reader.tableCount
        }
        ZIconButton {
            visible: root.reader.tableCount > 1
            enabled: root.tableIndex < root.reader.tableCount - 1
            opacity: enabled ? 1.0 : 0.4
            iconName: "chevron_right"
            tooltip: I18n.t("Bảng sau", "Next table")
            onClicked: root.tableIndex += 1
        }
        Item { Layout.fillWidth: true }
        ZButton {
            variant: "secondary"
            text: I18n.t("Đóng", "Close")
            onClicked: root.close()
        }
        ZButton {
            objectName: "imageTableCopy"
            text: I18n.t("Chép", "Copy")
            onClicked: {
                root.reader.copyTable(root.tableIndex);
                ZaloClient.showNotice(I18n.t("Đã chép bảng. Dán vào Excel hoặc Google Trang tính.", "Table copied. Paste it into Excel or Google Sheets."));
            }
        }
    }
}
