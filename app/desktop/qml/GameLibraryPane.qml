import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Pane {
    id: root
    objectName: "gamesSettings"
    required property var controller
    signal addRequested()
    signal relocateRequested(string id)
    property string renameId: ""
    padding: 0
    background: Rectangle { color: Theme.panel }
    UiDialog {
        id: renameDialog
        title: L10n.text(qsTrId("ui.GameLibraryPane.rename_installation_folder"))
        modal: true
        anchors.centerIn: parent
        width: Math.min(420, root.width - 32)
        standardButtons: Dialog.Ok | Dialog.Cancel
        onAccepted: root.controller.rename(root.renameId, renameField.text)
        UiTextField {
            id: renameField
            width: parent.width
            placeholderText: L10n.text(qsTrId("ui.GameLibraryPane.for_example_release_beta"))
            maximumLength: 160
            selectByMouse: true
            Accessible.name: L10n.text(qsTrId("ui.GameLibraryPane.installation_folder_display_name"))
            onAccepted: if (text.trim().length) renameDialog.accept()
        }
        onOpened: { renameField.forceActiveFocus(); renameField.selectAll(); }
    }
    ColumnLayout {
        anchors.fill: parent
        spacing: 16
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6
                Label { text: L10n.text(qsTrId("ui.GameLibraryPane.game_folders")); font.pixelSize: 17; font.weight: Font.DemiBold; color: Theme.foreground }
                Label { text: L10n.text(qsTrId("ui.GameLibraryPane.select_a_game_folder_to_scan_and_combine_its_assets_automatically_beta_and")); color: Theme.secondary; wrapMode: Text.WordWrap; Layout.fillWidth: true }
            }
            UiButton { objectName: "addGameVersion"; text: L10n.text(qsTrId("ui.GameLibraryPane.add_folder")); primary: true; enabled: !root.controller.busy; onClicked: root.addRequested() }
            UiToolButton { objectName: "reloadGameVersions"; text: L10n.text(qsTrId("ui.GameLibraryPane.refresh_installation_list")); iconName: "refresh"; enabled: !root.controller.busy; onClicked: root.controller.reload() }
            UiButton { text: L10n.text(qsTrId("ui.GameLibraryPane.cancel_operation")); visible: root.controller.busy && root.controller.cancellable; onClicked: root.controller.cancel() }
        }
        Label { visible: text.length > 0; text: L10n.text(root.controller.message); color: root.controller.errorCode.length ? Theme.error : Theme.secondary; wrapMode: Text.WrapAnywhere; Layout.fillWidth: true }
        ProgressBar { visible: root.controller.busy; indeterminate: root.controller.progress < 0; value: Math.max(0, root.controller.progress); Layout.fillWidth: true; Accessible.name: L10n.text(qsTrId("ui.GameLibraryPane.installation_folder_scan_progress")) }
        ListView {
            id: gameList
            Layout.fillWidth: true
            Layout.fillHeight: true
            model: root.controller.games
            clip: true
            reuseItems: true
            spacing: 10
            ScrollBar.vertical: ScrollBar {}
            Column {
                anchors.centerIn: parent
                width: Math.min(340, parent.width)
                spacing: 12
                visible: root.controller.games.length === 0 && !root.controller.busy
                UiIcon { anchors.horizontalCenter: parent.horizontalCenter; name: "game"; width: 32; height: 32 }
                Label { width: parent.width; text: L10n.text(qsTrId("ui.GameLibraryPane.no_game_folders_added")); font.pixelSize: 15; color: Theme.foreground; horizontalAlignment: Text.AlignHCenter }
                Label { width: parent.width; text: L10n.text(qsTrId("ui.GameLibraryPane.select_a_game_installation_folder_to_browse_all_its_assets_file_formats_are")); color: Theme.secondary; wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter }
            }
            delegate: Rectangle {
                id: gameCard
                required property var modelData
                required property int index
                property bool showDiagnostics: false
                objectName: "gameVersionCard" + index
                width: gameList.width - 10
                implicitHeight: details.implicitHeight + 32
                color: Theme.raised
                border.color: modelData.selected ? Theme.accent : Theme.border
                radius: 8
                ListView.onReused: showDiagnostics = false
                ColumnLayout {
                    id: details
                    x: 16; y: 16; width: parent.width - 32
                    spacing: 12
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12
                        UiIcon { name: "game"; width: 24; height: 24; ink: gameCard.modelData.selected ? Theme.accent : Theme.secondary }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 4
                            Label { text: L10n.text(gameCard.modelData.name); font.pixelSize: 15; font.weight: Font.DemiBold; color: Theme.foreground; elide: Text.ElideRight; Layout.fillWidth: true; textFormat: Text.PlainText }
                            TextEdit { text: L10n.text(gameCard.modelData.root); textFormat: TextEdit.PlainText; readOnly: true; selectByMouse: true; color: Theme.secondary; wrapMode: TextEdit.WrapAnywhere; font: root.font; Layout.fillWidth: true; Accessible.name: L10n.text(qsTrId("ui.GameLibraryPane.installation_folder_location")) }
                        }
                        UiButton {
                            objectName: "chooseGameFolder" + gameCard.index
                            text: L10n.text(gameCard.modelData.selected ? qsTrId("ui.GameLibraryPane.current_game") : qsTrId("ui.GameLibraryPane.browse_assets"))
                            primary: !gameCard.modelData.selected
                            flat: gameCard.modelData.selected
                            enabled: !root.controller.busy && !gameCard.modelData.selected
                            onClicked: root.controller.choose(gameCard.modelData.id)
                        }
                        UiToolButton {
                            id: versionButton
                            objectName: "gameVersionActions" + gameCard.index
                            text: L10n.text(qsTrId("ui.GameLibraryPane.manage_installation_folder"))
                            iconName: "more"
                            enabled: !root.controller.busy
                            onClicked: versionActions.popup(versionButton.width - versionActions.width, versionButton.height + 4)
                            UiMenu {
                                id: versionActions
                                parent: versionButton
                                UiMenuItem { text: L10n.text(qsTrId("ui.GameLibraryPane.rename")); onTriggered: { root.renameId = gameCard.modelData.id; renameField.text = gameCard.modelData.name; renameDialog.open(); } }
                                UiMenuItem { text: L10n.text(qsTrId("ui.GameLibraryPane.rescan_folder")); onTriggered: root.controller.update(gameCard.modelData.id) }
                                UiMenuItem { text: L10n.text(qsTrId("ui.GameLibraryPane.relocate")); onTriggered: root.relocateRequested(gameCard.modelData.id) }
                                MenuSeparator {}
                                UiMenuItem { text: L10n.text(qsTrId("ui.GameLibraryPane.remove_installation_registration_archive")); onTriggered: root.controller.remove(gameCard.modelData.id) }
                            }
                        }
                    }
                    UiButton { visible: gameCard.modelData.diagnosticCount > 0; text: L10n.text(L10n.format("ui.GameLibraryPane.scan_diagnostics", [(gameCard.showDiagnostics ? qsTrId("ui.GameLibraryPane.collapse") : qsTrId("ui.GameLibraryPane.view")), gameCard.modelData.diagnosticCount])); flat: true; onClicked: gameCard.showDiagnostics = !gameCard.showDiagnostics }
                    TextEdit { visible: gameCard.showDiagnostics; text: L10n.text(gameCard.modelData.diagnostics + (gameCard.modelData.diagnosticCount > 20 ? qsTrId("ui.GameLibraryPane.showing_the_first_20_items_only_full_diagnostics_are_stored_in_the_installation") : "")); textFormat: TextEdit.PlainText; readOnly: true; selectByMouse: true; color: Theme.secondary; wrapMode: TextEdit.WrapAnywhere; font: root.font; Layout.fillWidth: true; Accessible.name: L10n.text(qsTrId("ui.GameLibraryPane.asset_scan_diagnostics")) }
                }
            }
        }
    }
}
