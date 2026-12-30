pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Templates as T
import QtQuick.Layouts
import Zalos

Item {
    id: root
    anchors.fill: parent
    property string chosenProfile: ""
    property string chosenName: ""
    property string chosenLabel: ""
    property string chosenColor: ""
    property bool chosenCurrent: false
    property string notice: ""
    signal closeRequested()

    function openActions(anchor: Item): void {
        actions.x = PopupPlacement.mapX(anchor, root, anchor.width, 0) - actions.width;
        actions.y = PopupPlacement.mapY(anchor, root, 0, anchor.height);
        actions.open();
    }

    ZModalScrim {
        onDismissed: root.closeRequested()
    }

    ZModalCard {
        objectName: "accountManagerCard"
        width: Math.min(root.width - Theme.dp(32), Theme.dp(520))
        height: Math.min(root.height - Theme.dp(40), Theme.dp(520))
        title: I18n.t("Quản lý tài khoản", "Manage accounts")
        headerIcon: "group"
        onCloseRequested: root.closeRequested()

        Flickable {
            id: scroller
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: width
            contentHeight: cards.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            T.ScrollBar.vertical: ZScrollBar {}

            GridLayout {
                id: cards
                anchors.horizontalCenter: parent.horizontalCenter
                columns: Math.max(1, Math.floor((scroller.width + Theme.dp(12)) / (Theme.dp(148) + Theme.dp(12))))
                columnSpacing: Theme.dp(12)
                rowSpacing: Theme.dp(12)

                Repeater {
                    model: VariantRowModel { rows: Accounts.all }

                    AccountCard {
                        id: account
                        required property string profile
                        required property string label
                        required property bool running
                        required property bool current
                        objectName: "accountCard_" + (account.profile === "" ? "main" : account.profile)
                        note: account.current ? I18n.t("Đang dùng", "In use")
                              : (account.running ? "" : I18n.t("Chưa mở", "Not open"))
                        hasMenu: true
                        onChosen: {
                            if (account.current) return;
                            Accounts.open(account.profile);
                            root.closeRequested();
                        }
                        onMenuRequested: function(anchor: Item): void {
                            root.chosenProfile = account.profile;
                            root.chosenName = account.name;
                            root.chosenLabel = account.label;
                            root.chosenColor = account.ringColor;
                            root.chosenCurrent = account.current;
                            root.openActions(anchor);
                        }
                    }
                }

                AccountCard {
                    objectName: "accountCardAdd"
                    visible: Accounts.canAdd
                    addNew: true
                    name: I18n.t("Thêm", "Add")
                    detail: ""
                    picture: ""
                    ringColor: "transparent"
                    unread: 0
                    onChosen: {
                        Accounts.add();
                        root.closeRequested();
                    }
                }
            }
        }

        RowLayout {
            visible: Accounts.removing !== ""
            Layout.fillWidth: true
            spacing: Theme.dp(8)
            ZBusyIndicator {
                Layout.preferredWidth: Theme.dp(20)
                Layout.preferredHeight: Theme.dp(20)
                running: Accounts.removing !== ""
            }
            ZText {
                Layout.fillWidth: true
                text: I18n.t("Đang xóa tài khoản…", "Removing the account…")
                elide: Text.ElideRight
            }
        }
        ZText {
            objectName: "accountManagerNotice"
            visible: root.notice !== ""
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: root.notice
            font.pixelSize: Theme.fontSmall
            color: ThemeManager.secondaryTextColor
        }
        ZCheckBox {
            objectName: "managerAskAtStart"
            Layout.fillWidth: true
            text: I18n.t("Hỏi mỗi khi mở Noza", "Ask every time Noza opens")
            checked: Accounts.pickAtStart
            onToggled: function(v: bool) { Accounts.pickAtStart = v; }
        }
    }

    ZPopupMenu {
        id: actions
        objectName: "accountActions"

        contentItem: ColumnLayout {
            spacing: Theme.dp(2)

            ZMenuRow {
                objectName: "accountActionOpen"
                visible: !root.chosenCurrent
                icon: "open_external"
                label: I18n.t("Mở", "Open")
                onTriggered: {
                    actions.close();
                    Accounts.open(root.chosenProfile);
                    root.closeRequested();
                }
            }
            ZMenuRow {
                objectName: "accountActionEdit"
                icon: "edit"
                label: I18n.t("Sửa tên và màu", "Change name and color")
                onTriggered: {
                    actions.close();
                    editDialog.open();
                }
            }
            ZMenuRow {
                objectName: "accountActionShortcut"
                visible: Accounts.canMakeShortcut
                icon: "laptop"
                label: I18n.t("Tạo lối tắt ngoài màn hình", "Create a desktop shortcut")
                onTriggered: {
                    actions.close();
                    root.notice = Accounts.makeShortcut(root.chosenProfile)
                        ? I18n.t("Đã tạo lối tắt ngoài màn hình.", "The shortcut is on the desktop.")
                        : I18n.t("Không tạo được lối tắt.", "Could not create the shortcut.");
                }
            }
            ZMenuRow {
                objectName: "accountActionRemove"
                visible: !root.chosenCurrent
                enabled: Accounts.removing === ""
                danger: true
                icon: "trash"
                label: I18n.t("Xóa khỏi máy này", "Remove from this computer")
                onTriggered: {
                    actions.close();
                    removeDialog.open();
                }
            }
        }
    }

    ZConfirmDialog {
        id: editDialog
        objectName: "accountEditDialog"
        title: I18n.t("Sửa tên và màu", "Change name and color")
        okText: I18n.t("Lưu", "Save")
        onAboutToShow: labelField.text = root.chosenLabel
        onOpened: labelField.forceActiveFocus()

        ZTextField {
            id: labelField
            objectName: "accountLabelField"
            Layout.fillWidth: true
            placeholderText: I18n.t("Tên gợi nhớ, ví dụ: Công việc", "Nickname, for example: Work")
            maximumLength: Accounts.maxLabelLength
        }
        Row {
            spacing: Theme.dp(8)
            Repeater {
                model: Accounts.palette

                Rectangle {
                    id: swatch
                    required property string modelData
                    objectName: "accountColor_" + swatch.modelData
                    width: Theme.dp(24)
                    height: Theme.dp(24)
                    radius: width / 2
                    color: swatch.modelData
                    ZIcon {
                        anchors.centerIn: parent
                        visible: root.chosenColor === swatch.modelData
                        name: "check"
                        size: 14
                        color: Theme.textOnColor
                    }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.chosenColor = swatch.modelData
                    }
                }
            }
        }
        onAccepted: Accounts.decorate(root.chosenProfile, labelField.text, root.chosenColor)
    }

    ZConfirmDialog {
        id: removeDialog
        objectName: "accountRemoveDialog"
        danger: true
        title: I18n.t("Xóa “%1” khỏi máy này?", "Remove “%1” from this computer?").arg(root.chosenName)
        okText: I18n.t("Xóa", "Remove")

        ZText {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: I18n.t("Sẽ bị xóa: tin nhắn, ảnh, tệp và cài đặt mà Noza lưu trên máy này cho tài khoản đó.",
                         "Deleted: the messages, pictures, files and settings that Noza keeps on this computer for that account.")
        }
        ZText {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: I18n.t("Vẫn còn: bản sao lưu, tệp bạn đã lưu ở nơi khác và chính tài khoản Zalo.",
                         "Kept: backups, files you saved elsewhere and the Zalo account itself.")
        }
        onAccepted: {
            root.notice = "";
            Accounts.remove(root.chosenProfile);
        }
    }

    Connections {
        target: Accounts
        function onRemoved(done: bool): void {
            root.notice = done
                ? I18n.t("Đã xóa tài khoản khỏi máy này.", "The account was removed from this computer.")
                : I18n.t("Một số tệp chưa xóa được.", "Some files could not be deleted.");
        }
    }
}
