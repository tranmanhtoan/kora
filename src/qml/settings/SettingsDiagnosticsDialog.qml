pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Zalos

ZDialog {
    id: root
    objectName: "diagnosticsDialog"
    parent: T.Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(Theme.dp(560), T.Overlay.overlay.width - Theme.dp(32))
    title: I18n.t("Gói chẩn đoán", "Diagnostics package")

    property list<string> files: []
    property int shown: 0

    function start(): void {
        root.files = Diagnostics.prepare();
        root.shown = 0;
        root.open();
    }

    ZText {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: I18n.t("Kora chỉ gom thông tin máy, chính sách của tổ chức và nhật ký đã lọc, không có nội dung tin nhắn, tên hay mã số. Hãy xem trước rồi mới lưu, tệp không tự gửi đi đâu.",
                     "Only system facts, organisation policy and filtered logs, without message text, names or ids. Check it before saving; nothing is sent anywhere.")
        font.pixelSize: Theme.fontSmall
        color: ThemeManager.secondaryTextColor
    }

    Flow {
        Layout.fillWidth: true
        spacing: Theme.dp(6)

        Repeater {
            model: root.files
            delegate: SettingsSegmentedOption {
                id: fileOption
                required property int index
                required property string modelData
                width: Theme.dp(110)
                plain: true
                label: fileOption.modelData
                selected: root.shown === fileOption.index
                onChosen: root.shown = fileOption.index
            }
        }
    }

    Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: Theme.dp(260)
        radius: Theme.radiusSmall
        color: ThemeManager.cardBackgroundColor

        Flickable {
            id: previewFlick
            anchors.fill: parent
            anchors.margins: Theme.dp(8)
            clip: true
            contentWidth: width
            contentHeight: previewText.implicitHeight
            T.ScrollBar.vertical: ZScrollBar { policy: T.ScrollBar.AsNeeded }

            TextEdit {
                id: previewText
                objectName: "diagnosticsPreview"
                width: previewFlick.width - Theme.dp(8)
                readOnly: true
                textFormat: TextEdit.PlainText
                wrapMode: TextEdit.Wrap
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontCaption
                color: ThemeManager.textColor
                selectionColor: ThemeManager.accentColor
                selectedTextColor: ThemeManager.selectionTextColor
                text: root.files.length > 0 ? Diagnostics.preview(root.shown) : ""
            }
        }
    }

    ZText {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: I18n.t("Khung xem trước chỉ hiện 200 dòng cuối của mỗi tệp.", "The preview shows the last 200 lines of each file.")
        font.pixelSize: Theme.fontCaption
        color: ThemeManager.secondaryTextColor
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.dp(8)

        Item { Layout.fillWidth: true }

        ZButton {
            variant: "secondary"
            text: I18n.t("Hủy", "Cancel")
            onClicked: root.close()
        }

        ZButton {
            objectName: "diagnosticsSave"
            variant: "primary"
            text: I18n.t("Lưu tệp zip…", "Save zip…")
            onClicked: saveDialog.open()
        }
    }

    ZFilePicker {
        id: saveDialog
        title: I18n.t("Lưu gói chẩn đoán", "Save diagnostics package")
        fileMode: ZFilePicker.SaveFile
        currentFile: Diagnostics.suggestedFile()
        nameFilters: ["Zip (*.zip)"]
        onAccepted: {
            if (Diagnostics.save(selectedFile)) {
                ZaloClient.showNotice(I18n.t("Đã lưu gói chẩn đoán.", "Diagnostics package saved."));
                root.close();
            } else {
                ZaloClient.showNotice(I18n.t("Không lưu được tệp.", "Couldn't save the file."));
            }
        }
    }
}
