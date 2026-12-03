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
    readonly property var weaponRows: controller ? controller.weapons.filter(row => [row.title, row.chineseName, row.englishName, row.internalName].join(" ").toLowerCase().includes(search.text.toLowerCase())) : []
    readonly property var weaponData: weapons.currentIndex >= 0 && weapons.currentIndex < weaponRows.length ? weaponRows[weapons.currentIndex] : ({})
    readonly property var appearanceRows: weaponData.appearances || []
    readonly property var appearanceData: appearances.currentIndex >= 0 && appearances.currentIndex < appearanceRows.length ? appearanceRows[appearances.currentIndex] : ({})
    readonly property bool canPreview: controller !== null && appearanceData.available === true && controller.selectedIdentity === appearanceData.id && !controller.busy
    readonly property bool canAdd: canPreview && sequenceEditor !== null && sequenceEditor.currentGameCompatible
    onAppearanceDataChanged: if (controller) controller.selectAppearance(appearanceData.id || "", L10n.effectiveLanguage)
    Connections {
        target: root.controller
        function onRosterChanged() { Qt.callLater(function() { if (root.controller) root.controller.selectAppearance(root.appearanceData.id || "", L10n.effectiveLanguage) }) }
    }
    padding: Theme.gutter
    background: Rectangle { color: Theme.background }
    ColumnLayout {
        anchors.fill: parent
        spacing: 8
        Label { text: L10n.text(qsTrId("ui.WeaponsPane.weapons_and_attachments")); font.pixelSize: 26; font.bold: true }
        Label { visible: root.controller !== null && !root.controller.available; text: L10n.text(qsTrId("ui.WeaponsPane.select_a_registered_installation_that_supports_weapon_rosters_in_the_game_library")); color: Theme.secondary; Layout.fillWidth: true; wrapMode: Text.WordWrap }
        RowLayout {
            Layout.fillWidth: true
            UiButton { text: L10n.text(qsTrId("ui.WeaponsPane.read_weapon_roster")); enabled: root.controller !== null && root.controller.available && !root.controller.busy; onClicked: root.controller.refresh() }
            UiButton { text: L10n.text(qsTrId("ui.CharactersPane.cancel")); visible: root.controller !== null && root.controller.busy; onClicked: root.controller.cancel() }
        }
        RowLayout {
            Layout.fillWidth: true
            UiTextField { id: search; placeholderText: L10n.text(qsTrId("ui.WeaponsPane.search_weapons")); selectByMouse: true; Layout.fillWidth: true; Accessible.name: L10n.text(qsTrId("ui.WeaponsPane.search_weapons")) }
            UiComboBox { id: weapons; model: root.weaponRows; textRole: "title"; Layout.fillWidth: true; Accessible.name: L10n.text(qsTrId("ui.WeaponsPane.select_weapon")) }
            UiComboBox { id: appearances; model: root.appearanceRows; textRole: "title"; Layout.fillWidth: true; Accessible.name: L10n.text(qsTrId("ui.WeaponsPane.select_a_default_appearance_variant_or_blueprint")) }
        }
        Flow {
            Layout.fillWidth: true
            spacing: 8
            UiButton { text: L10n.text(qsTrId("ui.WeaponsPane.preview_appearance")); enabled: root.canPreview; onClicked: root.controller.previewWeapon() }
            UiButton { text: L10n.text(qsTrId("ui.WeaponsPane.read_attachment_slots")); enabled: root.canPreview; onClicked: root.controller.loadOptions() }
            UiButton { text: L10n.text(qsTrId("ui.CharactersPane.add_to_current_project")); enabled: root.canAdd; onClicked: if (root.controller.addToSequence()) root.projectRequested() }
            UiButton { text: L10n.text(qsTrId("ui.CharactersPane.replace_project_object")); enabled: root.canAdd && root.sequenceEditor.ready && root.sequenceEditor.selectedObject.id !== undefined && root.sequenceEditor.selectedScope.length === 0; onClicked: if (root.controller.addToSequence(false, true)) root.projectRequested() }
        }
        SplitView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            ScrollView {
                id: details
                SplitView.preferredWidth: 380
                SplitView.minimumWidth: 240
                clip: true
                ColumnLayout {
                    width: details.availableWidth
                    spacing: 8
                    Label { text: L10n.text(qsTrId("ui.WeaponsPane.appearance_components")); font.bold: true }
                    Label { visible: root.appearanceData.available !== true; text: L10n.text(qsTrId("ui.WeaponsPane.select_a_resolved_appearance_to_preview_unresolved_components_retain_their_source_and_reason")); color: Theme.secondary; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                    Repeater {
                        model: root.appearanceData.parts || []
                        delegate: Frame {
                            required property var modelData
                            Layout.fillWidth: true
                            ColumnLayout {
                                anchors.fill: parent
                                Label { text: L10n.text(modelData.title); font.bold: true }
                                Label { text: L10n.text(modelData.name); textFormat: Text.PlainText; Layout.fillWidth: true; wrapMode: Text.WrapAnywhere }
                                Label { text: L10n.text(modelData.diagnostic); visible: text.length > 0; textFormat: Text.PlainText; color: Theme.secondary; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                            }
                        }
                    }
                    Label { text: L10n.text(qsTrId("ui.WeaponsPane.native_attachment_slots")); visible: root.controller !== null && root.controller.optionsReady; font.bold: true }
                    Repeater {
                        model: root.controller ? root.controller.attachmentSlots : []
                        delegate: Frame {
                            id: slotFrame
                            required property var modelData
                            readonly property var optionData: slotChoice.currentIndex >= 0 ? modelData.options[slotChoice.currentIndex] || ({}) : ({})
                            Layout.fillWidth: true
                            ColumnLayout {
                                anchors.fill: parent
                                Label { text: L10n.text(slotFrame.modelData.title); font.bold: true }
                                UiComboBox {
                                    id: slotChoice
                                    Layout.fillWidth: true
                                    model: slotFrame.modelData.options
                                    textRole: "title"
                                    currentIndex: model.findIndex(option => option.id === slotFrame.modelData.selected)
                                    enabled: slotFrame.modelData.available && !root.controller.busy
                                    Accessible.name: L10n.text(slotFrame.modelData.title)
                                    delegate: ItemDelegate {
                                        required property var modelData
                                        required property int index
                                        width: slotChoice.width
                                        text: L10n.text(modelData.title + (modelData.available ? "" : qsTrId("ui.WeaponsPane.unavailable")))
                                        enabled: modelData.available
                                        highlighted: slotChoice.highlightedIndex === index
                                        ToolTip.visible: hovered && modelData.diagnostic.length > 0
                                        ToolTip.text: L10n.text(modelData.diagnostic)
                                    }
                                    onActivated: root.controller.selectOption(slotFrame.modelData.id, slotFrame.modelData.options[currentIndex].id)
                                }
                                Label { text: L10n.text(slotFrame.modelData.diagnostic || slotFrame.optionData.diagnostic || ""); visible: text.length > 0; textFormat: Text.PlainText; color: Theme.secondary; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                            }
                        }
                    }
                    Flow {
                        visible: root.controller !== null && root.controller.optionsReady
                        Layout.fillWidth: true
                        spacing: 8
                        UiButton { text: L10n.text(qsTrId("ui.WeaponsPane.preview_custom_configuration")); enabled: root.canPreview; onClicked: root.controller.previewWeapon(true) }
                        UiButton { text: L10n.text(qsTrId("ui.WeaponsPane.add_configuration_to_project")); enabled: root.canAdd; onClicked: if (root.controller.addToSequence(true)) root.projectRequested() }
                        UiButton { text: L10n.text(qsTrId("ui.WeaponsPane.replace_object_with_configuration")); enabled: root.canAdd && root.sequenceEditor.ready && root.sequenceEditor.selectedObject.id !== undefined && root.sequenceEditor.selectedScope.length === 0; onClicked: if (root.controller.addToSequence(true, true)) root.projectRequested() }
                    }
                    Repeater { model: (root.weaponData.diagnostics || []).concat(root.controller ? root.controller.blocked : []); delegate: Label { required property var modelData; text: L10n.text(modelData); textFormat: Text.PlainText; color: Theme.secondary; Layout.fillWidth: true; wrapMode: Text.WordWrap } }
                }
            }
            ColumnLayout {
                SplitView.fillWidth: true
                SplitView.minimumWidth: 250
                Label { text: L10n.text(root.controller && root.controller.geometryPreview.info.name ? root.controller.geometryPreview.info.name : qsTrId("ui.WeaponsPane.open_weapon_composition_preview")); textFormat: Text.PlainText; Layout.fillWidth: true; elide: Text.ElideMiddle }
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
            objectName: "weaponsLoading"
            Layout.fillWidth: true
            progress: root.loadingProgress
            busy: root.controller !== null && root.controller.busy
            errorText: L10n.text(root.controller ? root.controller.error : "")
            fallbackText: L10n.text(root.controller ? root.controller.status : "")
        }
    }
}
