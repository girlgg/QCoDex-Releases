import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

UiDialog {
    id: root
    required property var parameters
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(680, parent ? parent.width - 32 : 680)
    height: Math.min(540, parent ? parent.height - 32 : 540)
    title: L10n.text(qsTrId("ui.ExportConfigurationDialog.export_configuration_json"))
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    onOpened: { editor.text = parameters.configurationJson; editor.forceActiveFocus() }
    contentItem: ColumnLayout {
        Label { Layout.fillWidth: true; text: L10n.text(qsTrId("ui.ExportConfigurationDialog.copy_or_paste_the_complete_configuration_for_the_current_group")); color: Theme.secondary; textFormat: Text.PlainText }
        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            TextArea { id: editor; textFormat: TextEdit.PlainText; wrapMode: TextEdit.WrapAnywhere; selectByMouse: true; font.family: "Cascadia Mono"; color: Theme.foreground; Accessible.name: L10n.text(qsTrId("ui.ExportConfigurationDialog.complete_export_configuration_json")) }
        }
        Label { text: L10n.text(root.parameters ? root.parameters.configurationError : ""); visible: text.length > 0; textFormat: Text.PlainText; color: Theme.accent; wrapMode: Text.WrapAnywhere; Layout.fillWidth: true; Accessible.role: Accessible.AlertMessage }
    }
    footer: DialogButtonBox {
        UiButton { text: L10n.text(qsTrId("ui.CharactersPane.cancel")); DialogButtonBox.buttonRole: DialogButtonBox.RejectRole; onClicked: root.close() }
        UiButton { text: L10n.text(qsTrId("ui.ExportConfigurationDialog.use_configuration")); DialogButtonBox.buttonRole: DialogButtonBox.ApplyRole; onClicked: if (root.parameters.setConfigurationJson(editor.text)) root.close() }
    }
}
