import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window

Item {
    id: root
    required property var catalog
    required property var graphics
    required property var viewportPreferences
    required property var modelConfiguration
    required property var sequenceEditor
    signal assemblyRequested()
    signal configurationCloseReady()
    function saveConfigurationForClose() { showConfiguration(); inspector.editorItem.save(true) }
    property int currentKind: 0
    property bool configurationTabOpen: false
    property bool configurationTabActive: false
    property bool configurationFramed: false
    property bool animationOpen: false
    property real animationHeight: 200
    property int animationDetailTab: 0
    readonly property var animation: catalog ? catalog.animationPreview : null
    readonly property bool editingAnimation: currentKind === 2 && animationOpen
    readonly property bool inspectingTrack: currentKind === 2 && animationOpen && animationPane.trackDrilled
    property bool detailsOpen: width >= 660
    property real detailsWidth: 320
    readonly property var modelDocument: catalog ? catalog.media.model : null
    readonly property var mapDocument: catalog ? catalog.media.map : null
    readonly property var shapeDocument: catalog ? catalog.media.shape : null
    readonly property var viewport: currentKind === 0 ? modelView.viewport : currentKind === 1 ? mapView.viewport : currentKind === 2 ? animationView.viewport : currentKind === 4 ? shapeView.viewport : currentKind === 5 ? configurationView.viewport : null
    readonly property var openedDocuments: {
        const result = []
        if (modelDocument && modelDocument.available) result.push({kind: 0, name: modelDocument.selected.name || qsTrId("ui.AssemblyPane.model")})
        if (mapDocument && mapDocument.available) result.push({kind: 1, name: mapDocument.selected.name || qsTrId("ui.AssetPane.map")})
        if (animationOpen || animation && (animation.ready || animation.busy) || sequenceEditor && sequenceEditor.ready)
            result.push({kind: 2, name: qsTrId("ui.Main.animation")})
        if (shapeDocument && shapeDocument.available) result.push({kind: 4, name: shapeDocument.selected.name})
        if (modelConfiguration && modelConfiguration.available) result.push({kind: 5, name: qsTrId("ui.ModelConfiguration.current")})
        return result
    }
    onOpenedDocumentsChanged: {
        if (openedDocuments.length > 0 && !openedDocuments.some(document => document.kind === currentKind)) activate(openedDocuments[0].kind)
    }
    function activate(kind) { currentKind = kind; Qt.callLater(focusViewport) }
    function showConfiguration() {
        configurationTabOpen = true
        configurationTabActive = true
        detailsOpen = true
    }
    function closeConfiguration() { configurationTabActive = false; configurationTabOpen = false }
    function openAnimation(configuration) {
        if (!animationOpen && (currentKind === 0 && modelDocument?.available || !modelConfiguration.available))
            sequenceEditor.previewTarget = 0
        animationOpen = true
        activate(2)
    }
    function focusViewport() { if (viewport) viewport.forceActiveFocus() }
    function playbackShortcutAvailable(item) {
        for (let ancestor = item; ancestor; ancestor = ancestor.parent) {
            if (ancestor instanceof TextInput || ancestor instanceof TextEdit) return false
            if (ancestor === root) return true
        }
        return false
    }
    Shortcut {
        sequence: "Space"
        autoRepeat: false
        enabled: root.visible && root.editingAnimation && animationPane.canTogglePlayback &&
            root.playbackShortcutAvailable(root.Window.window?.activeFocusItem)
        onActivated: animationPane.togglePlayback()
    }
    Connections {
        target: root.modelConfiguration
        function onChanged() {
            if (!root.modelConfiguration.parts.length) root.configurationFramed = false
            if (root.modelConfiguration.ready && !root.configurationFramed) {
                root.configurationFramed = true
                if (!root.modelDocument?.available) root.sequenceEditor.previewTarget = 1
                Qt.callLater(() => configurationView.viewport.frameCamera())
            }
        }
    }

    Item {
        anchors.fill: parent
        ColumnLayout {
            anchors.fill: parent
            anchors.rightMargin: root.detailsOpen && root.width >= 660 ? inspector.width + 5 : 0
            spacing: 0
            RowLayout {
                Layout.fillWidth: true
                Layout.margins: 6
                visible: !root.editingAnimation && (root.openedDocuments.length > 1 || root.currentKind === 2 && !root.animationOpen)
                UiComboBox {
                    objectName: "renderDocumentChoice"
                    Layout.fillWidth: true
                    model: root.openedDocuments
                    textRole: "name"
                    currentIndex: root.openedDocuments.findIndex(document => document.kind === root.currentKind)
                    Accessible.name: L10n.text(qsTrId("ui.RenderWorkspace.open_render_documents"))
                    onActivated: root.activate(root.openedDocuments[currentIndex].kind)
                }
                UiButton {
                    objectName: "configurationPreview"
                    text: L10n.text(qsTrId("ui.ModelConfiguration.preview"))
                    enabled: root.modelConfiguration.available
                    onClicked: { root.showConfiguration(); root.activate(5) }
                }
                UiButton {
                    visible: root.currentKind === 2 && !root.animationOpen
                    text: L10n.text(qsTrId("ui.Main.animation"))
                    onClicked: root.animationOpen = true
                }
            }
            UiComboBox {
                objectName: "animationPreviewTarget"
                Layout.fillWidth: true
                Layout.margins: 6
                visible: root.editingAnimation && root.modelConfiguration.available
                model: root.modelDocument?.available ? [
                    {kind: 0, name: L10n.text(qsTrId("ui.AnimationPanel.preview_model"))},
                    {kind: 1, name: L10n.text(qsTrId("ui.AnimationPanel.preview_configuration"))}
                ] : [{kind: 1, name: L10n.text(qsTrId("ui.AnimationPanel.preview_configuration"))}]
                textRole: "name"
                currentIndex: Math.max(0, model.findIndex(row => row.kind === root.sequenceEditor.previewTarget))
                Accessible.name: L10n.text(qsTrId("ui.AnimationPanel.preview_target"))
                onActivated: root.sequenceEditor.previewTarget = model[currentIndex].kind
            }
            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: root.currentKind === 5 ? 4 : root.currentKind === 4 ? 3 : root.currentKind
                RenderViewport {
                    id: modelView
                    objectName: "modelDocument"
                    graphics: root.graphics
                    viewportPreferences: root.viewportPreferences
                    geometrySource: root.modelDocument ? root.modelDocument.geometryPreview : null
                    controller: root.modelDocument
                    collisionControls: true
                    busy: root.modelDocument && root.modelDocument.geometryReading
                    detailsOpen: root.detailsOpen
                    onDetailsRequested: root.detailsOpen = !root.detailsOpen
                    onReloadRequested: modelDetails.reload()
                    Connections {
                        target: modelView.viewport
                        function onCollisionViewChanged() {
                            if (modelView.viewport.collisionSelection > 0)
                                root.detailsOpen = true
                        }
                    }
                }
                RenderViewport {
                    id: mapView
                    objectName: "mapDocument"
                    graphics: root.graphics
                    viewportPreferences: root.viewportPreferences
                    geometrySource: root.mapDocument ? root.mapDocument.geometryPreview : null
                    controller: root.mapDocument
                    busy: root.mapDocument && root.mapDocument.geometryReading
                    detailsOpen: root.detailsOpen
                    emptyText: qsTrId("ui.RenderWorkspace.open_a_map_from_the_asset_browser_and_explore_it_using_the_same")
                    onDetailsRequested: root.detailsOpen = !root.detailsOpen
                }
                RenderViewport {
                    id: animationView
                    objectName: "animationDocument"
                    graphics: root.graphics
                    viewportPreferences: root.viewportPreferences
                    geometrySource: root.sequenceEditor.playback.ready ? root.sequenceEditor.playback.geometryPreview
                        : root.sequenceEditor.previewTarget === 1 ? root.modelConfiguration.geometryPreview : root.modelDocument?.geometryPreview
                    sequence: root.sequenceEditor
                    busy: animationPane.playbackBusy
                    selectedBone: root.editingAnimation && inspector.editorItem ? inspector.editorItem.selectedBone : -1
                    selectedBoneName: root.editingAnimation && inspector.editorItem ? inspector.editorItem.selectedBoneName : ""
                    detailsOpen: root.detailsOpen
                    emptyText: qsTrId("ui.AnimationPanel.waiting_model")
                    onDetailsRequested: root.detailsOpen = !root.detailsOpen
                    Binding { target: animationView.viewport; property: "sequenceCamera"; value: root.editingAnimation ? root.sequenceEditor.playback.cameraPose : ({}) }
                    UiComboBox {
                        objectName: "animationCameraChoice"
                        anchors.top: parent.top
                        anchors.right: parent.right
                        anchors.topMargin: 10
                        anchors.rightMargin: 84
                        model: [L10n.text(qsTrId("ui.SequencePane.free_camera")), ...root.sequenceEditor.playback.cameraBones]
                        currentIndex: Math.max(0, model.indexOf(root.sequenceEditor.playback.cameraBone))
                        visible: root.editingAnimation
                        Accessible.name: L10n.text(qsTrId("ui.AnimationPanel.camera_view"))
                        onActivated: root.sequenceEditor.playback.cameraBone = currentIndex ? model[currentIndex] : ""
                    }
                }
                RenderViewport {
                    id: shapeView
                    objectName: "shapeDocument"
                    graphics: root.graphics
                    viewportPreferences: root.viewportPreferences
                    geometrySource: root.shapeDocument ? root.shapeDocument.geometryPreview : null
                    controller: root.shapeDocument
                    busy: root.shapeDocument && root.shapeDocument.geometryReading
                    detailsOpen: root.detailsOpen
                    neutralGeometry: root.shapeDocument ? root.shapeDocument.surfaceSet : false
                    onNeutralGeometryChanged: if (neutralGeometry) viewport.materialEnabled = viewport.surfaceMode === 2
                    emptyText: root.shapeDocument && root.shapeDocument.surfaceSet
                        ? qsTrId("ui.RenderWorkspace.open_surface_set") : qsTrId("ui.RenderWorkspace.open_physics_shape")
                    onDetailsRequested: root.detailsOpen = !root.detailsOpen
                    Component.onCompleted: viewport.materialEnabled = false
                }
                RenderViewport {
                    id: configurationView
                    objectName: "configurationViewport"
                    graphics: root.graphics
                    viewportPreferences: root.viewportPreferences
                    geometrySource: root.modelConfiguration.geometryPreview
                    busy: root.modelConfiguration.busy
                    detailsOpen: root.detailsOpen
                    emptyText: qsTrId("ui.ModelConfiguration.empty")
                    onDetailsRequested: root.detailsOpen = !root.detailsOpen
                    onReloadRequested: root.modelConfiguration.retry()
                }
            }
            AnimationPane {
                id: animationPane
                objectName: "animationEditor"
                Layout.fillWidth: true
                Layout.minimumHeight: implicitHeight
                Layout.preferredHeight: compact ? implicitHeight : Math.min(root.animationHeight, root.height * 0.65)
                visible: root.animationOpen && root.currentKind === 2
                configuration: root.sequenceEditor
                onCloseRequested: root.animationOpen = false
                onResized: delta => root.animationHeight = Math.max(176, Math.min(root.height * 0.65, root.animationHeight + delta))
                onEditingRequested: { root.detailsOpen = true; if (root.animationDetailTab === 0) root.configurationTabActive = false }
                onTrackDetailRequested: { root.detailsOpen = true; root.configurationTabActive = false; root.animationDetailTab = 0 }
            }
        }
        ViewportDetailsPane {
            id: inspector
            objectName: "renderDetails"
            searchObjectName: "renderPropertySearch"
            opened: root.detailsOpen
            panelWidth: root.detailsWidth
            onCloseRequested: root.detailsOpen = false
            onWidthRequested: width => root.detailsWidth = width
            editing: root.configurationTabActive || root.editingAnimation || root.inspectingTrack
            tabBar: Component {
                RowLayout {
                    spacing: 2
                    UiTabButton {
                        objectName: "renderDetailsTab"
                        text: qsTrId("ui.RenderWorkspace.details")
                        Accessible.name: L10n.text(text)
                        checked: !root.configurationTabActive && (!root.editingAnimation || root.animationDetailTab !== 1)
                        onClicked: { root.configurationTabActive = false; root.animationDetailTab = 0 }
                    }
                    UiTabButton {
                        objectName: "animationBoneDetailsTab"
                        text: qsTrId("ui.SequencePane.skeleton_details")
                        visible: root.editingAnimation
                        checked: !root.configurationTabActive && root.animationDetailTab === 1
                        onClicked: { root.configurationTabActive = false; root.animationDetailTab = 1 }
                    }
                    UiTabButton {
                        objectName: "modelConfigurationTab"
                        visible: root.configurationTabOpen || root.modelConfiguration.available
                        text: qsTrId("ui.ModelConfiguration.title")
                        Accessible.name: L10n.text(text)
                        checked: root.configurationTabActive
                        onClicked: root.configurationTabActive = true
                    }
                    UiToolButton {
                        objectName: "closeModelConfigurationTab"
                        visible: root.configurationTabOpen
                        iconName: "close"
                        text: L10n.text(qsTrId("ui.ModelConfiguration.close_tab"))
                        onClicked: root.closeConfiguration()
                    }
                    Item { Layout.fillWidth: true }
                }
            }
            editor: Component {
                StackLayout {
                    currentIndex: root.configurationTabActive ? 0 : root.inspectingTrack && root.animationDetailTab === 0 ? 2 : 1
                    readonly property int selectedBone: animationDetailsEditor.item ? animationDetailsEditor.item.selectedBone : -1
                    readonly property string selectedBoneName: animationDetailsEditor.item ? animationDetailsEditor.item.selectedBoneName : ""
                    function save(forClose) { modelConfigPanel.save(forClose) }
                    ModelConfigurationPane {
                        id: modelConfigPanel
                        objectName: "modelConfigurationPanel"
                        controller: root.modelConfiguration
                        catalog: root.catalog
                        graphics: root.graphics
                        viewportPreferences: root.viewportPreferences
                        onAssemblyRequested: root.assemblyRequested()
                        onPreviewRequested: root.activate(5)
                        onCloseReady: root.configurationCloseReady()
                    }
                    Loader {
                        id: animationDetailsEditor
                        active: root.editingAnimation
                        sourceComponent: AnimationConfigurationDetails {
                            configuration: root.sequenceEditor
                            currentIndex: root.animationDetailTab
                        }
                    }
                    AnimationEventDetails {
                        objectName: "animationEventDetails"
                        occurrences: animationPane.eventOccurrences
                        inSeconds: true
                        configuration: root.sequenceEditor
                        onLocate: time => animationPane.seekTimeline(time)
                    }
                }
            }
            ViewportAnimationDetails {
                id: animationDetails
                objectName: "animationDetails"
                Layout.fillWidth: true
                visible: root.currentKind === 2 && !root.editingAnimation
                controller: root.animation
                filter: inspector.filter
                onConfigurationRequested: root.modelConfiguration.show()
            }
            UiButton {
                objectName: "renderOriginalAsset"
                Layout.margins: 6
                visible: root.currentKind === 0 ? !!(root.modelDocument && root.modelDocument.available)
                    : root.currentKind === 1 ? !!(root.mapDocument && root.mapDocument.available)
                    : root.currentKind === 4 ? root.shapeDocument && (root.shapeDocument.surfaceSet || shapeView.ready) && !root.shapeDocument.geometryReading
                    : false
                enabled: visible && !(root.currentKind === 0 ? root.modelDocument : root.currentKind === 1 ? root.mapDocument : root.shapeDocument).reading
                text: L10n.text(qsTrId("ui.DataPreview.open_original"))
                onClicked: root.catalog.openOriginalAsset(["model", "map", "animation", "", "shape"][root.currentKind])
            }
            UiButton {
                objectName: "addPreviewToConfiguration"
                Layout.fillWidth: true
                Layout.margins: 6
                visible: root.currentKind === 0 && root.modelDocument && root.modelDocument.available
                enabled: visible && !root.modelDocument.reading && !root.modelDocument.geometryReading && !root.modelConfiguration.busy
                text: L10n.text(qsTrId("ui.ModelConfiguration.add_current"))
                onClicked: root.modelConfiguration.addCurrentPreview(false)
            }
            UiComboBox {
                objectName: "shapeVariantChoice"
                Layout.fillWidth: true
                Layout.margins: 6
                visible: root.currentKind === 4 && count > 0
                enabled: visible && !root.shapeDocument.geometryReading
                model: root.shapeDocument ? root.shapeDocument.shapeChoices : []
                currentIndex: root.shapeDocument ? root.shapeDocument.shapeIndex : -1
                Accessible.name: L10n.text(root.shapeDocument && root.shapeDocument.surfaceSet
                    ? qsTrId("ui.AssetType.model_surface_set") : qsTrId("ui.RenderWorkspace.shape_variant"))
                onActivated: index => {
                    root.shapeDocument.selectShape(index)
                    shapeView.viewport.frameCamera()
                }
            }
            ViewportAssetDetails {
                id: modelDetails
                objectName: "modelDetails"
                Layout.fillWidth: true
                visible: root.currentKind === 0
                controller: root.modelDocument
                graphics: root.graphics
                viewportPreferences: root.viewportPreferences
                filter: inspector.filter
                collisionViewport: modelView.viewport
                onCollisionSourceRequested: root.catalog.openOriginalAsset("physics")
            }
            ViewportAssetDetails {
                id: mapDetails
                objectName: "mapDetails"
                Layout.fillWidth: true
                visible: root.currentKind === 1
                controller: root.mapDocument
                graphics: root.graphics
                viewportPreferences: root.viewportPreferences
                mapViewport: mapView.viewport
                filter: inspector.filter
            }
            Label { Layout.fillWidth: true; Layout.margins: 8; visible: root.currentKind === 5; text: L10n.text(root.modelConfiguration.name); wrapMode: Text.WrapAnywhere; color: Theme.foreground }
            UiButton { Layout.margins: 8; visible: root.currentKind === 5; text: L10n.text(qsTrId("ui.ModelConfiguration.title")); onClicked: root.showConfiguration() }
            Label { Layout.fillWidth: true; Layout.margins: 8; visible: root.currentKind !== 4 && root.currentKind !== 5 && inspector.filter.trim().length > 0 && !(root.currentKind === 0 ? modelDetails.hasMatches : root.currentKind === 1 ? mapDetails.hasMatches : animationDetails.hasMatches); text: L10n.text(qsTrId("ui.RenderWorkspace.no_matching_property_groups")); color: Theme.secondary; wrapMode: Text.WordWrap }
        }
    }
}
