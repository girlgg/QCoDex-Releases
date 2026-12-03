import QtQuick
import QtQuick.Controls.Basic as Basic

Basic.Menu {
    id: control
    popupType: Basic.Popup.Item
    padding: 4
    font.pixelSize: 13
    implicitWidth: Math.max(220, implicitContentWidth + leftPadding + rightPadding)
    delegate: UiMenuItem {}
    background: Rectangle {
        color: Theme.raised
        radius: 7
        border.width: 1
        border.color: Theme.border
    }
}
