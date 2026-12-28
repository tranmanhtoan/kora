import QtQuick
import QtQuick.Layouts
import Zalos

Image {
    id: wordmark
    property real size: 44
    readonly property real aspect: 187.5 / 67.8
    source: ThemeManager.isDarkMode ? "qrc:/Zalos/assets/brand/wordmark-dark.svg" : "qrc:/Zalos/assets/brand/wordmark.svg"
    sourceSize.width: Math.ceil(wordmark.size * wordmark.aspect * Screen.devicePixelRatio)
    sourceSize.height: Math.ceil(wordmark.size * Screen.devicePixelRatio)
    Layout.preferredWidth: wordmark.size * wordmark.aspect
    Layout.preferredHeight: wordmark.size
    Accessible.role: Accessible.StaticText
    Accessible.name: "Kora"
}
