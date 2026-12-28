pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

Item {
    id: host
    readonly property int backupState: CloudBackup.state
    readonly property int waitingChats: CloudBackup.waitingDeletedChats
    readonly property bool locked: ZaloClient.appLock.locked
    property string recoveryKey: ""
    property bool unlockAsked: false
    property bool setupAsked: false
    property bool lossAsked: false
    property int chatsAsked: 0

    onBackupStateChanged: host.prompt()
    onWaitingChatsChanged: host.prompt()
    onLockedChanged: {
        if (!host.locked) {
            if (host.recoveryKey !== "") host.openSetup("recovery");
            host.prompt();
            return;
        }
        setupLoader.active = false;
        restoreLoader.active = false;
        passphraseLoader.active = false;
        lossDialog.close();
        chatsDialog.close();
        disconnectDialog.close();
        deleteDialog.close();
    }

    function anyOpen(): bool {
        return setupLoader.active || restoreLoader.active || passphraseLoader.active || lossDialog.visible || chatsDialog.visible
            || disconnectDialog.visible || deleteDialog.visible;
    }

    function prompt(): void {
        if (host.backupState === CloudBackup.Detached) {
            host.unlockAsked = false;
            host.setupAsked = false;
            host.lossAsked = false;
            host.chatsAsked = 0;
            return;
        }
        if (host.backupState === CloudBackup.Ready) host.lossAsked = false;
        if (host.waitingChats === 0) host.chatsAsked = 0;
        if (host.locked || host.anyOpen()) return;
        if (!CloudBackup.keyringAvailable && !host.unlockAsked
            && (host.backupState === CloudBackup.NeedsCredentials || host.backupState === CloudBackup.Locked)) {
            host.unlockAsked = true;
            host.openSetup(host.backupState === CloudBackup.Locked ? "unlock"
                           : (CloudBackup.kind === "drive" || CloudBackup.kind === "onedrive" ? "cloud" : "secret"));
        } else if (host.backupState === CloudBackup.NotConfigured && !host.setupAsked && Policy.demands("BackupRequired")) {
            host.setupAsked = true;
            host.openSetup("place");
        } else if (host.backupState === CloudBackup.NeedsConfirmation && !host.lossAsked) {
            host.lossAsked = true;
            lossDialog.open();
        } else if (host.waitingChats > host.chatsAsked && SettingsCloudBackupUi.unlocked) {
            host.chatsAsked = host.waitingChats;
            chatsDialog.open();
        }
    }

    function openSetup(step: string): void {
        if (setupLoader.active) return;
        setupLoader.wanted = step;
        setupLoader.active = true;
    }

    function openRestore(): void {
        restoreLoader.active = true;
        (restoreLoader.item as SettingsCloudBackupRestoreDialog).open();
    }

    Connections {
        target: SettingsCloudBackupUi
        function onSetupRequested(step: string): void { host.openSetup(step); }
        function onRestoreRequested(): void { host.openRestore(); }
        function onPassphraseChangeRequested(): void { passphraseLoader.active = true; }
        function onDisconnectRequested(): void { disconnectDialog.open(); }
        function onDeleteRequested(): void { deleteDialog.open(); }
        function onDeletedChatsRequested(): void { chatsDialog.open(); }
        function onLossRequested(): void { lossDialog.open(); }
    }

    Connections {
        target: CloudBackup
        function onRecoveryKeyReady(recoveryKey: string): void {
            host.recoveryKey = recoveryKey;
            if (!host.locked) host.openSetup("recovery");
        }
        function onRestoreFinished(ok: bool, messagesAdded: int, damaged: int, message: string): void {
            if (host.locked) return;
            host.openRestore();
            (restoreLoader.item as SettingsCloudBackupRestoreDialog).report(ok, messagesAdded, damaged, message);
        }
    }

    Loader {
        id: setupLoader
        property string wanted: "store"
        active: false
        sourceComponent: SettingsCloudBackupSetupDialog {
            recoveryKey: host.recoveryKey
            onRecoveryDone: host.recoveryKey = ""
            onClosed: setupLoader.active = false
        }
        onLoaded: (setupLoader.item as SettingsCloudBackupSetupDialog).begin(setupLoader.wanted)
    }

    Loader {
        id: restoreLoader
        active: false
        sourceComponent: SettingsCloudBackupRestoreDialog {
            onClosed: restoreLoader.active = false
        }
    }

    Loader {
        id: passphraseLoader
        active: false
        sourceComponent: SettingsCloudBackupPassphraseDialog {
            onClosed: passphraseLoader.active = false
        }
        onLoaded: (passphraseLoader.item as SettingsCloudBackupPassphraseDialog).open()
    }

    SettingsCloudBackupDialog {
        id: lossDialog
        objectName: "cloudLossDialog"
        title: I18n.t("Sao lưu tiếp như hiện tại?", "Keep backing up as things are?")

        ZText {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: I18n.t("Những tháng dưới đây còn chưa tới một nửa số tin so với bản sao lưu, mà không phải do thu hồi hay xóa:",
                         "These months have less than half the messages the backup holds, and not because of recalls or deletions:")
        }
        Repeater {
            model: CloudBackup.suspiciousMonths
            ZText {
                objectName: "cloudLossMonth"
                required property string month
                required property int before
                required property int after
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                font.weight: Font.DemiBold
                textFormat: Text.PlainText
                text: I18n.t("Tháng %1/%2: từ %3 còn %4 tin", "Month %1/%2: from %3 down to %4 messages")
                    .arg(TextUtils.substring(month, TextUtils.substring(month, 5, 6) === "0" ? 6 : 5, 7)).arg(TextUtils.substring(month, 0, 4)).arg(before).arg(after)
            }
        }
        SettingsCloudBackupNotice {
            text: I18n.t("Nếu sao lưu tiếp, bản sao lưu của những tháng này bị thay bằng bản ít tin hơn và không lấy lại được. Chưa chắc thì hãy khôi phục trước.",
                         "If you continue, the backup of these months is replaced by the smaller one and cannot be undone. If unsure, restore first.")
        }

        footer: [
            ZButton {
                objectName: "cloudRestoreInsteadButton"
                variant: "accent"
                text: I18n.t("Khôi phục trước…", "Restore first…")
                onClicked: {
                    lossDialog.close();
                    host.openRestore();
                }
            },
            ZButton {
                objectName: "cloudContinueBackupButton"
                variant: "danger"
                text: I18n.t("Vẫn sao lưu tiếp", "Continue anyway")
                onClicked: {
                    CloudBackup.continueBackup();
                    lossDialog.close();
                }
            },
            ZButton {
                variant: "secondary"
                text: I18n.t("Để sau", "Later")
                onClicked: lossDialog.close()
            }
        ]
    }

    SettingsCloudBackupDialog {
        id: chatsDialog
        objectName: "cloudDeletedChatsDialog"
        title: I18n.t("Xóa cả trong bản sao lưu?", "Remove from the backup too?")

        ZText {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: I18n.t("Bạn đã xóa %1 trò chuyện có trong bản sao lưu của máy này.",
                         "You deleted %1 chats that are in this computer's backup.").arg(host.waitingChats)
        }
        ZText {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: I18n.t("Giữ lại thì sau này còn khôi phục được. Xóa khỏi bản sao lưu thì không lấy lại được.",
                         "Keep them and you can restore them later. Remove them and they cannot be recovered.")
        }

        footer: [
            ZButton {
                objectName: "cloudKeepChatsButton"
                variant: "accent"
                enabled: !CloudBackup.busy
                text: I18n.t("Giữ trong bản sao lưu", "Keep in the backup")
                onClicked: {
                    CloudBackup.answerDeletedChats(false);
                    chatsDialog.close();
                }
            },
            ZButton {
                objectName: "cloudRemoveChatsButton"
                variant: "danger"
                enabled: !CloudBackup.busy
                text: I18n.t("Xóa khỏi bản sao lưu", "Remove from backup")
                onClicked: {
                    CloudBackup.answerDeletedChats(true);
                    chatsDialog.close();
                }
            },
            ZButton {
                variant: "secondary"
                text: I18n.t("Để sau", "Later")
                onClicked: chatsDialog.close()
            }
        ]
    }

    ZConfirmDialog {
        id: disconnectDialog
        objectName: "cloudDisconnectDialog"
        maxWidth: 400
        title: I18n.t("Tắt sao lưu trên máy này?", "Turn backup off on this computer?")
        okText: I18n.t("Tắt sao lưu", "Turn off")
        onAccepted: CloudBackup.disconnectStore()
        ZText {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: I18n.t("Tin mới sẽ không được sao lưu nữa và máy quên thông tin kho. Dữ liệu đã tải lên vẫn nằm trên kho. Muốn bật lại, bạn cần thông tin kho và cụm mật khẩu.",
                         "New messages are no longer backed up and this computer forgets the storage. Uploaded data stays there. To turn it on again you need the storage details and passphrase.")
        }
        ZText {
            objectName: "cloudRevokeNote"
            Layout.fillWidth: true
            visible: CloudBackup.kind === "drive" || CloudBackup.kind === "onedrive"
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: CloudBackup.kind === "drive"
                ? I18n.t("Kora vẫn có tên trong tài khoản Google. Muốn gỡ quyền, hãy vào myaccount.google.com/permissions; máy khác dùng cùng tài khoản sẽ phải đăng nhập lại.",
                         "Kora stays listed in your Google account. To remove its access, go to myaccount.google.com/permissions; other computers on the same account then have to sign in again.")
                : I18n.t("Microsoft không cho Kora tự gỡ quyền. Muốn gỡ, hãy vào account.live.com/consent/Manage (tài khoản cá nhân) hoặc myapps.microsoft.com (tài khoản cơ quan).",
                         "Microsoft gives Kora no way to remove its own access. To remove it, go to account.live.com/consent/Manage (personal account) or myapps.microsoft.com (work account).")
        }
    }

    ZConfirmDialog {
        id: deleteDialog
        objectName: "cloudDeleteDialog"
        maxWidth: 400
        danger: true
        title: I18n.t("Xóa dữ liệu trên kho?", "Delete the data in storage?")
        okText: I18n.t("Xóa vĩnh viễn", "Delete for good")
        okEnabled: deleteAck.checked
        onAboutToShow: deleteAck.checked = false
        onAccepted: CloudBackup.deleteRemoteBackup(true)
        ZText {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: I18n.t("Bản sao lưu do máy này tải lên sẽ bị xóa khỏi kho và sao lưu được tắt. Tin nhắn trên máy không bị ảnh hưởng. Bản sao lưu của máy khác và khóa của nó vẫn còn trên kho.",
                         "The backup uploaded by this computer is removed from storage and backup is turned off. Messages here are not touched. Other computers' backups and the key stay in storage.")
        }
        ZText {
            objectName: "cloudDeleteRecycles"
            Layout.fillWidth: true
            visible: CloudBackup.recycles
            wrapMode: Text.Wrap
            text: I18n.t("Với OneDrive cá nhân, tệp đã xóa còn nằm trong Thùng rác của OneDrive một thời gian.",
                         "With a personal OneDrive, deleted files stay in the OneDrive recycle bin for a while.")
        }
        ZCheckBox {
            id: deleteAck
            objectName: "cloudDeleteAck"
            Layout.fillWidth: true
            text: I18n.t("Tôi hiểu dữ liệu đã xóa không lấy lại được", "I understand deleted data cannot be recovered")
            onToggled: function(v: bool): void { deleteAck.checked = v; }
        }
    }
}
