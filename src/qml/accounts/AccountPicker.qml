pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Templates as T
import QtQuick.Layouts
import Zalos

T.ApplicationWindow {
    id: picker
    property string language: "en"

    visible: true
    width: Theme.dp(720)
    height: Theme.dp(520)
    minimumWidth: Theme.dp(360)
    minimumHeight: Theme.dp(360)
    title: "Noza"
    color: ThemeManager.backgroundColor
    font.family: Theme.fontFamily

    Component.onCompleted: I18n.setLanguage(picker.language)

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.dp(24)
        spacing: Theme.dp(16)

        ZWordmark {
            Layout.alignment: Qt.AlignHCenter
            size: Theme.dp(40)
        }
        ZText {
            Layout.alignment: Qt.AlignHCenter
            text: I18n.t("Chọn tài khoản", "Choose an account")
            font.pixelSize: Theme.fontHeadline
            font.weight: Font.DemiBold
        }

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
                    model: VariantRowModel { rows: Accounts.others }

                    AccountCard {
                        id: account
                        required property string profile
                        objectName: "pickerCard_" + (account.profile === "" ? "main" : account.profile)
                        onChosen: {
                            Accounts.openOnly(account.profile);
                            Qt.quit();
                        }
                    }
                }

                AccountCard {
                    objectName: "pickerAdd"
                    visible: Accounts.canAdd
                    addNew: true
                    name: I18n.t("Thêm", "Add")
                    detail: ""
                    picture: ""
                    ringColor: "transparent"
                    unread: 0
                    onChosen: {
                        Accounts.add();
                        Qt.quit();
                    }
                }
            }
        }

        ZCheckBox {
            objectName: "pickerAskAtStart"
            Layout.alignment: Qt.AlignHCenter
            text: I18n.t("Hỏi mỗi khi mở Noza", "Ask every time Noza opens")
            checked: Accounts.pickAtStart
            onToggled: function(v: bool) { Accounts.pickAtStart = v; }
        }
    }
}
