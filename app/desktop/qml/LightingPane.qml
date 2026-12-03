import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

GroupBox {
    id: root
    required property var lighting
    required property var viewport
    readonly property bool hasLight: lighting !== null && lighting.selected.name !== undefined
    title: L10n.text(qsTrId("ui.LightingPane.lighting_and_environment"))
    label: Label { text: L10n.text(root.title); color: Theme.foreground; font.bold: true }
    function field(name, fallback) { const value = lighting ? lighting.selected[name] : undefined; return value === undefined ? fallback : value }
    background: Rectangle { color: Theme.panel; border.color: Theme.border; radius: 4 }
    ColumnLayout {
        anchors.fill: parent
        spacing: 8
        UiComboBox { Layout.fillWidth: true; model: root.lighting ? root.lighting.presets : []; currentIndex: root.lighting ? root.lighting.preset : 0; Accessible.name: L10n.text(qsTrId("ui.LightingPane.lighting_and_environment_preset")); onActivated: root.lighting.preset = currentIndex }
        UiComboBox { Layout.fillWidth: true; model: root.lighting; textRole: "name"; currentIndex: root.lighting ? root.lighting.selectedIndex : 0; Accessible.name: L10n.text(qsTrId("ui.LightingPane.select_light")); onActivated: root.lighting.selectedIndex = currentIndex }
        Flow {
            Layout.fillWidth: true
            spacing: 8
            UiButton { text: L10n.text(qsTrId("ui.LightingPane.directional_light")); onClicked: root.lighting.addLight(false) }
            UiButton { text: L10n.text(qsTrId("ui.LightingPane.area_light")); onClicked: root.lighting.addLight(true) }
            UiButton { text: L10n.text(qsTrId("ui.LightingPane.delete")); enabled: root.hasLight; Accessible.name: L10n.text(qsTrId("ui.LightingPane.delete_selected_light")); onClicked: root.lighting.removeLight() }
            UiButton { text: L10n.text(qsTrId("ui.LightingPane.reset")); Accessible.name: L10n.text(qsTrId("ui.LightingPane.reset_current_lighting_preset")); onClicked: root.lighting.resetPreset() }
        }
        UiTextField { Layout.fillWidth: true; enabled: root.hasLight; text: L10n.text(root.field("name", "")); Accessible.name: L10n.text(qsTrId("ui.LightingPane.light_name")); property bool edited: false; onTextEdited: edited = true; onEditingFinished: { if (edited) { root.lighting.editLight("name", text); edited = false } } }
        Flow {
            Layout.fillWidth: true
            spacing: 8
            UiCheckBox { text: L10n.text(qsTrId("ui.LightingPane.enabled")); enabled: root.hasLight; checked: root.field("enabled", false); onToggled: root.lighting.editLight("enabled", checked) }
            UiCheckBox { text: L10n.text(qsTrId("ui.LightingPane.area_light_2")); enabled: root.hasLight; checked: root.field("area", false); onToggled: root.lighting.editLight("area", checked) }
            UiButton { text: L10n.text(qsTrId("ui.LightingPane.color")); enabled: root.hasLight; Accessible.name: L10n.text(qsTrId("ui.LightingPane.choose_light_color")); onClicked: colorPicker.open() }
        }
        Repeater {
            model: [{key:"azimuth",label:qsTrId("ui.LightingPane.azimuth"),lo:-180,hi:180},{key:"elevation",label:qsTrId("ui.LightingPane.elevation"),lo:-90,hi:90},{key:"intensity",label:qsTrId("ui.LightingPane.intensity"),lo:0,hi:30},{key:"distance",label:qsTrId("ui.LightingPane.distance"),lo:1.2,hi:10},{key:"width",label:qsTrId("ui.LightingPane.width"),lo:0.1,hi:10},{key:"height",label:qsTrId("ui.LightingPane.height"),lo:0.1,hi:10}]
            RowLayout {
                id: row
                required property var modelData
                Layout.fillWidth: true
                visible: !["distance","width","height"].includes(modelData.key) || root.field("area", false)
                Label { text: L10n.text(row.modelData.label); color: Theme.secondary; Layout.preferredWidth: 36 }
                Slider { Layout.fillWidth: true; enabled: root.hasLight; from: row.modelData.lo; to: row.modelData.hi; value: root.field(row.modelData.key, from); Accessible.name: L10n.text(L10n.format("ui.LightingPane.light", [row.modelData.label])); onMoved: root.lighting.editLight(row.modelData.key, value) }
                Label { text: L10n.text(Number(root.field(row.modelData.key, row.modelData.lo)).toFixed(1)); color: Theme.secondary; Layout.preferredWidth: 44 }
            }
        }
        Label { text: L10n.text(qsTrId("ui.LightingPane.hdr_environment")); color: Theme.foreground; font.bold: true }
        Flow {
            Layout.fillWidth: true
            spacing: 8
            UiCheckBox { text: L10n.text(qsTrId("ui.LightingPane.environment_lighting")); checked: root.lighting ? root.lighting.environment.enabled : false; onToggled: root.lighting.editEnvironment("enabled", checked) }
            UiCheckBox { text: L10n.text(qsTrId("ui.LightingPane.show_background")); checked: root.lighting ? root.lighting.environment.background : false; onToggled: root.lighting.editEnvironment("background", checked) }
        }
        Label { Layout.fillWidth: true; text: L10n.text(root.viewport ? root.viewport.environmentName : ""); color: Theme.secondary; wrapMode: Text.Wrap }
        Flow {
            Layout.fillWidth: true
            spacing: 8
            UiButton { text: L10n.text(qsTrId("ui.LightingPane.select_hdr")); onClicked: environmentPicker.open() }
            UiButton { text: L10n.text(qsTrId("ui.LightingPane.restore_built_in_environment")); onClicked: root.viewport.defaultEnvironment() }
        }
        Repeater {
            model: [{key:"angle",label:qsTrId("ui.LightingPane.rotation"),lo:-180,hi:180},{key:"strength",label:qsTrId("ui.LightingPane.brightness"),lo:0,hi:10}]
            RowLayout {
                id: environmentRow
                required property var modelData
                Layout.fillWidth: true
                Label { text: L10n.text(environmentRow.modelData.label); color: Theme.secondary; Layout.preferredWidth: 36 }
                Slider { Layout.fillWidth: true; from: environmentRow.modelData.lo; to: environmentRow.modelData.hi; value: root.lighting ? root.lighting.environment[environmentRow.modelData.key] : from; Accessible.name: L10n.text(L10n.format("ui.LightingPane.environment", [environmentRow.modelData.label])); onMoved: root.lighting.editEnvironment(environmentRow.modelData.key, value) }
                Label { text: L10n.text(root.lighting ? Number(root.lighting.environment[environmentRow.modelData.key]).toFixed(1) : "0.0"); color: Theme.secondary; Layout.preferredWidth: 44 }
            }
        }
        RowLayout {
            visible: root.viewport && root.viewport.environmentPreparing
            BusyIndicator { running: parent.visible; Layout.preferredWidth: 24; Layout.preferredHeight: 24 }
            Label { text: L10n.text(qsTrId("ui.LightingPane.preparing_hdr_environment")); color: Theme.secondary }
        }
        RowLayout {
            Layout.fillWidth: true
            Label { text: L10n.text(qsTrId("ui.LightingPane.exposure")); color: Theme.secondary; Layout.preferredWidth: 36 }
            Slider { Layout.fillWidth: true; from: -5; to: 5; value: root.lighting ? root.lighting.exposure : 0; Accessible.name: L10n.text(qsTrId("ui.LightingPane.viewport_exposure")); onMoved: root.lighting.exposure = value }
            Label { text: L10n.text(root.lighting ? Number(root.lighting.exposure).toFixed(1) : "0.0"); color: Theme.secondary; Layout.preferredWidth: 44 }
        }
    }
    UiFileDialog { id: environmentPicker; title: L10n.text(qsTrId("ui.LightingPane.select_radiance_hdr_environment")); nameFilters: ["Radiance HDR (*.hdr)"]; fileMode: FileDialog.OpenFile; onAccepted: root.viewport.loadEnvironment(selectedFile) }
    ColorDialog { id: colorPicker; title: L10n.text(qsTrId("ui.LightingPane.light_color")); selectedColor: root.field("color", "white"); onAccepted: root.lighting.editLight("color", selectedColor) }
}
