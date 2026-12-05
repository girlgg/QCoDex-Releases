import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

UiDialog {
    id: root
    required property var controller
    property bool offscreen: false
    objectName: "exportDialog"
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(1040, parent ? parent.width - 32 : 1040)
    height: Math.min(840, parent ? parent.height - 32 : 840)
    title: L10n.text(qsTrId("ui.ExportDialog.export_assets"))
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    function syncOpen() {
        if (controller && controller.opened && !visible) open()
        else if ((!controller || !controller.opened) && visible) close()
    }
    Component.onCompleted: syncOpen()
    onClosed: if (controller && controller.opened) controller.close()
    Connections { target: root.controller; function onChanged() { root.syncOpen() } }
    ExportConfigurationDialog { id: configuration; parameters: root.controller ? root.controller.parameters : null }
    FolderDialog {
        id: directoryPicker
        objectName: "exportDirectoryPicker"
        parentWindow: root.parent ? root.parent.Window.window : null
        options: root.offscreen ? FolderDialog.DontUseNativeDialog : 0
        currentFolder: root.controller ? root.controller.directoryUrl : ""
        title: L10n.text(qsTrId("ui.ExportDialog.select_export_directory"))
        onAccepted: root.controller.chooseDirectory(selectedFolder)
    }
    contentItem: ColumnLayout {
        spacing: 8
        Label { Layout.fillWidth: true; text: L10n.text(root.controller ? root.controller.scope : ""); textFormat: Text.PlainText; color: Theme.foreground; wrapMode: Text.WrapAnywhere; maximumLineCount: 2; elide: Text.ElideRight }
        RowLayout {
            Layout.fillWidth: true
            Label { text: L10n.text(qsTrId("ui.ExportDialog.output_directory")); color: Theme.secondary }
            UiTextField { objectName: "exportDirectory"; text: root.controller ? root.controller.directory : ""; enabled: root.controller && !root.controller.busy && !root.controller.configuring; Layout.fillWidth: true; Accessible.name: L10n.text(qsTrId("ui.ExportDialog.asset_export_directory")); onTextEdited: root.controller.setDirectory(text) }
            UiButton { objectName: "exportBrowse"; text: L10n.text(qsTrId("ui.ExportDialog.browse")); enabled: root.controller && !root.controller.busy && !root.controller.configuring; onClicked: directoryPicker.open() }
        }
        RowLayout {
            Layout.fillWidth: true
            Label { text: qsTrId("export.filename"); color: Theme.secondary }
            UiTextField { objectName: "exportFileName"; Layout.fillWidth: true; enabled: root.controller && !root.controller.busy && !root.controller.configuring; maximumLength: 180
                text: root.controller ? root.controller.fileName.split("{name}").join(qsTrId("export.default_name")) : ""
                Accessible.name: qsTrId("export.filename")
                onTextEdited: root.controller.setFileName(text.split(qsTrId("export.default_name")).join("{name}"))
            }
            UiCheckBox { objectName: "exportIndividualDirectories"; text: qsTrId("export.individual_directories"); checked: root.controller && root.controller.individualDirectories; enabled: root.controller && !root.controller.busy && !root.controller.configuring; onClicked: root.controller.setIndividualDirectories(checked) }
        }
        Label { Layout.fillWidth: true; text: qsTrId("export.naming_hint"); color: Theme.secondary; wrapMode: Text.WordWrap }
        Label { objectName: "exportOutputPreview"; Layout.fillWidth: true; text: L10n.text(root.controller ? root.controller.outputPreview : ""); textFormat: Text.PlainText; color: Theme.secondary; elide: Text.ElideMiddle }
        RowLayout {
            Layout.fillWidth: true
            Label { text: L10n.text(qsTrId("ui.AudioPane.existing_files")); color: Theme.secondary }
            UiComboBox { model: [qsTrId("ui.AudioPane.skip"), qsTrId("ui.AudioPane.fail"), qsTrId("ui.AudioPane.overwrite"), qsTrId("ui.AudioPane.rename")]; currentIndex: root.controller ? root.controller.existing : 0; enabled: root.controller && !root.controller.busy && !root.controller.configuring; Accessible.name: L10n.text(qsTrId("ui.ExportDialog.existing_file_policy_for_export")); onActivated: root.controller.setExisting(currentIndex) }
            UiCheckBox { text: L10n.text(qsTrId("ui.ExportDialog.stop_on_failure")); checked: root.controller && root.controller.stopOnFailure; enabled: root.controller && !root.controller.busy && !root.controller.configuring; onToggled: root.controller.setStopOnFailure(checked) }
            Item { Layout.fillWidth: true }
        }
        SplitView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            orientation: Qt.Horizontal
            handle: Rectangle { implicitWidth: 6; color: Theme.border }
            ScrollView {
                SplitView.preferredWidth: 260
                SplitView.minimumWidth: 180
                clip: true
                contentWidth: availableWidth
                ColumnLayout {
                    width: parent.width
                    spacing: 6
                    Repeater {
                        model: root.controller ? root.controller.groups : []
                        delegate: Frame {
                            id: groupFrame
                            required property int index
                            required property var modelData
                            Layout.fillWidth: true
                            padding: 8
                            background: Rectangle { color: Theme.panel; border.color: root.controller && root.controller.activeGroup === index ? Theme.accent : Theme.border; radius: 5 }
                            ColumnLayout {
                                anchors.fill: parent
                                Label { visible: root.controller.groups.length > 1; text: L10n.text(groupFrame.modelData.name) + " · " + groupFrame.modelData.count; color: Theme.secondary }
                                Repeater {
                                    model: groupFrame.modelData.factories
                                    delegate: UiButton {
                                        required property int index
                                        required property var modelData
                                        objectName: "exportFormat" + groupFrame.index + "_" + index
                                        text: L10n.text(modelData); checkable: true
                                        checked: groupFrame.modelData.selected === index
                                        enabled: !root.controller.busy && !root.controller.configuring; Layout.fillWidth: true
                                        onClicked: root.controller.selectFactory(groupFrame.index, index)
                                    }
                                }
                            }
                        }
                    }
                }
            }
            ScrollView {
                id: fields
                visible: root.controller && root.controller.configuring
                SplitView.fillWidth: true
                SplitView.minimumWidth: 260
                contentWidth: availableWidth
                clip: true
                ColumnLayout {
                    width: fields.availableWidth
                    spacing: 10
                    RowLayout {
                        Layout.fillWidth: true
                        Label { text: L10n.text(qsTrId("ui.ExportDialog.export_parameters")); color: Theme.foreground; font.bold: true; Layout.fillWidth: true }
                        UiButton { text: L10n.text(qsTrId("ui.ExportDialog.restore_defaults")); enabled: root.controller && root.controller.parameters.available && !root.controller.busy; onClicked: root.controller.restoreDefaults() }
                        UiButton { text: L10n.text("JSON…"); enabled: root.controller && root.controller.parameters.available && !root.controller.busy; onClicked: configuration.open() }
                    }
                    Loader {
                        Layout.fillWidth: true
                        active: root.controller && root.controller.configuring && root.controller.parameters.available
                        property url page: root.controller ? root.controller.parameters.pageUrl : ""
                        onPageChanged: reload()
                        onActiveChanged: if (active) reload()
                        function reload() { if (active && page.toString().length) setSource(page, { parameters: root.controller.parameters, controller: root.controller }) }
                        Component.onCompleted: reload()
                    }
                }
            }
        }
        Label { Layout.fillWidth: true; text: L10n.text(root.controller ? root.controller.validation : ""); visible: text.length > 0 && root.controller && root.controller.configuring; textFormat: Text.PlainText; color: Theme.accent; wrapMode: Text.WrapAnywhere; maximumLineCount: 3; elide: Text.ElideRight; Accessible.role: Accessible.AlertMessage }
        ProgressBar { Layout.fillWidth: true; visible: root.controller && (root.controller.busy || root.controller.configuring); indeterminate: !root.controller || root.controller.progress < 0; value: root.controller ? root.controller.progress : 0; Accessible.name: L10n.text(qsTrId("ui.ExportDialog.export_plan_and_execution_progress")) }
        Label { Layout.fillWidth: true; text: L10n.text(root.controller ? root.controller.status : ""); textFormat: Text.PlainText; color: Theme.secondary; wrapMode: Text.WrapAnywhere; maximumLineCount: 2; elide: Text.ElideRight }
        ScrollView {
            Layout.fillWidth: true
            Layout.preferredHeight: root.controller && root.controller.report.length ? 100 : 0
            visible: root.controller && root.controller.report.length > 0
            clip: true
            TextArea { text: L10n.text(root.controller ? root.controller.report : ""); readOnly: true; selectByMouse: true; textFormat: TextEdit.PlainText; wrapMode: TextEdit.WrapAnywhere; color: Theme.foreground; Accessible.name: L10n.text(qsTrId("ui.ExportDialog.asset_export_results_and_report")) }
        }
        RowLayout {
            Layout.fillWidth: true
            visible: root.controller && (root.controller.savePending || L10n.text(root.controller.saveError).length > 0)
            Label { text: L10n.text(root.controller ? L10n.text(root.controller.saveError).length ? root.controller.saveError : qsTrId("ui.ExportDialog.saving_export_settings") : ""); textFormat: Text.PlainText; color: Theme.accent; wrapMode: Text.WrapAnywhere; Layout.fillWidth: true }
            UiButton { text: L10n.text(qsTrId("ui.DownloadSettingsPane.retry_saving")); visible: root.controller && L10n.text(root.controller.saveError).length > 0; onClicked: root.controller.retrySave() }
        }
    }
    footer: DialogButtonBox {
        UiButton { text: L10n.text(qsTrId("ui.ExportDialog.view_report")); visible: root.controller && String(root.controller.reportUrl).length > 0; onClicked: Qt.openUrlExternally(root.controller.reportUrl) }
        UiButton { text: L10n.text(qsTrId("ui.AudioPane.cancel_export")); visible: root.controller && (root.controller.busy || root.controller.configuring); onClicked: root.controller.cancel() }
        UiButton { objectName: "exportStart"; text: L10n.text(qsTrId("ui.AudioPane.start_export")); enabled: root.controller && root.controller.canStart; DialogButtonBox.buttonRole: DialogButtonBox.ActionRole; onClicked: root.controller.start() }
        UiButton { text: L10n.text(qsTrId("ui.ExportDialog.close")); DialogButtonBox.buttonRole: DialogButtonBox.RejectRole; onClicked: root.close() }
    }
    UiDialog {
        id: picker
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(760, parent ? parent.width - 48 : 760)
        height: Math.min(580, parent ? parent.height - 48 : 580)
        title: L10n.text(qsTrId("ui.ExportDialog.select_binding_model"))
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape
        onClosed: if (root.controller && root.controller.pickerOpened) root.controller.closePicker()
        Connections {
            target: root.controller
            function onPickerChanged() {
                if (root.controller.pickerOpened && !picker.visible) { assetSearch.text = ""; assetList.currentIndex = -1; picker.open() }
                else if (!root.controller.pickerOpened && picker.visible) picker.close()
            }
        }
        contentItem: ColumnLayout {
            RowLayout {
                Layout.fillWidth: true
                UiTextField { id: assetSearch; Layout.fillWidth: true; placeholderText: L10n.text(qsTrId("ui.ExportDialog.search_names_hashes_or_asset_identities")); enabled: root.controller && !root.controller.pickerBusy; Accessible.name: L10n.text(qsTrId("ui.ExportDialog.search_models_eligible_for_export")); onAccepted: root.controller.searchPicker(text) }
                UiButton { text: L10n.text(qsTrId("ui.ExportDialog.search")); enabled: root.controller && !root.controller.pickerBusy; onClicked: root.controller.searchPicker(assetSearch.text) }
            }
            ListView {
                id: assetList
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: root.controller ? root.controller.pickerAssets : null
                keyNavigationEnabled: true
                activeFocusOnTab: true
                ScrollBar.vertical: ScrollBar {}
                delegate: ItemDelegate {
                    required property int index
                    required property string assetName
                    required property var typeName
                    required property string sourceName
                    width: assetList.width
                    height: 56
                    enabled: root.controller && !root.controller.pickerBusy
                    highlighted: ListView.isCurrentItem
                    Accessible.name: L10n.text(assetName + "，" + sourceName)
                    onClicked: assetList.currentIndex = index
                    onDoubleClicked: root.controller.pickAsset(index)
                    contentItem: Column {
                        Label { width: parent.width; text: L10n.text(assetName); textFormat: Text.PlainText; color: Theme.foreground; elide: Text.ElideMiddle }
                        Label { width: parent.width; text: L10n.text(typeName + " · " + sourceName); textFormat: Text.PlainText; color: Theme.secondary; elide: Text.ElideRight; font.pixelSize: 12 }
                    }
                }
            }
            Label { text: L10n.text(root.controller ? root.controller.pickerStatus : ""); textFormat: Text.PlainText; color: Theme.secondary; wrapMode: Text.WrapAnywhere; Layout.fillWidth: true }
        }
        footer: DialogButtonBox {
            UiButton { text: L10n.text(qsTrId("ui.ExportDialog.more")); enabled: root.controller && root.controller.pickerHasMore && !root.controller.pickerBusy; onClicked: root.controller.searchPicker(assetSearch.text, true) }
            UiButton { text: L10n.text(qsTrId("ui.ExportDialog.cancel_query")); visible: root.controller && (root.controller.pickerBusy || root.controller.configuring); onClicked: root.controller.cancelPickerQuery() }
            UiButton { text: L10n.text(qsTrId("ui.ExportDialog.select")); enabled: root.controller && assetList.currentIndex >= 0 && !root.controller.pickerBusy; onClicked: root.controller.pickAsset(assetList.currentIndex) }
            UiButton { text: L10n.text(qsTrId("ui.ExportDialog.close")); DialogButtonBox.buttonRole: DialogButtonBox.RejectRole; onClicked: picker.close() }
        }
    }
}
