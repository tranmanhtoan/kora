import QtQuick
import Zalos

Text {
    property bool mono: false
    textFormat: Text.PlainText
    font.family: mono ? Theme.fontMonoFamily : Theme.fontFamily
    font.pixelSize: Theme.fontBody
    color: ThemeManager.textColor
}
