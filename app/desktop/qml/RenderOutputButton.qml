import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ViewportToolButton {
    id: root
    required property var viewport
    objectName: viewport.objectName + ".renderOutput"
    text: qsTrId("ui.render.output")
    enabled: viewport && viewport.geometrySource && !viewport.materialPreparing
    onClicked: openOutput()
    function openOutput() { technique.currentIndex = [0, 2, 3].indexOf(viewport.renderTechnique); outputDialog.open() }
    UiDialog {
        id: outputDialog
        objectName: root.viewport.objectName + ".renderDialog"
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(540, parent ? parent.width - 32 : 540)
        title: L10n.text(qsTrId("ui.render.output"))
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape
        contentItem: ColumnLayout {
            spacing: 12
            Label { text: L10n.text(qsTrId("ui.render.frozen_view")); wrapMode: Text.WordWrap; Layout.fillWidth: true; color: Theme.secondary }
            GridLayout {
                columns: 2
                columnSpacing: 16
                rowSpacing: 8
                Layout.fillWidth: true
                Label { text: L10n.text(qsTrId("ui.render.directory")); color: Theme.foreground }
                RowLayout {
                    Layout.fillWidth: true
                    UiTextField { id: directory; objectName: outputDialog.objectName + ".directory"; Layout.fillWidth: true; Accessible.name: L10n.text(qsTrId("ui.render.directory")) }
                    UiButton { text: qsTrId("ui.render.browse"); onClicked: folder.open() }
                }
                Label { text: L10n.text(qsTrId("ui.render.filename")); color: Theme.foreground }
                UiTextField { id: filename; text: "frame_{frame}"; Layout.fillWidth: true; Accessible.name: L10n.text(qsTrId("ui.render.filename")) }
                Label { text: L10n.text(qsTrId("ui.render.dimensions")); color: Theme.foreground }
                RowLayout {
                    UiSpinBox { id: widthInput; from: 1; to: 16384; value: 1920; editable: true; Accessible.name: L10n.text(qsTrId("ui.render.width")) }
                    Label { text: "×"; color: Theme.secondary }
                    UiSpinBox { id: heightInput; from: 1; to: 16384; value: 1080; editable: true; Accessible.name: L10n.text(qsTrId("ui.render.height")) }
                }
                Label { text: L10n.text(qsTrId("ui.render.technique")); color: Theme.foreground }
                UiComboBox { id: technique; Layout.fillWidth: true; model: [qsTrId("ui.render.forward"), qsTrId("ui.render.deferred"), qsTrId("ui.render.path_tracing")]; Accessible.name: L10n.text(qsTrId("ui.render.technique")) }
                Label { text: L10n.text(qsTrId("ui.render.frames")); color: Theme.foreground }
                RowLayout {
                    UiSpinBox { id: firstFrame; from: 0; to: 1000000; value: 0; editable: true; Accessible.name: L10n.text(qsTrId("ui.render.first_frame")) }
                    Label { text: "–"; color: Theme.secondary }
                    UiSpinBox { id: lastFrame; from: firstFrame.value; to: 1000000; value: 0; editable: true; Accessible.name: L10n.text(qsTrId("ui.render.last_frame")) }
                }
                Label { text: L10n.text(qsTrId("ui.render.fps")); color: Theme.foreground }
                UiSpinBox { id: fps; from: 1; to: 240; value: 30; editable: true; Accessible.name: L10n.text(qsTrId("ui.render.fps")) }
                Label { text: L10n.text(qsTrId("ui.render.time")); color: Theme.foreground }
                UiTextField { id: time; Layout.fillWidth: true; text: "0"; validator: DoubleValidator { bottom: 0 } Accessible.name: L10n.text(qsTrId("ui.render.time")) }
                Label { visible: technique.currentIndex === 2; text: L10n.text(qsTrId("ui.render.samples")); color: Theme.foreground }
                UiSpinBox { id: samples; visible: technique.currentIndex === 2; from: 1; to: 1048576; value: 64; editable: true; Accessible.name: L10n.text(qsTrId("ui.render.samples")) }
                Label { visible: technique.currentIndex === 2; text: L10n.text(qsTrId("ui.render.depth")); color: Theme.foreground }
                UiSpinBox { id: depth; visible: technique.currentIndex === 2; from: 1; to: 64; value: 8; editable: true; Accessible.name: L10n.text(qsTrId("ui.render.depth")) }
                Label { text: L10n.text(qsTrId("ui.render.existing")); color: Theme.foreground }
                UiComboBox { id: existing; Layout.fillWidth: true; currentIndex: 1; model: [qsTrId("ui.render.skip"), qsTrId("ui.render.error"), qsTrId("ui.render.overwrite"), qsTrId("ui.render.rename")]; Accessible.name: L10n.text(qsTrId("ui.render.existing")) }
            }
            Label { visible: text.length > 0; text: L10n.text(root.viewport.graphics.renderJobs.error); color: Theme.error; wrapMode: Text.WordWrap; Layout.fillWidth: true }
        }
        footer: RowLayout {
            Item { Layout.fillWidth: true }
            UiButton { text: qsTrId("ui.CharactersPane.cancel"); onClicked: outputDialog.close() }
            UiButton {
                text: qsTrId("ui.render.start")
                enabled: directory.text.trim().length > 0 && time.acceptableInput && filename.text.length > 0
                onClicked: {
                    const task = root.viewport.renderOutput({directory: directory.text, width: widthInput.value, height: heightInput.value, technique: [0, 2, 3][technique.currentIndex],
                        firstFrame: firstFrame.value, lastFrame: lastFrame.value, fps: fps.value, time: Number(time.text), samples: samples.value, maxDepth: depth.value,
                        filename: filename.text, existing: existing.currentIndex})
                    if (task.length > 0) outputDialog.close()
                }
            }
        }
    }
    UiFolderDialog { id: folder; onAccepted: directory.text = String(selectedFolder) }
}
