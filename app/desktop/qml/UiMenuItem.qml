import QtQuick
import QtQuick.Controls.Basic as Basic

Basic.MenuItem {
    id: control
    implicitWidth: Math.max(160, contentItem.implicitWidth + leftPadding + rightPadding)
    implicitHeight: 32
    leftPadding: 28
    rightPadding: 24
    font.pixelSize: 13
    contentItem: Text {
        text: L10n.text(control.text.replace(/\(&.\)/g, "").replace(/&/g, ""))
        font: control.font
        color: control.enabled ? Theme.foreground : Theme.disabled
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    indicator: UiIcon {
        x: 6
        y: (control.height - height) / 2
        name: "check"
        visible: control.checked
        ink: Theme.accent
    }
    arrow: UiIcon {
        x: control.width - width - 4
        y: (control.height - height) / 2
        name: "right"
        visible: control.subMenu !== null
    }
    background: Rectangle {
        color: control.highlighted ? Theme.selection : "transparent"
        radius: 4
        border.width: control.visualFocus ? 1 : 0
        border.color: Theme.accent
    }
}
