import QtQuick
import QtQuick.Controls.Basic as Basic

Basic.TabButton {
    id: control
    implicitWidth: Math.max(64, contentItem.implicitWidth + 24)
    implicitHeight: 32
    padding: 6
    font.pixelSize: 13
    contentItem: Text {
        text: L10n.text(control.text)
        font: control.font
        color: !control.enabled ? Theme.disabled : control.checked ? Theme.accent : Theme.secondary
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    background: Rectangle {
        color: control.checked ? Theme.selection : control.hovered ? Theme.hover : "transparent"
        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 2
            color: control.checked ? Theme.accent : "transparent"
        }
        border.width: control.visualFocus ? 1 : 0
        border.color: Theme.accent
    }
}
