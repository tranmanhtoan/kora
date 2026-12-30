pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Templates as T
import QtQuick.Layouts
import Zalos

ZPopup {
    id: reminderPopup
    required property Item host
    required property ZTextArea input
    property string editingId: ""
    property real tonightMs: 0

    signal listRequested()

    margins: Theme.dp(8)
    width: Math.min(Theme.dp(320), reminderPopup.host.width - Theme.dp(24))
    height: Math.min(reminderCol.implicitHeight + Theme.dp(24), Math.max(Theme.dp(180), reminderPopup.host.height - Theme.dp(40)))
    padding: Theme.dp(12)
    modal: true
    focus: true
    closePolicy: T.Popup.CloseOnEscape | T.Popup.CloseOnPressOutside
    anchors.centerIn: parent
    background: ZSurface {
        border.color: ThemeManager.popupBorderColor
        radius: Theme.radiusMedium
    }

    function openNew(): void {
        reminderPopup.editingId = "";
        scheduleContentInput.text = reminderPopup.input.text;
        ZaloClient.composer.beginMentionCopy(scheduleContentInput.text);
        dateInput.text = TextUtils.formatLocalTime(ZaloClient.chatController.scheduler.presetMs("tomorrow"), "dd/MM/yyyy");
        timeInput.text = "08:00";
        reminderPopup.present();
    }

    function openEdit(entryId: string, body: string, sendAt: real): void {
        reminderPopup.editingId = entryId;
        scheduleContentInput.text = body;
        dateInput.text = TextUtils.formatLocalTime(sendAt, "dd/MM/yyyy");
        timeInput.text = TextUtils.formatLocalTime(sendAt, "HH:mm");
        reminderPopup.present();
    }

    function present(): void {
        reminderPopup.tonightMs = ZaloClient.chatController.scheduler.presetMs("tonight");
        reminderPopup.open();
    }

    function schedule(atMs: real): void {
        if (reminderPopup.editingId !== "") {
            if (ZaloClient.chatController.scheduler.update(reminderPopup.editingId, scheduleContentInput.text, atMs))
                reminderPopup.close();
            else
                ZaloClient.showNotice(I18n.t("Hãy nhập nội dung và chọn thời điểm ở tương lai.", "Enter a message and pick a time in the future."));
            return;
        }
        if (ZaloClient.scheduleMessage(scheduleContentInput.text, atMs)) {
            if (scheduleContentInput.text === reminderPopup.input.text) reminderPopup.input.text = "";
            scheduleContentInput.text = "";
            reminderPopup.close();
        }
    }

    function scheduleExact(): void {
        const atMs = ZaloClient.chatController.scheduler.parseMs(dateInput.text, timeInput.text);
        if (atMs === 0) {
            ZaloClient.showNotice(I18n.t("Ngày hoặc giờ chưa đúng. Ví dụ: 25/12/2026 và 08:30.",
                                         "Check the date and time, for example 25/12/2026 and 08:30."));
            return;
        }
        reminderPopup.schedule(atMs);
    }

    ListModel {
        id: schedPresets
        ListElement { vi: "Sau 15 phút"; en: "In 15 minutes"; offset: 900000; preset: "" }
        ListElement { vi: "Sau 1 giờ"; en: "In 1 hour"; offset: 3600000; preset: "" }
        ListElement { vi: "Tối nay 20:00"; en: "Tonight 20:00"; offset: 0; preset: "tonight" }
        ListElement { vi: "Sáng mai 08:00"; en: "Tomorrow 08:00"; offset: 0; preset: "tomorrow" }
        ListElement { vi: "Sáng thứ Hai 08:00"; en: "Monday 08:00"; offset: 0; preset: "monday" }
    }

    contentItem: Flickable {
        id: reminderFlick
        clip: true
        contentWidth: width
        contentHeight: reminderCol.implicitHeight
        boundsBehavior: Flickable.StopAtBounds

        ColumnLayout {
            id: reminderCol
            width: reminderFlick.contentWidth
            spacing: 8

        ZText {
            text: reminderPopup.editingId !== "" ? I18n.t("Sửa tin đã hẹn", "Edit scheduled message")
                                                 : I18n.t("Hẹn giờ gửi tin nhắn", "Schedule message")
            font.weight: Font.DemiBold
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: Math.min(scheduleContentInput.implicitHeight, Theme.dp(120))
            color: ThemeManager.inputFillColor
            border.color: scheduleContentInput.activeFocus ? Theme.zaloBlue : ThemeManager.borderColor
            border.width: 1
            radius: Theme.corner(4)

            Flickable {
                anchors.fill: parent
                contentWidth: width
                contentHeight: scheduleContentInput.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds

                ZTextArea {
                    id: scheduleContentInput
                    objectName: "scheduleContent"
                    width: parent.width
                    padding: Theme.dp(8)
                    placeholderText: I18n.t("Nội dung tin nhắn...", "Message...")
                    font.pixelSize: Theme.fontSmall
                    onTextChanged: ZaloClient.composer.followMentionCopy(scheduleContentInput.text, scheduleContentInput.cursorPosition)
                }
            }
        }

        ZText {
            text: I18n.t("Gửi lúc:", "Send at:")
            font.pixelSize: Theme.fontCaption
            color: ThemeManager.secondaryTextColor
        }

        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 6
            rowSpacing: 6

            Repeater {
                model: schedPresets
                delegate: Rectangle {
                    id: schedPresetRow
                    required property string vi
                    required property string en
                    required property real offset
                    required property string preset
                    objectName: "schedulePreset" + schedPresetRow.preset
                    Layout.fillWidth: true
                    Layout.preferredHeight: Theme.dp(28)
                    radius: Theme.corner(4)
                    enabled: !TextUtils.isBlank(scheduleContentInput.text)
                             && (schedPresetRow.preset !== "tonight" || reminderPopup.tonightMs > 0)
                    opacity: enabled ? 1 : 0.5
                    color: schedMouse.containsMouse ? ThemeManager.inputFillHoverColor : ThemeManager.inputFillColor
                    border.color: ThemeManager.borderColor
                    border.width: 1

                    ZText {
                        anchors.centerIn: parent
                        text: I18n.t(schedPresetRow.vi, schedPresetRow.en)
                        font.pixelSize: Theme.fontCaption
                    }

                    MouseArea {
                        id: schedMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: reminderPopup.schedule(schedPresetRow.preset !== ""
                                                          ? ZaloClient.chatController.scheduler.presetMs(schedPresetRow.preset)
                                                          : TextUtils.nowMs() + schedPresetRow.offset)
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            ZTextField {
                id: dateInput
                objectName: "scheduleDate"
                Layout.fillWidth: true
                font.pixelSize: Theme.fontSmall
                placeholderText: I18n.t("Ngày/tháng/năm", "Day/month/year")
            }

            ZTextField {
                id: timeInput
                objectName: "scheduleTime"
                Layout.preferredWidth: Theme.dp(64)
                font.pixelSize: Theme.fontSmall
                placeholderText: "08:30"
            }

            ZButton {
                objectName: "scheduleConfirm"
                enabled: !TextUtils.isBlank(scheduleContentInput.text)
                text: reminderPopup.editingId !== "" ? I18n.t("Lưu", "Save") : I18n.t("Hẹn giờ", "Schedule")
                onClicked: reminderPopup.scheduleExact()
            }
        }

        ZText {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: I18n.t("Tin nhắn được gửi từ máy này, nên Noza cần đang mở và đăng nhập vào thời điểm đó.",
                         "The message is sent from this computer, so Noza must be running and signed in at that time.")
            font.pixelSize: Theme.fontCaption
            color: ThemeManager.secondaryTextColor
        }

        ZText {
            id: listLink
            objectName: "scheduleListLink"
            visible: reminderPopup.editingId === ""
            text: I18n.t("Xem tin đã hẹn", "See scheduled messages")
            font.pixelSize: Theme.fontSmall
            color: Theme.zaloBlue
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    reminderPopup.close();
                    reminderPopup.listRequested();
                }
            }
        }
        }
    }
}
