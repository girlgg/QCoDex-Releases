import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import QtCore
import Qt.labs.folderlistmodel

UiDialog {
    id: root
    objectName: "filePicker:" + title
    property int fileMode: FileDialog.OpenFile
    property bool selectFolder: false
    property string defaultSuffix: ""
    property var nameFilters: [qsTrId("ui.UiFileDialog.all_files")]
    property int filterIndex: 0
    property url initialFolder: ""
    property url currentFolder: LocalFiles.url(StandardPaths.writableLocation(StandardPaths.HomeLocation), "")
    property var picked: []
    property url selectedFile: ""
    property bool updatingSelection: false
    property string selectionError: ""
    property var driveRoots: []
    onSelectedFileChanged: if (!updatingSelection)
        pathField.text = displayPath(selectedFile)
    readonly property var selectedFiles: picked.length ? picked : selectedFile.toString().length ? [selectedFile] : []
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(760, parent ? parent.width - 32 : 760)
    height: Math.min(540, parent ? parent.height - 40 : 540)
    modal: true
    focus: true
    popupType: Popup.Item
    standardButtons: (fileMode === FileDialog.SaveFile ? Dialog.Save : Dialog.Open) | Dialog.Cancel
    function selectionUrl() {
        let value = pathField.text.length ? pathField.text : L10n.text(selectFolder ? displayPath(currentFolder) : "");
        if (value.length && fileMode === FileDialog.SaveFile && defaultSuffix.length && value.split(/[\\/]/).pop().indexOf(".") < 0)
            value += "." + defaultSuffix;
        return toUrl(value);
    }
    function toUrl(value) {
        return LocalFiles.url(String(value), currentFolder);
    }
    function displayPath(value) {
        return LocalFiles.path(value);
    }
    function chooseFolder(value) {
        currentFolder = value;
        picked = [];
        pathField.text = root.selectFolder ? displayPath(value) : "";
    }
    function currentDriveIndex() {
        const path = displayPath(currentFolder).toUpperCase();
        for (let i = 0; i < driveRoots.length; ++i)
            if (path.startsWith(driveRoots[i].toUpperCase()))
                return i;
        return -1;
    }
    function updateSelection() {
        selectionError = "";
        updatingSelection = true;
        selectedFile = selectionUrl();
        updatingSelection = false;
    }
    function acceptSelection() {
        updateSelection();
        const values = selectedFiles;
        if (!values.length) {
            selectionError = selectFolder ? qsTrId("ui.UiFileDialog.select_a_folder") : qsTrId("ui.UiFileDialog.select_a_file");
            return;
        }
        for (const value of values) {
            const info = LocalFiles.information(value);
            if (selectFolder) {
                if (!info.directory) {
                    selectionError = qsTrId("ui.UiFileDialog.the_folder_does_not_exist");
                    return;
                }
            } else if (info.directory) {
                chooseFolder(value);
                return;
            } else if (fileMode === FileDialog.SaveFile) {
                if (!info.parentExists) {
                    selectionError = qsTrId("ui.UiFileDialog.the_destination_folder_does_not_exist");
                    return;
                }
                if (info.exists) {
                    overwriteConfirmation.open();
                    return;
                }
            } else if (!info.file) {
                selectionError = qsTrId("ui.UiFileDialog.the_file_does_not_exist_check_the_path");
                return;
            }
        }
        accept();
    }
    onAboutToShow: {
        picked = [];
        selectionError = "";
        driveRoots = LocalFiles.driveRoots();
        const selection = LocalFiles.information(selectedFile);
        if (LocalFiles.information(initialFolder).directory)
            currentFolder = initialFolder;
        else if (selectFolder && selection.directory)
            currentFolder = selectedFile;
        else if (!selectFolder && selection.parentExists)
            currentFolder = selection.parent;
        pathField.text = selectFolder ? displayPath(currentFolder) : displayPath(selectedFile);
    }
    UiDialog {
        id: overwriteConfirmation
        objectName: "filePickerOverwrite"
        parent: Overlay.overlay
        anchors.centerIn: parent
        title: L10n.text(qsTrId("ui.UiFileDialog.replace_the_existing_file"))
        modal: true
        width: Math.min(540, root.width - 32)
        standardButtons: Dialog.Yes | Dialog.No
        contentItem: Label {
            text: L10n.text(root.displayPath(root.selectedFile))
            wrapMode: Text.WrapAnywhere
        }
        onAccepted: root.accept()
    }
    footer: RowLayout {
        spacing: 8
        Item {
            Layout.fillWidth: true
        }
        UiButton {
            text: L10n.text(qsTrId("ui.CharactersPane.cancel"))
            onClicked: root.reject()
        }
        UiButton {
            objectName: "filePickerAccept"
            text: L10n.text(root.fileMode === FileDialog.SaveFile ? qsTrId("ui.SequencePane.save") : qsTrId("ui.AssemblyPane.open"))
            primary: true
            onClicked: root.acceptSelection()
        }
    }
    contentItem: ColumnLayout {
        spacing: 8
        RowLayout {
            Layout.fillWidth: true
            visible: root.driveRoots.length > 0
            Label {
                text: L10n.text(qsTrId("ui.UiFileDialog.drive"))
                color: Theme.secondary
            }
            UiComboBox {
                objectName: "filePickerDrive"
                model: root.driveRoots
                currentIndex: root.currentDriveIndex()
                Accessible.name: L10n.text(qsTrId("ui.UiFileDialog.drive"))
                onActivated: index => root.chooseFolder(root.toUrl(root.driveRoots[index]))
            }
            Item { Layout.fillWidth: true }
        }
        RowLayout {
            Layout.fillWidth: true
            UiToolButton {
                text: L10n.text(qsTrId("ui.UiFileDialog.parent_folder"))
                iconName: "up"
                enabled: entries.parentFolder.toString().length > 0
                onClicked: root.chooseFolder(entries.parentFolder)
            }
            UiTextField {
                id: folderField
                objectName: "filePickerFolder"
                Layout.fillWidth: true
                text: L10n.text(root.displayPath(root.currentFolder))
                Accessible.name: L10n.text(qsTrId("ui.UiFileDialog.current_folder"))
                onAccepted: root.chooseFolder(root.toUrl(text))
            }
            UiButton {
                text: L10n.text(qsTrId("ui.UiFileDialog.go"))
                onClicked: root.chooseFolder(root.toUrl(folderField.text))
            }
        }
        ListView {
            id: files
            objectName: "filePickerEntries"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: FolderListModel {
                id: entries
                folder: root.currentFolder
                showDirs: true
                showFiles: !root.selectFolder
                showDotAndDotDot: false
                sortField: FolderListModel.Name
                showDirsFirst: true
                sortReversed: false
                nameFilters: {
                    const match = root.nameFilters.length ? String(root.nameFilters[root.filterIndex]).match(/\(([^)]+)\)/) : null;
                    return match ? match[1].split(/\s+/) : ["*"];
                }
            }
            ScrollBar.vertical: ScrollBar {}
            delegate: ItemDelegate {
                id: entry
                required property string fileName
                required property url fileUrl
                required property bool fileIsDir
                width: files.width
                height: 34
                highlighted: root.picked.some(value => String(value) === String(fileUrl)) || String(root.selectedFile) === String(fileUrl)
                text: L10n.text(fileName + (fileIsDir ? "/" : ""))
                palette.text: Theme.foreground
                background: Rectangle {
                    color: entry.highlighted ? Theme.selection : entry.hovered ? Theme.raised : "transparent"
                    radius: 4
                }
                onClicked: {
                    if (fileIsDir) {
                        if (root.selectFolder)
                            pathField.text = root.displayPath(fileUrl);
                        return;
                    }
                    if (root.fileMode === FileDialog.OpenFiles) {
                        const next = root.picked.slice();
                        const index = next.findIndex(value => String(value) === String(fileUrl));
                        if (index >= 0)
                            next.splice(index, 1);
                        else
                            next.push(fileUrl);
                        root.picked = next;
                    } else
                        pathField.text = root.displayPath(fileUrl);
                }
                onDoubleClicked: {
                    if (fileIsDir)
                        root.chooseFolder(fileUrl);
                    else {
                        pathField.text = root.displayPath(fileUrl);
                        root.acceptSelection();
                    }
                }
            }
            Label {
                anchors.centerIn: parent
                visible: files.count === 0
                text: L10n.text(qsTrId("ui.UiFileDialog.no_matching_items_in_this_folder"))
                color: Theme.secondary
            }
        }
        Label {
            visible: root.fileMode === FileDialog.OpenFiles
            text: L10n.text(L10n.format("ui.UiFileDialog.selected_files", [root.picked.length]))
            color: Theme.secondary
        }
        UiComboBox {
            visible: root.nameFilters.length > 1
            model: root.nameFilters
            Layout.fillWidth: true
            onActivated: root.filterIndex = currentIndex
        }
        Label {
            text: L10n.text(root.selectFolder ? qsTrId("ui.UiFileDialog.folder_path") : qsTrId("ui.UiFileDialog.file_path"))
            color: Theme.secondary
        }
        Label {
            text: L10n.text(root.selectionError)
            visible: text.length > 0
            color: Theme.error
            Layout.fillWidth: true
            wrapMode: Text.WrapAnywhere
        }
        UiTextField {
            id: pathField
            objectName: "filePickerPath"
            Layout.fillWidth: true
            Accessible.name: L10n.text(root.selectFolder ? qsTrId("ui.UiFileDialog.folder_path") : qsTrId("ui.UiFileDialog.file_path"))
            onTextChanged: root.updateSelection()
            onTextEdited: root.picked = []
            onAccepted: root.acceptSelection()
        }
    }
}
