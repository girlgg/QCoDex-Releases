import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var controller
    required property var graphics
    required property var viewportPreferences
    property string filter: ""
    property var collisionViewport: null
    property var mapViewport: null
    property bool physicsOpen: false
    signal collisionSourceRequested()
    readonly property var geometry: controller ? controller.geometryPreview : null
    readonly property var info: geometry ? geometry.info : ({})
    readonly property bool scene: controller && controller.selected.sceneAvailable === true
    readonly property bool busy: controller && (controller.reading || controller.geometryReading || controller.imageReading)
    readonly property bool hasMatches: true
    spacing: 0
    function reload() { if (controller && controller.previewParameters.valid) controller.readConfiguredPreview() }
    Connections {
        target: root.collisionViewport
        function onCollisionSourceChanged() { root.physicsOpen = false }
        function onCollisionViewChanged() {
            if (root.collisionViewport.collisionSelection || root.collisionViewport.collisionMode)
                root.physicsOpen = true
        }
    }
    RowLayout {
        Layout.fillWidth: true
        visible: !!root.collisionViewport && root.collisionViewport.collisionRows.length > 0
        UiTabButton {
            text: qsTrId("ui.Collision.model")
            checked: !root.physicsOpen
            onClicked: root.physicsOpen = false
        }
        UiTabButton {
            text: qsTrId("ui.Collision.physics")
            checked: root.physicsOpen
            onClicked: root.physicsOpen = true
        }
    }
    ViewportCollisionDetails {
        Layout.fillWidth: true
        visible: root.physicsOpen
        viewport: root.collisionViewport
        filter: root.filter
        onSourceRequested: root.collisionSourceRequested()
    }
    ViewportDetailsSection {
        title: qsTrId("ui.ViewportAnimationDetails.information")
        available: !root.physicsOpen
        Label { Layout.fillWidth: true; text: root.controller ? root.controller.selected.name || "" : ""; color: Theme.foreground; textFormat: Text.PlainText; wrapMode: Text.WrapAnywhere }
        Repeater {
            model: [
                {key: "meshes", title: qsTrId("ui.Preview.meshes")},
                {key: "vertices", title: qsTrId("ui.Preview.vertices")},
                {key: "triangles", title: qsTrId("ui.Preview.triangles")},
                {key: "materialCount", title: qsTrId("ui.Preview.materials")},
                {key: "bones", title: qsTrId("ui.Preview.bones")},
                {key: "dimensions", title: qsTrId("ui.render.dimensions")}
            ]
            RowLayout {
                required property var modelData
                Layout.fillWidth: true
                visible: root.info[modelData.key] !== undefined
                Label { text: L10n.text(modelData.title); color: Theme.secondary; Layout.fillWidth: true }
                Label { text: String(root.info[modelData.key] ?? ""); color: Theme.foreground; textFormat: Text.PlainText }
            }
        }
    }
    ViewportDetailsSection {
        title: qsTrId("ui.ViewportAssetDetails.environment_state")
        available: !root.physicsOpen && root.mapViewport && root.mapViewport.renderTechnique === 0
                   && root.mapViewport.mapEnvironmentStateCount > 0
        UiComboBox {
            objectName: "mapEnvironmentState"
            Layout.fillWidth: true
            Accessible.name: L10n.text(qsTrId("ui.ViewportAssetDetails.environment_state"))
            model: [qsTrId("ui.ViewportAssetDetails.environment_camera"),
                ...Array.from({length: root.mapViewport ? root.mapViewport.mapEnvironmentStateCount : 0},
                              (_, n) => String(n + 1))]
            currentIndex: root.mapViewport ? root.mapViewport.mapEnvironmentState : 0
            onActivated: if (root.mapViewport) root.mapViewport.mapEnvironmentState = currentIndex
        }
    }
    ViewportDetailsSection {
        title: qsTrId("ui.ViewportAssetDetails.fog_state")
        available: !root.physicsOpen && root.mapViewport && root.mapViewport.renderTechnique === 0
                   && root.mapViewport.mapFogStateCount > 0
        UiComboBox {
            objectName: "mapFogState"
            Layout.fillWidth: true
            Accessible.name: L10n.text(qsTrId("ui.ViewportAssetDetails.fog_state"))
            model: [qsTrId("ui.ViewportAssetDetails.fog_default"),
                ...Array.from({length: root.mapViewport ? root.mapViewport.mapFogStateCount : 0},
                              (_, n) => String(n + 1))]
            currentIndex: root.mapViewport ? root.mapViewport.mapFogState : 0
            onActivated: if (root.mapViewport) root.mapViewport.mapFogState = currentIndex
        }
    }
    ViewportDetailsSection {
        title: qsTrId("ui.ViewportAssetDetails.sky")
        available: root.mapViewport && root.mapViewport.skySampleCount > 1 && root.mapViewport.renderTechnique !== 3
        RowLayout {
            Layout.fillWidth: true
            Label {
                text: L10n.text(qsTrId("ui.ViewportAssetDetails.sky_sample"))
                color: Theme.secondary
            }
            Slider {
                objectName: "mapSkySample"
                Layout.fillWidth: true
                from: 0
                to: root.mapViewport ? Math.max(0, root.mapViewport.skySampleCount - 1) : 0
                value: root.mapViewport ? root.mapViewport.skySample : 0
                stepSize: 0.01
                Accessible.name: L10n.text(qsTrId("ui.ViewportAssetDetails.sky_sample"))
                onMoved: if (root.mapViewport) root.mapViewport.skySample = value
            }
            Label {
                color: Theme.foreground
                text: root.mapViewport ? Number(root.mapViewport.skySample).toFixed(2) : ""
            }
        }
    }
    ViewportDetailsSection {
        title: qsTrId("ui.ViewportAssetDetails.weather")
        available: !root.physicsOpen && root.mapViewport && root.mapViewport.renderTechnique === 0
                   && (root.mapViewport.mapWeatherRowCount > 0 || root.mapViewport.mapWeatherTimeAvailable)
        RowLayout {
            Layout.fillWidth: true
            visible: root.mapViewport && root.mapViewport.mapWeatherRowCount > 0
            Label {
                text: L10n.text(qsTrId("ui.ViewportAssetDetails.weather_row"))
                color: Theme.secondary
            }
            UiComboBox {
                objectName: "mapWeatherRow"
                Layout.fillWidth: true
                Accessible.name: L10n.text(qsTrId("ui.ViewportAssetDetails.weather_row"))
                model: [qsTrId("ui.ViewportAssetDetails.weather_common"),
                    ...Array.from({length: root.mapViewport ? root.mapViewport.mapWeatherRowCount : 0}, (_, n) => String(n))]
                currentIndex: root.mapViewport ? root.mapViewport.mapWeatherRow + 1 : 0
                onActivated: if (root.mapViewport) root.mapViewport.mapWeatherRow = currentIndex - 1
            }
        }
        RowLayout {
            Layout.fillWidth: true
            visible: root.mapViewport && root.mapViewport.mapWeatherTimeAvailable
            Label {
                text: L10n.text(qsTrId("ui.ViewportAssetDetails.weather_time"))
                color: Theme.secondary
            }
            UiTextField {
                objectName: "mapWeatherTime"
                Layout.fillWidth: true
                Accessible.name: L10n.text(qsTrId("ui.ViewportAssetDetails.weather_time"))
                text: root.mapViewport ? String(root.mapViewport.mapWeatherTime) : ""
                selectByMouse: true
                validator: DoubleValidator { locale: "C"; bottom: 0 }
                onEditingFinished: {
                    if (root.mapViewport && acceptableInput && text.trim().length)
                        root.mapViewport.mapWeatherTime = Number(text)
                }
            }
        }
    }
    CheckBox {
        objectName: "mapDirectionalLight"
        visible: root.mapViewport && (root.mapViewport.mapDirectionalLightAvailable || root.mapViewport.mapSpotLightsAvailable
                                     || root.mapViewport.mapBakedLightingAvailable)
        text: L10n.text(qsTrId("ui.ViewportAssetDetails.map_directional_light"))
        checked: root.mapViewport && root.mapViewport.mapLighting
        onToggled: if (root.mapViewport) root.mapViewport.mapLighting = checked
    }
    ViewportDetailsSection {
        title: qsTrId("ui.ViewportAssetDetails.material_slots")
        available: !root.physicsOpen && !root.scene && root.geometry && root.geometry.materialSlots.count > 0
        ViewportMaterialSlots {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.max(100, Math.min(320, (root.geometry ? root.geometry.materialSlots.count : 0) * 34 + 36))
            slotModel: root.geometry ? root.geometry.materialSlots : null
            inspector: root.controller ? root.controller.materialInspector : null
        }
    }
    ViewportDetailsSection {
        title: qsTrId("ui.CharactersPane.skeleton")
        available: !root.physicsOpen && !root.scene && root.geometry && root.geometry.skeletonModel.available
        SkeletonTree { Layout.fillWidth: true; Layout.preferredHeight: 280; bones: root.geometry ? root.geometry.skeletonModel : null }
    }
}
