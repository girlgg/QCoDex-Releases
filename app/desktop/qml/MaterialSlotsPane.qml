import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

GroupBox {
    id: root
    required property var slotModel
    required property var inspector
    title: L10n.text(qsTrId("ui.MaterialSlotsPane.model_material_slots"))
    implicitHeight: 216
    label: Label { text: L10n.text(root.title); color: Theme.foreground; font.bold: true }
    background: Rectangle { color: Theme.panel; border.color: Theme.border; radius: 4 }
    contentItem: ViewportMaterialSlots {
        slotModel: root.slotModel
        inspector: root.inspector
    }
}
