pragma Singleton
import QtQuick
import Zalos

QtObject {
    id: root
    readonly property bool unlocked: CloudBackup.state === CloudBackup.Ready || CloudBackup.state === CloudBackup.Offline
                                     || CloudBackup.state === CloudBackup.WaitingForChats
                                     || CloudBackup.state === CloudBackup.NeedsConfirmation
                                     || CloudBackup.state === CloudBackup.NotAllowed
    readonly property bool restorable: CloudBackup.state === CloudBackup.Ready || CloudBackup.state === CloudBackup.NeedsConfirmation
                                       || CloudBackup.state === CloudBackup.NotAllowed

    signal setupRequested(step: string)
    signal restoreRequested()
    signal passphraseChangeRequested()
    signal disconnectRequested()
    signal deleteRequested()
    signal deletedChatsRequested()
    signal lossRequested()

    function timeText(ms: real): string {
        return TextUtils.formatLocalTime(ms, "HH:mm dd/MM/yyyy");
    }
}
