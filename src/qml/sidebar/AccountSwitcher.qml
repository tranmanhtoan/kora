pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

ColumnLayout {
    id: root
    signal picked()
    signal manageRequested()
    spacing: Theme.dp(2)

    Repeater {
        model: VariantRowModel { rows: Accounts.others }

        Rectangle {
            id: account
            required property string profile
            required property string name
            required property string picture
            required property string ringColor
            required property int unread
            required property bool running
            objectName: "accountRow_" + (account.profile === "" ? "main" : account.profile)

            function open(): void {
                root.picked();
                Accounts.open(account.profile);
            }

            Layout.fillWidth: true
            Layout.preferredHeight: Theme.dp(48)
            implicitWidth: Math.ceil(accountRow.implicitWidth) + Theme.dp(20)
            radius: Theme.radiusSmall
            color: accountMouse.containsMouse ? ThemeManager.hoverColor : ThemeManager.hoverClearColor
            Accessible.role: Accessible.MenuItem
            Accessible.name: I18n.t("Mở tài khoản %1", "Open account %1").arg(account.name)
            Accessible.onPressAction: account.open()

            RowLayout {
                id: accountRow
                anchors.fill: parent
                anchors.leftMargin: Theme.dp(10)
                anchors.rightMargin: Theme.dp(10)
                spacing: Theme.dp(10)

                AccountPicture {
                    size: Theme.dp(32)
                    picture: account.picture
                    name: account.name
                    ringColor: account.ringColor
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    ZText {
                        Layout.fillWidth: true
                        text: account.name !== "" ? account.name : I18n.t("Tài khoản Zalo", "Zalo account")
                        elide: Text.ElideRight
                    }
                    ZText {
                        Layout.fillWidth: true
                        visible: !account.running
                        text: I18n.t("Chưa mở", "Not open")
                        elide: Text.ElideRight
                        font.pixelSize: Theme.fontSmall
                        color: ThemeManager.secondaryTextColor
                    }
                }
                Rectangle {
                    visible: account.unread > 0
                    Layout.preferredHeight: Theme.dp(20)
                    Layout.preferredWidth: Math.max(Theme.dp(20), unreadText.implicitWidth + Theme.dp(10))
                    radius: Theme.dp(10)
                    color: Theme.badgeRed
                    ZText {
                        id: unreadText
                        anchors.centerIn: parent
                        text: account.unread > 99 ? "99+" : TextUtils.numberText(account.unread)
                        color: "#FFFFFF"
                        font.pixelSize: Theme.fontCaption
                        font.weight: Font.DemiBold
                    }
                }
            }

            MouseArea {
                id: accountMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: account.open()
            }
        }
    }

    ZMenuRow {
        objectName: "accountMenuAdd"
        visible: Accounts.canAdd
        icon: "user_add"
        label: I18n.t("Thêm tài khoản", "Add account")
        onTriggered: {
            root.picked();
            Accounts.add();
        }
    }

    ZMenuRow {
        objectName: "accountMenuManage"
        visible: Accounts.several
        icon: "group"
        label: I18n.t("Quản lý tài khoản", "Manage accounts")
        onTriggered: {
            root.picked();
            root.manageRequested();
        }
    }
}
