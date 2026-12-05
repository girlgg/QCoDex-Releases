import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/** @brief Dock 面板 2 的材质页面，仅装配共享视口和详情，不创建子文档导航。 */
Item {
    id: root
    required property var controller
    required property var graphics
    required property var viewportPreferences
    readonly property var inspector: controller ? controller.materialInspector : null
    property bool detailsOpen: width >= 660
    property real detailsWidth: 320
    property var originalMeshOverride
    readonly property int documentGeneration: controller ? controller.requestGeneration.geometry : 0
    readonly property bool originalMesh: originalMeshOverride ?? (inspector ? inspector.primitiveRequiresGeometry : false)
    onDocumentGenerationChanged: originalMeshOverride = undefined
    readonly property bool busy: controller && (controller.reading || inspector.busy || inspector.previewPreparing || inspector.primitivePreparing)
    property alias viewport: materialView.viewport
    signal originalAssetRequested()
    RenderViewport {
        id: materialView
        objectName: "materialDocument"
        anchors.fill: parent
        anchors.rightMargin: root.detailsOpen && root.width >= 660 ? details.width + 5 : 0
        graphics: root.graphics
        viewportPreferences: root.viewportPreferences
        controller: root.controller
        materialInspector: root.inspector
        originalMeshAvailable: root.controller && root.controller.materialOriginalMeshAvailable
        originalMesh: originalMeshAvailable && root.originalMesh
        geometrySource: originalMesh ? root.controller.geometryPreview : root.inspector ? root.inspector.primitivePreview : null
        busy: root.busy
        emptyText: qsTrId("ui.Main.material_preview")
        detailsOpen: root.detailsOpen
        onDetailsRequested: root.detailsOpen = !root.detailsOpen
        onReloadRequested: root.controller.readMaterialPreview()
        onOriginalMeshRequested: enabled => root.originalMeshOverride = enabled
    }
    ViewportDetailsPane {
        id: details
        objectName: "materialDetailsPane"
        opened: root.detailsOpen
        panelWidth: root.detailsWidth
        onCloseRequested: root.detailsOpen = false
        onWidthRequested: width => root.detailsWidth = width
        UiButton {
            objectName: "materialOriginalAsset"
            Layout.margins: 6
            visible: !!(root.controller && root.controller.available)
            enabled: visible && !root.controller.reading
            text: L10n.text(qsTrId("ui.DataPreview.open_original"))
            onClicked: root.originalAssetRequested()
        }
        MaterialInspectorView { enabled: !root.controller || !root.controller.reading; objectName: "materialDetails"; Layout.fillWidth: true; inspector: root.inspector; graphics: root.graphics; viewportPreferences: root.viewportPreferences; filter: details.filter }
    }
}
