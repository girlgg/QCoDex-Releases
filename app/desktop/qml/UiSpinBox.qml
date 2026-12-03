import QtQuick
import QtQuick.Controls.Basic as Basic

Basic.SpinBox {
    id: control
    implicitWidth: Math.max(100, contentItem.implicitWidth + leftPadding + rightPadding)
    implicitHeight: 32
    leftPadding: 29
    rightPadding: 29
    font.pixelSize: 13
    up.indicator: Rectangle {
        x: control.width - width - 1
        y: 1
        width: 26
        height: control.height - 2
        radius: 5
        color: control.up.pressed ? Theme.selection : control.up.hovered ? Theme.hover : "transparent"
        UiIcon {
            anchors.centerIn: parent
            name: "plus"
            width: 14
            height: 14
            ink: parent.enabled ? Theme.secondary : Theme.disabled
        }
    }
    down.indicator: Rectangle {
        x: 1
        y: 1
        width: 26
        height: control.height - 2
        radius: 5
        color: control.down.pressed ? Theme.selection : control.down.hovered ? Theme.hover : "transparent"
        UiIcon {
            anchors.centerIn: parent
            name: "minimize"
            width: 14
            height: 14
            ink: parent.enabled ? Theme.secondary : Theme.disabled
        }
    }
    background: Rectangle {
        color: control.enabled ? Theme.raised : Theme.panel
        radius: 6
        border.width: 1
        border.color: control.visualFocus ? Theme.accent : Theme.inputBorder
    }
}
