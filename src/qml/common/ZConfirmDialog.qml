import QtQuick
import QtQuick.Templates as T
import QtQuick.Layouts
import Zalos

ZPopup {
    id: root
    property string title: ""
    property string okText: I18n.t("Đồng ý", "OK")
    property string cancelText: I18n.t("Hủy", "Cancel")
    property bool danger: false
    property bool okEnabled: true
    property bool showCancel: true
    property real maxWidth: 360
    default property alias content: body.data
    signal accepted()
    signal rejected()

    function accept(): void {
        root.close();
        root.accepted();
    }
    function reject(): void {
        root.close();
        root.rejected();
    }

    parent: T.Overlay.overlay
    anchors.centerIn: T.Overlay.overlay
    modal: true
    focus: true
    width: (T.Overlay.overlay && T.Overlay.overlay.width > Theme.dp(24))
           ? Math.min(T.Overlay.overlay.width - Theme.dp(24), Math.max(Theme.dp(240), Theme.dp(root.maxWidth)))
           : Theme.dp(root.maxWidth)
    padding: Theme.spacingLarge
    closePolicy: T.Popup.CloseOnEscape | T.Popup.CloseOnPressOutside

    background: ZSurface {
        border.color: ThemeManager.popupBorderColor
        radius: Theme.corner(12)
    }

    // Pixel snapping moves opposing paddings together without changing their sum.
    implicitHeight: Math.min(viewport.implicitHeight + 2 * verticalPadding,
                             T.Overlay.overlay ? Math.max(0, T.Overlay.overlay.height - Theme.dp(24)) : Infinity)
    contentItem: Flickable {
        id: viewport
        implicitHeight: dialogLayout.implicitHeight
        implicitWidth: dialogLayout.implicitWidth
        contentWidth: width
        contentHeight: dialogLayout.height
        clip: true
        interactive: contentHeight > height
        onVisibleChanged: if (visible) contentY = 0
        boundsBehavior: Flickable.StopAtBounds
        T.ScrollBar.vertical: ZScrollBar {}

        ColumnLayout {
            id: dialogLayout
            width: viewport.width
            height: Math.max(viewport.height, implicitHeight)
            spacing: Theme.spacingMedium
            focus: true
            Keys.onReturnPressed: function(event: KeyEvent) {
                if (!root.okEnabled || (root.danger && (event.modifiers & Qt.ControlModifier) === 0)) return;
                event.accepted = true;
                root.accept();
            }
            Keys.onEnterPressed: function(event: KeyEvent) {
                if (!root.okEnabled || (root.danger && (event.modifiers & Qt.ControlModifier) === 0)) return;
                event.accepted = true;
                root.accept();
            }

            ZText {
                Layout.fillWidth: true
                visible: root.title !== ""
                text: root.title
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontTitle
                font.weight: Font.DemiBold
            }

            ColumnLayout {
                id: body
                Layout.fillWidth: true
                spacing: Theme.dp(10)
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: Theme.spacingTiny
                spacing: Theme.dp(10)
                Item { Layout.fillWidth: true }
                ZButton {
                    visible: root.showCancel
                    variant: "secondary"
                    text: root.cancelText
                    onClicked: root.reject()
                }
                ZButton {
                    variant: root.danger ? "danger" : "primary"
                    text: root.okText
                    enabled: root.okEnabled
                    onClicked: root.accept()
                }
            }
        }
    }
}
