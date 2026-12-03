import QtQuick
import QtQuick.Controls.Basic as Basic

Basic.CheckBox {
    id: control
    implicitHeight: Math.max(30, implicitContentHeight + topPadding + bottomPadding)
    implicitWidth: labelMetrics.advanceWidth + indicator.width + spacing + leftPadding + rightPadding
    font.pixelSize: 13
    padding: 4
    spacing: 8
    TextMetrics {
        id: labelMetrics
        text: L10n.text(control.text)
        font: control.font
    }
    indicator: Rectangle {
        x: control.leftPadding
        y: (control.height - height) / 2
        width: 16
        height: 16
        radius: 3
        color: control.checked ? Theme.selection : Theme.raised
        border.width: 1
        border.color: control.visualFocus ? Theme.accent : Theme.inputBorder
        UiIcon {
            anchors.centerIn: parent
            width: 14
            height: 14
            name: "check"
            ink: control.enabled ? Theme.accent : Theme.disabled
            visible: control.checkState === Qt.Checked
        }
        Rectangle {
            anchors.centerIn: parent
            width: 8
            height: 2
            color: Theme.accent
            visible: control.checkState === Qt.PartiallyChecked
        }
    }
    contentItem: Text {
        text: L10n.text(control.text)
        font: control.font
        color: control.enabled ? Theme.foreground : Theme.disabled
        leftPadding: control.indicator.width + control.spacing
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
}
