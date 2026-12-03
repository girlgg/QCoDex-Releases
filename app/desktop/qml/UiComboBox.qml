import QtQuick
import QtQuick.Controls.Basic as Basic

Basic.ComboBox {
    id: control
    // Measure the same localized text as the delegates, including model edits.
    property int textRevision: 0
    readonly property real optionTextWidth: optionMeasurements.childrenRect.width
    readonly property real contentWidth: Math.ceil(optionTextWidth) + leftPadding + rightPadding
    property var optionEnabled: function(index) { return true }
    implicitWidth: contentWidth
    implicitHeight: 32
    Connections {
        target: control.model && typeof control.model.rowCount === "function" ? control.model : null
        ignoreUnknownSignals: true
        function onDataChanged() { control.textRevision++ }
        function onModelReset() { control.textRevision++ }
        function onRowsInserted() { control.textRevision++ }
        function onRowsRemoved() { control.textRevision++ }
        function onLayoutChanged() { control.textRevision++ }
    }
    Column {
        id: optionMeasurements
        visible: false
        Repeater {
            model: control.count
            Text {
                required property int index
                text: {
                    const revision = control.textRevision
                    return L10n.choiceText(control.model, control.textRole, index)
                }
                font: control.font
            }
        }
    }
    font.pixelSize: 13
    leftPadding: 10
    rightPadding: 28
    contentItem: Text {
        text: control.displayText !== control.currentText ? L10n.text(control.displayText) : L10n.choiceText(control.model, control.textRole, control.currentIndex)
        font: control.font
        color: control.enabled ? Theme.foreground : Theme.disabled
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    delegate: Basic.ItemDelegate {
        required property int index
        width: control.popup.availableWidth - menuScroll.implicitWidth
        leftPadding: 8
        rightPadding: 8
        height: Math.max(32, implicitContentHeight + topPadding + bottomPadding)
        enabled: control.optionEnabled(index)
        highlighted: control.highlightedIndex === index
        contentItem: Text {
            text: {
                const revision = control.textRevision
                return L10n.choiceText(control.model, control.textRole, index)
            }
            font: control.font
            wrapMode: Text.Wrap
            color: parent.enabled ? (control.currentIndex === index ? Theme.accent : Theme.foreground) : Theme.disabled
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: 4
            color: parent.highlighted ? Theme.hover : control.currentIndex === parent.index ? Theme.selection : "transparent"
        }
    }
    indicator: UiIcon {
        x: control.width - width - 7
        y: (control.height - height) / 2
        name: "down"
        ink: control.enabled ? Theme.secondary : Theme.disabled
    }
    background: Rectangle {
        color: control.enabled ? Theme.raised : Theme.panel
        radius: 6
        border.width: 1
        border.color: control.visualFocus ? Theme.accent : Theme.inputBorder
    }
    popup: Basic.Popup {
        objectName: control.objectName.length ? control.objectName + ".popup" : ""
        y: control.height + 4
        readonly property Item overlay: Basic.Overlay.overlay
        readonly property real anchorX: overlay ? control.mapToItem(overlay, 0, 0).x : 0
        x: overlay ? Math.max(8 - anchorX, Math.min(0, overlay.width - width - 8 - anchorX)) : 0
        width: Math.min(Math.max(control.width, control.optionTextWidth + 16 + 8 + menuScroll.implicitWidth), overlay ? Math.max(1, overlay.width - 16) : control.Screen.width - 16)
        padding: 4
        implicitHeight: Math.min(contentItem.implicitHeight + 8, 320, overlay ? Math.max(1, overlay.height - 16) : 320)
        popupType: Basic.Popup.Item
        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: control.popup.visible ? control.delegateModel : null
            currentIndex: control.highlightedIndex
            Basic.ScrollBar.vertical: Basic.ScrollBar { id: menuScroll }
        }
        background: Rectangle {
            color: Theme.raised
            radius: 7
            border.color: Theme.border
        }
    }
}
