pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

ColumnLayout {
    id: fields
    readonly property int minLength: 12
    readonly property string value: first.text
    readonly property bool valid: first.length >= fields.minLength && first.text === second.text
    signal accepted()

    Layout.fillWidth: true
    spacing: Theme.dp(6)

    function focusFirst(): void {
        first.forceActiveFocus();
    }

    function clear(): void {
        first.text = "";
        second.text = "";
        show.checked = false;
    }

    ZTextField {
        id: first
        objectName: "cloudPassphraseInput"
        Layout.fillWidth: true
        echoMode: show.checked ? TextInput.Normal : TextInput.Password
        inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
        placeholderText: I18n.t("Cụm mật khẩu mới", "New passphrase")
        onAccepted: second.forceActiveFocus()
    }
    ZText {
        objectName: "cloudPassphraseHint"
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        font.pixelSize: Theme.fontCaption
        color: ThemeManager.secondaryTextColor
        textFormat: Text.PlainText
        text: first.length === 0 ? I18n.t("Ít nhất %1 ký tự. Vài từ không liên quan ghép lại vừa dễ nhớ vừa khó đoán.",
                                          "At least %1 characters. A few unrelated words are easy to remember and hard to guess.").arg(fields.minLength)
            : (first.length < fields.minLength
               ? I18n.t("Còn ngắn, thêm %1 ký tự nữa", "Too short, add %1 more characters").arg(fields.minLength - first.length)
               : (first.length < 16 ? I18n.t("Dùng được, dài hơn sẽ an toàn hơn", "Acceptable, longer is safer")
                                    : I18n.t("Độ dài tốt", "Good length")))
    }
    ZTextField {
        id: second
        objectName: "cloudPassphraseRepeatInput"
        Layout.fillWidth: true
        echoMode: first.echoMode
        inputMethodHints: first.inputMethodHints
        placeholderText: I18n.t("Nhập lại cụm mật khẩu", "Enter the passphrase again")
        onAccepted: if (fields.valid) fields.accepted()
    }
    ZText {
        Layout.fillWidth: true
        visible: second.length > 0 && first.text !== second.text
        wrapMode: Text.WordWrap
        font.pixelSize: Theme.fontCaption
        color: Theme.badgeRed
        text: I18n.t("Hai lần nhập chưa giống nhau", "The two entries do not match")
    }
    ZCheckBox {
        id: show
        Layout.fillWidth: true
        text: I18n.t("Hiện cụm mật khẩu", "Show the passphrase")
        onToggled: function(v: bool): void { show.checked = v; }
    }
}
