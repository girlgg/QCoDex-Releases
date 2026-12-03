import QtQuick
import QtQuick.Controls

Rectangle {
    id: root
    required property var controller
    property bool animation: false
    property bool timeline: false
    property string objectId: ""
    property string trackId: ""
    property string scope: ""
    property bool snap: true
    property real pixelsPerSecond: 0
    color: drop.containsDrag ? "#304d9de0" : "transparent"
    border.color: Theme.accent
    border.width: drop.containsDrag ? 2 : 0
    function token(event) { return event.source && event.source.assetToken ? event.source.assetToken : "" }
    DropArea {
        id: drop
        anchors.fill: parent
        keys: ["qcodex.native-asset"]
        onEntered: event => { event.accepted = root.controller !== null && root.controller.acceptsAssetDrop(root.token(event), root.animation, root.objectId) }
        onDropped: event => {
            const start = root.timeline ? (root.pixelsPerSecond > 0 ? event.x / root.pixelsPerSecond : event.x / Math.max(1, width) * root.controller.duration) : root.controller.time
            if (root.controller.dropAsset(root.token(event), root.animation, root.objectId, root.scope, start, root.snap, root.trackId)) event.acceptProposedAction()
        }
    }
    Label { anchors.top: parent.top; anchors.right: parent.right; anchors.margins: 8; visible: drop.containsDrag; text: L10n.text(root.animation ? qsTrId("ui.AssetDropSurface.add_animation_clip") : qsTrId("ui.AssetDropSurface.add_model_object")); color: Theme.foreground }
}
