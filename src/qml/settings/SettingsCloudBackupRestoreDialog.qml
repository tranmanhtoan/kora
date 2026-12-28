pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

SettingsCloudBackupDialog {
    id: root
    objectName: "cloudRestoreDialog"
    property bool finished: false
    property bool succeeded: false
    property int added: 0
    property int damaged: 0
    property string message: ""
    readonly property bool running: CloudBackup.state === CloudBackup.Restoring

    title: !root.finished ? I18n.t("Khôi phục tin nhắn", "Restore messages")
        : (root.succeeded ? I18n.t("Đã khôi phục xong", "Restore finished") : I18n.t("Khôi phục chưa xong", "Restore did not finish"))

    function report(ok: bool, messagesAdded: int, damagedParts: int, text: string): void {
        root.finished = true;
        root.succeeded = ok;
        root.added = messagesAdded;
        root.damaged = damagedParts;
        root.message = text;
    }

    ZText {
        Layout.fillWidth: true
        visible: !root.running && !root.finished
        wrapMode: Text.Wrap
        text: I18n.t("Tin nhắn trong bản sao lưu, kể cả từ các máy khác của bạn, được thêm vào máy này. Tin đang có trên máy vẫn giữ nguyên.",
                     "Messages in the backup, including those from your other computers, are added to this one. Messages already here stay.")
    }

    ZText {
        Layout.fillWidth: true
        visible: root.running
        wrapMode: Text.Wrap
        text: I18n.t("Đang tải và thêm tin nhắn. Bạn có thể đóng cửa sổ này, việc khôi phục vẫn tiếp tục.",
                     "Downloading and adding messages. You can close this window, the restore keeps going.")
    }
    ZProgressBar {
        visible: root.running
        Layout.fillWidth: true
        value: CloudBackup.progress
    }

    SettingsCloudBackupNotice {
        objectName: "cloudRestoreError"
        visible: root.finished && !root.succeeded
        iconName: "priority_high"
        tone: Theme.badgeRed
        text: root.message
    }
    ZText {
        objectName: "cloudRestoreCount"
        Layout.fillWidth: true
        visible: root.finished && (root.succeeded || root.added > 0)
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        text: {
            if (root.added > 0) return I18n.t("Đã thêm %1 tin nhắn.", "Added %1 messages.").arg(root.added);
            return root.damaged > 0 ? I18n.t("Không có tin nào mới được thêm.", "No new messages were added.")
                                    : I18n.t("Không có tin nào mới, máy này đã có đủ.", "Nothing new, this computer already has them all.");
        }
    }
    ZText {
        objectName: "cloudRestoreMachines"
        Layout.fillWidth: true
        visible: root.finished && CloudBackup.machineCount > 0
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        text: I18n.t("Đã đọc bản sao lưu của %1 máy.", "Read the backups of %1 computers.").arg(CloudBackup.machineCount)
    }
    SettingsCloudBackupNotice {
        objectName: "cloudRestoreDamaged"
        visible: root.finished && root.damaged > 0
        text: I18n.t("%1 phần của bản sao lưu bị hỏng nên không khôi phục được.", "%1 damaged parts of the backup could not be restored.")
            .arg(root.damaged)
    }
    ZText {
        Layout.fillWidth: true
        visible: root.finished && CloudBackup.state === CloudBackup.NeedsConfirmation
        wrapMode: Text.Wrap
        text: I18n.t("Sao lưu vẫn đang dừng. Hãy tiếp tục khi bạn thấy tin nhắn trên máy đã đủ.",
                     "Backup is still stopped. Continue once the messages on this computer look complete.")
    }

    footer: [
        ZButton {
            objectName: "cloudStartRestoreButton"
            visible: !root.running && !root.finished
            variant: "accent"
            enabled: SettingsCloudBackupUi.restorable
            text: I18n.t("Khôi phục", "Restore")
            onClicked: CloudBackup.restore()
        },
        ZButton {
            objectName: "cloudContinueAfterRestoreButton"
            visible: root.finished && CloudBackup.state === CloudBackup.NeedsConfirmation
            variant: "accent"
            text: I18n.t("Tiếp tục sao lưu", "Continue backup")
            onClicked: {
                CloudBackup.continueBackup();
                root.close();
            }
        },
        ZButton {
            objectName: "cloudRestoreCloseButton"
            variant: "secondary"
            text: I18n.t("Đóng", "Close")
            onClicked: root.close()
        },
        ZButton {
            objectName: "cloudCancelRestoreButton"
            visible: root.running
            variant: "secondary"
            text: I18n.t("Dừng khôi phục", "Stop restoring")
            onClicked: CloudBackup.cancel()
        }
    ]
}
