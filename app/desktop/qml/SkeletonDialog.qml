import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

UiDialog {
    id: root
    required property var geometryPreview
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(560, parent ? parent.width - 32 : 560)
    height: Math.min(620, parent ? parent.height - 32 : 620)
    title: L10n.text(qsTrId("ui.CharactersPane.skeleton"))
    modal: true
    focus: true
    contentItem: SkeletonTree { bones: root.geometryPreview ? root.geometryPreview.skeletonModel : null }
    standardButtons: Dialog.Close
}
