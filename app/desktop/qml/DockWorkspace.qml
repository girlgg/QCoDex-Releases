import QtQuick
import QtQuick.Controls

Item {
    id: root
    required property var controller
    property list<Item> panelItems
    readonly property var layout: controller.state
    property bool dragCancelled: false
    property bool initialized: false
    clip: true
    function areaBounds(area) { return layout ? controller.bounds(area, width, height) : ({x: 0, y: 0, width: 0, height: 0}) }
    function placePanels() {
        if (!initialized || !layout || panelItems.length !== layout.panels.length) return
        for (let id = 0; id < panelItems.length; ++id) {
            const panel = layout.panels[id]
            const host = areas.itemAt(panel.area)
            if (!host) continue
            const pane = panelItems[id]
            if (pane.parent !== host.panelContent) pane.parent = host.panelContent
            pane.visible = panel.visible && layout.active[panel.area] === id
        }
    }
    Component.onCompleted: {
        for (let id = 0; id < panelItems.length; ++id) {
            const pane = panelItems[id]
            pane.x = 0; pane.y = 0
            pane.width = Qt.binding(function() { return pane.parent ? pane.parent.width : 0 })
            pane.height = Qt.binding(function() { return pane.parent ? pane.parent.height : 0 })
        }
        initialized = true
        placePanels()
    }
    Connections { target: root.controller; function onChanged() { root.placePanels() } }
    Shortcut {
        sequence: "Escape"
        enabled: root.controller.dragId >= 0
        onActivated: { root.dragCancelled = true; root.controller.cancelDrag() }
    }
    Repeater { id: areas; model: 14; delegate: DockArea { required property int index; areaId: index; workspace: root } }
    Repeater {
        model: 3
        delegate: Rectangle {
            required property int index
            readonly property var box: root.areaBounds(index)
            visible: root.layout.counts[index] > 0
            x: index === 0 ? box.width : index === 1 ? box.x - 5 : box.x
            y: index === 2 ? box.y - 5 : 0
            width: index === 2 ? box.width : 5
            height: index === 2 ? 5 : root.height
            color: splitter.containsMouse || splitter.pressed ? Theme.accent : Theme.border
            z: 1
            MouseArea {
                id: splitter
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: index === 2 ? Qt.SplitVCursor : Qt.SplitHCursor
                property point start
                property real before
                onPressed: mouse => { start = mapToItem(root, mouse.x, mouse.y); before = index === 0 ? root.layout.left : index === 1 ? root.layout.right : root.layout.bottom }
                onPositionChanged: mouse => {
                    if (!pressed) return
                    const point = mapToItem(root, mouse.x, mouse.y)
                    const change = index === 0 ? point.x - start.x : index === 1 ? start.x - point.x : start.y - point.y
                    root.controller.resizeSplit(index, before + change)
                }
                onReleased: root.controller.save()
                onCanceled: root.controller.save()
            }
        }
    }
    Rectangle {
        id: dropIndicator
        readonly property int area: root.controller.targetArea
        readonly property var box: area >= 0 ? root.areaBounds(area) : ({x: 0, y: 0, width: 0, height: 0})
        visible: root.controller.dragId >= 0 && area >= 0
        x: area === 1 && box.width === 0 ? root.width - 100 : box.x
        y: area === 2 && box.height === 0 ? root.height - 100 : box.y
        width: box.width > 0 ? box.width : area <= 1 ? 100 : root.width
        height: box.height > 0 ? box.height : area === 2 ? 100 : root.height
        color: "#224d9de0"; border.color: Theme.accent; border.width: 2
        z: 100
        Rectangle {
            readonly property int count: dropIndicator.area >= 0 ? root.layout.counts[dropIndicator.area] : 0
            x: Math.min(parent.width - 3, root.controller.targetOrder * Math.max(1, Math.min(150, (parent.width - (dropIndicator.area >= 4 ? 62 : 28)) / Math.max(1, count))))
            width: 3; height: 32; color: Theme.accent
        }
    }
}
