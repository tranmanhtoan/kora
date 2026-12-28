pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Zalos

SettingsCloudBackupDialog {
    id: root
    objectName: "cloudSetupDialog"
    property string step: "place"
    property string service: ""
    property bool moving: false
    property bool picked: false
    property string recoveryKey: ""
    property string problem: ""
    property bool testPassed: false
    property bool useRecovery: false
    property bool stored: false
    signal recoveryDone()

    readonly property bool busy: CloudBackup.busy
    readonly property bool secretKept: CloudBackup.kind === "s3" && CloudBackup.state !== CloudBackup.NeedsCredentials
    readonly property bool signInReady: root.service === "drive" ? CloudBackup.googleReady : CloudBackup.microsoftReady
    readonly property string serviceName: root.service === "drive" ? "Google Drive" : "OneDrive"
    readonly property bool plainHttp: TextUtils.startsWith(TextUtils.trimmed(endpointInput.text), "http://")

    title: {
        switch (root.step) {
        case "place":
            return root.moving ? I18n.t("Chuyển sang nơi khác", "Move to another place")
                               : I18n.t("Chọn nơi sao lưu", "Choose where to back up");
        case "folder": return I18n.t("Chọn thư mục sao lưu", "Choose the backup folder");
        case "cloud": return root.serviceName;
        case "moved": return I18n.t("Đã chuyển sang nơi mới", "Moved to the new place");
        case "store": return I18n.t("Thông tin kho lưu trữ", "Storage details");
        case "secret": return I18n.t("Mở lại sao lưu", "Resume backup");
        case "create": return I18n.t("Tạo cụm mật khẩu", "Create a passphrase");
        case "unlock": return I18n.t("Mở khóa bản sao lưu", "Unlock the backup");
        case "recovery": return I18n.t("Cất khóa khôi phục", "Save your recovery key");
        }
        return I18n.t("Đã mở khóa", "Unlocked");
    }
    showClose: root.step !== "recovery"
    closePolicy: root.step === "recovery" ? T.Popup.NoAutoClose : T.Popup.CloseOnEscape

    onStepChanged: {
        root.problem = "";
        root.scrollToTop();
        root.focusStep();
    }
    onRecoveryKeyChanged: if (root.recoveryKey !== "") root.step = "recovery"
    onOpened: root.focusStep()
    onClosed: if (CloudBackup.signingIn) CloudBackup.cancel()

    function begin(wanted: string): void {
        root.moving = wanted === "move";
        root.picked = false;
        root.service = CloudBackup.kind === "drive" || CloudBackup.kind === "onedrive" ? CloudBackup.kind : "";
        folderInput.text = CloudBackup.folder;
        CloudBackup.lookForFolders();
        endpointInput.text = Policy.fixed("BackupS3Endpoint", CloudBackup.endpoint);
        bucketInput.text = Policy.fixed("BackupS3Bucket", CloudBackup.bucket);
        regionInput.text = Policy.fixed("BackupS3Region", CloudBackup.region);
        prefixInput.text = Policy.fixed("BackupS3Prefix", CloudBackup.prefix);
        accessInput.text = CloudBackup.accessKey;
        pathStyleBox.checked = CloudBackup.bucket === "" || CloudBackup.pathStyle;
        plainHttpBox.checked = root.plainHttp;
        root.step = root.recoveryKey !== "" ? "recovery" : (root.moving ? "place" : wanted);
        root.open();
    }

    function focusStep(): void {
        switch (root.step) {
        case "place": folderTile.forceActiveFocus(); break;
        case "folder": folderInput.forceActiveFocus(); break;
        case "cloud": signInButton.forceActiveFocus(); break;
        case "moved": doneButton.forceActiveFocus(); break;
        case "store": endpointInput.forceActiveFocus(); break;
        case "secret": secretAgainInput.forceActiveFocus(); break;
        case "create": passphraseFields.focusFirst(); break;
        case "unlock": unlockInput.forceActiveFocus(); break;
        case "recovery": copyButton.forceActiveFocus(); break;
        case "done": doneButton.forceActiveFocus(); break;
        }
    }

    function endpointText(): string {
        const typed = TextUtils.trimmed(endpointInput.text);
        return typed === "" || TextUtils.contains(typed, "://") ? typed : "https://" + typed;
    }

    function madeOf(value: string, marks: string): bool {
        const allowed = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789" + marks;
        for (let i = 0; i < value.length; ++i) {
            if (!TextUtils.contains(allowed, TextUtils.substring(value, i, i + 1))) return false;
        }
        return true;
    }

    function bucketValid(name: string): bool {
        if (name === "" || !root.madeOf(name, "._-")) return false;
        const first = TextUtils.substring(name, 0, 1);
        return root.madeOf(first, "");
    }

    function storeProblem(secret: string): string {
        if (root.endpointText() === "") return I18n.t("Hãy nhập địa chỉ kho (Endpoint).", "Enter the storage address (Endpoint).");
        if (root.plainHttp && !plainHttpBox.checked)
            return I18n.t("Địa chỉ http không được mã hóa. Hãy dùng https, hoặc đánh dấu cho phép bên dưới.",
                          "An http address is not encrypted. Use https, or allow it below.");
        if (!root.bucketValid(TextUtils.trimmed(bucketInput.text)))
            return I18n.t("Tên bucket gồm chữ không dấu, số, dấu chấm, gạch nối hoặc gạch dưới, không có khoảng trắng.",
                          "A bucket name uses plain letters, digits, dots, hyphens or underscores, with no spaces.");
        if (!root.madeOf(TextUtils.trimmed(regionInput.text), "_-"))
            return I18n.t("Vùng (Region) chỉ gồm chữ không dấu, số và gạch nối.", "The region uses plain letters, digits and hyphens only.");
        const folder = "/" + TextUtils.trimmed(prefixInput.text) + "/";
        if (folder !== "//" && (TextUtils.contains(folder, "//") || TextUtils.contains(folder, "/./") || TextUtils.contains(folder, "/../")))
            return I18n.t("Tên thư mục không bắt đầu hay kết thúc bằng \"/\", và không chứa \"//\" hay \"..\".",
                          "The folder cannot start or end with \"/\", or contain \"//\" or \"..\".");
        const access = TextUtils.trimmed(accessInput.text);
        if (access === "" || TextUtils.contains(access, ":"))
            return I18n.t("Hãy chép đúng khóa truy cập (Access Key ID).", "Copy the access key (Access Key ID) exactly.");
        if (secret === "" && !root.secretKept)
            return I18n.t("Hãy nhập khóa bí mật (Secret Access Key).", "Enter the secret key (Secret Access Key).");
        return "";
    }

    function storeConfig(secret: string): var {
        return {
            "kind": "s3",
            "endpoint": root.endpointText(),
            "region": TextUtils.trimmed(regionInput.text) === "" ? "us-east-1" : TextUtils.trimmed(regionInput.text),
            "bucket": TextUtils.trimmed(bucketInput.text),
            "prefix": TextUtils.trimmed(prefixInput.text),
            "accessKey": TextUtils.trimmed(accessInput.text),
            "secretKey": secret,
            "pathStyle": pathStyleBox.checked,
            "allowPlainHttp": root.plainHttp && plainHttpBox.checked
        };
    }

    function testStore(): void {
        root.testPassed = false;
        root.problem = root.storeProblem(secretInput.text);
        if (root.problem === "") CloudBackup.testConnection(root.storeConfig(secretInput.text));
    }

    function saveStore(secret: string): void {
        root.testPassed = false;
        const found = root.storeProblem(secret);
        if (found !== "") {
            if (root.step === "secret") root.step = "store";
            root.problem = found;
            return;
        }
        root.problem = "";
        root.apply(root.storeConfig(secret));
    }

    function apply(config: var): void {
        if (root.moving) CloudBackup.moveStore(config);
        else CloudBackup.setupStore(config);
    }

    function pick(step: string, service: string): void {
        root.service = service;
        root.picked = true;
        root.step = step;
    }

    function saveFolder(): void {
        if (root.busy) return;
        const folder = TextUtils.trimmed(folderInput.text);
        root.problem = folder === "" ? I18n.t("Hãy chọn một thư mục.", "Choose a folder.") : "";
        if (folder !== "") root.apply({"kind": "folder", "folder": folder});
    }

    function createPassphrase(): void {
        if (passphraseFields.valid && !root.busy) CloudBackup.createPassphrase(passphraseFields.value);
    }

    function unlockBackup(): void {
        if (unlockInput.length === 0 || root.busy) return;
        root.problem = "";
        if (root.useRecovery) CloudBackup.useRecoveryKey(unlockInput.text);
        else CloudBackup.unlock(unlockInput.text);
    }

    function afterStore(): void {
        secretInput.text = "";
        secretAgainInput.text = "";
        if (CloudBackup.state === CloudBackup.NeedsPassphrase) root.step = "create";
        else if (CloudBackup.state === CloudBackup.Locked) root.step = "unlock";
        else root.close();
    }

    function afterUnlock(): void {
        unlockInput.text = "";
        if (CloudBackup.lastSuccessTime > 0) root.close();
        else root.step = "done";
    }

    component Label: ZText {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        font.pixelSize: Theme.fontSmall
        color: ThemeManager.secondaryTextColor
        textFormat: Text.PlainText
    }

    component PlaceTile: Rectangle {
        id: tile
        property string iconName: ""
        property string label: ""
        property string caption: ""
        signal chosen()

        implicitHeight: tileColumn.implicitHeight + Theme.dp(24)
        radius: Theme.radiusMedium
        color: tileMouse.containsMouse ? ThemeManager.hoverColor : ThemeManager.cardBackgroundColor
        border.width: tile.activeFocus ? 2 : 1
        border.color: tile.activeFocus || tileMouse.containsMouse ? Theme.zaloBlue : ThemeManager.borderColor
        activeFocusOnTab: true
        Keys.onSpacePressed: function(event: KeyEvent): void {
            tile.chosen();
            event.accepted = true;
        }
        Keys.onReturnPressed: function(event: KeyEvent): void {
            tile.chosen();
            event.accepted = true;
        }
        Accessible.role: Accessible.Button
        Accessible.name: tile.label
        Accessible.description: tile.caption
        Accessible.onPressAction: tile.chosen()

        Column {
            id: tileColumn
            anchors.left: tile.left
            anchors.right: tile.right
            anchors.margins: Theme.dp(6)
            anchors.verticalCenter: tile.verticalCenter
            spacing: Theme.dp(4)
            ZIcon {
                anchors.horizontalCenter: tileColumn.horizontalCenter
                name: tile.iconName
                size: 24
                color: Theme.zaloBlueTonalText
            }
            ZText {
                width: tileColumn.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                font.weight: Font.DemiBold
                textFormat: Text.PlainText
                text: tile.label
            }
            ZText {
                width: tileColumn.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                font.pixelSize: Theme.fontCaption
                color: ThemeManager.secondaryTextColor
                textFormat: Text.PlainText
                text: tile.caption
            }
        }

        MouseArea {
            id: tileMouse
            anchors.fill: tile
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: tile.chosen()
        }
    }

    ColumnLayout {
        visible: root.step === "place"
        Layout.fillWidth: true
        spacing: Theme.dp(8)

        SettingsCloudBackupNotice {
            visible: Policy.demands("BackupRequired") && !root.moving
            text: I18n.t("Tổ chức của bạn yêu cầu bật sao lưu trên máy này.", "Your organisation requires backup on this computer.")
        }
        Label {
            text: root.moving
                ? I18n.t("Bản sao lưu được chép sang nơi mới rồi Kora dùng nơi đó. Dữ liệu ở nơi cũ vẫn giữ nguyên.",
                         "The backup is copied to the new place and Kora uses it from then on. The old place is left as it is.")
                : I18n.t("Tin nhắn được khóa trên máy trước khi gửi đi, nơi lưu không đọc được.",
                         "Messages are locked on this computer before they leave it, so the storage cannot read them.")
        }
        SettingsTileFlow {
            id: placeFlow
            count: 4
            PlaceTile {
                objectName: "cloudPlaceDrive"
                width: placeFlow.tileWidth
                visible: CloudBackup.allowedKinds.includes("drive") || CloudBackup.allowedKinds.includes("folder")
                iconName: "cloud"
                label: "Google Drive"
                caption: I18n.t("Tài khoản Google", "Google account")
                onChosen: root.pick("cloud", "drive")
            }
            PlaceTile {
                objectName: "cloudPlaceOneDrive"
                width: placeFlow.tileWidth
                visible: CloudBackup.allowedKinds.includes("onedrive") || CloudBackup.allowedKinds.includes("folder")
                iconName: "cloud"
                label: "OneDrive"
                caption: I18n.t("Tài khoản Microsoft", "Microsoft account")
                onChosen: root.pick("cloud", "onedrive")
            }
            PlaceTile {
                id: folderTile
                objectName: "cloudPlaceFolder"
                width: placeFlow.tileWidth
                visible: CloudBackup.allowedKinds.includes("folder")
                iconName: "folder"
                label: I18n.t("Thư mục khác", "Another folder")
                caption: I18n.t("USB, ổ mạng, thư mục đồng bộ", "USB, network drive, synced folder")
                onChosen: root.pick("folder", "")
            }
            PlaceTile {
                objectName: "cloudPlaceS3"
                width: placeFlow.tileWidth
                visible: CloudBackup.allowedKinds.includes("s3")
                iconName: "archive"
                label: I18n.t("Kho S3", "S3 storage")
                caption: I18n.t("Kho riêng của bạn", "Your own storage")
                onChosen: root.pick("store", "")
            }
        }
    }

    ColumnLayout {
        visible: root.step === "cloud"
        Layout.fillWidth: true
        spacing: Theme.dp(8)

        Label {
            visible: root.signInReady
            text: I18n.t("Trình duyệt sẽ mở để bạn đăng nhập. Kora chỉ dùng được những tệp do chính Kora tạo ra trong %1.",
                         "Your browser opens so you can sign in. Kora can only use the files it creates itself in %1.")
                .arg(root.serviceName)
        }
        Label {
            objectName: "cloudNoSignIn"
            visible: !root.signInReady
            text: I18n.t("Bản Kora này chưa đăng nhập thẳng vào %1 được. Bạn vẫn sao lưu được qua thư mục %1 trên máy, khi máy đã cài %1.",
                         "This copy of Kora cannot sign in to %1 directly. You can still back up through the %1 folder on this computer, once %1 is installed.")
                .arg(root.serviceName)
        }
        ZButton {
            objectName: "cloudUseFolderButton"
            visible: CloudBackup.allowedKinds.includes("folder")
            variant: "secondary"
            iconName: "folder"
            enabled: !root.busy
            text: I18n.t("Dùng thư mục %1 trên máy", "Use the %1 folder on this computer").arg(root.serviceName)
            onClicked: {
                folderInput.text = "";
                root.pick("folder", root.service);
            }
        }
    }

    ColumnLayout {
        visible: root.step === "folder"
        Layout.fillWidth: true
        spacing: Theme.dp(8)

        Label {
            text: I18n.t("Kora ghi các tệp đã khóa vào thư mục này. Nếu đó là thư mục của OneDrive hoặc Google Drive, chúng tự được đưa lên mạng.",
                         "Kora writes the locked files into this folder. If it is a OneDrive or Google Drive folder, they are uploaded from there.")
        }
        Repeater {
            model: CloudBackup.syncFolders
            ZCheckBox {
                id: found
                objectName: "cloudFoundFolder"
                required property string service
                required property string path
                Layout.fillWidth: true
                round: true
                visible: root.service === "" || found.service === root.service
                checked: folderInput.text === found.path
                text: (found.service === "drive" ? "Google Drive" : "OneDrive") + ": " + found.path
                onToggled: folderInput.text = found.path
            }
        }
        Label { text: I18n.t("Thư mục sao lưu", "Backup folder") }
        ZTextField {
            id: folderInput
            objectName: "cloudFolderInput"
            Layout.fillWidth: true
            onAccepted: root.saveFolder()
        }
        ZButton {
            objectName: "cloudPickFolderButton"
            variant: "secondary"
            iconName: "folder"
            enabled: !root.busy
            text: I18n.t("Chọn thư mục khác…", "Choose another folder…")
            onClicked: folderPicker.open()
        }
        Label {
            text: I18n.t("Máy khác đã sao lưu vào đây? Hãy đợi thư mục đồng bộ xong rồi mới tiếp tục.",
                         "Did another computer already back up here? Wait for the folder to finish syncing before going on.")
        }
    }

    Label {
        objectName: "cloudMovedText"
        visible: root.step === "moved"
        text: I18n.t("Từ giờ Kora sao lưu vào nơi mới. Dữ liệu ở nơi cũ vẫn còn, bạn tự xóa khi không cần nữa.",
                     "Kora backs up to the new place from now on. The data in the old place is still there; delete it yourself when you no longer need it.")
    }

    ColumnLayout {
        visible: root.step === "store"
        Layout.fillWidth: true
        spacing: Theme.dp(6)

        Label {
            text: I18n.t("Chép các giá trị này từ trang quản lý kho của nhà cung cấp.",
                         "Copy these values from your storage provider's console.")
        }
        Label { text: I18n.t("Địa chỉ kho (Endpoint)", "Storage address (Endpoint)") }
        ZTextField {
            id: endpointInput
            objectName: "cloudEndpointInput"
            enabled: !Policy.isLocked("BackupS3Endpoint")
            Layout.fillWidth: true
            placeholderText: "https://s3.example.com"
            onTextEdited: root.testPassed = false
            onAccepted: root.saveStore(secretInput.text)
        }
        Label { text: I18n.t("Tên bucket", "Bucket name") }
        ZTextField {
            id: bucketInput
            objectName: "cloudBucketInput"
            enabled: !Policy.isLocked("BackupS3Bucket")
            Layout.fillWidth: true
            onTextEdited: root.testPassed = false
            onAccepted: root.saveStore(secretInput.text)
        }
        Label { text: I18n.t("Vùng (Region), để trống nếu nhà cung cấp không ghi", "Region, leave empty if your provider lists none") }
        ZTextField {
            id: regionInput
            objectName: "cloudRegionInput"
            enabled: !Policy.isLocked("BackupS3Region")
            Layout.fillWidth: true
            placeholderText: "us-east-1"
            onTextEdited: root.testPassed = false
            onAccepted: root.saveStore(secretInput.text)
        }
        Label { text: I18n.t("Thư mục trong bucket, không bắt buộc", "Folder inside the bucket, optional") }
        ZTextField {
            id: prefixInput
            objectName: "cloudPrefixInput"
            enabled: !Policy.isLocked("BackupS3Prefix")
            Layout.fillWidth: true
            onTextEdited: root.testPassed = false
            onAccepted: root.saveStore(secretInput.text)
        }
        Label { text: I18n.t("Khóa truy cập (Access Key ID)", "Access key (Access Key ID)") }
        ZTextField {
            id: accessInput
            objectName: "cloudAccessKeyInput"
            Layout.fillWidth: true
            onTextEdited: root.testPassed = false
            onAccepted: root.saveStore(secretInput.text)
        }
        Label { text: I18n.t("Khóa bí mật (Secret Access Key)", "Secret key (Secret Access Key)") }
        ZTextField {
            id: secretInput
            objectName: "cloudSecretKeyInput"
            Layout.fillWidth: true
            echoMode: TextInput.Password
            inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
            placeholderText: root.secretKept ? I18n.t("Để trống để giữ khóa đang dùng", "Leave empty to keep the current key") : ""
            onTextEdited: root.testPassed = false
            onAccepted: root.saveStore(secretInput.text)
        }
        ZCheckBox {
            id: pathStyleBox
            objectName: "cloudPathStyleBox"
            Layout.fillWidth: true
            text: I18n.t("Kiểu địa chỉ path-style (để nguyên nếu không chắc)", "Path-style addresses (leave as is if unsure)")
            onToggled: function(v: bool): void { pathStyleBox.checked = v; root.testPassed = false; }
        }
        ZCheckBox {
            id: plainHttpBox
            objectName: "cloudPlainHttpBox"
            Layout.fillWidth: true
            visible: root.plainHttp
            text: I18n.t("Cho phép http không mã hóa (chỉ dùng cho kho trong mạng nhà bạn)",
                         "Allow unencrypted http (only for storage on your own network)")
            onToggled: function(v: bool): void { plainHttpBox.checked = v; root.testPassed = false; }
        }
    }

    ColumnLayout {
        visible: root.step === "secret"
        Layout.fillWidth: true
        spacing: Theme.dp(6)

        Label {
            text: CloudBackup.keyringAvailable
                ? I18n.t("Không đọc được khóa bí mật đã lưu. Sao lưu đang tạm dừng cho tới khi bạn nhập lại.",
                         "The saved secret key could not be read. Backup is paused until you enter it again.")
                : I18n.t("Máy này không có nơi cất mật khẩu an toàn, nên mỗi lần mở Kora bạn cần nhập lại khóa bí mật, rồi cụm mật khẩu. Sao lưu đang tạm dừng.",
                         "This computer has no safe place for passwords, so each time Kora starts you enter the secret key, then your passphrase. Backup is paused.")
        }
        Label {
            text: I18n.t("Kho: %1 · bucket %2", "Storage: %1 · bucket %2").arg(CloudBackup.endpoint).arg(CloudBackup.bucket)
        }
        Label { text: I18n.t("Khóa bí mật (Secret Access Key)", "Secret key (Secret Access Key)") }
        ZTextField {
            id: secretAgainInput
            objectName: "cloudSecretAgainInput"
            Layout.fillWidth: true
            echoMode: TextInput.Password
            inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
            onAccepted: root.saveStore(secretAgainInput.text)
        }
    }

    ColumnLayout {
        visible: root.step === "create"
        Layout.fillWidth: true
        spacing: Theme.dp(8)

        Label {
            text: I18n.t("Tin nhắn được khóa bằng cụm mật khẩu này trước khi rời máy. Ai lấy được dữ liệu trên kho có thể thử đoán nó, nên hãy đặt cụm đủ dài.",
                         "Messages are locked with this passphrase before they leave your computer. Anyone who gets the stored data can try to guess it, so make it long.")
        }
        SettingsCloudBackupNotice {
            text: I18n.t("Nếu mất cả cụm mật khẩu lẫn khóa khôi phục thì mất luôn bản sao lưu. Không ai lấy lại giúp được.",
                         "If you lose both the passphrase and the recovery key, the backup is lost. Nobody can get it back for you.")
        }
        SettingsCloudBackupPassphraseFields {
            id: passphraseFields
            onAccepted: root.createPassphrase()
        }
    }

    ColumnLayout {
        visible: root.step === "unlock"
        Layout.fillWidth: true
        spacing: Theme.dp(8)

        Label {
            text: root.useRecovery ? I18n.t("Nhập khóa khôi phục đã cất khi tạo bản sao lưu.",
                                            "Enter the recovery key you saved when the backup was created.")
                                   : I18n.t("Kho này đã có bản sao lưu. Nhập cụm mật khẩu đã dùng cho nó.",
                                            "This storage already has a backup. Enter the passphrase used for it.")
        }
        ZTextField {
            id: unlockInput
            objectName: "cloudUnlockInput"
            Layout.fillWidth: true
            echoMode: unlockShow.checked ? TextInput.Normal : TextInput.Password
            inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
            placeholderText: root.useRecovery ? I18n.t("Khóa khôi phục", "Recovery key") : I18n.t("Cụm mật khẩu", "Passphrase")
            onAccepted: root.unlockBackup()
        }
        ZCheckBox {
            id: unlockShow
            Layout.fillWidth: true
            text: I18n.t("Hiện chữ đang nhập", "Show what I type")
            onToggled: function(v: bool): void { unlockShow.checked = v; }
        }
        ZButton {
            objectName: "cloudUseRecoveryButton"
            variant: "secondary"
            text: root.useRecovery ? I18n.t("Dùng cụm mật khẩu", "Use the passphrase")
                                   : I18n.t("Quên cụm mật khẩu? Dùng khóa khôi phục", "Forgot it? Use the recovery key")
            onClicked: {
                root.useRecovery = !root.useRecovery;
                unlockInput.text = "";
                root.problem = "";
                unlockInput.forceActiveFocus();
            }
        }
    }

    ColumnLayout {
        visible: root.step === "recovery"
        Layout.fillWidth: true
        spacing: Theme.dp(10)
        Keys.onEscapePressed: closeAnywayDialog.open()

        Label {
            text: I18n.t("Khóa này mở được bản sao lưu khi bạn quên cụm mật khẩu. Nó chỉ hiện một lần này, hãy chép ra giấy hoặc cất vào nơi an toàn ngoài máy này.",
                         "This key opens the backup if you forget the passphrase. It is shown only this once, so write it down or keep it somewhere safe outside this computer.")
        }
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: keyText.implicitHeight + Theme.dp(24)
            radius: Theme.radiusSmall
            color: ThemeManager.inputFillColor
            border.width: 1
            border.color: ThemeManager.controlBorderColor

            ZText {
                id: keyText
                objectName: "cloudRecoveryKey"
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.margins: Theme.dp(12)
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontTitle
                font.weight: Font.DemiBold
                textFormat: Text.PlainText
                text: root.recoveryKey
            }
        }
        Flow {
            Layout.fillWidth: true
            spacing: Theme.dp(8)
            ZButton {
                id: copyButton
                objectName: "cloudCopyKeyButton"
                variant: "secondary"
                iconName: "copy"
                text: I18n.t("Sao chép", "Copy")
                onClicked: {
                    ZaloClient.copyText(root.recoveryKey);
                    saveNote.text = I18n.t("Đã sao chép. Dán vào nơi an toàn rồi chép thứ khác đè lên.",
                                           "Copied. Paste it somewhere safe, then copy something else over it.");
                }
            }
            ZButton {
                objectName: "cloudSaveKeyButton"
                variant: "secondary"
                iconName: "download"
                text: I18n.t("Lưu ra tệp…", "Save to a file…")
                onClicked: keyPicker.open()
            }
        }
        Label {
            id: saveNote
            visible: saveNote.text !== ""
        }
        ZCheckBox {
            id: storedBox
            objectName: "cloudStoredBox"
            Layout.fillWidth: true
            checked: root.stored
            text: I18n.t("Tôi đã cất khóa khôi phục ở nơi an toàn", "I have stored the recovery key somewhere safe")
            onToggled: function(v: bool): void { root.stored = v; }
        }
    }

    Label {
        visible: root.step === "done"
        text: I18n.t("Máy này đã mở được bản sao lưu. Bạn có thể lấy tin nhắn từ đó về ngay bây giờ.",
                     "This computer can now open the backup. You can bring its messages here right away.")
    }

    RowLayout {
        visible: root.busy
        Layout.fillWidth: true
        spacing: Theme.dp(10)
        ZBusyIndicator { running: root.busy }
        Label {
            text: CloudBackup.signingIn
                ? I18n.t("Đang chờ bạn đăng nhập trên trình duyệt…", "Waiting for you to sign in in the browser…")
                : (CloudBackup.state === CloudBackup.Moving
                   ? I18n.t("Đang chép bản sao lưu sang nơi mới…", "Copying the backup to the new place…")
                   : I18n.t("Đang làm việc với kho…", "Contacting the storage…"))
        }
    }

    ZProgressBar {
        visible: CloudBackup.state === CloudBackup.Moving
        Layout.fillWidth: true
        value: CloudBackup.progress
    }

    SettingsCloudBackupNotice {
        objectName: "cloudSetupProblem"
        visible: root.problem !== "" && !root.busy
        iconName: "priority_high"
        tone: Theme.badgeRed
        text: root.problem
    }

    SettingsCloudBackupNotice {
        objectName: "cloudTestPassed"
        visible: root.testPassed && root.step === "store"
        iconName: "check"
        tone: Theme.onlineGreen
        text: I18n.t("Kết nối được. Đã thử ghi, đọc và xóa một tệp.", "Connected. Writing, reading and deleting a test file worked.")
    }

    SettingsCloudBackupNotice {
        objectName: "cloudSetupVersioning"
        visible: CloudBackup.versioningEnabled && (root.step === "create" || root.step === "unlock"
                                                   || (root.step === "store" && root.testPassed))
        text: I18n.t("Kho này đang giữ phiên bản cũ của tệp (Versioning): tin bạn thu hồi hoặc xóa vẫn còn trên kho. Nên tắt trong trang quản lý kho trước khi tiếp tục.",
                     "This storage keeps old file versions (Versioning): messages you recall or delete stay there. Turn it off in your storage console before going on.")
    }

    footer: [
        ZButton {
            objectName: "cloudContinueButton"
            visible: root.step === "store" || root.step === "secret" || root.step === "folder"
            variant: "accent"
            enabled: !root.busy
            text: root.moving ? I18n.t("Chuyển sang đây", "Move here") : I18n.t("Tiếp tục", "Continue")
            onClicked: {
                if (root.step === "folder") root.saveFolder();
                else root.saveStore(root.step === "secret" ? secretAgainInput.text : secretInput.text);
            }
        },
        ZButton {
            id: signInButton
            objectName: "cloudSignInButton"
            visible: root.step === "cloud" && root.signInReady && CloudBackup.allowedKinds.includes(root.service)
            variant: "accent"
            enabled: !root.busy
            text: root.service === "drive" ? I18n.t("Đăng nhập Google", "Sign in with Google")
                                           : I18n.t("Đăng nhập Microsoft", "Sign in with Microsoft")
            onClicked: {
                root.problem = "";
                CloudBackup.signIn(root.service, root.moving);
            }
        },
        ZButton {
            objectName: "cloudCancelWorkButton"
            visible: CloudBackup.signingIn || CloudBackup.state === CloudBackup.Moving
            variant: "secondary"
            text: I18n.t("Hủy", "Cancel")
            onClicked: CloudBackup.cancel()
        },
        ZButton {
            objectName: "cloudTestButton"
            visible: root.step === "store"
            variant: "secondary"
            enabled: !root.busy
            text: I18n.t("Kiểm tra kết nối", "Test connection")
            onClicked: root.testStore()
        },
        ZButton {
            objectName: "cloudBackButton"
            visible: root.picked && !root.busy
                     && (root.step === "store" || root.step === "folder" || root.step === "cloud")
            variant: "secondary"
            text: I18n.t("Quay lại", "Back")
            onClicked: root.step = "place"
        },
        ZButton {
            objectName: "cloudEditStoreButton"
            visible: root.step === "secret" || (root.step === "create" && root.problem !== "")
            variant: "secondary"
            enabled: !root.busy
            text: root.step === "create" ? I18n.t("Đổi thư mục hoặc kho", "Change folder or storage")
                                         : I18n.t("Sửa thông tin kho", "Edit storage")
            onClicked: {
                const change = root.step === "create";
                passphraseFields.clear();
                if (change && CloudBackup.kind !== "s3") {
                    root.pick("place", "");
                    return;
                }
                root.step = "store";
                if (change) prefixInput.forceActiveFocus();
            }
        },
        ZButton {
            objectName: "cloudCreateButton"
            visible: root.step === "create"
            variant: "accent"
            enabled: passphraseFields.valid && !root.busy
            text: I18n.t("Tạo cụm mật khẩu", "Create passphrase")
            onClicked: root.createPassphrase()
        },
        ZButton {
            objectName: "cloudUnlockButton"
            visible: root.step === "unlock"
            variant: "accent"
            enabled: unlockInput.length > 0 && !root.busy
            text: I18n.t("Mở khóa", "Unlock")
            onClicked: root.unlockBackup()
        },
        ZButton {
            objectName: "cloudRecoveryDoneButton"
            visible: root.step === "recovery"
            variant: "accent"
            enabled: root.stored
            text: CloudBackup.state === CloudBackup.Ready ? I18n.t("Xong và sao lưu ngay", "Done, back up now") : I18n.t("Xong", "Done")
            onClicked: {
                if (CloudBackup.state === CloudBackup.Ready) CloudBackup.backUpNow();
                root.recoveryDone();
                root.close();
            }
        },
        ZButton {
            objectName: "cloudRecoveryCloseButton"
            visible: root.step === "recovery"
            variant: "secondary"
            text: I18n.t("Đóng", "Close")
            onClicked: {
                if (!root.stored) {
                    closeAnywayDialog.open();
                    return;
                }
                root.recoveryDone();
                root.close();
            }
        },
        ZButton {
            id: doneButton
            objectName: "cloudDoneButton"
            visible: root.step === "done" || root.step === "moved"
            variant: "secondary"
            text: root.step === "moved" ? I18n.t("Xong", "Done") : I18n.t("Để sau", "Later")
            onClicked: root.close()
        },
        ZButton {
            objectName: "cloudDoneRestoreButton"
            visible: root.step === "done" && SettingsCloudBackupUi.restorable
            variant: "accent"
            text: I18n.t("Khôi phục tin nhắn…", "Restore messages…")
            onClicked: {
                SettingsCloudBackupUi.restoreRequested();
                root.close();
            }
        }
    ]

    Connections {
        target: CloudBackup
        function onOperationFinished(operation: string, ok: bool, message: string): void {
            switch (operation) {
            case "test":
                root.testPassed = ok;
                root.problem = ok ? "" : message;
                break;
            case "setup":
                if (ok) root.afterStore();
                else root.problem = message;
                break;
            case "move":
                if (ok) {
                    secretInput.text = "";
                    root.step = "moved";
                } else {
                    root.problem = message;
                }
                break;
            case "passphrase":
                if (ok) {
                    passphraseFields.clear();
                    root.step = "done";
                    break;
                }
                if (CloudBackup.state === CloudBackup.Locked) root.step = "unlock";
                root.problem = message;
                break;
            case "unlock":
            case "recovery":
                if (ok) {
                    root.afterUnlock();
                    break;
                }
                if (CloudBackup.state === CloudBackup.NeedsPassphrase) root.step = "create";
                root.problem = message;
                break;
            }
        }
    }

    ZFilePicker {
        id: folderPicker
        fileMode: ZFilePicker.SelectFolder
        title: I18n.t("Chọn thư mục sao lưu", "Choose the backup folder")
        onAccepted: folderInput.text = CloudBackup.proposedFolder(folderPicker.selectedFile)
    }

    ZFilePicker {
        id: keyPicker
        fileMode: ZFilePicker.SaveFile
        title: I18n.t("Lưu khóa khôi phục", "Save the recovery key")
        currentFile: ZaloClient.downloadFileUrl("nola-khoa-khoi-phuc.txt")
        onAccepted: saveNote.text = keyPicker.writeText(root.recoveryKey + "\n")
            ? I18n.t("Đã lưu. Hãy chuyển tệp sang nơi an toàn, đừng để trên máy này.",
                     "Saved. Move the file somewhere safe, off this computer.")
            : I18n.t("Không lưu được tệp. Hãy chọn chỗ khác.", "Could not save the file. Choose another place.")
    }

    ZConfirmDialog {
        id: closeAnywayDialog
        objectName: "cloudCloseAnywayDialog"
        maxWidth: 380
        danger: true
        title: I18n.t("Đóng mà chưa cất khóa?", "Close without saving the key?")
        okText: I18n.t("Đóng dù sao", "Close anyway")
        cancelText: I18n.t("Xem lại khóa", "Back to the key")
        onAccepted: {
            root.recoveryDone();
            root.close();
        }
        ZText {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: I18n.t("Khóa này không hiện lại được. Nếu sau này quên cụm mật khẩu, bạn sẽ không mở được bản sao lưu.",
                         "This key cannot be shown again. If you forget the passphrase later, you cannot open the backup.")
        }
    }
}
