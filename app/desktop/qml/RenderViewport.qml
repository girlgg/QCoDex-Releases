import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    required property var graphics
    required property var viewportPreferences
    property var geometrySource: null
    property var controller: null
    property var materialInspector: null
    property bool originalMesh: false
    property bool originalMeshAvailable: false
    signal originalMeshRequested(bool enabled)
    property var animation: null
    property int selectedBone: -1
    property string selectedBoneName: ""
    readonly property var boneMarker: {
        const camera = viewport.viewProjection
        const frame = animation ? animation.frame : 0
        const sequenceTime = sequence ? sequence.playback.evaluatedTime : -1
        const scene = geometrySource ? geometrySource.info : ({})
        const size = width + height
        return selectedBone >= 0 ? viewport.projectBone(selectedBone) : ({})
    }
    property var sequence: null
    property bool busy: false
    property bool detailsOpen: true
    property bool detailsAvailable: true
    property bool collisionControls: false
    property bool neutralGeometry: false
    property bool statisticsOpen: true
    property string emptyText: qsTrId("ui.RenderViewport.open_a_model_map_or_animation_from_the_asset_browser")
    property alias viewport: viewport
    readonly property bool loading: busy || loadProgress.active === true
    readonly property var loadProgress: controller && controller.available ? controller.geometryProgress : ({})
    readonly property var info: geometrySource ? geometrySource.info : ({})
    readonly property bool ready: info.name !== undefined
    readonly property bool scene: info.kind === "scene"
    readonly property var lods: scene ? Array.from({length: 32}, (_, i) => ({index: i, label: "LOD " + i, reason: ""})) : info.lods ? info.lods.map(lod => ({index: lod.index, label: "LOD " + lod.index, reason: lod.reason})) : []
    signal detailsRequested()
    signal reloadRequested()
    color: ViewportStyle.background
    clip: true
    function closePopups() { displayMenu.close(); surfaceMenu.close(); lightingPopup.close(); helpPopup.close() }
    onVisibleChanged: if (!visible) closePopups()

    Item {
        id: content
        anchors.fill: parent
        NativeViewport {
            id: viewport
            objectName: root.objectName + ".viewport"
            anchors.fill: parent
            graphics: root.graphics
            preferences: root.viewportPreferences
            geometrySource: root.geometrySource
            background: ViewportStyle.background
            visible: root.ready
            activeFocusOnTab: true
            Accessible.role: Accessible.Pane
            Accessible.name: L10n.text(qsTrId("ui.RenderViewport.render_viewport_left_drag_to_orbit_middle_drag_to_pan_right_mouse_to"))
            Keys.onPressed: event => {
                if (cameraNavigating) return
                if (root.sequence && root.sequence.playback.ready && !root.sequence.playback.busy) {
                    switch (event.key) {
                    case Qt.Key_Space: root.sequence.playback.togglePlay(); break
                    case Qt.Key_Left: root.sequence.seek(root.sequence.time - 1 / 30); break
                    case Qt.Key_Right: root.sequence.seek(root.sequence.time + 1 / 30); break
                    case Qt.Key_Home: root.sequence.playback.rewind(); break
                    case Qt.Key_End: root.sequence.seek(root.sequence.duration); break
                    default: return
                    }
                } else if (root.animation && root.animation.bound && !root.animation.busy) {
                    switch (event.key) {
                    case Qt.Key_Space: root.animation.togglePlay(); break
                    case Qt.Key_Left: root.animation.step(-1); break
                    case Qt.Key_Right: root.animation.step(1); break
                    case Qt.Key_Home: root.animation.rewind(); break
                    case Qt.Key_End: root.animation.jumpEnd(); break
                    default: return
                    }
                } else return
                event.accepted = true
            }
        }
        Rectangle { anchors.fill: parent; color: "transparent"; border.width: 2; border.color: Theme.accent; visible: viewport.activeFocus }
        Rectangle {
            visible: root.boneMarker.visible === true
            x: (root.boneMarker.x || 0) - 6
            y: (root.boneMarker.y || 0) - 6
            width: 12; height: 12; radius: 6
            color: Theme.accent; border.color: Theme.foreground; border.width: 2
            Label { x: 16; y: -4; text: root.selectedBoneName; textFormat: Text.PlainText; color: Theme.foreground; style: Text.Outline; styleColor: Theme.background }
        }
        Flow {
            id: tools
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.margins: 10
            width: Math.max(0, parent.width - (axes.visible ? axes.width + 30 : 20))
            spacing: 4
            UiComboBox {
                objectName: root.objectName + ".materialShape"
                visible: root.materialInspector !== null
                model: root.originalMeshAvailable ? [qsTrId("ui.MaterialInspectorView.sphere"), qsTrId("ui.MaterialInspectorView.plane"), qsTrId("ui.MaterialInspectorView.model_map_materials")] : [qsTrId("ui.MaterialInspectorView.sphere"), qsTrId("ui.MaterialInspectorView.plane")]
                currentIndex: root.originalMesh && root.originalMeshAvailable ? 2 : root.materialInspector ? root.materialInspector.primitiveShape - 1 : 0
                Accessible.name: L10n.text(qsTrId("ui.MaterialInspectorView.material_preview_primitive"))
                onActivated: index => {
                    if (index < 2) {
                        root.materialInspector.primitiveShape = index + 1
                    }
                    root.originalMeshRequested(index === 2)
                }
            }
            RenderTechniqueSelector { viewport: root.viewport; enabled: root.ready }
            RenderOutputButton { viewport: root.viewport }
            ViewportToolButton {
                id: surfaceButton
                objectName: "renderSurfaceMode"
                readonly property var choices: root.neutralGeometry
                    ? [qsTrId("ui.RenderViewport.neutral_shading"), qsTrId("ui.MaterialInspectorView.wireframe")]
                    : [
                        qsTrId("ui.RenderViewport.lit"),
                        qsTrId("ui.RenderViewport.unlit"),
                        qsTrId("ui.MaterialInspectorView.wireframe"),
                        qsTrId("ui.RenderViewport.geometry_normals"),
                        qsTrId("ui.RenderViewport.material_normals"),
                        qsTrId("ui.RenderViewport.material_roughness"),
                        qsTrId("ui.RenderViewport.material_specular"),
                        qsTrId("ui.RenderViewport.material_ambient_occlusion"),
                        qsTrId("ui.RenderViewport.material_emission")
                    ]
                readonly property int selection: root.neutralGeometry ? (viewport.surfaceMode === 2 ? 1 : 0)
                    : !viewport.materialEnabled ? 3
                    : viewport.surfaceMode === 0 && viewport.materialView >= 2 ? viewport.materialView + 2
                    : viewport.surfaceMode
                text: L10n.text(choices[selection]) + " ▾"
                enabled: root.ready
                onClicked: surfaceMenu.popup(0, height + 4)
                UiMenu {
                    id: surfaceMenu
                    popupType: Popup.Item
                    Repeater {
                        model: surfaceButton.choices
                        UiMenuItem {
                            required property var modelData
                            required property int index
                            text: L10n.text(modelData)
                            checkable: true
                            checked: index === surfaceButton.selection
                            onTriggered: {
                                if (root.neutralGeometry) {
                                    viewport.surfaceMode = index === 1 ? 2 : 0
                                    viewport.materialEnabled = index === 1
                                } else {
                                    viewport.materialView = index >= 4 ? index - 2 : 0
                                    if (index !== 3) viewport.surfaceMode = index < 3 ? index : 0
                                    viewport.materialEnabled = index !== 3
                                }
                            }
                        }
                    }
                }
            }
            ViewportToolButton {
                text: L10n.text(qsTrId("ui.RenderViewport.overlays"))
                onClicked: displayMenu.popup()
                UiMenu {
                    id: displayMenu
                    popupType: Popup.Item
                    UiMenuItem { text: L10n.text(qsTrId("ui.RenderViewport.skeleton_orange")); enabled: root.ready && root.info.hasSkeletonDisplay === true; checkable: true; checked: (viewport.displayFlags & 4) !== 0; onTriggered: viewport.setDisplayEnabled(4, checked) }
                    UiMenuItem { text: L10n.text(qsTrId("ui.MediaPane.normal_arrows_cyan")); enabled: root.ready; checkable: true; checked: (viewport.displayFlags & 1) !== 0; onTriggered: viewport.setDisplayEnabled(1, checked) }
                    UiMenuItem { text: L10n.text(qsTrId("ui.MediaPane.tangent_arrows_magenta")); enabled: root.ready; checkable: true; checked: (viewport.displayFlags & 2) !== 0; onTriggered: viewport.setDisplayEnabled(2, checked) }
                    UiMenuItem { text: L10n.text(qsTrId("ui.MediaPane.face_orientation_blue_front_red_back_2")); enabled: root.ready; checkable: true; checked: (viewport.displayFlags & 8) !== 0; onTriggered: viewport.setDisplayEnabled(8, checked) }
                    MenuSeparator {}
                    UiMenuItem { text: L10n.text(qsTrId("ui.RenderViewport.statistics")); checkable: true; checked: root.statisticsOpen; onTriggered: root.statisticsOpen = checked }
                    UiMenuItem { text: L10n.text(qsTrId("ui.RenderViewport.smooth_axis_transitions")); checkable: true; checked: viewport.cameraAnimations; onTriggered: viewport.cameraAnimations = checked }
                }
            }
            ViewportToolButton {
                objectName: "collisionOverlay"
                visible: root.collisionControls && viewport.collisionRows.length > 0
                text: L10n.text(qsTrId("ui.Collision.overlay"))
                enabled: viewport.collisionDrawable && viewport.collisionAligned
                checkable: true
                checked: viewport.collisionMode === 1
                onClicked: viewport.collisionMode = viewport.collisionMode === 1 ? 0 : 1
            }
            ViewportToolButton {
                objectName: "collisionOnly"
                visible: root.collisionControls && viewport.collisionRows.length > 0
                text: L10n.text(qsTrId("ui.Collision.only"))
                enabled: viewport.collisionDrawable
                checkable: true
                checked: viewport.collisionMode === 2
                onClicked: viewport.collisionMode = viewport.collisionMode === 2 ? 0 : 2
            }
            ViewportToolButton { id: lamp; text: L10n.text(qsTrId("ui.LightingPane.lighting_and_environment")); iconName: "sun"; enabled: root.ready && viewport.materialEnabled; checkable: true; checked: lightingPopup.visible; onClicked: { if (lightingPopup.visible) lightingPopup.close(); else { displayMenu.close(); surfaceMenu.close(); lightingPopup.open() } } }
            ViewportToolButton { objectName: "frameRenderView"; text: L10n.text(qsTrId("ui.RenderViewport.fit_view_f")); iconName: "frame"; enabled: root.ready; onClicked: { viewport.frameCamera(); viewport.forceActiveFocus() } }
        }
        ViewportAxes { id: axes; anchors.top: parent.top; anchors.right: parent.right; anchors.margins: 6; viewport: viewport; visible: root.ready && parent.width >= 260 && parent.height >= 170 }
        Rectangle {
            anchors.left: parent.left
            anchors.top: tools.bottom
            anchors.margins: 6
            anchors.leftMargin: 10
            width: Math.min(statistics.implicitWidth + 16, Math.max(0, parent.width - 120))
            height: statistics.implicitHeight + 12
            radius: 3
            color: ViewportStyle.overlay
            visible: root.ready && root.statisticsOpen
            Label {
                id: statistics
                anchors.fill: parent
                anchors.margins: 6
                text: L10n.format("ui.Preview.geometry_summary", [(root.info.vertices || 0), (root.info.triangles || 0)])
                textFormat: Text.PlainText
                color: ViewportStyle.secondary
                font.pixelSize: 12
                elide: Text.ElideMiddle
            }
        }
        Label { anchors.centerIn: parent; width: Math.max(0, parent.width - 40); text: L10n.text(root.emptyText); visible: false; color: ViewportStyle.secondary; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap }
        Rectangle {
            id: fpsOverlay
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            anchors.margins: 10
            width: Math.max(92, fpsLabel.implicitWidth + 16)
            height: fpsLabel.implicitHeight + 10
            radius: 3
            color: ViewportStyle.overlay
            visible: root.ready
            Label {
                id: fpsLabel
                objectName: root.objectName + ".fps"
                anchors.centerIn: parent
                text: "FPS " + (viewport.framesPerSecond < 0 ? "—" : viewport.framesPerSecond.toFixed(1))
                textFormat: Text.PlainText
                color: ViewportStyle.foreground
                font.pixelSize: 12
                font.family: "Consolas"
                Accessible.description: qsTrId("ui.RenderViewport.fps_description")
            }
        }
        ViewportToolButton { anchors.right: parent.right; anchors.bottom: help.top; anchors.margins: 10; text: L10n.text(root.detailsOpen ? qsTrId("ui.RenderViewport.collapse_details_panel") : qsTrId("ui.RenderViewport.expand_details_panel")); iconName: "inspector"; visible: root.detailsAvailable; checkable: true; checked: root.detailsOpen; onClicked: root.detailsRequested() }
        ViewportToolButton { id: help; anchors.right: parent.right; anchors.bottom: parent.bottom; anchors.margins: 10; text: L10n.text(qsTrId("ui.RenderViewport.camera_controls")); iconName: "info"; onClicked: helpPopup.open() }
        Popup {
            id: helpPopup
            x: Math.max(4, root.width - width - 10)
            y: Math.max(4, root.height - height - 46)
            width: Math.min(300, root.width - 8)
            padding: 12
            popupType: Popup.Item
            closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
            background: Rectangle { color: Theme.panel; border.color: Theme.border; radius: 5 }
            contentItem: Label { text: L10n.text(qsTrId("ui.RenderViewport.left_drag_to_orbit_middle_drag_to_pan_scroll_to_zoom_right_mouse")); color: Theme.foreground; wrapMode: Text.WordWrap }
        }
        Popup {
            id: lightingPopup
            objectName: "viewportLightingPopup"
            x: 10
            y: tools.y + tools.height + 6
            width: Math.min(350, Math.max(0, root.width - 20))
            height: Math.min(620, Math.max(0, root.height - y - 10))
            padding: 8
            focus: true
            popupType: Popup.Item
            closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
            background: Rectangle { color: Theme.panel; border.color: Theme.border; radius: 5 }
            contentItem: ScrollView { id: lightingScroll; clip: true; contentWidth: availableWidth; LightingPane { width: lightingScroll.availableWidth; lighting: viewport.lighting; viewport: viewport } }
        }
    }
    LoadingFeedback {
        id: loadStatus
        central: true
        foreground: ViewportStyle.foreground
        errorColor: ViewportStyle.xAxis
        z: 3
        objectName: root.objectName + ".loading"
        anchors.centerIn: parent
        width: Math.max(0, Math.min(480, parent.width - 32))
        subjectText: root.controller ? L10n.text(root.controller.selected.name || "") : ""
        progress: root.loadProgress
        normalOnly: true
        visible: root.loading
        busy: root.loading
        fallbackText: L10n.text(qsTrId("ui.Preview.loading"))
        canCancel: false
        canRetry: false
        onCancelRequested: { if (root.materialInspector) { if (root.controller) root.controller.cancelText(); root.materialInspector.cancelPreparation() } else root.controller.cancelGeometry() }
        onRetryRequested: root.materialInspector ? root.reloadRequested() : root.controller.retryGeometry()
    }
}
