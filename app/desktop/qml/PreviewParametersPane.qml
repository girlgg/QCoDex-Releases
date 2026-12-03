import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Frame {
    id: root
    required property var parameters
    property bool chooseFactory: true
    property bool busy: false
    readonly property var factoryNames: parameters ? parameters.factories : []
    signal applyRequested()
    padding: 8
    background: Rectangle { color: Theme.panel; border.color: Theme.border; radius: 4 }
    PreviewConfigurationDialog { id: configurationDialog; parameters: root.parameters }
    contentItem: ColumnLayout {
        spacing: 8
        RowLayout {
            Layout.fillWidth: true
            Label { text: L10n.text(qsTrId("ui.PreviewParametersPane.read_parameters")); font.bold: true }
            Label { text: L10n.text(root.parameters ? root.parameters.previewerName : ""); color: Theme.secondary; Layout.fillWidth: true; elide: Text.ElideRight }
            UiButton { text: L10n.text("JSON…"); enabled: root.parameters && root.parameters.available; Accessible.name: L10n.text(qsTrId("ui.PreviewParametersPane.edit_complete_preview_configuration_json")); onClicked: configurationDialog.open() }
            UiButton { text: L10n.text(qsTrId("ui.ExportDialog.restore_defaults")); enabled: root.parameters && root.parameters.available; onClicked: root.parameters.restoreDefaults() }
        }
        UiComboBox {
            Layout.fillWidth: true
            visible: root.chooseFactory && root.factoryNames.length > 1
            model: root.factoryNames
            currentIndex: root.parameters ? root.parameters.selectedFactory : -1
            Accessible.name: L10n.text(qsTrId("ui.PreviewParametersPane.preview_mode"))
            onActivated: root.parameters.selectFactory(currentIndex)
        }
        Label {
            Layout.fillWidth: true
            visible: root.parameters && L10n.text(root.parameters.error).length > 0
            text: L10n.text(root.parameters ? root.parameters.error : "")
            textFormat: Text.PlainText
            wrapMode: Text.WrapAnywhere
            color: Theme.secondary
        }
        UiButton { visible: root.parameters && !root.parameters.available && L10n.text(root.parameters.error).length > 0; text: L10n.text(qsTrId("ui.PreviewParametersPane.retry")); onClicked: root.parameters.refresh() }
        Repeater {
            model: root.parameters
            delegate: ColumnLayout {
                id: fieldRow
                required property string parameterKey
                required property var fieldLabel
                required property int kind
                required property string textValue
                required property bool boolValue
                required property bool optionalValue
                required property var fieldError
                required property var rangeText
                Layout.fillWidth: true
                spacing: 4
                UiCheckBox {
                    visible: fieldRow.kind === 0
                    text: L10n.text(fieldRow.fieldLabel)
                    checked: fieldRow.boolValue
                    Accessible.name: L10n.text(fieldRow.fieldLabel)
                    Accessible.description: L10n.text(fieldRow.fieldError)
                    onClicked: root.parameters.setBool(fieldRow.parameterKey, checked)
                }
                Label { visible: fieldRow.kind === 1; text: L10n.text(fieldRow.fieldLabel); textFormat: Text.PlainText }
                UiTextField {
                    visible: fieldRow.kind === 1
                    Layout.fillWidth: true
                    text: L10n.text(fieldRow.textValue)
                    placeholderText: L10n.text(fieldRow.optionalValue ? qsTrId("ui.MediaPane.automatic") : "")
                    selectByMouse: true
                    Accessible.name: L10n.text(fieldRow.fieldLabel)
                    Accessible.description: L10n.text(L10n.text(fieldRow.fieldError).length ? fieldRow.fieldError : fieldRow.rangeText)
                    onTextEdited: root.parameters.setText(fieldRow.parameterKey, text)
                    onAccepted: if (root.parameters.valid) root.applyRequested()
                }
                Label {
                    Layout.fillWidth: true
                    visible: L10n.text(fieldRow.fieldError).length > 0
                    text: L10n.text(fieldRow.fieldError)
                    textFormat: Text.PlainText
                    color: Theme.accent
                    wrapMode: Text.WrapAnywhere
                    Accessible.role: Accessible.AlertMessage
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Label { text: L10n.text(qsTrId("ui.PreviewParametersPane.apply_and_read_again_images_are_limited_to_1024_pixels_on_the_longest")); color: Theme.secondary; wrapMode: Text.WordWrap; Layout.fillWidth: true }
            UiButton { text: L10n.text(root.busy ? qsTrId("ui.PreviewParametersPane.reapply") : qsTrId("ui.PreviewParametersPane.apply_and_read")); enabled: root.parameters && root.parameters.valid; onClicked: root.applyRequested() }
        }
        Label {
            Layout.fillWidth: true
            visible: root.parameters && L10n.text(root.parameters.saveError).length > 0
            text: L10n.text(root.parameters ? L10n.format("ui.PreviewParametersPane.read_parameter_settings", [root.parameters.saveError]) : "")
            textFormat: Text.PlainText
            wrapMode: Text.WrapAnywhere
            color: Theme.accent
            Accessible.role: Accessible.AlertMessage
        }
        UiButton { visible: root.parameters && L10n.text(root.parameters.saveError).length > 0 && root.parameters.pending; text: L10n.text(qsTrId("ui.DownloadSettingsPane.retry_saving")); onClicked: root.parameters.retrySave() }
    }
}
