pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

ColumnLayout {
    id: customizeSection
    property bool compact: false
    spacing: Theme.dp(10)

    component ChoiceCard: Rectangle {
        id: choiceCard
        required property string title
        required property list<string> options
        required property int current
        signal chosen(int index)

        Layout.fillWidth: true
        Layout.preferredWidth: 1
        implicitHeight: choiceColumn.implicitHeight + Theme.dp(24)
        radius: Theme.radiusMedium
        color: ThemeManager.cardBackgroundColor

        ColumnLayout {
            id: choiceColumn
            anchors.left: choiceCard.left
            anchors.right: choiceCard.right
            anchors.top: choiceCard.top
            anchors.margins: Theme.dp(12)
            spacing: Theme.dp(8)

            ZText {
                Layout.fillWidth: true
                text: choiceCard.title
                font.weight: Font.DemiBold
                wrapMode: Text.WordWrap
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.dp(4)

                Repeater {
                    model: choiceCard.options
                    SettingsSegmentedOption {
                        id: choiceOption
                        required property string modelData
                        required property int index
                        objectName: choiceCard.objectName + "Option" + choiceOption.index
                        Layout.preferredWidth: 1
                        label: choiceOption.modelData
                        selected: choiceCard.current === choiceOption.index
                        onChosen: choiceCard.chosen(choiceOption.index)
                    }
                }
            }
        }
    }

    component PreviewRow: Item {
        id: previewRow
        required property string name
        required property string message
        property bool selected: false

        Layout.fillWidth: true
        implicitHeight: Theme.listRowHeight

        Rectangle {
            anchors.fill: parent
            anchors.margins: 1
            visible: previewRow.selected
            radius: Theme.corner(14)
            color: ThemeManager.selectedColor
        }

        ZAvatar {
            id: previewAvatar
            anchors.left: previewRow.left
            anchors.leftMargin: Theme.dp(10)
            anchors.verticalCenter: previewRow.verticalCenter
            size: Theme.listAvatarSize
            name: previewRow.name
        }

        ColumnLayout {
            anchors.left: previewAvatar.right
            anchors.leftMargin: Theme.dp(10)
            anchors.right: previewRow.right
            anchors.rightMargin: Theme.dp(10)
            anchors.verticalCenter: previewRow.verticalCenter
            spacing: Theme.dp(2)

            ZText {
                Layout.fillWidth: true
                text: previewRow.name
                font.pixelSize: Theme.fontBodyLarge
                elide: Text.ElideRight
            }
            ZText {
                Layout.fillWidth: true
                text: previewRow.message
                color: ThemeManager.secondaryTextColor
                elide: Text.ElideRight
            }
        }
    }

    component PreviewBubble: Rectangle {
        id: previewBubble
        required property string message
        property bool mine: false
        readonly property real room: Theme.dp(24)

        Layout.alignment: previewBubble.mine ? Qt.AlignRight : Qt.AlignLeft
        Layout.maximumWidth: previewChat.width * 0.85
        Layout.preferredWidth: Math.min(bubbleText.implicitWidth + previewBubble.room, previewChat.width * 0.85)
        implicitHeight: bubbleText.height + Theme.dp(16)
        radius: Theme.bubbleRadius
        color: previewBubble.mine ? ThemeManager.chatBubbleMine : ThemeManager.chatBubbleTheir

        ZText {
            id: bubbleText
            x: Theme.dp(12)
            y: Theme.dp(8)
            width: Math.max(0, previewBubble.width - previewBubble.room)
            text: previewBubble.message
            font.pixelSize: Theme.fontMessage
            wrapMode: Text.WordWrap
        }
    }

    SettingsSectionTitle { text: I18n.t("Tùy chỉnh theo ý bạn", "Make it yours") }

    Rectangle {
        id: previewCard
        objectName: "appearancePreview"
        Layout.fillWidth: true
        implicitHeight: Math.max(previewList.implicitHeight + Theme.dp(12), previewChat.implicitHeight + Theme.dp(24))
        radius: Theme.radiusMedium
        color: ThemeManager.chatBackgroundColor
        border.color: ThemeManager.borderColor
        border.width: 1
        clip: true

        Rectangle {
            id: previewListPane
            visible: !customizeSection.compact
            anchors.left: previewCard.left
            anchors.top: previewCard.top
            anchors.bottom: previewCard.bottom
            anchors.margins: 1
            width: previewListPane.visible ? Math.round(previewCard.width * Theme.sidebarWidth / Theme.dp(760)) : 0
            topLeftRadius: previewCard.radius - 1
            bottomLeftRadius: previewCard.radius - 1
            color: ThemeManager.surfaceColor

            ColumnLayout {
                id: previewList
                anchors.left: previewListPane.left
                anchors.right: previewListPane.right
                anchors.verticalCenter: previewListPane.verticalCenter
                anchors.margins: Theme.dp(6)
                spacing: 0

                PreviewRow {
                    selected: true
                    name: I18n.t("Hội bạn thân", "Best friends")
                    message: I18n.t("Tối nay ăn gì?", "Dinner tonight?")
                }
                PreviewRow {
                    name: I18n.t("Mẹ", "Mom")
                    message: I18n.t("Về sớm nhé con", "Come home early")
                }
            }
        }

        ColumnLayout {
            id: previewChat
            anchors.left: previewListPane.right
            anchors.right: previewCard.right
            anchors.verticalCenter: previewCard.verticalCenter
            anchors.leftMargin: Theme.dp(12)
            anchors.rightMargin: Theme.dp(12)
            spacing: Theme.dp(6)

            ZText {
                id: previewSender
                Layout.fillWidth: true
                text: I18n.t("Linh", "Lena")
                font.pixelSize: Theme.fontSmall
                font.weight: Font.DemiBold
                color: ThemeManager.coloredNames ? Theme.nameColor(previewSender.text) : ThemeManager.secondaryTextColor
            }
            PreviewBubble { message: I18n.t("Tối nay ăn gì?", "Dinner tonight?") }
            PreviewBubble { mine: true; message: I18n.t("Bún chả đi!", "Let's get noodles!") }
        }
    }

    GridLayout {
        Layout.fillWidth: true
        columns: customizeSection.compact ? 1 : 2
        columnSpacing: Theme.dp(10)
        rowSpacing: Theme.dp(10)

        ChoiceCard {
            objectName: "cornerStyle"
            title: I18n.t("Góc bo", "Corners")
            options: [I18n.t("Ít", "Slight"), I18n.t("Vừa", "Round"), I18n.t("Nhiều", "Extra")]
            current: ThemeManager.cornerStyle
            onChosen: function(index: int): void { ThemeManager.cornerStyle = index; }
        }
        ChoiceCard {
            objectName: "avatarShape"
            title: I18n.t("Ảnh đại diện", "Profile pictures")
            options: [I18n.t("Tròn", "Circle"), I18n.t("Vuông bo", "Square")]
            current: ThemeManager.avatarShape
            onChosen: function(index: int): void { ThemeManager.avatarShape = index; }
        }
        ChoiceCard {
            objectName: "listDensity"
            title: I18n.t("Khoảng cách danh sách chat", "Chat list spacing")
            options: [I18n.t("Gọn", "Tight"), I18n.t("Vừa", "Normal"), I18n.t("Thoáng", "Roomy")]
            current: ThemeManager.listDensity
            onChosen: function(index: int): void { ThemeManager.listDensity = index; }
        }
        ChoiceCard {
            objectName: "listWidth"
            title: I18n.t("Độ rộng danh sách chat", "Chat list width")
            options: [I18n.t("Hẹp", "Narrow"), I18n.t("Vừa", "Normal"), I18n.t("Rộng", "Wide")]
            current: ThemeManager.listWidth
            onChosen: function(index: int): void { ThemeManager.listWidth = index; }
        }
        ChoiceCard {
            objectName: "scrollFeel"
            title: I18n.t("Kiểu cuộn", "Scrolling")
            options: [I18n.t("Tức thì", "Instant"), I18n.t("Gọn", "Crisp"), I18n.t("Êm", "Soft")]
            current: ThemeManager.scrollFeel
            onChosen: function(index: int): void { ThemeManager.scrollFeel = index; }
        }
        ChoiceCard {
            objectName: "scrollSpeed"
            title: I18n.t("Tốc độ cuộn", "Scroll speed")
            options: [I18n.t("Chậm", "Slow"), I18n.t("Vừa", "Normal"), I18n.t("Nhanh", "Fast")]
            current: ThemeManager.scrollSpeed
            onChosen: function(index: int): void { ThemeManager.scrollSpeed = index; }
        }
    }

    SettingsRow {
        objectName: "messageTextSizeRow"
        title: I18n.t("Cỡ chữ tin nhắn", "Message text size")
        subtitle: I18n.t("Chỉ đổi chữ trong tin nhắn và ô soạn", "Only changes messages and the message box")

        ZIconButton {
            objectName: "messageTextSmaller"
            iconName: "minus"
            enabled: ThemeManager.messageTextSize > 12
            opacity: enabled ? 1.0 : 0.4
            tooltip: I18n.t("Nhỏ hơn", "Smaller")
            onClicked: ThemeManager.messageTextSize = ThemeManager.messageTextSize - 1
        }
        ZText {
            objectName: "messageTextSizeValue"
            Layout.preferredWidth: Theme.dp(28)
            horizontalAlignment: Text.AlignHCenter
            text: ThemeManager.messageTextSize
            font.weight: Font.DemiBold
        }
        ZIconButton {
            objectName: "messageTextLarger"
            iconName: "plus"
            enabled: ThemeManager.messageTextSize < 22
            opacity: enabled ? 1.0 : 0.4
            tooltip: I18n.t("Lớn hơn", "Larger")
            onClicked: ThemeManager.messageTextSize = ThemeManager.messageTextSize + 1
        }
    }

    SettingsToggleRow {
        objectName: "coloredNamesRow"
        title: I18n.t("Tên người gửi có màu trong nhóm", "Colored sender names in groups")
        checked: ThemeManager.coloredNames
        onToggled: function(value: bool): void { ThemeManager.coloredNames = value; }
    }

    ZButton {
        objectName: "resetAppearanceButton"
        Layout.alignment: Qt.AlignLeft
        variant: "secondary"
        text: I18n.t("Đặt lại toàn bộ giao diện", "Reset all appearance settings")
        onClicked: resetDialog.open()
    }

    ZConfirmDialog {
        id: resetDialog
        objectName: "resetAppearanceDialog"
        title: I18n.t("Đặt lại giao diện?", "Reset the appearance?")
        okText: I18n.t("Đặt lại", "Reset")
        ZText {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: I18n.t("Giao diện, màu nhấn, phông chữ, tỉ lệ và các tùy chỉnh ở trên sẽ về mặc định. Tin nhắn không bị ảnh hưởng.",
                         "Theme, accent color, font, scale and the options above go back to their defaults. Your messages are not affected.")
        }
        onAccepted: {
            ThemeManager.resetAppearance();
            ZaloClient.interfaceScale = 100;
        }
    }
}
