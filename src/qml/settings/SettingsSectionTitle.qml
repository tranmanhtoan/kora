pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

ZText {
    Layout.fillWidth: true
    font.weight: Font.DemiBold
    font.pixelSize: Theme.fontCaption
    font.capitalization: Font.AllUppercase
    font.letterSpacing: 0.85
    color: ThemeManager.secondaryTextColor
    wrapMode: Text.WordWrap
}
