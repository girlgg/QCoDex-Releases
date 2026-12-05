import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

Pane {
    id: root
    objectName: "nameLibraryPage"
    required property var controller
    readonly property real hashWidth: width < 520 ? 116 : 150
    readonly property bool hasSaluki: controller.sources.some(source => source.localSaluki)
    readonly property bool activeSaluki: controller.sources.some(source => source.localSaluki && source.id === controller.activeId)
    implicitHeight: 340
    padding: 0
    background: Item {}

    function sourceIndex() {
        for (let i = 0; i < controller.sources.length; ++i)
            if (controller.sources[i].id === controller.activeId)
                return i;
        return -1;
    }
    function openCandidates(button, hash) {
        if (choicePopup.visible && choicePopup.anchorHash === hash) {
            choicePopup.close();
            return;
        }
        choicePopup.close();
        choicePopup.anchorItem = button;
        choicePopup.anchorHash = hash;
        controller.inspect(hash);
        choicePopup.open();
    }
    property var notificationMessage: ""
    Connections {
        target: root.controller
        function onChanged() {
            if (choicePopup.visible && (root.controller.busy || root.controller.selectedHash !== choicePopup.anchorHash))
                choicePopup.close();
        }
        function onDataChanged() {
            if (choicePopup.visible && !root.controller.candidateBusy && !L10n.text(root.controller.candidateError).length) {
                candidateList.currentIndex = Math.max(0, root.controller.candidates.indexOf(root.controller.selectedName));
                candidateList.forceActiveFocus();
            }
        }
        function onNotice(message) {
            root.notificationMessage = message;
            notificationTimer.restart();
        }
    }
    ColumnLayout {
        anchors.fill: parent
        spacing: 12
        Label {
            text: L10n.text(qsTrId("ui.Main.name_dictionary_2"))
            font.pixelSize: 17
            font.weight: Font.DemiBold
            color: Theme.foreground
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            UiComboBox {
                id: sourceChoice
                objectName: "nameSourceChoice"
                Layout.fillWidth: true
                Layout.minimumWidth: 120
                model: {
                    const items = [];
                    for (const item of root.controller.sources)
                        items.push(item);
                    items.push({ id: "__add__", title: L10n.text(qsTrId("ui.NameDictionaryPane.add_github_repository")) });
                    return items;
                }
                textRole: "title"
                valueRole: "id"
                currentIndex: root.sourceIndex()
                enabled: !root.controller.busy
                onActivated: {
                    const selected = currentValue;
                    currentIndex = Qt.binding(function() { return root.sourceIndex(); });
                    if (selected === "__add__")
                        sourceDialog.open();
                    else
                        root.controller.selectSource(selected);
                }
                Accessible.name: L10n.text(qsTrId("ui.NameDictionaryPane.github_name_dictionary_sources"))
            }
            UiButton {
                objectName: "importSalukiHashPackage"
                text: L10n.text(qsTrId("ui.NameDictionaryPane.import_saluki"))
                enabled: !root.controller.busy
                onClicked: {
                    if (root.hasSaluki)
                        salukiExists.open();
                    else
                        salukiFolder.open();
                }
            }
            UiButton {
                objectName: "syncNameLibrary"
                visible: !root.activeSaluki
                text: L10n.text(root.controller.acquired ? qsTrId("ui.NameDictionaryPane.sync_updates") : qsTrId("ui.NameDictionaryPane.get_from_github"))
                primary: true
                enabled: !root.controller.busy && root.controller.sources.length > 0
                onClicked: root.controller.synchronize()
            }
            UiToolButton {
                id: moreButton
                objectName: "nameLibraryMore"
                text: L10n.text(qsTrId("ui.NameDictionaryPane.more_dictionary_actions"))
                iconName: "more"
                onClicked: moreMenu.popup(width - moreMenu.width, height + 4)
                UiMenu {
                    id: moreMenu
                    UiMenuItem {
                        objectName: "importNameCsv"
                        text: L10n.text(qsTrId("ui.NameDictionaryPane.import_csv_offline"))
                        enabled: !root.controller.busy
                        onTriggered: importDialog.open()
                    }
                    UiMenuItem {
                        objectName: "exportMissingNames"
                        text: L10n.text(qsTrId("ui.NameDictionaryPane.export_missing_hashes"))
                        enabled: root.controller.missingExportAvailable
                        onTriggered: {
                            missingFile.selectedFile = root.controller.missingExportDefault;
                            missingFile.open();
                        }
                    }
                    MenuSeparator {}
                    UiMenuItem {
                        objectName: "reloadNameLibrary"
                        text: L10n.text(qsTrId("ui.NameDictionaryPane.reload_local_dictionary"))
                        enabled: !root.controller.busy
                        onTriggered: root.controller.reload()
                    }
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            UiTextField {
                id: search
                objectName: "nameLibrarySearch"
                Layout.fillWidth: true
                placeholderText: L10n.text(qsTrId("ui.NameDictionaryPane.search_hashes_or_candidate_names"))
                onTextChanged: root.controller.search(text, filters.currentValue || "conflicts")
                Accessible.name: L10n.text(qsTrId("ui.NameDictionaryPane.search_hashes_or_candidate_names"))
            }
            UiComboBox {
                id: filters
                objectName: "nameLibraryFilter"
                Layout.preferredWidth: 124
                model: [
                    { label: qsTrId("ui.NameDictionaryPane.multiple_candidates"), value: "conflicts" },
                    { label: qsTrId("ui.NameDictionaryPane.all_mappings"), value: "all" },
                    { label: qsTrId("ui.NameDictionaryPane.manual_selections"), value: "manual" }
                ]
                textRole: "label"
                valueRole: "value"
                onActivated: root.controller.search(search.text, currentValue)
                Accessible.name: L10n.text(qsTrId("ui.NameDictionaryPane.name_mapping_filter"))
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            Label { text: L10n.text(qsTrId("ui.NameDictionaryPane.hash")); color: Theme.secondary; font.pixelSize: 12; Layout.preferredWidth: root.hashWidth }
            Label { text: L10n.text(qsTrId("ui.NameDictionaryPane.candidates")); color: Theme.secondary; font.pixelSize: 12; Layout.preferredWidth: 40; horizontalAlignment: Text.AlignHCenter }
            Label { text: L10n.text(qsTrId("ui.NameDictionaryPane.current_name")); color: Theme.secondary; font.pixelSize: 12; Layout.fillWidth: true }
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.border }
        ListView {
            id: names
            objectName: "nameLibraryRows"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 100
            model: root.controller.rows
            clip: true
            reuseItems: true
            ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                id: nameRow
                required property var rowData
                required property int index
                objectName: "nameLibraryRow" + index
                width: names.width
                height: 48
                color: choicePopup.visible && choicePopup.anchorHash === rowData.hash ? Theme.selection : index % 2 === 0 ? Theme.raised : "transparent"
                RowLayout {
                    anchors.fill: parent
                    anchors.rightMargin: 8
                    spacing: 12
                    Label {
                        text: L10n.text(nameRow.rowData.hash)
                        textFormat: Text.PlainText
                        font.family: "Consolas"
                        font.pixelSize: 12
                        color: Theme.foreground
                        Layout.preferredWidth: root.hashWidth
                        elide: Text.ElideMiddle
                    }
                    Label {
                        text: L10n.text(nameRow.rowData.candidates)
                        color: Theme.secondary
                        Layout.preferredWidth: 40
                        horizontalAlignment: Text.AlignHCenter
                    }
                    UiButton {
                        id: nameButton
                        objectName: "nameChoice" + nameRow.index
                        visible: nameRow.rowData.candidates > 1
                        Layout.fillWidth: true
                        text: L10n.text(nameRow.rowData.name)
                        flat: true
                        enabled: !root.controller.busy
                        contentItem: RowLayout {
                            spacing: 6
                            Label {
                                text: L10n.text(nameButton.text)
                                textFormat: Text.PlainText
                                color: Theme.foreground
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                            }
                            UiIcon { visible: nameRow.rowData.manual; name: "check"; ink: Theme.accent; width: 16; height: 16 }
                            UiIcon { name: "down"; width: 16; height: 16 }
                        }
                        ToolTip.visible: hovered
                        ToolTip.text: L10n.text(text + (nameRow.rowData.manual ? qsTrId("ui.NameDictionaryPane.manually_selected") : ""))
                        ToolTip.delay: 600
                        Accessible.name: L10n.text(L10n.format("ui.NameDictionaryPane.select_name_currently", [nameRow.rowData.hash, text]))
                        onClicked: root.openCandidates(nameButton, nameRow.rowData.hash)
                    }
                    Label {
                        visible: nameRow.rowData.candidates <= 1
                        text: L10n.text(nameRow.rowData.name)
                        textFormat: Text.PlainText
                        color: Theme.foreground
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        HoverHandler { id: nameHover }
                        ToolTip.visible: nameHover.hovered
                        ToolTip.text: L10n.text(text)
                    }
                }
                Rectangle { anchors.bottom: parent.bottom; height: 1; width: parent.width; color: Theme.border }
            }
            Label {
                anchors.centerIn: parent
                width: Math.max(0, parent.width - 24)
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                visible: names.count === 0
                text: L10n.text(root.controller.busy ? qsTrId("ui.NameDictionaryPane.reading_name_dictionary") : !root.controller.loaded && root.controller.errorCode.length ? qsTrId("ui.NameDictionaryPane.could_not_read_name_dictionary") : !root.controller.acquired ? qsTrId("ui.NameDictionaryPane.no_name_dictionary_downloaded") : filters.currentValue === "conflicts" && !search.text.length ? qsTrId("ui.NameDictionaryPane.no_mappings_with_multiple_candidates") : qsTrId("ui.NameDictionaryPane.no_matching_mappings"))
                color: Theme.secondary
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            visible: root.controller.acquired || root.controller.busy
            UiButton {
                objectName: "previousNamePage"
                text: L10n.text(qsTrId("ui.AssemblyPane.previous_page"))
                enabled: !root.controller.busy && root.controller.hasPrevious
                onClicked: root.controller.previousPage()
            }
            Label { text: L10n.text(L10n.format("ui.AssemblyPane.page", [root.controller.pageNumber])); color: Theme.secondary; Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter }
            UiButton {
                objectName: "nextNamePage"
                text: L10n.text(qsTrId("ui.AssemblyPane.next_page"))
                enabled: !root.controller.busy && root.controller.hasNext
                onClicked: root.controller.nextPage()
            }
            UiButton { text: L10n.text(qsTrId("ui.CharactersPane.cancel")); visible: root.controller.busy; onClicked: root.controller.cancel() }
        }
        Label {
            visible: root.controller.errorCode.length > 0
            text: L10n.text(root.controller.message)
            textFormat: Text.PlainText
            wrapMode: Text.WrapAnywhere
            Layout.fillWidth: true
            color: Theme.error
            Accessible.role: Accessible.AlertMessage
        }
    }

    Popup {
        id: choicePopup
        objectName: "nameCandidatesPopup"
        property Item anchorItem: null
        property string anchorHash: ""
        parent: anchorItem || root
        x: parent ? parent.width - width : 0
        y: parent ? parent.height + 4 : 0
        width: Math.min(720, (root.Overlay.overlay ? root.Overlay.overlay.width : root.width) - 24, Math.max(320, root.width * 0.85))
        height: Math.min((root.Overlay.overlay ? root.Overlay.overlay.height : root.height) - 32, choiceContents.implicitHeight + topPadding + bottomPadding)
        margins: 12
        padding: 8
        popupType: Popup.Item
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
        onClosed: root.controller.cancelCandidates()
        background: Rectangle { color: Theme.raised; radius: 8; border.color: Theme.border }
        contentItem: ColumnLayout {
            id: choiceContents
            spacing: 6
            RowLayout {
                Layout.fillWidth: true
                Label { text: L10n.text(choicePopup.anchorHash); font.family: "Consolas"; font.pixelSize: 12; color: Theme.secondary; Layout.fillWidth: true }
                UiToolButton { text: L10n.text(qsTrId("ui.NameDictionaryPane.close_candidate_names")); iconName: "close"; onClicked: choicePopup.close() }
            }
            Label {
                visible: root.controller.candidateBusy
                text: L10n.text(qsTrId("ui.NameDictionaryPane.reading_candidates"))
                color: Theme.secondary
                padding: 8
            }
            Label {
                visible: L10n.text(root.controller.candidateError).length > 0
                text: L10n.text(root.controller.candidateError)
                textFormat: Text.PlainText
                color: Theme.error
                wrapMode: Text.WrapAnywhere
                Layout.fillWidth: true
            }
            UiButton {
                visible: L10n.text(root.controller.candidateError).length > 0
                text: L10n.text(qsTrId("ui.NameDictionaryPane.reload_local_dictionary"))
                onClicked: root.controller.reload()
            }
            ListView {
                id: candidateList
                objectName: "nameCandidateList"
                visible: !root.controller.candidateBusy && !L10n.text(root.controller.candidateError).length
                Layout.fillWidth: true
                Layout.fillHeight: true
                implicitHeight: Math.min(Math.max(40, contentHeight), 320)
                model: root.controller.candidates
                clip: true
                keyNavigationWraps: true
                ScrollBar.vertical: ScrollBar {}
                function acceptCurrent() {
                    if (!root.controller.busy && currentIndex >= 0 && currentIndex < count) {
                        root.controller.choose(root.controller.candidates[currentIndex]);
                        choicePopup.close();
                    }
                }
                Keys.onReturnPressed: acceptCurrent()
                Keys.onEnterPressed: acceptCurrent()
                delegate: ItemDelegate {
                    id: candidate
                    required property var modelData
                    required property int index
                    objectName: "nameCandidate" + index
                    width: candidateList.width
                    implicitHeight: Math.max(40, candidateText.implicitHeight + 20)
                    highlighted: candidateList.currentIndex === index
                    enabled: !root.controller.busy && !root.controller.candidateBusy
                    background: Rectangle {
                        radius: 5
                        color: candidate.modelData === root.controller.selectedName ? Theme.selection : candidate.highlighted || candidate.hovered ? Theme.hover : "transparent"
                    }
                    contentItem: RowLayout {
                        spacing: 10
                        UiIcon { name: "check"; opacity: candidate.modelData === root.controller.selectedName ? 1 : 0; ink: Theme.accent }
                        Label {
                            id: candidateText
                            text: L10n.text(candidate.modelData)
                            textFormat: Text.PlainText
                            color: Theme.foreground
                            wrapMode: Text.WrapAnywhere
                            Layout.fillWidth: true
                        }
                    }
                    Accessible.name: L10n.text(modelData)
                    onClicked: {
                        root.controller.choose(modelData);
                        choicePopup.close();
                    }
                }
            }
            UiButton {
                objectName: "restoreDefaultName"
                visible: root.controller.manual && !root.controller.candidateBusy && !L10n.text(root.controller.candidateError).length
                text: L10n.text(qsTrId("ui.ExportDialog.restore_defaults"))
                flat: true
                onClicked: {
                    root.controller.restoreDefault();
                    choicePopup.close();
                }
            }
        }
    }

    UiDialog {
        id: sourceDialog
        objectName: "addNameSourceDialog"
        title: L10n.text(qsTrId("ui.NameDictionaryPane.add_github_name_dictionary"))
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(460, parent.width - 32)
        modal: true
        focus: true
        onOpened: repository.forceActiveFocus()
        contentItem: ColumnLayout {
            spacing: 10
            Label { text: L10n.text(qsTrId("ui.NameDictionaryPane.github_repository")); color: Theme.foreground }
            UiTextField {
                id: repository
                objectName: "nameSourceRepository"
                Layout.fillWidth: true
                placeholderText: L10n.text("https://github.com/owner/repository")
                Accessible.name: L10n.text(qsTrId("ui.NameDictionaryPane.github_repository_url_or_owner_repository"))
            }
            Label { text: L10n.text(qsTrId("ui.NameDictionaryPane.branch")); color: Theme.foreground }
            UiTextField {
                id: branch
                objectName: "nameSourceBranch"
                Layout.fillWidth: true
                placeholderText: L10n.text(qsTrId("ui.NameDictionaryPane.leave_blank_to_use_the_repository_s_default_branch"))
                Accessible.name: L10n.text(qsTrId("ui.NameDictionaryPane.dictionary_branch"))
            }
        }
        footer: RowLayout {
            Item { Layout.fillWidth: true }
            UiButton { text: L10n.text(qsTrId("ui.CharactersPane.cancel")); onClicked: sourceDialog.reject() }
            UiButton {
                text: L10n.text(qsTrId("ui.NameDictionaryPane.add_from_github"))
                primary: true
                enabled: !root.controller.busy && repository.text.trim().length > 0
                onClicked: {
                    root.controller.addSource(repository.text, branch.text);
                    sourceDialog.accept();
                }
            }
        }
    }
    UiDialog {
        id: importDialog
        objectName: "importNameCsvDialog"
        title: L10n.text(qsTrId("ui.NameDictionaryPane.import_csv_offline_2"))
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(460, parent.width - 32)
        modal: true
        focus: true
        contentItem: ColumnLayout {
            spacing: 10
            Label { text: L10n.text(qsTrId("ui.NameDictionaryPane.dictionary_commit")); color: Theme.foreground }
            UiTextField {
                id: commit
                objectName: "nameCsvCommit"
                Layout.fillWidth: true
                placeholderText: L10n.text(qsTrId("ui.NameDictionaryPane.40_character_commit"))
                Accessible.name: L10n.text(qsTrId("ui.NameDictionaryPane.40_character_commit_associated_with_the_offline_csv"))
            }
        }
        footer: RowLayout {
            Item { Layout.fillWidth: true }
            UiButton { text: L10n.text(qsTrId("ui.CharactersPane.cancel")); onClicked: importDialog.reject() }
            UiButton {
                text: L10n.text(qsTrId("ui.NameDictionaryPane.select_csv_directory"))
                primary: true
                enabled: !root.controller.busy && /^[0-9a-fA-F]{40}$/.test(commit.text.trim())
                onClicked: {
                    importDialog.accept();
                    csvFolder.open();
                }
            }
        }
    }
    UiDialog {
        id: salukiExists
        objectName: "salukiAlreadyExists"
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        title: L10n.text(qsTrId("ui.NameDictionaryPane.saluki_already_exists"))
        standardButtons: Dialog.Ok
        contentItem: Label {
            text: L10n.text(qsTrId("ui.NameDictionaryPane.saluki_existing_hint"))
            wrapMode: Text.WordWrap
        }
        width: Math.min(440, parent.width - 40)
    }
    UiFolderDialog {
        id: salukiFolder
        objectName: "salukiHashPackagePicker"
        title: L10n.text(qsTrId("ui.NameDictionaryPane.select_saluki_folder"))
        onAccepted: root.controller.importSaluki(selectedFolder)
    }
    UiFileDialog {
        id: missingFile
        title: L10n.text(qsTrId("ui.NameDictionaryPane.export_missing_names_to_a_new_csv_file"))
        fileMode: FileDialog.SaveFile
        nameFilters: [qsTrId("ui.NameDictionaryPane.csv_files_csv")]
        defaultSuffix: "csv"
        onAccepted: root.controller.exportMissing(selectedFile)
    }
    UiFolderDialog {
        id: csvFolder
        title: L10n.text(qsTrId("ui.NameDictionaryPane.select_the_directory_containing_original_csv_files"))
        onAccepted: root.controller.importCsv(selectedFolder, commit.text.trim())
    }
    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 44
        width: Math.min(root.width - 16, notificationLabel.implicitWidth + 24)
        height: notificationLabel.implicitHeight + 20
        radius: 7
        color: Theme.selection
        visible: notificationTimer.running
        z: 5
        Label {
            id: notificationLabel
            text: L10n.text(root.notificationMessage)
            objectName: "nameLibraryNotice"
            anchors.fill: parent
            anchors.margins: 10
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            textFormat: Text.PlainText
            wrapMode: Text.WrapAnywhere
            color: Theme.foreground
        }
    }
    Timer { id: notificationTimer; interval: 3500 }
}
