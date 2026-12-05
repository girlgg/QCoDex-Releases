import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/** @brief 同级贴图 Dock 的当前图像页面，共用预览工具与详情，不创建额外文档。 */
Item {
    id: root
    required property var controller
    required property var viewportPreferences
    property var graphics: null
    property bool detailsOpen: width >= 660
    property real detailsWidth: 320
    property int channelMask: 15
    readonly property var info: controller ? controller.imageInfo : ({})
    readonly property int availableChannels: info.channels || 0
    readonly property bool busy: controller && controller.imageReading
    readonly property bool retainedTexture: !!(controller && controller.inspectionImage)
    readonly property var retainedMips: retainedTexture ? (info.mips || []) : []
    readonly property bool volume: info.slice !== undefined
    readonly property string planeLabel: L10n.text(volume ? qsTrId("message.media-previewer.image_depth_slice") : qsTrId("message.media-previewer.image_layer_or_face"))
    property bool fitMode: true
    property real zoom: 1
    property real panX: 0
    property real panY: 0
    readonly property real fitScale: image.pixelSize.width > 0 ? Math.min(canvas.width / image.pixelSize.width, canvas.height / image.pixelSize.height) : 1
    readonly property real effectiveZoom: fitMode ? fitScale : zoom
    signal originalAssetRequested()
    function volumeDepth(mip) { return Math.max(1, Math.floor(root.info.depth / Math.pow(2, mip))) }
    function selectImagePlane(field, value) {
        if (root.retainedTexture) {
            root.controller.materialInspector.inspectImagePlane(field === "mip" ? value : root.info.mip,
                                                                 field === "mip" ? -1 : value)
            return
        }
        const parameters = root.controller.previewParameters
        if (field === "mip" && root.volume && parameters.values.slice != null && parameters.values.slice >= root.volumeDepth(value))
            parameters.setText("slice", String(root.volumeDepth(value) - 1))
        parameters.setText(field, String(value))
        root.controller.readConfiguredPreview(1024)
    }
    function fit() { fitMode = true; panX = 0; panY = 0 }
    function actualSize() { fitMode = false; zoom = 1; panX = 0; panY = 0 }
    function zoomAt(factor, x, y) {
        const previous = effectiveZoom
        const next = Math.max(0.01, Math.min(64, previous * factor))
        const dx = x - canvas.width / 2
        const dy = y - canvas.height / 2
        panX = dx - (dx - panX) * next / previous
        panY = dy - (dy - panY) * next / previous
        zoom = next
        fitMode = false
    }
    Rectangle {
        id: canvas
        objectName: "imageCanvas"
        anchors.fill: parent
        anchors.rightMargin: root.detailsOpen && root.width >= 660 ? details.width + 5 : 0
        color: ViewportStyle.background
        clip: true
        focus: true
        activeFocusOnTab: true
        Accessible.role: Accessible.Pane
        Accessible.name: L10n.text(qsTrId("ui.Preview.image_controls"))
        Canvas {
            id: checker
            x: Math.max(0, imageArea.x)
            y: Math.max(0, imageArea.y)
            width: Math.max(0, Math.min(canvas.width, imageArea.x + imageArea.width) - x)
            height: Math.max(0, Math.min(canvas.height, imageArea.y + imageArea.height) - y)
            visible: (image.channels & 8) !== 0 && (image.channels & 7) !== 0 && [1,2,4].indexOf(image.channels & 7) === -1
            onWidthChanged: requestPaint()
            onHeightChanged: requestPaint()
            onPaint: {
                const ctx = getContext("2d")
                ctx.fillStyle = ViewportStyle.border
                ctx.fillRect(0, 0, width, height)
                ctx.fillStyle = ViewportStyle.background
                for (let y = 0; y < height; y += 12) {
                    for (let x = 0; x < width; x += 12) {
                        if ((Math.floor(x / 12) + Math.floor(y / 12)) % 2 === 0) ctx.fillRect(x, y, 12, 12)
                    }
                }
            }
        }
        Item {
            id: imageArea
            x: (canvas.width - width) / 2 + root.panX
            y: (canvas.height - height) / 2 + root.panY
            width: image.pixelSize.width * root.effectiveZoom
            height: image.pixelSize.height * root.effectiveZoom
            visible: (root.channelMask & root.availableChannels) !== 0
            PreviewImage {
                id: image
                objectName: "previewImage"
                anchors.fill: parent
                source: root.controller ? root.controller.imageUrl : ""
                channels: root.channelMask & root.availableChannels
            }
        }
        MouseArea {
            id: pan
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton | Qt.MiddleButton
            cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
            property point last
            onPressed: mouse => { last = Qt.point(mouse.x, mouse.y); canvas.forceActiveFocus() }
            onPositionChanged: mouse => { if (pressed) { root.panX += mouse.x - last.x; root.panY += mouse.y - last.y; last = Qt.point(mouse.x, mouse.y) } }
            onWheel: wheel => { root.zoomAt(Math.pow(1.2, wheel.angleDelta.y / 120), wheel.x, wheel.y); wheel.accepted = true }
            onDoubleClicked: root.fit()
        }
        Keys.onPressed: event => {
            switch (event.key) {
            case Qt.Key_F: root.fit(); break
            case Qt.Key_1: root.actualSize(); break
            case Qt.Key_Plus: case Qt.Key_Equal: root.zoomAt(1.2, canvas.width / 2, canvas.height / 2); break
            case Qt.Key_Minus: root.zoomAt(1 / 1.2, canvas.width / 2, canvas.height / 2); break
            case Qt.Key_Left: root.panX += 24; break
            case Qt.Key_Right: root.panX -= 24; break
            case Qt.Key_Up: root.panY += 24; break
            case Qt.Key_Down: root.panY -= 24; break
            default: return
            }
            event.accepted = true
        }
        Flow {
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.margins: 10
            width: Math.max(0, parent.width - 20)
            spacing: 4
            Repeater {
                model: ["R", "G", "B", "A"]
                ViewportToolButton {
                    required property int index
                    required property string modelData
                    objectName: "imageChannel" + modelData
                    text: modelData
                    checkable: true
                    checked: (root.channelMask & (1 << index)) !== 0 && enabled
                    enabled: (root.availableChannels & (1 << index)) !== 0
                    Accessible.name: L10n.format("ui.Preview.channel", [modelData])
                    onClicked: root.channelMask ^= 1 << index
                }
            }
            ViewportToolButton { objectName: "imageFit"; text: qsTrId("ui.Preview.fit"); checkable: true; checked: root.fitMode; onClicked: root.fit() }
            ViewportToolButton { objectName: "imageActualSize"; text: "100%"; checkable: true; checked: !root.fitMode && root.zoom === 1; onClicked: root.actualSize() }
            ViewportToolButton { objectName: "imageZoomOut"; text: "−"; Accessible.name: L10n.text(qsTrId("ui.Preview.zoom_out")); onClicked: root.zoomAt(1 / 1.2, canvas.width / 2, canvas.height / 2) }
            ViewportToolButton { objectName: "imageZoomIn"; text: "+"; Accessible.name: L10n.text(qsTrId("ui.Preview.zoom_in")); onClicked: root.zoomAt(1.2, canvas.width / 2, canvas.height / 2) }
        }
        ViewportToolButton { anchors.right: parent.right; anchors.bottom: parent.bottom; anchors.margins: 10; iconName: "inspector"; text: qsTrId("ui.RenderWorkspace.details"); checkable: true; checked: root.detailsOpen; onClicked: root.detailsOpen = !root.detailsOpen }
        LoadingFeedback {
            objectName: "imageLoading"
            anchors.centerIn: parent
            central: true
            normalOnly: true
            busy: root.busy && image.source.toString().length === 0
            foreground: ViewportStyle.foreground
            fallbackText: L10n.text(qsTrId("ui.Preview.loading"))
        }
    }
    ViewportDetailsPane {
        id: details
        objectName: "imageDetailsPane"
        opened: root.detailsOpen
        panelWidth: root.detailsWidth
        onCloseRequested: root.detailsOpen = false
        onWidthRequested: width => root.detailsWidth = width
        ViewportDetailsSection {
            title: qsTrId("ui.ViewportAnimationDetails.information")
            Label { Layout.fillWidth: true; text: L10n.text(root.info.name || (root.controller ? root.controller.selected.name || "" : "")); color: Theme.foreground; textFormat: Text.PlainText; wrapMode: Text.WrapAnywhere }
            UiButton {
                objectName: "imageOriginalAsset"
                visible: !!(root.controller && root.controller.available)
                enabled: !root.busy
                text: L10n.text(qsTrId("ui.DataPreview.open_original"))
                onClicked: root.originalAssetRequested()
            }
            RowLayout {
                visible: root.info.width !== undefined
                Layout.fillWidth: true
                Label { text: L10n.text(qsTrId("ui.render.dimensions")); color: Theme.secondary; Layout.fillWidth: true }
                Label { text: (root.info.width || 0) + " × " + (root.info.height || 0) + (root.volume ? " × " + root.info.depth : ""); color: Theme.foreground }
            }
            RowLayout {
                visible: image.pixelSize.width > 0 && (image.pixelSize.width !== root.info.width || image.pixelSize.height !== root.info.height)
                Layout.fillWidth: true
                Label { text: L10n.text(qsTrId("ui.Preview.display_size")); color: Theme.secondary; Layout.fillWidth: true }
                Label { text: image.pixelSize.width + " × " + image.pixelSize.height; color: Theme.foreground }
            }
            RowLayout {
                visible: String(root.info.formatName || "").length > 0
                Layout.fillWidth: true
                Label { text: L10n.text(qsTrId("ui.Preview.format")); color: Theme.secondary; Layout.fillWidth: true }
                Label { text: root.info.formatName || ""; color: Theme.foreground }
            }
            RowLayout {
                visible: root.retainedTexture ? root.retainedMips.length > 1 : !!root.info.mipSelectable && root.info.mips > 1
                Layout.fillWidth: true
                Label { text: L10n.text(qsTrId("ui.MediaPane.image_mip_level")); color: Theme.secondary; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                UiSpinBox {
                    objectName: "imageMipLevel"
                    visible: !root.retainedTexture
                    from: 0
                    to: Math.max(0, (root.info.mips || 1) - 1)
                    value: root.info.mip || 0
                    editable: true
                    enabled: !root.busy
                    Accessible.name: L10n.text(qsTrId("ui.MediaPane.image_mip_level"))
                    onValueModified: root.selectImagePlane("mip", value)
                }
                UiComboBox {
                    objectName: "retainedImageMipLevel"
                    visible: root.retainedTexture
                    model: root.retainedMips.map(String)
                    currentIndex: root.retainedTexture ? root.retainedMips.indexOf(root.info.mip) : -1
                    enabled: !root.busy
                    Accessible.name: L10n.text(qsTrId("ui.MediaPane.image_mip_level"))
                    onActivated: index => root.selectImagePlane("mip", root.retainedMips[index])
                }
            }
            RowLayout {
                visible: root.volume || root.info.layer !== undefined
                Layout.fillWidth: true
                Label { text: root.planeLabel; color: Theme.secondary; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                UiSpinBox {
                    objectName: "imagePlaneIndex"
                    from: 0
                    to: (root.volume ? root.volumeDepth(root.info.mip || 0) : (root.info.layers || 1)) - 1
                    value: root.volume ? root.info.slice : (root.info.layer || 0)
                    editable: true
                    enabled: !root.busy && to > 0
                    Accessible.name: root.planeLabel
                    onValueModified: root.selectImagePlane(root.volume ? "slice" : "layer", value)
                }
            }
            Label {
                visible: text.length > 0
                Layout.fillWidth: true
                text: L10n.text(root.info.error || (root.controller ? root.controller.imageError : ""))
                color: Theme.error
                wrapMode: Text.WrapAnywhere
            }
        }
    }
}
