pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

RowLayout {
    id: note
    objectName: "policyNote"
    spacing: Theme.dp(4)

    ZIcon {
        name: "lock"
        size: 12
        color: ThemeManager.secondaryTextColor
    }

    ZText {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: I18n.t("Do tổ chức của bạn quản lý", "Managed by your organisation")
        font.pixelSize: Theme.fontCaption
        color: ThemeManager.secondaryTextColor
    }
}
