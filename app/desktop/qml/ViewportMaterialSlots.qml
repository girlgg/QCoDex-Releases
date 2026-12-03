import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/** @brief 槽位选择与三个独立显示控件；仅明确打开或双击导航。 */
ColumnLayout {
    id: root
    required property var slotModel
    required property var inspector
    spacing: 4
    ListView {
        id: rows
        objectName: "materialSlotList"
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        model: root.slotModel
        reuseItems: true
        activeFocusOnTab: true
        keyNavigationEnabled: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        Keys.onReturnPressed: if (currentItem && root.inspector) root.inspector.openSlot(currentItem.slot)
        delegate: Rectangle {
            id: row
            required property int index
            required property int slot
            required property var name
            required property bool slotVisible
            required property bool highlighted
            required property bool isolated
            width: ListView.view.width
            height: 34
            color: ListView.isCurrentItem ? Theme.selection : Theme.panel
            border.color: ListView.isCurrentItem && rows.activeFocus ? Theme.accent : "transparent"
            MouseArea {
                anchors.fill: parent
                onClicked: { rows.currentIndex = row.index; rows.forceActiveFocus() }
                onDoubleClicked: if (root.inspector) root.inspector.openSlot(row.slot)
            }
            RowLayout {
                anchors.fill: parent
                spacing: 2
                UiToolButton {
                    objectName: "materialSlotEye" + row.index
                    Layout.preferredWidth: 30
                    implicitHeight: 30
                    text: L10n.format("ui.MaterialSlotsPane.show_material_slot", [row.slot])
                    iconName: row.slotVisible ? "eye" : "eyeOff"
                    checkable: true
                    checked: row.slotVisible
                    onClicked: root.slotModel.setState(row.slot, 0, checked)
                }
                UiCheckBox {
                    objectName: "materialSlotHighlight" + row.index
                    Layout.preferredWidth: 30
                    padding: 3
                    checked: row.highlighted
                    Accessible.name: L10n.format("ui.MaterialSlotsPane.highlight_material_slot", [row.slot])
                    ToolTip.visible: hovered || visualFocus
                    ToolTip.text: Accessible.name
                    onToggled: root.slotModel.setState(row.slot, 1, checked)
                }
                UiCheckBox {
                    objectName: "materialSlotSolo" + row.index
                    Layout.preferredWidth: 30
                    padding: 3
                    checked: row.isolated
                    Accessible.name: L10n.format("ui.ViewportMaterialSlots.solo_material_slot", [row.slot])
                    ToolTip.visible: hovered || visualFocus
                    ToolTip.text: Accessible.name
                    onToggled: root.slotModel.setState(row.slot, 2, checked)
                }
                Label {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    text: L10n.text(row.name)
                    textFormat: Text.PlainText
                    elide: Text.ElideMiddle
                    color: Theme.foreground
                    font.pixelSize: 12
                    ToolTip.visible: nameHover.hovered && truncated
                    ToolTip.text: text
                    HoverHandler { id: nameHover }
                }
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        UiToolButton {
            objectName: "openSelectedMaterial"
            text: qsTrId("ui.AssemblyPane.open")
            enabled: rows.currentItem !== null
            onClicked: root.inspector.openSlot(rows.currentItem.slot)
        }
        Item { Layout.fillWidth: true }
        UiToolButton { text: qsTrId("ui.ViewportMaterialSlots.restore_material_visibility"); enabled: root.slotModel && root.slotModel.count > 0; onClicked: root.slotModel.resetStates() }
    }
}
