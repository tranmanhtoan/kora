import QtQuick
import Zalos

Text {
    property bool mono: false
    textFormat: Text.PlainText
    font.family: mono ? Theme.fontMonoFamily : Theme.fontFamily
    font.pixelSize: Theme.fontBody
    font.hintingPreference: Qt.platform.os === "windows" ? Font.PreferVerticalHinting : Font.PreferDefaultHinting
    renderTypeQuality: Qt.platform.os === "windows" ? Text.HighRenderTypeQuality : Text.DefaultRenderTypeQuality
    color: ThemeManager.textColor
}
