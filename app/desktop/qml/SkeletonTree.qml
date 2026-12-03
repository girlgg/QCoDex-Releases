import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/** @brief 按展开层级投影已保留骨架，ListView 仅实例化可见行。 */
ListView {
    id: root
    required property var bones
    objectName: "previewSkeletonTree"
    property int selectedBone: -1
    model: bones
    onCurrentItemChanged: if (currentItem) selectedBone = currentItem.boneIndex
    Connections {
        target: root.bones
        function onHierarchyReplaced() { root.selectedBone = -1; root.currentIndex = -1 }
        function onModelReset() { root.currentIndex = root.bones.rowForBone(root.selectedBone) }
    }
    clip: true
    reuseItems: true
    activeFocusOnTab: true
    keyNavigationEnabled: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}
    Accessible.name: L10n.text(qsTrId("ui.CharactersPane.skeleton"))
    Keys.onRightPressed: if (currentItem) bones.setExpanded(currentItem.boneIndex, true)
    Keys.onLeftPressed: if (currentItem) bones.setExpanded(currentItem.boneIndex, false)
    delegate: ItemDelegate {
        id: row
        required property int index
        required property int boneIndex
        required property string boneName
        required property int treeDepth
        required property bool hasChildren
        required property bool expanded
        width: ListView.view.width
        height: 30
        topPadding: 0
        bottomPadding: 0
        highlighted: ListView.isCurrentItem
        onClicked: { root.currentIndex = index; root.forceActiveFocus() }
        background: Rectangle { color: row.highlighted ? Theme.selection : row.hovered ? Theme.hover : "transparent"; border.color: row.visualFocus ? Theme.accent : "transparent" }
        contentItem: RowLayout {
            spacing: 2
            Item { Layout.preferredWidth: Math.min(row.treeDepth * 12, root.width * 0.35) }
            UiToolButton { implicitWidth: 24; implicitHeight: 24; Layout.alignment: Qt.AlignVCenter; iconName: row.expanded ? "down" : "right"; opacity: row.hasChildren ? 1 : 0; enabled: row.hasChildren; text: row.boneName; Accessible.name: row.boneName; onClicked: root.bones.setExpanded(row.boneIndex, !row.expanded) }
            Label {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumWidth: 0
                verticalAlignment: Text.AlignVCenter
                text: row.boneName
                textFormat: Text.PlainText
                color: Theme.foreground
                elide: Text.ElideRight
            }
        }
    }
}
