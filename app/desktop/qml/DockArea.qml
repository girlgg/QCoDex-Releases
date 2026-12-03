import QtQuick
import QtQuick.Controls

Rectangle {
    id: root
    required property var workspace
    required property int areaId
    readonly property var box: workspace.areaBounds(areaId)
    readonly property int activePanel: workspace.layout.active[areaId]
    readonly property int panelCount: workspace.layout.counts[areaId]
    readonly property bool floating: areaId >= 4
    readonly property real tabWidth: Math.max(1, Math.min(150, (width - (floating ? 62 : 28)) / Math.max(1, panelCount)))
    property alias panelContent: contentHost
    x: box.x; y: box.y; width: box.width; height: box.height
    visible: panelCount > 0
    z: floating ? 2 + workspace.layout.layers.indexOf(areaId) : 0
    color: Theme.panel
    border.color: Theme.border
    border.width: floating ? 1 : 0
    clip: true
    TapHandler {
        acceptedButtons: Qt.AllButtons
        onPressedChanged: if (pressed && root.activePanel >= 0) root.workspace.controller.focusPanel(root.activePanel)
    }
    Rectangle { width: parent.width; height: 32; color: Theme.background }
    Repeater {
        model: root.workspace.layout.panels.length
        delegate: Rectangle {
            id: tab
            required property int index
            readonly property var panel: root.workspace.layout.panels[index]
            readonly property int rank: root.workspace.layout.panels.filter(p => p.visible && p.area === root.areaId && p.order < panel.order).length
            x: rank * root.tabWidth; y: 0; width: root.tabWidth; height: 32
            visible: panel.visible && panel.area === root.areaId
            color: root.activePanel === index ? Theme.panel : "transparent"
            Rectangle { width: parent.width; height: 2; color: root.activePanel === tab.index ? Theme.accent : "transparent" }
            Text { x: 7; width: Math.max(0, parent.width - 35); height: 32; text: L10n.text(tab.panel.title); textFormat: Text.PlainText; color: Theme.foreground; verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight; font.pixelSize: 12 }
            MouseArea {
                width: Math.max(0, parent.width - 26); height: 32
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                property point start
                property bool dragged: false
                onPressed: mouse => {
                    if (mouse.button === Qt.RightButton) { placement.panelId = tab.index; placement.popup(); return }
                    start = mapToItem(root.workspace, mouse.x, mouse.y)
                    dragged = false; root.workspace.dragCancelled = false
                    root.workspace.forceActiveFocus()
                    root.workspace.controller.showPanel(tab.index)
                }
                onPositionChanged: mouse => {
                    if (!pressed || !(mouse.buttons & Qt.LeftButton) || root.workspace.dragCancelled) return
                    const point = mapToItem(root.workspace, mouse.x, mouse.y)
                    if (dragged || Math.abs(point.x - start.x) + Math.abs(point.y - start.y) > 5) {
                        dragged = true
                        root.workspace.controller.drag(tab.index, point.x, point.y, root.workspace.width, root.workspace.height)
                    }
                }
                onReleased: { if (dragged) root.workspace.controller.finishDrag(); dragged = false }
                onCanceled: { root.workspace.controller.cancelDrag(); dragged = false }
            }
            UiToolButton {
                x: Math.max(0, parent.width - 26); width: 26; height: 32
                text: L10n.text(L10n.format("ui.DockArea.hide", [tab.panel.title]))
                iconName: "close"
                Accessible.name: L10n.text(L10n.format("ui.DockArea.hide", [tab.panel.title]))
                onClicked: root.workspace.controller.hidePanel(tab.index)
            }
        }
    }
    Rectangle {
        visible: root.floating
        x: parent.width - 62; width: 30; height: 32
        color: "transparent"
        UiIcon { anchors.centerIn: parent; name: "grip" }
        MouseArea {
            anchors.fill: parent
            cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
            property point start
            property var before
            onPressed: mouse => { start = mapToItem(root.workspace, mouse.x, mouse.y); before = root.box; root.workspace.controller.focusPanel(root.activePanel) }
            onPositionChanged: mouse => {
                if (!pressed) return
                const point = mapToItem(root.workspace, mouse.x, mouse.y)
                root.workspace.controller.setFloating(root.areaId, before.x + point.x - start.x, before.y + point.y - start.y, before.width, before.height)
            }
            onReleased: root.workspace.controller.save()
            onCanceled: root.workspace.controller.save()
        }
    }
    UiToolButton {
        x: parent.width - 28; width: 28; height: 32; text: L10n.text(qsTrId("ui.DockArea.move_current_panel")); iconName: "more"
        Accessible.name: L10n.text(qsTrId("ui.DockArea.move_current_panel"))
        onClicked: { placement.panelId = root.activePanel; placement.popup() }
    }
    UiMenu { popupType: Popup.Item;

        id: placement
        property int panelId: -1
        UiMenuItem { text: L10n.text(qsTrId("ui.DockArea.dock_left")); onTriggered: root.workspace.controller.movePanel(placement.panelId, 0, root.workspace.layout.counts[0]) }
        UiMenuItem { text: L10n.text(qsTrId("ui.DockArea.dock_right")); onTriggered: root.workspace.controller.movePanel(placement.panelId, 1, root.workspace.layout.counts[1]) }
        UiMenuItem { text: L10n.text(qsTrId("ui.DockArea.dock_below")); onTriggered: root.workspace.controller.movePanel(placement.panelId, 2, root.workspace.layout.counts[2]) }
        UiMenuItem { text: L10n.text(qsTrId("ui.DockArea.group_in_center")); onTriggered: root.workspace.controller.movePanel(placement.panelId, 3, root.workspace.layout.counts[3]) }
        UiMenuItem { text: L10n.text(qsTrId("ui.DockArea.float")); onTriggered: root.workspace.controller.floatPanel(placement.panelId) }
        MenuSeparator { }
        UiMenuItem { text: L10n.text(qsTrId("ui.DockArea.hide_panel")); onTriggered: root.workspace.controller.hidePanel(placement.panelId) }
    }
    Item { id: contentHost; x: root.border.width; y: 32; width: Math.max(0, parent.width - 2 * root.border.width); height: Math.max(0, parent.height - 32 - root.border.width); clip: true }
    Rectangle {
        anchors.right: parent.right; anchors.bottom: parent.bottom; width: 14; height: 14
        visible: root.floating
        color: Theme.border
        MouseArea {
            anchors.fill: parent; cursorShape: Qt.SizeFDiagCursor
            property point start
            property var before
            onPressed: mouse => { start = mapToItem(root.workspace, mouse.x, mouse.y); before = root.box; root.workspace.controller.focusPanel(root.activePanel) }
            onPositionChanged: mouse => {
                if (!pressed) return
                const point = mapToItem(root.workspace, mouse.x, mouse.y)
                root.workspace.controller.setFloating(root.areaId, before.x, before.y, before.width + point.x - start.x, before.height + point.y - start.y)
            }
            onReleased: root.workspace.controller.save()
            onCanceled: root.workspace.controller.save()
        }
    }
}
