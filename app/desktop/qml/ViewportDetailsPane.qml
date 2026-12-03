import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/** @brief 预览页共用的右侧详情外观、宽度、折叠和滚动；不拥有文档或导航身份。 */
Item {
    id: root
    property bool opened: true
    property real panelWidth: 320
    property bool searchable: false
    property Component tabBar: null
    property Component editor: null
    property bool editing: false
    readonly property alias editorItem: editorLoader.item
    property string searchObjectName: objectName + ".search"
    property alias filter: propertyFilter.text
    property alias navigation: navigationColumn.data
    default property alias contents: detailColumn.data
    signal closeRequested()
    signal widthRequested(real requestedWidth)
    anchors.right: parent.right
    height: parent.height
    width: Math.min(panelWidth, Math.max(0, parent.width - 44))
    visible: opened
    data: [
        Rectangle {
            anchors.right: pane.left
            width: 5
            height: parent.height
            visible: root.parent.width >= 660
            color: resizeArea.containsMouse || resizeArea.pressed ? Theme.accent : Theme.border
            MouseArea {
                id: resizeArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.SplitHCursor
                property real before
                property real startX
                onPressed: mouse => { startX = mapToItem(root.parent, mouse.x, mouse.y).x; before = root.panelWidth }
                onPositionChanged: mouse => { if (pressed) root.widthRequested(Math.max(280, Math.min(root.parent.width * 0.6, before + startX - mapToItem(root.parent, mouse.x, mouse.y).x))) }
            }
        },
        Pane {
            id: pane
            anchors.fill: parent
            padding: 0
            background: Rectangle { color: Theme.panel; border.color: Theme.border }
            contentItem: ColumnLayout {
                spacing: 0
                RowLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: false
                    Layout.leftMargin: 8
                    Layout.rightMargin: 4
                    spacing: 2
                    Label { visible: !root.tabBar; text: L10n.text(qsTrId("ui.RenderWorkspace.details")); color: Theme.foreground; font.weight: Font.DemiBold; Layout.fillWidth: true }
                    Loader { Layout.fillWidth: true; visible: !!root.tabBar; sourceComponent: root.tabBar }
                    UiToolButton { text: L10n.text(qsTrId("ui.RenderWorkspace.narrow_details_panel")); iconName: "left"; visible: !root.tabBar && root.parent.width >= 660; enabled: root.panelWidth > 280; onClicked: root.widthRequested(Math.max(280, root.panelWidth - 32)) }
                    UiToolButton { text: L10n.text(qsTrId("ui.RenderWorkspace.widen_details_panel")); iconName: "right"; visible: !root.tabBar && root.parent.width >= 660; enabled: root.panelWidth < root.parent.width * 0.6; onClicked: root.widthRequested(Math.min(root.parent.width * 0.6, root.panelWidth + 32)) }
                    UiToolButton { objectName: root.objectName + ".close"; text: L10n.text(qsTrId("ui.RenderWorkspace.collapse_details")); iconName: "close"; onClicked: root.closeRequested() }
                }
                ColumnLayout { id: navigationColumn; Layout.fillWidth: true; Layout.fillHeight: false; visible: children.length > 0; spacing: 0 }
                UiTextField { id: propertyFilter; visible: root.searchable && !root.editing; objectName: root.searchObjectName; Layout.fillWidth: true; Layout.margins: 6; placeholderText: L10n.text(qsTrId("ui.RenderWorkspace.search_properties")); Accessible.name: L10n.text(qsTrId("ui.RenderWorkspace.search_property_groups_of_the_current_asset")) }
                ScrollView {
                    id: detailScroll
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    visible: !root.editing
                    clip: true
                    contentWidth: availableWidth
                    ColumnLayout { id: detailColumn; width: detailScroll.availableWidth; spacing: 0 }
                }
                Loader {
                    id: editorLoader
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    visible: root.editing
                    sourceComponent: root.editor
                }
            }
        }
    ]
}
