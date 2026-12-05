import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var parameters
    required property var controller
    spacing: 10
    Repeater {
        model: root.parameters
        delegate: ColumnLayout {
            required property string fieldKey
            required property var fieldLabel
            required property bool groupStart
            required property var fieldGroup
            required property var fieldHelp
            required property int fieldKind
            required property string textValue
            required property bool boolValue
            required property var choices
            required property int choiceIndex
            required property bool fieldVisible
            required property var fieldError
            visible: fieldVisible
            Layout.fillWidth: true
            spacing: 4
            Label { visible: groupStart && fieldGroup.length > 0; text: L10n.text(fieldGroup); color: Theme.secondary; font.bold: true; Layout.topMargin: 8 }
            Label { text: L10n.text(fieldLabel); textFormat: Text.PlainText; color: Theme.foreground }
            UiCheckBox { visible: fieldKind === 0; checked: boolValue; enabled: !root.controller.busy; Accessible.name: L10n.text(fieldLabel); onToggled: root.parameters.setBool(fieldKey, checked) }
            UiTextField { visible: fieldKind === 1 || fieldKind === 2; text: L10n.text(textValue); enabled: !root.controller.busy; Layout.fillWidth: true; Accessible.name: L10n.text(fieldLabel); onTextEdited: root.parameters.setText(fieldKey, text) }
            UiComboBox {
                visible: fieldKind === 3
                model: choices
                currentIndex: choiceIndex
                enabled: !root.controller.busy && fieldKey !== "quality"
                Layout.fillWidth: true
                Accessible.name: L10n.text(fieldLabel)
                onActivated: root.parameters.setChoice(fieldKey, currentIndex)
            }
            RowLayout {
                visible: fieldKind === 4
                Layout.fillWidth: true
                UiButton { text: L10n.text(textValue.length ? textValue : qsTrId("ui.ExportFieldsPane.select_binding_model")); enabled: !root.controller.busy; Layout.fillWidth: true; Accessible.name: L10n.text(fieldLabel); onClicked: root.controller.openPicker(fieldKey) }
                UiButton { text: L10n.text(qsTrId("ui.ExportFieldsPane.clear")); enabled: !root.controller.busy; onClicked: root.parameters.clearAsset(fieldKey) }
            }
            ScrollView {
                visible: fieldKind === 5
                Layout.fillWidth: true
                Layout.preferredHeight: 144
                clip: true
                TextArea {
                    text: textValue
                    enabled: !root.controller.busy
                    textFormat: TextEdit.PlainText
                    wrapMode: TextEdit.WrapAnywhere
                    selectByMouse: true
                    font.family: "Cascadia Mono"
                    color: Theme.foreground
                    Accessible.name: L10n.text(fieldLabel)
                    Accessible.description: L10n.text(fieldHelp) + " " + L10n.text(fieldError)
                    KeyNavigation.priority: KeyNavigation.BeforeItem
                    KeyNavigation.tab: clearObject
                    onTextChanged: if (activeFocus) root.parameters.setText(fieldKey, text)
                }
            }
            UiButton {
                id: clearObject
                visible: fieldKind === 5
                text: L10n.text(qsTrId("ui.ExportFieldsPane.clear"))
                enabled: !root.controller.busy
                onClicked: root.parameters.setText(fieldKey, "")
            }
            Label { text: L10n.text(fieldHelp); visible: text.length > 0; textFormat: Text.PlainText; color: Theme.secondary; Layout.fillWidth: true; wrapMode: Text.WrapAnywhere; font.pixelSize: 12 }
            Label { text: L10n.text(fieldError); visible: text.length > 0; textFormat: Text.PlainText; color: Theme.accent; Layout.fillWidth: true; wrapMode: Text.WrapAnywhere; Accessible.role: Accessible.AlertMessage }
        }
    }
}
