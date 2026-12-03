import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    required property var parameters
    required property var controller
    Label { text: L10n.text(qsTrId("ui.AnimationExportPage.animation_and_skeleton")); color: Theme.foreground; font.bold: true }
    Label { text: L10n.text(qsTrId("ui.AnimationExportPage.export_using_the_selected_model_s_skeleton_and_reference_pose_fbx_and_gltf")); textFormat: Text.PlainText; color: Theme.secondary; Layout.fillWidth: true; wrapMode: Text.WordWrap }
    ExportFieldsPane { Layout.fillWidth: true; parameters: parent.parameters; controller: parent.controller }
}
