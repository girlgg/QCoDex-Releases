import QtQuick
import QtQuick.Controls.Basic as Basic

Basic.ToolButton {
    id: control
    property string iconName: ""
    readonly property bool closeAction: iconName === "close"
    implicitWidth: iconName.length ? 32 : Math.max(28, contentItem.implicitWidth + 16)
    implicitHeight: 32
    font.pixelSize: 13
    Accessible.name: L10n.text(text)
    contentItem: Item {
        implicitWidth: control.iconName.length ? 18 : label.implicitWidth
        implicitHeight: 18
        UiIcon {
            anchors.centerIn: parent
            visible: control.iconName.length > 0
            name: control.iconName
            ink: !control.enabled ? Theme.disabled : control.closeAction && (control.hovered || control.down) ? Theme.error : control.checked ? Theme.accent : Theme.secondary
            width: control.closeAction ? 14 : 18
            height: width
        }
        Text {
            id: label
            anchors.fill: parent
            visible: !control.iconName.length
            text: L10n.text(control.text)
            font: control.font
            color: !control.enabled ? Theme.disabled : control.checked ? Theme.accent : Theme.foreground
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
    }
    background: Item {
        Rectangle {
            anchors.centerIn: parent
            width: control.closeAction ? 22 : parent.width
            height: control.closeAction ? 22 : parent.height
            color: control.closeAction && (control.hovered || control.down) ? Theme.errorSurface : control.down || control.checked ? Theme.selection : control.hovered ? Theme.hover : "transparent"
            radius: control.closeAction ? 4 : 6
            border.width: control.visualFocus ? 1 : 0
            border.color: Theme.accent
        }
    }
    Basic.ToolTip.visible: hovered && text.length > 0
    Basic.ToolTip.text: L10n.text(text)
    Basic.ToolTip.delay: 600
}
