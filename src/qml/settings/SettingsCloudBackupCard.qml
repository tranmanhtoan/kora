pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

Rectangle {
    id: card
    objectName: "cloudBackupCard"
    readonly property int backupState: CloudBackup.state
    readonly property bool configured: CloudBackup.kind !== ""
    readonly property bool signedIn: CloudBackup.kind === "drive" || CloudBackup.kind === "onedrive"
    readonly property string serviceName: CloudBackup.kind === "drive" ? "Google Drive" : "OneDrive"
    readonly property bool running: card.backupState === CloudBackup.BackingUp || card.backupState === CloudBackup.Restoring
                                    || card.backupState === CloudBackup.Moving
    readonly property bool working: card.running || card.backupState === CloudBackup.Working
    readonly property bool failing: CloudBackup.lastError !== "" && card.backupState === CloudBackup.Ready
    readonly property bool asking: CloudBackup.waitingDeletedChats > 0 && SettingsCloudBackupUi.unlocked
    readonly property bool healthy: card.backupState === CloudBackup.Ready && !card.failing && !card.asking
                                    && CloudBackup.lastSuccessTime > 0
    readonly property string primaryAction: {
        switch (card.backupState) {
        case CloudBackup.NotConfigured: return I18n.t("Thiết lập sao lưu…", "Set up backup…");
        case CloudBackup.NeedsCredentials:
            return card.signedIn ? I18n.t("Đăng nhập lại…", "Sign in again…") : I18n.t("Nhập lại khóa…", "Enter the key again…");
        case CloudBackup.NotAllowed: return I18n.t("Chuyển sang nơi khác…", "Move to another place…");
        case CloudBackup.NeedsPassphrase: return I18n.t("Tạo cụm mật khẩu…", "Create a passphrase…");
        case CloudBackup.Locked: return I18n.t("Mở khóa…", "Unlock…");
        case CloudBackup.NeedsConfirmation: return I18n.t("Xem và quyết định…", "Review and decide…");
        case CloudBackup.Ready:
            return card.asking ? I18n.t("Trả lời…", "Answer…") : I18n.t("Sao lưu ngay", "Back up now");
        case CloudBackup.BackingUp:
        case CloudBackup.Restoring:
        case CloudBackup.Moving: return I18n.t("Hủy", "Cancel");
        }
        return "";
    }

    Layout.fillWidth: true
    implicitHeight: column.implicitHeight + Theme.dp(28)
    radius: Theme.radiusMedium
    color: ThemeManager.cardBackgroundColor

    function headline(): string {
        switch (card.backupState) {
        case CloudBackup.Detached: return I18n.t("Sao lưu chưa hoạt động", "Backup is not running");
        case CloudBackup.Unsupported: return I18n.t("Máy này chưa sao lưu được", "This computer cannot back up");
        case CloudBackup.NotConfigured: return I18n.t("Sao lưu đang tắt", "Backup is off");
        case CloudBackup.DatabaseUnavailable: return I18n.t("Chưa sao lưu được", "Cannot back up right now");
        case CloudBackup.NeedsPassphrase: return I18n.t("Chưa bật xong sao lưu", "Backup setup is not finished");
        case CloudBackup.NeedsCredentials:
        case CloudBackup.Locked:
        case CloudBackup.Offline: return I18n.t("Sao lưu đang tạm dừng", "Backup is paused");
        case CloudBackup.WaitingForChats: return I18n.t("Đang chờ, chưa sao lưu", "Waiting, not backing up yet");
        case CloudBackup.NeedsConfirmation: return I18n.t("Sao lưu đã dừng, cần bạn xem", "Backup stopped and needs you");
        case CloudBackup.Working: return I18n.t("Đang xử lý…", "Working…");
        case CloudBackup.BackingUp: return I18n.t("Đang sao lưu…", "Backing up…");
        case CloudBackup.Restoring: return I18n.t("Đang khôi phục…", "Restoring…");
        case CloudBackup.Moving: return I18n.t("Đang chuyển sang nơi mới…", "Moving to the new place…");
        case CloudBackup.NotAllowed: return I18n.t("Sao lưu đang tạm dừng", "Backup is paused");
        }
        if (card.failing) return I18n.t("Sao lưu đang gặp lỗi", "Backup is failing");
        if (card.asking) return I18n.t("Sao lưu chờ bạn trả lời", "Backup is waiting for your answer");
        if (CloudBackup.lastSuccessTime <= 0) return I18n.t("Chưa có bản sao lưu nào từ máy này", "Nothing backed up from this computer yet");
        return I18n.t("Sao lưu đang bật", "Backup is on");
    }

    function detail(): string {
        switch (card.backupState) {
        case CloudBackup.Detached: return I18n.t("Đăng nhập Zalo để dùng sao lưu.", "Sign in to Zalo to use backup.");
        case CloudBackup.Unsupported:
            return I18n.t("Phần mềm mạng của máy quá cũ. Hãy cập nhật hệ điều hành rồi mở lại Kora.",
                          "This computer's network software is too old. Update the system, then reopen Kora.");
        case CloudBackup.NotConfigured:
            return I18n.t("Tin nhắn chưa được sao lưu. Bạn có thể lưu vào Google Drive, OneDrive, một thư mục hoặc kho S3.",
                          "Your messages are not backed up. You can store them in Google Drive, OneDrive, a folder or S3 storage.");
        case CloudBackup.DatabaseUnavailable:
            return I18n.t("Không mở được tin nhắn trên máy trong lần chạy này. Hãy thoát hẳn Kora rồi mở lại.",
                          "The messages on this computer could not be opened this time. Quit Kora completely and reopen it.");
        case CloudBackup.NeedsCredentials:
            if (card.signedIn)
                return I18n.t("Lần đăng nhập %1 đã hết hạn hoặc bị gỡ. Hãy đăng nhập lại để sao lưu tiếp.",
                              "The %1 sign-in expired or was removed. Sign in again to continue.").arg(card.serviceName);
            return CloudBackup.keyringAvailable
                ? I18n.t("Không đọc được khóa bí mật của kho đã lưu trên máy. Hãy nhập lại để sao lưu tiếp.",
                         "The saved secret key of your storage could not be read. Enter it again to continue.")
                : I18n.t("Máy này không có nơi cất mật khẩu an toàn, nên mỗi lần mở Kora bạn cần nhập lại.",
                         "This computer has no safe place for passwords, so you need to enter them each time Kora starts.");
        case CloudBackup.NeedsPassphrase:
            return I18n.t("Đã kết nối được kho. Chưa có gì được sao lưu cho tới khi bạn tạo cụm mật khẩu.",
                          "The storage is connected. Nothing is backed up until you create a passphrase.");
        case CloudBackup.Locked:
            return I18n.t("Nhập cụm mật khẩu hoặc khóa khôi phục để sao lưu tiếp.",
                          "Enter your passphrase or recovery key to continue backing up.");
        case CloudBackup.WaitingForChats:
            return I18n.t("Đang chờ Zalo gửi danh sách trò chuyện ẩn, để không đưa nhầm chúng lên kho. Nếu chờ lâu, hãy thoát hẳn Kora rồi mở lại.",
                          "Waiting for Zalo to send the list of hidden chats, so none is uploaded by mistake. If this takes long, quit Kora and reopen it.");
        case CloudBackup.Offline:
            return I18n.t("Chưa kết nối được với Zalo. Sao lưu sẽ tự tiếp tục khi có kết nối.",
                          "Not connected to Zalo. Backup continues by itself once connected.");
        case CloudBackup.NeedsConfirmation:
            return I18n.t("Số tin trên máy giảm nhiều bất thường, nên bản sao lưu chưa bị ghi đè.",
                          "Far fewer messages are on this computer than before, so the backup was not overwritten.");
        case CloudBackup.Working: return I18n.t("Vui lòng đợi một chút.", "Please wait a moment.");
        case CloudBackup.BackingUp:
        case CloudBackup.Restoring:
        case CloudBackup.Moving:
            return I18n.t("Bạn có thể đóng cửa sổ này, việc đang làm vẫn tiếp tục.", "You can close this window, it keeps going.");
        case CloudBackup.NotAllowed:
            return I18n.t("Tổ chức của bạn không cho sao lưu vào nơi này nữa. Hãy chuyển sang nơi khác; bản cũ vẫn khôi phục được.",
                          "Your organisation no longer allows backing up to this place. Move to another one; the old backup can still be restored.");
        }
        if (card.failing) return I18n.t("Tin mới có thể chưa có trong bản sao lưu. Kora sẽ tự thử lại.",
                                        "New messages may be missing from the backup. Kora will try again.");
        if (card.asking)
            return I18n.t("Bạn đã xóa %1 trò chuyện có trong bản sao lưu. Một phần tin mới chưa được sao lưu cho tới khi bạn trả lời.",
                          "You deleted %1 chats that are in the backup. Some new messages are not backed up until you answer.")
                .arg(CloudBackup.waitingDeletedChats);
        if (CloudBackup.lastSuccessTime <= 0)
            return I18n.t("Lần đầu sẽ tự chạy sau vài phút. Bạn cũng có thể sao lưu ngay.",
                          "The first run starts by itself in a few minutes. You can also start it now.");
        return I18n.t("Tin mới được tự sao lưu sau vài phút khi Kora đang chạy.",
                      "New messages are backed up after a few minutes while Kora is running.");
    }

    function place(): string {
        switch (CloudBackup.kind) {
        case "s3": return I18n.t("Nơi lưu: kho S3 %1 · bucket %2", "Stored in: S3 storage %1 · bucket %2")
                              .arg(CloudBackup.endpoint).arg(CloudBackup.bucket);
        case "folder": return I18n.t("Nơi lưu: thư mục %1", "Stored in: folder %1").arg(CloudBackup.folder);
        case "drive":
        case "onedrive":
            return I18n.t("Nơi lưu: %1", "Stored in: %1")
                .arg(CloudBackup.accountName === "" ? card.serviceName : card.serviceName + " · " + CloudBackup.accountName);
        }
        return "";
    }

    function runPrimary(): void {
        switch (card.backupState) {
        case CloudBackup.NotConfigured: SettingsCloudBackupUi.setupRequested("place"); break;
        case CloudBackup.NeedsCredentials: SettingsCloudBackupUi.setupRequested(card.signedIn ? "cloud" : "secret"); break;
        case CloudBackup.NotAllowed: SettingsCloudBackupUi.setupRequested("move"); break;
        case CloudBackup.NeedsPassphrase: SettingsCloudBackupUi.setupRequested("create"); break;
        case CloudBackup.Locked: SettingsCloudBackupUi.setupRequested("unlock"); break;
        case CloudBackup.NeedsConfirmation: SettingsCloudBackupUi.lossRequested(); break;
        case CloudBackup.Ready:
            if (card.asking) SettingsCloudBackupUi.deletedChatsRequested();
            else CloudBackup.backUpNow();
            break;
        case CloudBackup.BackingUp:
        case CloudBackup.Restoring:
        case CloudBackup.Moving: CloudBackup.cancel(); break;
        }
    }

    ColumnLayout {
        id: column
        anchors.left: card.left
        anchors.right: card.right
        anchors.verticalCenter: card.verticalCenter
        anchors.leftMargin: Theme.dp(16)
        anchors.rightMargin: Theme.dp(12)
        spacing: Theme.dp(10)

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.dp(12)

            Rectangle {
                Layout.alignment: Qt.AlignTop
                Layout.preferredWidth: Theme.dp(36)
                Layout.preferredHeight: Theme.dp(36)
                radius: width / 2
                color: card.healthy ? Theme.onlineGreen
                     : (card.failing || card.backupState === CloudBackup.NeedsConfirmation ? Theme.badgeRed
                        : (card.working ? Theme.zaloBlue
                           : (card.backupState === CloudBackup.NotConfigured || card.backupState === CloudBackup.Detached
                              ? ThemeManager.secondaryTextColor : Theme.warningColor)))

                ZIcon {
                    anchors.centerIn: parent
                    name: card.healthy ? "check" : (card.working ? "refresh"
                        : (card.backupState === CloudBackup.NotConfigured || card.backupState === CloudBackup.Detached ? "cloud" : "priority_high"))
                    size: 20
                    color: Theme.textOnColor
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.dp(2)
                ZText {
                    objectName: "cloudHeadline"
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    font.weight: Font.DemiBold
                    textFormat: Text.PlainText
                    text: card.headline()
                }
                ZText {
                    objectName: "cloudDetail"
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    font.pixelSize: Theme.fontSmall
                    color: ThemeManager.secondaryTextColor
                    textFormat: Text.PlainText
                    text: card.detail()
                }
            }
        }

        ZText {
            objectName: "cloudPlace"
            Layout.fillWidth: true
            visible: card.configured
            wrapMode: Text.Wrap
            font.pixelSize: Theme.fontSmall
            color: ThemeManager.secondaryTextColor
            textFormat: Text.PlainText
            text: card.place()
        }

        ZProgressBar {
            objectName: "cloudProgress"
            visible: card.running
            Layout.fillWidth: true
            value: CloudBackup.progress
        }

        SettingsCloudBackupNotice {
            objectName: "cloudError"
            visible: CloudBackup.lastError !== "" && card.configured && !card.working
            iconName: "priority_high"
            tone: Theme.badgeRed
            text: CloudBackup.lastError
        }

        ZText {
            objectName: "cloudLastSuccess"
            Layout.fillWidth: true
            visible: card.configured
            wrapMode: Text.WordWrap
            font.pixelSize: Theme.fontSmall
            textFormat: Text.PlainText
            text: CloudBackup.lastSuccessTime > 0
                ? I18n.t("Sao lưu thành công lần cuối: %1 · %2 tin nhắn", "Last successful backup: %1 · %2 messages")
                      .arg(SettingsCloudBackupUi.timeText(CloudBackup.lastSuccessTime)).arg(CloudBackup.messageCount)
                : I18n.t("Sao lưu thành công lần cuối: chưa có", "Last successful backup: never")
        }

        ZText {
            objectName: "cloudPending"
            Layout.fillWidth: true
            visible: card.configured && !card.working && CloudBackup.pendingChanges
            wrapMode: Text.WordWrap
            font.pixelSize: Theme.fontSmall
            text: I18n.t("Có thay đổi mới chưa được sao lưu.", "There are new changes that are not backed up yet.")
        }

        SettingsCloudBackupNotice {
            objectName: "cloudDamaged"
            visible: CloudBackup.damagedCount > 0 && card.configured
            text: I18n.t("%1 phần của bản sao lưu bị hỏng và không đọc được.", "%1 parts of the backup are damaged and unreadable.")
                .arg(CloudBackup.damagedCount)
        }

        SettingsCloudBackupNotice {
            objectName: "cloudSkippedMedia"
            visible: CloudBackup.skippedMediaCount > 0 && card.configured
            text: I18n.t("%1 tệp lớn hơn 1 GB không được sao lưu.", "%1 files larger than 1 GB are not backed up.")
                .arg(CloudBackup.skippedMediaCount)
        }

        SettingsCloudBackupNotice {
            objectName: "cloudRecycles"
            visible: CloudBackup.recycles && card.configured
            text: I18n.t("Với OneDrive cá nhân, tệp mà Kora xóa còn nằm trong Thùng rác của OneDrive một thời gian.",
                         "With a personal OneDrive, files Kora deletes stay in the OneDrive recycle bin for a while.")
        }

        SettingsCloudBackupNotice {
            objectName: "cloudVersioning"
            visible: CloudBackup.versioningEnabled && card.configured
            text: I18n.t("Kho đang giữ phiên bản cũ của tệp (Versioning), nên tin đã thu hồi hoặc xóa vẫn còn trên đó. Hãy tắt trong trang quản lý kho.",
                         "The storage keeps old file versions (Versioning), so recalled or deleted messages stay there. Turn it off in your storage console.")
        }

        Flow {
            Layout.fillWidth: true
            spacing: Theme.dp(8)

            ZButton {
                objectName: "cloudPrimaryButton"
                visible: card.primaryAction !== ""
                variant: card.running ? "secondary" : "accent"
                text: card.primaryAction
                onClicked: card.runPrimary()
            }
            ZButton {
                objectName: "cloudRestoreButton"
                visible: SettingsCloudBackupUi.restorable
                variant: "secondary"
                text: I18n.t("Khôi phục…", "Restore…")
                onClicked: SettingsCloudBackupUi.restoreRequested()
            }
            ZButton {
                objectName: "cloudPassphraseButton"
                visible: SettingsCloudBackupUi.unlocked && card.backupState !== CloudBackup.NotAllowed
                variant: "secondary"
                text: I18n.t("Đổi cụm mật khẩu…", "Change passphrase…")
                onClicked: SettingsCloudBackupUi.passphraseChangeRequested()
            }
            ZButton {
                objectName: "cloudStoreButton"
                visible: card.configured && !card.working && !card.signedIn && card.backupState !== CloudBackup.NeedsCredentials
                         && card.backupState !== CloudBackup.Unsupported && card.backupState !== CloudBackup.NotAllowed
                variant: "secondary"
                text: CloudBackup.kind === "folder" ? I18n.t("Đổi thư mục…", "Change folder…")
                                                    : I18n.t("Sửa thông tin kho…", "Edit storage…")
                onClicked: SettingsCloudBackupUi.setupRequested(CloudBackup.kind === "folder" ? "folder" : "store")
            }
            ZButton {
                objectName: "cloudMoveButton"
                visible: SettingsCloudBackupUi.unlocked && card.backupState !== CloudBackup.NotAllowed
                variant: "secondary"
                text: I18n.t("Chuyển sang nơi khác…", "Move to another place…")
                onClicked: SettingsCloudBackupUi.setupRequested("move")
            }
            ZButton {
                objectName: "cloudDisconnectButton"
                visible: card.configured && !card.working && !Policy.demands("BackupRequired")
                variant: "secondary"
                text: I18n.t("Tắt sao lưu…", "Turn backup off…")
                onClicked: SettingsCloudBackupUi.disconnectRequested()
            }
            ZButton {
                objectName: "cloudDeleteButton"
                visible: SettingsCloudBackupUi.unlocked && !Policy.demands("BackupRequired")
                variant: "danger"
                text: I18n.t("Xóa dữ liệu trên kho…", "Delete data in storage…")
                onClicked: SettingsCloudBackupUi.deleteRequested()
            }
        }
    }
}
