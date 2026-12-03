import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Shapes

UiDialog {
    id: root
    required property var controller
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(1200, parent ? parent.width - 32 : 1200)
    height: Math.min(800, parent ? parent.height - 32 : 800)
    title: L10n.text(qsTrId("ui.ReferenceDialog.reference_viewer"))
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    property real zoom: 1
    property real panX: 0
    property real panY: 0
    function resetView() { zoom = 1; panX = 0; panY = 0 }
    function syncOpen() {
        if (controller && controller.opened && !visible) open()
        else if ((!controller || !controller.opened) && visible) close()
    }
    onClosed: if (controller && controller.opened) controller.close()
    Component.onCompleted: syncOpen()
    Connections {
        target: root.controller
        function onChanged() { root.syncOpen() }
        function onLayoutChanged() { root.panX = 0; root.panY = 0 }
    }
    onOpened: { resetView(); graphViewport.forceActiveFocus() }
    contentItem: ColumnLayout {
        spacing: 8
        RowLayout {
            Layout.fillWidth: true
            UiButton { text: L10n.text(qsTrId("ui.ReferenceDialog.back")); enabled: root.controller && root.controller.canBack && !root.controller.busy; onClicked: root.controller.back() }
            Label { text: L10n.text(qsTrId("ui.ReferenceDialog.depth")); color: Theme.secondary }
            UiSpinBox { id: depth; from: 1; to: 4; value: root.controller ? root.controller.depth : 1; Accessible.name: L10n.text(qsTrId("ui.ReferenceDialog.reference_traversal_depth")); onValueModified: root.controller.setLimits(value, budget.value) }
            Label { text: L10n.text(qsTrId("ui.ReferenceDialog.node_limit")); color: Theme.secondary }
            UiSpinBox { id: budget; from: 10; to: 1000; value: root.controller ? root.controller.maxNodes : 150; editable: true; Accessible.name: L10n.text(qsTrId("ui.ReferenceDialog.reference_graph_node_limit")); onValueModified: root.controller.setLimits(depth.value, value) }
            UiButton { text: L10n.text(qsTrId("ui.ReferenceDialog.update")); enabled: root.controller && !root.controller.busy; onClicked: root.controller.refresh(depth.value, budget.value) }
            Item { Layout.fillWidth: true }
            BusyIndicator { running: root.controller && root.controller.busy; visible: running; implicitWidth: 28; implicitHeight: 28; Accessible.name: L10n.text(qsTrId("ui.ReferenceDialog.reading_reference_relationships")) }
            UiButton { text: L10n.text(qsTrId("ui.ExportDialog.cancel_query")); visible: root.controller && root.controller.busy; onClicked: root.controller.cancel() }
        }
        Label { text: L10n.text(root.controller ? root.controller.title : L10n.text("")); textFormat: Text.PlainText; elide: Text.ElideMiddle; Layout.fillWidth: true; color: Theme.foreground; font.bold: true }
        RowLayout {
            Layout.fillWidth: true
            Label { text: L10n.text(qsTrId("ui.ReferenceDialog.referrers_current_asset_dependencies")); color: Theme.secondary; Layout.fillWidth: true }
            UiButton { text: L10n.text("−"); Accessible.name: L10n.text(qsTrId("ui.ReferenceDialog.zoom_out_reference_graph")); onClicked: root.zoom = Math.max(0.25, root.zoom / 1.2) }
            UiButton { text: L10n.text(Math.round(root.zoom * 100) + "%"); Accessible.name: L10n.text(qsTrId("ui.ReferenceDialog.reset_reference_graph")); onClicked: root.resetView() }
            UiButton { text: L10n.text("+"); Accessible.name: L10n.text(qsTrId("ui.ReferenceDialog.zoom_in_reference_graph")); onClicked: root.zoom = Math.min(2.5, root.zoom * 1.2) }
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 8
            Rectangle {
                id: graphViewport
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumWidth: 220
                Layout.minimumHeight: 160
                color: Theme.background
                border.color: activeFocus ? Theme.accent : Theme.border
                clip: true
                activeFocusOnTab: true
                Accessible.role: Accessible.Pane
                Accessible.name: L10n.text(qsTrId("ui.ReferenceDialog.asset_reference_graph_drag_to_pan_scroll_to_zoom_home_to_reset"))
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Left) root.panX += 32
                    else if (event.key === Qt.Key_Right) root.panX -= 32
                    else if (event.key === Qt.Key_Up) root.panY += 32
                    else if (event.key === Qt.Key_Down) root.panY -= 32
                    else if (event.key === Qt.Key_Home) root.resetView()
                    else if (event.key === Qt.Key_Plus || event.key === Qt.Key_Equal) root.zoom = Math.min(2.5, root.zoom * 1.2)
                    else if (event.key === Qt.Key_Minus) root.zoom = Math.max(0.25, root.zoom / 1.2)
                    else { event.accepted = false; return }
                    event.accepted = true
                }
                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton | Qt.MiddleButton
                    property real startX: 0
                    property real startY: 0
                    property real pressX: 0
                    property real pressY: 0
                    onPressed: mouse => { graphViewport.forceActiveFocus(); startX = root.panX; startY = root.panY; pressX = mouse.x; pressY = mouse.y }
                    onPositionChanged: mouse => { if (pressed) { root.panX = startX + mouse.x - pressX; root.panY = startY + mouse.y - pressY } }
                    onWheel: wheel => {
                        const before = root.zoom
                        const next = Math.max(0.25, Math.min(2.5, before * (wheel.angleDelta.y >= 0 ? 1.2 : 1 / 1.2)))
                        root.panX = wheel.x - graphViewport.width / 2 - (wheel.x - graphViewport.width / 2 - root.panX) * next / before
                        root.panY = wheel.y - graphViewport.height / 2 - (wheel.y - graphViewport.height / 2 - root.panY) * next / before
                        root.zoom = next
                        wheel.accepted = true
                    }
                }
                Item {
                    id: plane
                    width: root.controller ? root.controller.graphWidth : 0
                    height: root.controller ? root.controller.graphHeight : 0
                    x: graphViewport.width / 2 + root.panX - (root.controller ? root.controller.rootX : 0) * root.zoom
                    y: graphViewport.height / 2 + root.panY - (root.controller ? root.controller.rootY : 0) * root.zoom
                    scale: root.zoom
                    transformOrigin: Item.TopLeft
                    Shape {
                        anchors.fill: parent
                        preferredRendererType: Shape.CurveRenderer
                        ShapePath { strokeColor: Theme.border; strokeWidth: 1.3; fillColor: "transparent"; PathSvg { path: root.controller ? root.controller.linkPath : "" } }
                    }
                    Repeater {
                        model: root.controller ? root.controller.nodes : null
                        delegate: ItemDelegate {
                            required property int index
                            required property string nodeId
                            required property string nodeName
                            required property string nodeKind
                            required property real nodeX
                            required property real nodeY
                            required property bool unresolved
                            required property bool hasAsset
                            x: nodeX; y: nodeY; width: 190; height: 78
                            enabled: root.controller && !root.controller.busy
                            highlighted: root.controller && root.controller.selectedId === nodeId
                            Accessible.name: L10n.text(nodeKind + "，" + nodeName + (unresolved ? qsTrId("ui.ReferenceDialog.unresolved") : ""))
                            onClicked: root.controller.selectNode(index)
                            onDoubleClicked: if (hasAsset) root.controller.recenter(index)
                            background: Rectangle { color: parent.highlighted ? Theme.selection : parent.hovered ? Theme.raised : Theme.panel; border.width: parent.highlighted ? 2 : 1; border.color: parent.unresolved ? Theme.accent : Theme.border; radius: 5 }
                            contentItem: Column {
                                spacing: 4
                                Label { width: parent.width; text: L10n.text(nodeKind + (unresolved ? qsTrId("ui.ReferenceDialog.unresolved_2") : "")); textFormat: Text.PlainText; elide: Text.ElideRight; color: Theme.secondary; font.pixelSize: 11 }
                                Label { width: parent.width; text: L10n.text(nodeName); textFormat: Text.PlainText; wrapMode: Text.WrapAnywhere; maximumLineCount: 2; elide: Text.ElideRight; color: Theme.foreground; font.pixelSize: 12 }
                            }
                            ToolTip.visible: hovered
                            ToolTip.text: L10n.text(nodeName)
                        }
                    }
                }
            }
            Pane {
                Layout.preferredWidth: 260
                Layout.fillHeight: true
                padding: 10
                background: Rectangle { color: Theme.panel; border.color: Theme.border; radius: 5 }
                ColumnLayout {
                    anchors.fill: parent
                    Label { text: L10n.text(qsTrId("ui.ReferenceDialog.node_and_reference_details")); color: Theme.foreground; font.bold: true }
                    ScrollView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        TextArea { text: L10n.text(root.controller ? root.controller.details : ""); readOnly: true; selectByMouse: true; wrapMode: TextEdit.WrapAnywhere; textFormat: TextEdit.PlainText; color: Theme.foreground; Accessible.name: L10n.text(qsTrId("ui.ReferenceDialog.selected_node_and_relationship_fields")) }
                    }
                    UiButton { text: L10n.text(qsTrId("ui.ReferenceDialog.center_on_this_asset")); Layout.fillWidth: true; enabled: root.controller && root.controller.selectedResolvable && !root.controller.busy; onClicked: root.controller.recenter() }
                    UiButton { text: L10n.text(qsTrId("ui.ReferenceDialog.preview_this_asset")); Layout.fillWidth: true; enabled: root.controller && root.controller.selectedResolvable && !root.controller.busy; onClicked: root.controller.previewSelected() }
                }
            }
        }
        Label {
            Layout.fillWidth: true
            text: L10n.text(root.controller ? root.controller.status : "")
            textFormat: Text.PlainText
            color: Theme.secondary
            wrapMode: Text.WrapAnywhere
            maximumLineCount: 4
            elide: Text.ElideRight
            ToolTip.visible: statusHover.hovered
            ToolTip.text: L10n.text(text)
            HoverHandler { id: statusHover }
        }
        Label { Layout.fillWidth: true; text: L10n.text(root.controller ? root.controller.error : ""); visible: text.length > 0; textFormat: Text.PlainText; color: Theme.accent; wrapMode: Text.WrapAnywhere; Accessible.role: Accessible.AlertMessage }
    }
    footer: DialogButtonBox { UiButton { text: L10n.text(qsTrId("ui.ExportDialog.close")); DialogButtonBox.buttonRole: DialogButtonBox.RejectRole; onClicked: root.close() } }
}
