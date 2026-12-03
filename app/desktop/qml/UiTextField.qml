import QtQuick
import QtQuick.Controls.Basic as Basic

Basic.TextField {
    id: control
    implicitHeight: 32
    leftPadding: 9
    rightPadding: 9
    font.pixelSize: 13
    color: enabled ? Theme.foreground : Theme.disabled
    placeholderTextColor: Theme.secondary
    selectionColor: Theme.selection
    selectedTextColor: Theme.foreground
    background: Rectangle {
        color: control.enabled ? Theme.raised : Theme.panel
        radius: 6
        border.width: 1
        border.color: control.activeFocus ? Theme.accent : Theme.inputBorder
    }
}
