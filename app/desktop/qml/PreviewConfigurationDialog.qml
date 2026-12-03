import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

UiDialog {
    id: root
    required property var parameters
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(640, parent ? parent.width - 32 : 640)
    height: Math.min(520, parent ? parent.height - 32 : 520)
    title: L10n.text(qsTrId("ui.PreviewConfigurationDialog.preview_configuration_json"))
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    onOpened: {
        parameters.clearConfigurationError()
        editor.text = parameters.configurationJson
        editor.forceActiveFocus()
    }
    contentItem: ColumnLayout {
        spacing: 8
        Label {
            Layout.fillWidth: true
            text: L10n.text(root.parameters ? L10n.format("ui.PreviewConfigurationDialog.full_configuration", [root.parameters.previewerName]) : qsTrId("ui.PreviewConfigurationDialog.full_configuration_2"))
            font.bold: true
            textFormat: Text.PlainText
        }
        Label {
            Layout.fillWidth: true
            text: L10n.text(qsTrId("ui.PreviewConfigurationDialog.copy_or_paste_json_after_applying_the_configuration_choose_apply_and_read_to"))
            textFormat: Text.PlainText
            color: Theme.secondary
            wrapMode: Text.WordWrap
        }
        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            TextArea {
                id: editor
                selectByMouse: true
                textFormat: TextEdit.PlainText
                wrapMode: TextEdit.WrapAnywhere
                font.family: "Cascadia Mono"
                color: Theme.foreground
                Accessible.name: L10n.text(qsTrId("ui.PreviewConfigurationDialog.complete_preview_configuration_json"))
                Accessible.description: L10n.text(root.parameters ? root.parameters.configurationError : "")
            }
        }
        Label {
            Layout.fillWidth: true
            visible: root.parameters && L10n.text(root.parameters.configurationError).length > 0
            text: L10n.text(root.parameters ? root.parameters.configurationError : "")
            textFormat: Text.PlainText
            color: Theme.accent
            wrapMode: Text.WrapAnywhere
            Accessible.role: Accessible.AlertMessage
        }
    }
    footer: DialogButtonBox {
        UiButton {
            text: L10n.text(qsTrId("ui.CharactersPane.cancel"))
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            onClicked: root.close()
        }
        UiButton {
            text: L10n.text(qsTrId("ui.ExportConfigurationDialog.use_configuration"))
            enabled: root.parameters && root.parameters.available
            DialogButtonBox.buttonRole: DialogButtonBox.ApplyRole
            onClicked: if (root.parameters.setConfigurationJson(editor.text)) root.close()
        }
    }
}
