import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

UiDialog {
    id: root
    objectName: "updateDialog"
    required property QtObject controller
    required property string currentVersion
    readonly property string phaseText: L10n.format(root.controller.phase)
    readonly property string errorText: L10n.text(root.controller.error)
    signal installRequested()
    title: qsTrId("ui.UpdateDialog.check")
    modal: true
    width: Math.min(590, parent ? parent.width - 32 : 590)

    UiFileDialog {
        id: archivePicker
        title: L10n.text(qsTrId("ui.UpdateDialog.choose"))
        nameFilters: ["ZIP (*.zip)"]
        fileMode: FileDialog.OpenFile
        onAccepted: root.controller.choose(selectedFile)
    }

    contentItem: ColumnLayout {
        spacing: 12
        Label {
            Layout.fillWidth: true
            color: Theme.secondary
            text: root.controller.available
                ? root.currentVersion + " → " + root.controller.version + " · " + root.controller.size
                    + (root.controller.preview ? " · " + L10n.text(qsTrId("ui.UpdateDialog.preview")) : "")
                : L10n.text(L10n.format("ui.AboutDialog.version", [root.currentVersion]))
        }
        Label {
            Layout.fillWidth: true
            color: Theme.foreground
            wrapMode: Text.Wrap
            text: root.phaseText
        }
        ProgressBar {
            Layout.fillWidth: true
            visible: root.controller.busy
            indeterminate: root.controller.progress < 0
            value: Math.max(0, root.controller.progress)
            Accessible.name: root.phaseText
        }
        Label {
            Layout.fillWidth: true
            visible: text.length > 0
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            color: Theme.secondary
            text: root.errorText
        }
        Flow {
            Layout.fillWidth: true
            spacing: 8
            UiButton {
                text: L10n.text(qsTrId("ui.UpdateDialog.check"))
                visible: !root.controller.busy && !root.controller.ready
                onClicked: root.controller.check()
            }
            UiButton {
                text: L10n.text(qsTrId("ui.UpdateDialog.choose"))
                visible: root.controller.managed && !root.controller.busy && !root.controller.ready
                onClicked: archivePicker.open()
            }
            UiButton {
                text: L10n.text(qsTrId("ui.UpdateDialog.release_page"))
                visible: root.controller.available && !root.controller.busy
                onClicked: Qt.openUrlExternally(root.controller.releasePage)
            }
            UiButton {
                text: L10n.text(qsTrId("ui.UpdateDialog.download"))
                visible: root.controller.managed && root.controller.available && !root.controller.busy && !root.controller.ready
                primary: true
                onClicked: root.controller.download()
            }
            UiButton {
                text: L10n.text(qsTrId("ui.CharactersPane.cancel"))
                visible: root.controller.busy
                onClicked: root.controller.cancel()
            }
            UiButton {
                text: L10n.text(qsTrId("ui.UpdateDialog.install"))
                visible: root.controller.ready
                primary: true
                onClicked: root.installRequested()
            }
        }
    }
}
