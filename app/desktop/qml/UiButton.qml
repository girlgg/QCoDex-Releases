import QtQuick
import QtQuick.Controls.Basic as Basic

Basic.Button {
    id: control
    property bool primary: false
    property string displayText: text
    implicitHeight: Math.max(32, contentItem.implicitHeight + 12)
    implicitWidth: Math.max(48, contentItem.implicitWidth + leftPadding + rightPadding)
    padding: 6
    leftPadding: 10
    rightPadding: 10
    font.pixelSize: 13
    Accessible.name: L10n.text(displayText)
    contentItem: Text {
        text: L10n.text(control.displayText)
        font: control.font
        color: !control.enabled ? Theme.disabled : control.primary ? Theme.accentText : control.checked ? Theme.accent : Theme.foreground
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    background: Rectangle {
        color: control.primary && control.enabled ? (control.down ? Qt.darker(Theme.accent, 1.16) : control.hovered ? Qt.darker(Theme.accent, 1.07) : Theme.accent) : control.down || control.checked ? Theme.selection : control.hovered ? Theme.hover : control.flat ? "transparent" : Theme.raised
        radius: 6
        border.width: control.visualFocus || (!control.flat && !control.primary) ? 1 : 0
        border.color: control.visualFocus ? Theme.accent : Theme.border
    }
}
