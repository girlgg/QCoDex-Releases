import QtQuick
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts

Basic.ToolButton {
    id: control
    property string iconName: ""
    implicitHeight: 30
    implicitWidth: Math.max(30, contentItem.implicitWidth + 12)
    padding: 6
    font.pixelSize: 12
    Accessible.name: L10n.text(text)
    contentItem: RowLayout {
        spacing: 5
        UiIcon { visible: control.iconName.length > 0; name: control.iconName; ink: control.enabled ? ViewportStyle.foreground : ViewportStyle.secondary; width: 16; height: 16 }
        Text { visible: control.iconName.length === 0; text: L10n.text(control.text); color: ViewportStyle.foreground; font: control.font }
    }
    background: Rectangle {
        color: control.down || control.checked ? ViewportStyle.selected : control.hovered ? ViewportStyle.hover : ViewportStyle.overlay
        border.color: control.visualFocus ? Theme.accent : ViewportStyle.border
        border.width: control.visualFocus ? 2 : 1
        radius: 5
        opacity: control.enabled ? 1 : 0.55
    }
    Basic.ToolTip.visible: hovered || visualFocus
    Basic.ToolTip.text: L10n.text(text)
    Basic.ToolTip.delay: 450
}
