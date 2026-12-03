import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var inspector
    required property var graphics
    required property var viewportPreferences
    property bool registryActive: false
    property string filter: ""
    readonly property bool hasMatches: fields.count > 0 || parameterList.count > 0
    onRegistryActiveChanged: if (registryActive && inspector && !inspector.opened) inspector.openRegistry()
    onFilterChanged: { appliedQuery = filter; if (inspector) inspector.search(filter) }
    property string appliedQuery: ""
    Binding { target: root.inspector ? root.inspector.rows : null; property: "displayLanguage"; value: L10n.effectiveLanguage }
    Binding { target: root.inspector ? root.inspector.rows : null; property: "showAdvanced"; value: advanced.checked }
    function sourceText(value) {
        const query = appliedQuery.toLowerCase()
        return L10n.text(value).split("\n").map((line, index) => ({line:line, number:index + 1})).filter(row => query.length === 0 || row.line.toLowerCase().includes(query)).map(row => String(row.number).padStart(5, " ") + "  " + row.line).join("\n")
    }
    spacing: 8
    ColumnLayout {
        Layout.fillWidth: true
        spacing: 8
        Flow {
            Layout.fillWidth: true
            spacing: 4
            UiButton { text: L10n.text(qsTrId("ui.MaterialInspectorView.document_materials")); onClicked: root.inspector.openDocument() }
            UiButton { text: L10n.text(qsTrId("ui.MaterialInspectorView.program_registry")); onClicked: root.inspector.openRegistry() }
            UiCheckBox { text: L10n.text(qsTrId("ui.MaterialInspectorView.automatically_load_preview_textures")); checked: root.inspector && root.inspector.automaticImages; onToggled: root.inspector.automaticImages = checked }
            UiButton { text: L10n.text(qsTrId("ui.MaterialInspectorView.upgrade_to_mip_0")); enabled: root.inspector && root.inspector.imageUpgradeAvailable && !root.inspector.imageUpgrading; onClicked: root.inspector.upgradeImages() }
            UiButton { text: L10n.text(qsTrId("ui.MaterialInspectorView.cancel_texture_update")); visible: root.inspector && root.inspector.imageUpgrading; onClicked: root.inspector.cancelImageUpgrade() }
        }
        Label {
            Layout.fillWidth: true
            visible: root.inspector && root.inspector.opened
            text: L10n.text(root.inspector && root.inspector.supportLevel >= 0
                ? [qsTrId("material.support.complete"), qsTrId("material.support.partial_previewable"), qsTrId("material.support.partial_blocked"), qsTrId("material.support.unresolved")][root.inspector.supportLevel]
                : qsTrId("material.support.not_checked"))
            color: Theme.foreground
            font.bold: true
            wrapMode: Text.WordWrap
        }
        RowLayout {
            Layout.fillWidth: true
            BusyIndicator { running: root.inspector && root.inspector.busy; visible: running; Layout.preferredWidth: 24; Layout.preferredHeight: 24 }
            Label { text: L10n.text(root.inspector ? root.inspector.status : ""); color: Theme.secondary; wrapMode: Text.Wrap; Layout.fillWidth: true }
        }
        Label { visible: text.length > 0; text: L10n.text(root.inspector ? root.inspector.error : ""); color: Theme.accent; wrapMode: Text.WrapAnywhere; Layout.fillWidth: true; Accessible.role: Accessible.AlertMessage }
        RowLayout {
            visible: root.inspector && (root.inspector.imageUpgrading || L10n.text(root.inspector.imageUpgradeStatus).length > 0)
            Layout.fillWidth: true
            BusyIndicator { running: root.inspector.imageUpgrading; visible: running; Layout.preferredWidth: 24; Layout.preferredHeight: 24 }
            Label { text: L10n.text(root.inspector ? root.inspector.imageUpgradeStatus : ""); color: Theme.secondary; Layout.fillWidth: true; wrapMode: Text.WrapAnywhere }
        }
        RowLayout {
            visible: parameterList.count > 0 || (root.inspector && root.inspector.previewPreparing)
            Layout.fillWidth: true
            Label { text: L10n.text(L10n.format("ui.MaterialInspectorView.preview_parameters", [(root.inspector && root.inspector.previewModified ? qsTrId("ui.MaterialInspectorView.modified") : "")])); font.bold: true; color: Theme.foreground; Layout.fillWidth: true }
            BusyIndicator { running: root.inspector && root.inspector.previewPreparing; visible: running; Layout.preferredWidth: 24; Layout.preferredHeight: 24; Accessible.name: L10n.text(qsTrId("ui.MaterialInspectorView.preparing_material_preview_overrides")) }
            UiButton { text: L10n.text(qsTrId("ui.MaterialInspectorView.reset_current_material")); enabled: root.inspector && root.inspector.previewModified; onClicked: root.inspector.resetParameters() }
        }
        Label { visible: text.length > 0; text: L10n.text(root.inspector ? root.inspector.previewError : ""); color: Theme.accent; wrapMode: Text.WrapAnywhere; Layout.fillWidth: true; Accessible.role: Accessible.AlertMessage }
        ListView {
            id: parameterList
            visible: count > 0
            Layout.fillWidth: true
            Layout.preferredHeight: contentHeight
            clip: true
            reuseItems: true
            model: root.inspector ? root.inspector.parameters : null
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { }
            delegate: ColumnLayout {
                id: parameter
                required property string pId
                required property var pLabel
                required property var pType
                required property var pValues
                required property var pLabels
                required property string pToken
                width: ListView.view.width
                height: 92
                ListView.onReused: component.currentIndex = 0
                Label { text: L10n.text(parameter.pLabel) + " · " + L10n.text(parameter.pType); color: Theme.foreground; Layout.fillWidth: true; elide: Text.ElideRight }
                RowLayout {
                    Layout.fillWidth: true
                    UiComboBox { id: component; model: parameter.pLabels; Layout.preferredWidth: 90; Accessible.name: L10n.text(L10n.format("ui.MaterialInspectorView.component", [parameter.pLabel])) }
                    UiTextField { id: entry; Layout.fillWidth: true; text: L10n.text(component.currentIndex >= 0 ? parameter.pValues[component.currentIndex] : ""); selectByMouse: true; placeholderText: L10n.text(qsTrId("ui.MaterialInspectorView.enter_a_value_then_press_enter_or_apply")); Accessible.name: L10n.text(L10n.format("ui.MaterialInspectorView.parameter_value", [parameter.pLabel])); onAccepted: root.inspector.editParameter(parameter.pToken, parameter.pId, component.currentIndex, text) }
                    UiButton { text: L10n.text(qsTrId("ui.MaterialInspectorView.apply")); Accessible.name: L10n.text(L10n.format("ui.MaterialInspectorView.apply_2", [parameter.pLabel])); onClicked: root.inspector.editParameter(parameter.pToken, parameter.pId, component.currentIndex, entry.text) }
                }
            }
        }
        UiToolButton {
            id: advanced
            text: L10n.text(qsTrId("ui.MaterialInspectorView.fields")) + " / JSON / HLSL"
            checkable: true
        }
        UiComboBox {
            id: pages
            Layout.fillWidth: true
            visible: advanced.checked
            model: [qsTrId("ui.MaterialInspectorView.fields"), "JSON", "HLSL"]
        }
        ColumnLayout {
            Layout.fillWidth: true
            ListView {
                id: fields
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(contentHeight, 900)
                visible: !advanced.checked || pages.currentIndex === 0
                clip: true
                model: root.inspector ? root.inspector.rows : null
                reuseItems: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { }
                delegate: Item {
                    id: entry
                    required property int index
                    required property var category
                    required property var label
                    required property var content
                    required property string resolvedName
                    required property bool linked
                    required property string thumbnail
                    width: ListView.view.width
                    height: 90
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 4
                        RowLayout {
                            Layout.fillWidth: true
                            Image { source: entry.thumbnail; visible: source.toString().length > 0; Layout.preferredWidth: 40; Layout.preferredHeight: 40; fillMode: Image.PreserveAspectFit; Accessible.ignored: true }
                            Label { text: L10n.text(entry.category) + " · " + L10n.text(entry.label); textFormat: Text.PlainText; font.bold: true; color: Theme.foreground; Layout.fillWidth: true; elide: Text.ElideRight }
                            UiButton { text: L10n.text(entry.linked ? qsTrId("ui.AssemblyPane.open") : qsTrId("ui.MaterialInspectorView.full_value")); Accessible.name: text + " " + L10n.text(entry.label); onClicked: root.inspector.openRow(entry.index) }
                        }
                        Label { text: (entry.resolvedName.length ? entry.resolvedName + "\n" : "") + L10n.text(entry.content); textFormat: Text.PlainText; color: Theme.secondary; Layout.fillWidth: true; Layout.fillHeight: true; wrapMode: Text.WrapAnywhere; maximumLineCount: 2; elide: Text.ElideRight }
                    }
                    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
                }
                Label { anchors.centerIn: parent; visible: fields.count === 0 && root.inspector && !root.inspector.busy; text: L10n.text(qsTrId("ui.MaterialInspectorView.no_matching_fields")); color: Theme.secondary }
            }
            ScrollView {
                Layout.fillWidth: true
                Layout.preferredHeight: 280
                visible: advanced.checked && pages.currentIndex === 1
                TextArea { text: L10n.text(root.inspector ? root.sourceText(root.inspector.specification) : ""); readOnly: true; selectByMouse: true; wrapMode: TextEdit.NoWrap; font.family: "Cascadia Mono"; color: Theme.foreground; Accessible.name: L10n.text(qsTrId("ui.MaterialInspectorView.program_specification_read_only")) }
            }
            ScrollView {
                Layout.fillWidth: true
                Layout.preferredHeight: 280
                visible: advanced.checked && pages.currentIndex === 2
                TextArea { text: L10n.text(root.inspector ? root.sourceText(root.inspector.hlsl) : ""); readOnly: true; selectByMouse: true; wrapMode: TextEdit.NoWrap; font.family: "Cascadia Mono"; color: Theme.foreground; Accessible.name: L10n.text(qsTrId("ui.MaterialInspectorView.program_hlsl_read_only")) }
            }
        }

        ScrollView {
            visible: pages.currentIndex === 0 && root.inspector && L10n.text(root.inspector.detail).length > 0
            Layout.fillWidth: true
            Layout.preferredHeight: 150
            TextArea { text: L10n.text(root.inspector ? root.inspector.detail : ""); readOnly: true; selectByMouse: true; wrapMode: TextEdit.WrapAnywhere; font.family: "Cascadia Mono"; color: Theme.foreground; Accessible.name: L10n.text(qsTrId("ui.MaterialInspectorView.full_material_field_value_read_only")) }
        }
    }
}
