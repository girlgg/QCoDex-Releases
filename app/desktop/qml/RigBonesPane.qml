import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Frame {
    id: root
    required property var bones
    property bool mask: false
    property bool showChecks: mask
    signal boneActivated(string identifier)
    padding: 6
    background: Rectangle { color: Theme.panel; border.color: Theme.border }
    contentItem: ColumnLayout {
        spacing: 6
        UiTextField { id: query; Layout.fillWidth: true; placeholderText: L10n.text(root.mask ? qsTrId("ui.RigBonesPane.search_affected_bones") : qsTrId("ui.RigBonesPane.search_attachment_bones")); Accessible.name: L10n.text(placeholderText); onTextEdited: delay.restart() }
        Timer { id: delay; interval: 250; onTriggered: if (root.bones) root.bones.search(query.text) }
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(240, Math.max(56, contentHeight))
            clip: true
            reuseItems: true
            model: root.bones
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { }
            delegate: ItemDelegate {
                id: boneRow
                required property string boneIdentifier
                required property string boneName
                required property bool boneSelected
                required property bool boneUsable
                width: list.width
                enabled: boneUsable
                highlighted: boneSelected && (!root.mask || root.showChecks)
                onClicked: root.boneActivated(boneIdentifier)
                Accessible.name: L10n.text(boneName + " · " + boneIdentifier + (boneUsable ? "" : qsTrId("ui.RigBonesPane.duplicate_identity_attachment_unavailable")))
                ToolTip.visible: hovered
                ToolTip.text: L10n.text(boneIdentifier + (boneUsable ? "" : qsTrId("ui.RigBonesPane.identity_is_not_unique_within_the_current_scope")))
                contentItem: RowLayout {
                    UiCheckBox { visible: root.showChecks; checked: boneRow.boneSelected; onClicked: root.boneActivated(boneRow.boneIdentifier); Accessible.name: L10n.text(boneRow.boneName) }
                    Label { text: L10n.text(boneRow.boneName); textFormat: Text.PlainText; Layout.fillWidth: true; elide: Text.ElideRight; color: boneRow.boneUsable ? Theme.foreground : Theme.secondary }
                }
            }
            Label { anchors.centerIn: parent; visible: list.count === 0; text: L10n.text(qsTrId("ui.RigBonesPane.no_matching_bones_in_the_current_scope")); color: Theme.secondary }
        }
    }
}
