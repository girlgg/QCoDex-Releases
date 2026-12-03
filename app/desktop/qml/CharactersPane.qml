import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Pane {
    id: root
    readonly property var loadingProgress: controller ? controller.loadingProgress : ({})
    required property var controller
    required property var graphics
    required property var viewportPreferences
    property var sequenceEditor: null
    signal projectRequested()
    readonly property var characterRows: controller ? controller.characters.filter(row => [row.title, row.chineseName, row.englishName, row.internalName].join(" ").toLowerCase().includes(search.text.toLowerCase())) : []
    readonly property var characterData: characters.currentIndex >= 0 && characters.currentIndex < characterRows.length ? characterRows[characters.currentIndex] : ({})
    readonly property var skinRows: characterData.skins || []
    readonly property var skinData: skins.currentIndex >= 0 && skins.currentIndex < skinRows.length ? skinRows[skins.currentIndex] : ({})
    readonly property bool frontendRequested: skinData.frontendConfigured === true && useFrontend.checked
    readonly property bool pairAvailable: frontendRequested ? skinData.frontend === true : skinData.standard === true
    padding: Theme.gutter
    background: Rectangle { color: Theme.background }
    ColumnLayout {
        anchors.fill: parent
        spacing: 8
        Label { text: L10n.text(qsTrId("ui.CharactersPane.characters_and_skins")); font.pixelSize: 26; font.bold: true }
        Label { visible: root.controller !== null && !root.controller.available; text: L10n.text(qsTrId("ui.CharactersPane.select_a_registered_installation_that_supports_character_rosters_in_the_game_library")); color: Theme.secondary; Layout.fillWidth: true; wrapMode: Text.WordWrap }
        RowLayout {
            Layout.fillWidth: true
            UiTextField { id: source; placeholderText: L10n.text(qsTrId("ui.CharactersPane.character_filename_or_source_id_leave_blank_for_the_main_character_file")); selectByMouse: true; Layout.fillWidth: true; Accessible.name: L10n.text(qsTrId("ui.CharactersPane.character_roster_source")); onAccepted: if (load.enabled) root.controller.refresh(text) }
            UiButton { id: load; text: L10n.text(qsTrId("ui.CharactersPane.read_roster")); enabled: root.controller !== null && root.controller.available && !root.controller.busy; onClicked: root.controller.refresh(source.text) }
            UiButton { text: L10n.text(qsTrId("ui.CharactersPane.cancel")); visible: root.controller !== null && root.controller.busy; onClicked: root.controller.cancel() }
        }
        RowLayout {
            Layout.fillWidth: true
            UiTextField { id: search; placeholderText: L10n.text(qsTrId("ui.CharactersPane.search_characters")); selectByMouse: true; Layout.fillWidth: true; Accessible.name: L10n.text(qsTrId("ui.CharactersPane.search_characters")) }
            UiComboBox { id: characters; model: root.characterRows; textRole: "title"; Layout.fillWidth: true; Accessible.name: L10n.text(qsTrId("ui.CharactersPane.select_character")) }
            UiComboBox { id: skins; model: root.skinRows; textRole: "title"; Layout.fillWidth: true; Accessible.name: L10n.text(qsTrId("ui.CharactersPane.select_skin")) }
        }
        Label { text: L10n.text(root.characterData.gender || ""); visible: text.length > 0; color: Theme.secondary }
        Flow {
            Layout.fillWidth: true
            spacing: 8
            Label { text: L10n.text(qsTrId("ui.CharactersPane.model_lod")); height: 40; verticalAlignment: Text.AlignVCenter }
            UiSpinBox { id: lod; from: 0; to: 2147483647; editable: true; Accessible.name: L10n.text(qsTrId("ui.CharactersPane.character_and_part_model_lod")) }
            UiCheckBox { id: useFrontend; text: L10n.text(qsTrId("ui.CharactersPane.use_frontend_head_and_body")); visible: root.skinData.frontendConfigured === true }
            UiButton { text: L10n.text(qsTrId("ui.CharactersPane.preview_head_and_body")); enabled: root.pairAvailable && !root.controller.busy; onClicked: root.controller.previewCharacter(root.skinData.id, root.frontendRequested, lod.value, L10n.effectiveLanguage) }
            UiButton { text: L10n.text(qsTrId("ui.CharactersPane.add_to_current_project")); enabled: root.pairAvailable && !root.controller.busy && root.sequenceEditor !== null && root.sequenceEditor.currentGameCompatible; onClicked: if (root.controller.addToSequence(root.skinData.id, root.frontendRequested, lod.value, false, L10n.effectiveLanguage)) root.projectRequested() }
            UiButton { text: L10n.text(qsTrId("ui.CharactersPane.replace_project_object")); enabled: root.pairAvailable && !root.controller.busy && root.sequenceEditor !== null && root.sequenceEditor.currentGameCompatible && root.sequenceEditor.ready && root.sequenceEditor.selectedObject.id !== undefined && root.sequenceEditor.selectedScope.length === 0; onClicked: if (root.controller.addToSequence(root.skinData.id, root.frontendRequested, lod.value, true, L10n.effectiveLanguage)) root.projectRequested() }
        }
        SplitView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            ScrollView {
                id: partsView
                SplitView.preferredWidth: 340
                SplitView.minimumWidth: 240
                clip: true
                ColumnLayout {
                    width: partsView.availableWidth
                    spacing: 8
                    Label { text: L10n.text(root.skinData.id ? L10n.format("ui.CharactersPane.standard_head_and_body", [(root.skinData.standard ? qsTrId("ui.CharactersPane.resolved") : qsTrId("ui.CharactersPane.unresolved")), (root.skinData.frontendConfigured ? " · frontend：" + (root.skinData.frontend ? qsTrId("ui.CharactersPane.resolved") : qsTrId("ui.CharactersPane.unresolved")) : "")]) : qsTrId("ui.CharactersPane.select_a_character_and_skin_to_inspect_parts")); Layout.fillWidth: true; wrapMode: Text.WordWrap; color: Theme.secondary }
                    Repeater {
                        model: root.skinData.parts || []
                        delegate: Frame {
                            required property var modelData
                            Layout.fillWidth: true
                            ColumnLayout {
                                anchors.fill: parent
                                Label { text: L10n.text(modelData.title); font.bold: true }
                                Label { text: L10n.text(modelData.name || modelData.reference || qsTrId("ui.CharactersPane.not_configured")); textFormat: Text.PlainText; Layout.fillWidth: true; wrapMode: Text.WrapAnywhere }
                                Label { text: L10n.text(modelData.diagnostic); visible: text.length > 0; textFormat: Text.PlainText; color: Theme.secondary; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                                UiButton { text: L10n.text(qsTrId("ui.CharactersPane.preview_part")); enabled: modelData.available && !root.controller.busy; onClicked: root.controller.previewPart(modelData.asset, lod.value) }
                            }
                        }
                    }
                    Repeater { model: (root.characterData.diagnostics || []).concat(root.skinData.diagnostics || [], root.controller ? root.controller.blocked : []); delegate: Label { required property var modelData; text: L10n.text(modelData); textFormat: Text.PlainText; color: Theme.secondary; Layout.fillWidth: true; wrapMode: Text.WordWrap } }
                }
            }
            ColumnLayout {
                SplitView.fillWidth: true
                SplitView.minimumWidth: 250
                Label { text: L10n.text(root.controller && root.controller.geometryPreview.info.name ? root.controller.geometryPreview.info.name : qsTrId("ui.CharactersPane.open_resolved_model_part")); textFormat: Text.PlainText; Layout.fillWidth: true; elide: Text.ElideMiddle }
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumHeight: 180
                    color: Theme.panel
                    border.color: viewport.activeFocus ? Theme.accent : Theme.border
                    NativeViewport { id: viewport; anchors.fill: parent; anchors.margins: 2; graphics: root.graphics; geometrySource: root.controller ? root.controller.geometryPreview : null; preferences: root.viewportPreferences; background: Theme.panel; activeFocusOnTab: true }
                }
                RowLayout {
                    RenderTechniqueSelector { viewport: viewport }
                    RenderOutputButton { viewport: viewport }
                    UiButton { text: L10n.text(qsTrId("ui.CharactersPane.fit_model")); onClicked: viewport.frameCamera() }
                    UiCheckBox { text: L10n.text(qsTrId("ui.CharactersPane.skeleton")); checked: (viewport.displayFlags & 4) !== 0; onToggled: viewport.setDisplayEnabled(4, checked) }
                    UiCheckBox { text: L10n.text(qsTrId("ui.CharactersPane.normals")); checked: (viewport.displayFlags & 1) !== 0; onToggled: viewport.setDisplayEnabled(1, checked) }
                }
                Label { text: L10n.text(viewport.error); visible: text.length > 0; textFormat: Text.PlainText; color: Theme.accent; Layout.fillWidth: true; wrapMode: Text.WrapAnywhere }
                Label { visible: root.controller !== null && root.controller.geometryPreview.info.name !== undefined && !viewport.materialReady; text: L10n.text(viewport.materialPreparing ? qsTrId("ui.CharactersPane.preparing_native_materials_showing_inspection_geometry") : viewport.materialRendered ? qsTrId("ui.RenderViewport.materials_incomplete") : qsTrId("ui.CharactersPane.native_materials_are_not_ready_showing_inspection_geometry")); color: Theme.secondary; Layout.fillWidth: true; wrapMode: Text.WordWrap }
            }
        }
        LoadingStatus {
            objectName: "charactersLoading"
            Layout.fillWidth: true
            progress: root.loadingProgress
            busy: root.controller !== null && root.controller.busy
            errorText: L10n.text(root.controller ? root.controller.error : "")
            fallbackText: L10n.text(root.controller ? root.controller.status : "")
        }
    }
}
