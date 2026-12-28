pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Zalos

ZDialog {
    id: root
    parent: T.Overlay.overlay
    x: root.parent ? Math.round((root.parent.width - root.width) / 2) : 0
    y: Math.round((root.overlayHeight - root.height) / 2)
    width: Math.round(Math.min(Theme.dp(520), (root.parent ? root.parent.width : Theme.dp(552)) - Theme.dp(32)))
    closePolicy: T.Popup.CloseOnEscape
    focus: true
    contentSpacing: Theme.dp(12)

    readonly property real overlayHeight: root.parent ? root.parent.height : 0
    default property alias body: bodyColumn.data
    property alias footer: footerFlow.data

    function scrollToTop(): void {
        bodyFlick.contentY = 0;
    }

    content: [
        Flickable {
            id: bodyFlick
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(bodyColumn.implicitHeight, Math.max(Theme.dp(120), root.overlayHeight - Theme.dp(200)))
            contentHeight: bodyColumn.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            T.ScrollBar.vertical: ZScrollBar { policy: T.ScrollBar.AsNeeded }

            ColumnLayout {
                id: bodyColumn
                width: root.availableWidth
                spacing: Theme.dp(10)
            }
        },
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: footerFlow.implicitHeight

            Flow {
                id: footerFlow
                width: root.availableWidth
                layoutDirection: Qt.RightToLeft
                spacing: Theme.dp(8)
            }
        }
    ]
}
