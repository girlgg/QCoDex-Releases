import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Pane {
    id: root
    required property var controller
    padding: 8
    background: Rectangle { color: Theme.background }
        ColumnLayout {
            anchors.fill: parent
            Flow {
                Layout.fillWidth: true
                spacing: 8
                UiButton { text: L10n.text(qsTrId("ui.PreviewPane.open_preview")); enabled: controller && controller.previewParameters.valid; onClicked: controller.readConfiguredPreview() }
                UiButton { text: L10n.text(qsTrId("ui.MediaPane.material_fields")); visible: controller && controller.selected.materialAvailable === true; onClicked: controller.readMaterial(readShaderInputs.checked) }
                UiButton { text: L10n.text(qsTrId("ui.PreviewPane.read_text")); visible: controller && controller.selected.textAvailable === true; enabled: controller && !controller.reading; onClicked: controller.readText() }
                UiButton { text: L10n.text(qsTrId("ui.PreviewPane.inspect_record")); visible: controller && controller.selected.recordAvailable === true; enabled: controller && !controller.reading; onClicked: controller.readRecord() }
                UiButton { text: L10n.text(qsTrId("ui.PreviewPane.references")); enabled: controller && controller.selected.assetId !== undefined; onClicked: controller.showReferences() }
                UiButton { text: L10n.text(qsTrId("ui.AudioPane.cancel_reading")); visible: controller && controller.reading; onClicked: controller.cancelText() }
            }
            Label { text: L10n.text(controller && controller.selected.nativeKey ? controller.selected.type + " · " + controller.selected.nativeKey : qsTrId("ui.PreviewPane.select_an_asset_to_view_information")); textFormat: Text.PlainText; color: Theme.secondary; Layout.fillWidth: true; elide: Text.ElideRight }
            PreviewParametersPane {
                Layout.fillWidth: true
                parameters: controller ? controller.previewParameters : null
                visible: parameters && (parameters.available || L10n.text(parameters.error).length > 0)
                busy: controller && controller.reading
                onApplyRequested: controller.readConfiguredPreview(1024)
            }
            RowLayout {
                UiCheckBox { id: readShaderInputs; text: L10n.text(qsTrId("ui.PreviewPane.read_local_vs_ps_for_material_fields")); visible: controller && controller.selected.materialAvailable === true; checked: false }
            }
            Label { text: L10n.text(controller ? controller.textError : ""); visible: text.length > 0; wrapMode: Text.WrapAnywhere; Layout.fillWidth: true; color: Theme.accent }
            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                TextArea { text: L10n.text(controller ? controller.textValue : ""); readOnly: true; selectByMouse: true; wrapMode: TextEdit.NoWrap; font.family: "Consolas"; placeholderText: L10n.text(qsTrId("ui.PreviewPane.explicitly_opened_models_materials_images_and_maps_remain_in_their_own_panels")); color: Theme.foreground; placeholderTextColor: Theme.secondary }
            }
        }

}
