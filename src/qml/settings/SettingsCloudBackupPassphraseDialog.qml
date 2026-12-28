pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

SettingsCloudBackupDialog {
    id: root
    objectName: "cloudPassphraseDialog"
    property string problem: ""
    property bool changed: false

    title: I18n.t("Đổi cụm mật khẩu", "Change passphrase")
    onOpened: fields.focusFirst()

    function save(): void {
        if (!fields.valid || CloudBackup.busy) return;
        root.problem = "";
        CloudBackup.changePassphrase(fields.value);
    }

    SettingsCloudBackupNotice {
        visible: !root.changed
        text: I18n.t("Khóa khôi phục cũ vẫn dùng được. Ai đã giữ bản sao cũ của dữ liệu trên kho vẫn mở được nó bằng cụm mật khẩu cũ.",
                     "The old recovery key keeps working. Anyone who kept an old copy of the stored data can still open it with the old passphrase.")
    }
    SettingsCloudBackupPassphraseFields {
        id: fields
        visible: !root.changed
        onAccepted: root.save()
    }
    SettingsCloudBackupNotice {
        visible: root.problem !== ""
        iconName: "priority_high"
        tone: Theme.badgeRed
        text: root.problem
    }
    SettingsCloudBackupNotice {
        objectName: "cloudPassphraseChanged"
        visible: root.changed
        iconName: "check"
        tone: Theme.onlineGreen
        text: I18n.t("Đã đổi cụm mật khẩu. Lần mở khóa sau hãy dùng cụm mới.", "Passphrase changed. Use the new one next time you unlock.")
    }

    footer: [
        ZButton {
            objectName: "cloudSavePassphraseButton"
            visible: !root.changed
            variant: "accent"
            enabled: fields.valid && !CloudBackup.busy
            text: I18n.t("Đổi", "Change")
            onClicked: root.save()
        },
        ZButton {
            variant: "secondary"
            text: I18n.t("Đóng", "Close")
            onClicked: root.close()
        }
    ]

    Connections {
        target: CloudBackup
        function onOperationFinished(operation: string, ok: bool, message: string): void {
            if (operation !== "change") return;
            root.changed = ok;
            root.problem = ok ? "" : message;
            if (ok) fields.clear();
        }
    }
}
