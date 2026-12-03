import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var controller
    property string filter: ""
    signal configurationRequested()
    readonly property bool ready: controller && controller.ready
    readonly property bool editable: ready && !controller.busy
    readonly property bool hasMatches: children.some(child => child.available === true && child.matches === true)
    spacing: 0
    SkeletonDialog { id: skeletonDetails; geometryPreview: root.controller ? root.controller.geometryPreview : null }
    ViewportDetailsSection {
        title: L10n.text(qsTrId("ui.ViewportAnimationDetails.information"))
        keywords: qsTrId("ui.ViewportAnimationDetails.name_animation_frames_duration_status")
        filter: root.filter
        Label { Layout.fillWidth: true; text: L10n.text(root.controller && root.controller.name.length ? root.controller.name : qsTrId("ui.ViewportAnimationDetails.no_animation_open")); textFormat: Text.PlainText; font.weight: Font.DemiBold; color: Theme.foreground; wrapMode: Text.WrapAnywhere }
        Label { Layout.fillWidth: true; text: L10n.text(root.ready ? root.controller.info : qsTrId("ui.AnimationPanel.no_animation")); textFormat: Text.PlainText; color: Theme.secondary; wrapMode: Text.WrapAnywhere }
        Label { Layout.fillWidth: true; text: root.controller ? root.controller.modelName : ""; textFormat: Text.PlainText; wrapMode: Text.WrapAnywhere; color: Theme.foreground }
        UiButton { objectName: "editAnimationConfiguration"; text: L10n.text(qsTrId("ui.ModelConfiguration.edit")); onClicked: root.configurationRequested() }
        UiButton { text: L10n.text(qsTrId("ui.ViewportAnimationDetails.model_skeleton_details")); enabled: root.controller && root.controller.geometryPreview.skeletonModel.available; onClicked: skeletonDetails.open() }
        RowLayout {
            Layout.fillWidth: true
            UiToolButton { text: L10n.text(qsTrId("ui.AudioPane.read_again")); iconName: "refresh"; enabled: root.editable; onClicked: root.controller.reload() }
            UiToolButton { text: L10n.text(qsTrId("ui.AudioPane.cancel_reading")); visible: root.controller && root.controller.busy; onClicked: root.controller.cancel() }
            Item { Layout.fillWidth: true }
            UiToolButton { text: L10n.text(qsTrId("ui.ViewportAnimationDetails.close_animation")); iconName: "close"; enabled: root.ready || (root.controller && root.controller.busy); onClicked: root.controller.clear() }
        }
        Label { Layout.fillWidth: true; text: L10n.text(root.controller ? root.controller.playbackStatus : ""); textFormat: Text.PlainText; color: Theme.secondary; wrapMode: Text.WrapAnywhere }
    }
}
