import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

Page {
    id: root
    objectName: "workbench"
    required property var windowHost
    property int settingsCategory: 0
    required property var providerModel
    required property var probeController
    required property var gameLibrary
    required property var nameDictionary
    property string relocationId: ""
    required property var preferences
    required property var viewportPreferences
    required property var downloadPreferences
    required property var dockController
    required property var sourceNavigation
    required property var masterInspector
    required property var transferTasks
    property var catalogController: null
    property var assemblyCatalogController
    property var mapCatalogController: null
    readonly property var browserController: assetTabs.currentIndex === 3 ? mapCatalogController : catalogController
    readonly property var browserPane: assetTabs.currentIndex === 3 ? mapsBrowser : assetBrowser
    property var sequenceEditor: null
    property var characterRoster: null
    property var weaponRoster: null
    property var modelConfiguration: null
    property var graphics: null
    required property string applicationVersion
    required property QtObject updates
    property bool showProviders: preferences.initial.showProviders
    property bool showDetails: preferences.initial.showDetails
    readonly property bool showTasks: taskPopup.visible
    readonly property bool loading: previewBusy || (materialPreview.visible && materialPreview.busy) || gameLibrary.busy || nameDictionary.busy || probeController.busy || (catalogController && (catalogController.busy || catalogController.querying || catalogController.reading)) || transferTasks.running > 0 || transferTasks.waiting > 0
    readonly property bool assemblyStatusVisible: assetTabs.currentIndex === 2 && (assemblyCharactersLoading.hasStatus || assemblyWeaponsLoading.hasStatus)
    readonly property var denoiseViewport: materialPreview.visible ? materialPreview.viewport : renderWorkspace.visible ? renderWorkspace.viewport : null
    readonly property var previewDocument: materialPreview.visible ? materialPreview.controller : imagePreview.visible ? imagePreview.controller : renderWorkspace.visible ? (renderWorkspace.currentKind === 0 ? renderWorkspace.modelDocument : renderWorkspace.currentKind === 1 ? renderWorkspace.mapDocument : renderWorkspace.currentKind === 4 ? renderWorkspace.shapeDocument : null) : null
    readonly property var previewProgress: previewDocument ? previewDocument.geometryProgress : ({})
    readonly property bool previewBusy: previewDocument && (previewProgress.active === true || previewDocument.reading || previewDocument.geometryReading || previewDocument.imageReading || previewDocument.materialInspector.busy || previewDocument.materialInspector.previewPreparing || previewDocument.materialInspector.primitivePreparing || previewDocument.materialInspector.imageUpgrading || previewDocument.materialInspector.geometryImagesUpdating)
    readonly property bool previewFailed: previewDocument !== null && !previewBusy && previewProgress.state === 2
    LoadingState {
        id: previewLoadingState
        progress: root.previewProgress
        busy: root.previewBusy
        normalOnly: true
        subjectText: root.previewDocument ? L10n.text(root.previewDocument.selected.name || "") : ""
        fallbackText: L10n.text(qsTrId("ui.Preview.loading"))
    }
    readonly property string loadingInfo: {
        if (previewDocument) {
            return [previewLoadingState.heading, previewLoadingState.detail].filter(text => text.length > 0).join(" · ");
        }
        if (gameLibrary.busy) return L10n.text(gameLibrary.message);
        if (probeController.busy) return L10n.text(probeController.message);
        if (browserController && browserController.busy) return L10n.text(browserController.status);
        if (browserController && browserController.querying) return qsTrId("ui.Main.querying_assets");
        if (nameDictionary.busy) return L10n.text(nameDictionary.message);
        if (L10n.text(transferTasks.activityDetail).length) return L10n.text(transferTasks.activityDetail);
        if (browserController && browserController.reading) return qsTrId("ui.Main.loading_assets");
        return "";
    }
    property bool darkTheme: preferences.initial.dark
    onDarkThemeChanged: windowHost.setDark(darkTheme)
    Component.onCompleted: windowHost.setDark(darkTheme)

    Binding {
        target: Theme
        property: "dark"
        value: root.darkTheme
    }
    Binding {
        target: root.Overlay.overlay
        property: "width"
        value: root.width
        when: target !== null
    }
    Binding {
        target: root.Overlay.overlay
        property: "height"
        value: root.height
        when: target !== null
    }
    Binding {
        target: root.Overlay.overlay
        property: "x"
        value: 0
        when: target !== null
    }
    Binding {
        target: root.Overlay.overlay
        property: "y"
        value: 0
        when: target !== null
    }
    function saveDesktopPreferences() {
        return preferences.save({
            width: root.width,
            height: root.height,
            showProviders: root.showProviders,
            showDetails: root.showDetails,
            dark: root.darkTheme
        });
    }

    padding: 0
    background: Rectangle {
        color: Theme.background
    }
    font.family: Qt.platform.os === "windows" ? "Microsoft YaHei UI" : "sans-serif"
    font.pixelSize: 13
    function close() {
        windowHost.acceptClose();
    }
    Connections {
        target: root.windowHost
        function onCloseRequested() {
            root.close();
        }
    }
    function prepareClose() {
        if (root.modelConfiguration && root.modelConfiguration.modified && root.modelConfiguration.parts.length > 0) {
            configurationCloseDialog.open()
            return false
        }
        if (sequenceEditor && !sequenceEditor.requestClose()) {
            return false;
        }
        if ((catalogController && (!catalogController.previewParameters.flush() || !catalogController.exporter.flush())) || (mapCatalogController && (!mapCatalogController.previewParameters.flush() || !mapCatalogController.exporter.flush())) || !dockController.flush() || !downloadPreferences.flush() || !viewportPreferences.flush() || !root.saveDesktopPreferences()) {
            gameLibrary.resume();
            nameDictionary.resume();
            if (catalogController)
                catalogController.resumePending();
            if (mapCatalogController) mapCatalogController.resumePending();
            if (dockController.state.panels[5].visible)
                masterInspector.openRegistry();
            settingsFailure.open();
            return false;
        }
        if (!root.updates.commitClose(String(L10n.effectiveLanguage).startsWith("zh")))
            return false;
        sourceNavigation.cancel();
        gameLibrary.prepareClose();
        nameDictionary.prepareClose();
        masterInspector.suspend();
        if (catalogController)
            catalogController.cancelPending();
        if (mapCatalogController) mapCatalogController.cancelPending();
        probeController.cancel();
        if (root.modelConfiguration) root.modelConfiguration.cancel()
        return true;
    }
    UiDialog {
        id: configurationCloseDialog
        title: L10n.text(qsTrId("ui.ModelConfiguration.title"))
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(480, parent ? parent.width - 32 : 480)
        modal: true
        contentItem: ColumnLayout {
            Label { Layout.fillWidth: true; text: L10n.text(qsTrId("ui.ModelConfiguration.unsaved")); wrapMode: Text.Wrap; color: Theme.foreground }
            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                UiButton { text: L10n.text(qsTrId("ui.ModelConfiguration.save")); enabled: root.modelConfiguration && !root.modelConfiguration.busy; onClicked: { configurationCloseDialog.close(); root.modelConfiguration.show(); renderWorkspace.saveConfigurationForClose() } }
                UiButton { text: L10n.text(qsTrId("ui.ModelConfiguration.discard")); onClicked: { root.modelConfiguration.discardChanges(); configurationCloseDialog.close(); root.close() } }
                UiButton { text: L10n.text(qsTrId("ui.CharactersPane.cancel")); onClicked: configurationCloseDialog.close() }
            }
        }
    }
    palette.window: Theme.background
    palette.windowText: Theme.foreground
    palette.base: Theme.panel
    palette.alternateBase: Theme.raised
    palette.text: Theme.foreground
    palette.button: Theme.raised
    palette.buttonText: Theme.foreground
    palette.highlight: Theme.selection
    palette.highlightedText: Theme.foreground
    palette.mid: Theme.border
    palette.dark: Theme.border
    palette.light: Theme.raised
    palette.midlight: Theme.panel
    palette.shadow: Theme.border
    palette.placeholderText: Theme.secondary
    palette.disabled.text: Theme.disabled
    palette.disabled.windowText: Theme.disabled
    palette.disabled.buttonText: Theme.disabled
    palette.disabled.base: Theme.panel

    function restoreLayout() {
        showProviders = true;
        showDetails = true;
        taskPopup.close();
        dockController.reset();
        assetTabs.currentIndex = 1;
    }
    function setTasksVisible(visible) {
        if (visible)
            taskPopup.open();
        else
            taskPopup.close();
    }
    function setTheme(dark) {
        darkTheme = dark;
        if (!saveDesktopPreferences())
            settingsFailure.open();
    }
    function openSettings(category) {
        settingsCategory = category;
        dockController.showPanel(6);
        if (category === 2)
            nameDictionary.reload();
    }
    function openAnimationSource() {
        dockController.showPanel(1);
        renderWorkspace.openAnimation(false);
    }
    function openAnimationConfiguration() {
        dockController.showPanel(1);
        renderWorkspace.openAnimation(true);
    }

    function activateRender(kind) {
        renderWorkspace.activate(kind);
    }
    Connections {
        target: root.preferences
        function onErrorChanged() {
            if (L10n.text(root.preferences.error).length > 0)
                settingsFailure.open();
        }
    }
    Connections {
        target: root.dockController
        function onRenderRequested(previousPanel) { if (previousPanel === 7) root.activateRender(1) }
    }
    Connections {
        target: root.catalogController ? root.catalogController.audioPreview : null
        function onOpenRequested() {
            dockController.showPanel(8);
            audioPane.forceActiveFocus();
        }
    }
    Connections {
        target: root.catalogController ? root.catalogController.animationPreview : null
        function onOpenRequested() { root.openAnimationSource() }
        function onPreviewRequested() { root.openAnimationSource() }
    }
    Connections {
        target: root.modelConfiguration
        function onOpenRequested() { renderWorkspace.showConfiguration(); root.dockController.showPanel(1) }
        function onPreviewRequested() { root.activateRender(5); root.dockController.showPanel(1) }
        function onAnimationRequested() { root.openAnimationSource() }
    }
    Connections {
        target: root.catalogController ? root.catalogController.media : null
        function onOpenRequested(panel) {
            if (panel === 0 || panel === 3) {
                root.activateRender(panel === 0 ? 0 : 1);
                dockController.showPanel(1);
            } else if (panel === 4) {
                root.activateRender(4);
                dockController.showPanel(1);
            } else dockController.showPanel([1, 2, 3, 7][panel]);
        }
        function onRegistryRequested() {
            dockController.showPanel(5);
        }
    }
    Connections {
        target: root.catalogController
        function onContentRequested() {
            dockController.showPanel(9);
        }
        function onDataPreviewRequested() {
            dockController.showPanel(10);
        }
        function onBrowserRequested() {
            assetTabs.currentIndex = 1;
            dockController.showPanel(0);
        }
    }
    Connections {
        target: root.sequenceEditor
        function onCloseReady() {
            root.close();
        }
        function onProjectRequested() {
            root.openAnimationConfiguration();
        }
        function onConfirmationRequested() { root.dockController.showPanel(1) }
    }

    Action {
        id: providerAction
        objectName: "toggleProviders"
        text: L10n.text(qsTrId("ui.GameLibraryPane.game_folders"))
        shortcut: "Ctrl+1"
        onTriggered: root.openSettings(0)
    }
    Action {
        id: detailsAction
        objectName: "toggleDetails"
        text: L10n.text(qsTrId("ui.Main.asset_details"))
        shortcut: "Ctrl+2"
        onTriggered: root.dockController.showPanel(9)
    }
    Action {
        id: tasksAction
        objectName: "toggleTasks"
        text: L10n.text(qsTrId("ui.Main.background_tasks"))
        shortcut: "Ctrl+3"
        checkable: true
        checked: root.showTasks
        onTriggered: root.setTasksVisible(checked)
    }

    header: ToolBar {
        implicitHeight: 36
        padding: 0
        background: Rectangle {
            color: Theme.panel
            Rectangle {
                anchors.bottom: parent.bottom
                height: 1
                width: parent.width
                color: Theme.border
            }
        }
        contentItem: RowLayout {
            spacing: 2
            MenuBar {
                id: appMenu
                objectName: "workbenchMenu"
                Layout.preferredHeight: 36
                background: Rectangle {
                    color: Theme.panel
                }
                delegate: MenuBarItem {
                    id: menuItem
                    implicitHeight: 36
                    contentItem: Text {
                        text: L10n.text(menuItem.text.replace(/\(&.\)/g, "").replace(/&/g, ""))
                        font: root.font
                        color: Theme.foreground
                        verticalAlignment: Text.AlignVCenter
                    }
                    background: Rectangle {
                        color: menuItem.highlighted ? Theme.selection : "transparent"
                        radius: 4
                    }
                }
                UiMenu {
                    popupType: Popup.Item
                    title: L10n.text(qsTrId("ui.Main.file"))
                    Action {
                        text: L10n.text(qsTrId("ui.Main.settings"))
                        onTriggered: root.openSettings(0)
                    }
                    Action {
                        text: L10n.text(qsTrId("ui.Main.add_game_folder"))
                        enabled: !root.gameLibrary.busy
                        onTriggered: {
                            root.openSettings(0);
                            root.relocationId = "";
                            libraryFile.open();
                        }
                    }
                    Action {
                        text: L10n.text(qsTrId("ui.Main.download_settings"))
                        onTriggered: root.openSettings(1)
                    }
                    Action {
                        text: L10n.text(qsTrId("ui.Main.name_dictionary"))
                        onTriggered: {
                            root.openSettings(2);
                        }
                    }
                    MenuSeparator {}
                    Action {
                        text: L10n.text(qsTrId("ui.AssetPane.export_selected_2"))
                        shortcut: "Ctrl+E"
                        enabled: (assetTabs.currentIndex === 1 || assetTabs.currentIndex === 3) && root.browserPane.canExport
                        onTriggered: root.browserPane.exportSelected()
                    }
                    Action {
                        text: L10n.text(qsTrId("ui.Main.export_current_results"))
                        enabled: (assetTabs.currentIndex === 1 || assetTabs.currentIndex === 3) && root.browserController && root.browserController.available && !root.browserController.querying && !root.browserController.exporter.busy
                        onTriggered: root.browserController.exportQuery()
                    }
                    MenuSeparator {}
                    Action {
                        text: L10n.text(qsTrId("ui.Main.quit"))
                        shortcut: StandardKey.Quit
                        onTriggered: root.close()
                    }
                }
                UiMenu {
                    popupType: Popup.Item
                    title: L10n.text(qsTrId("ui.Main.view"))
                    UiMenuItem {
                        action: providerAction
                    }
                    UiMenuItem {
                        action: detailsAction
                    }
                    UiMenuItem {
                        action: tasksAction
                    }
                    UiMenu {
                        popupType: Popup.Item
                        title: L10n.text(qsTrId("ui.Main.panels"))
                        UiMenuItem {
                            objectName: "toggleModelConfiguration"
                            text: L10n.text(qsTrId("ui.ModelConfiguration.title"))
                            checkable: true
                            checked: root.dockController.state.panels[1].visible && renderWorkspace.detailsOpen && renderWorkspace.configurationTabOpen
                            onTriggered: { if (checked) root.modelConfiguration.show(); else renderWorkspace.closeConfiguration() }
                        }
                        UiMenuItem {
                            text: L10n.text(qsTrId("ui.Main.asset_browser"))
                            checkable: true
                            checked: root.dockController.state.panels[0].visible
                            onTriggered: checked ? root.dockController.showPanel(0) : root.dockController.hidePanel(0)
                        }
                        UiMenuItem {
                            text: L10n.text(qsTrId("ui.Main.model_preview"))
                            checkable: true
                            checked: root.dockController.state.panels[1].visible && renderWorkspace.currentKind === 0
                            onTriggered: { if (checked) { root.activateRender(0); root.dockController.showPanel(1) } else root.dockController.hidePanel(1) }
                        }
                        UiMenuItem {
                            text: L10n.text(qsTrId("ui.Main.material_preview"))
                            checkable: true
                            checked: root.dockController.state.panels[2].visible
                            onTriggered: checked ? root.dockController.showPanel(2) : root.dockController.hidePanel(2)
                        }
                        UiMenuItem {
                            text: L10n.text(qsTrId("ui.Main.texture_preview"))
                            checkable: true
                            checked: root.dockController.state.panels[3].visible
                            onTriggered: checked ? root.dockController.showPanel(3) : root.dockController.hidePanel(3)
                        }
                        UiMenuItem {
                            text: L10n.text(qsTrId("ui.Main.material_programs"))
                            checkable: true
                            checked: root.dockController.state.panels[5].visible
                            onTriggered: checked ? root.dockController.showPanel(5) : root.dockController.hidePanel(5)
                        }
                        UiMenuItem {
                            text: L10n.text(qsTrId("ui.Main.settings_2"))
                            checkable: true
                            checked: root.dockController.state.panels[6].visible
                            onTriggered: checked ? root.dockController.showPanel(6) : root.dockController.hidePanel(6)
                        }
                        UiMenuItem {
                            text: L10n.text(qsTrId("ui.AssetPane.map"))
                            checkable: true
                            checked: root.dockController.state.panels[1].visible && renderWorkspace.currentKind === 1
                            onTriggered: checked ? root.dockController.showPanel(7) : root.dockController.hidePanel(7)
                        }
                        UiMenuItem {
                            text: L10n.text(qsTrId("ui.AudioPane.audio"))
                            checkable: true
                            checked: root.dockController.state.panels[8].visible
                            onTriggered: checked ? root.dockController.showPanel(8) : root.dockController.hidePanel(8)
                        }
                        UiMenuItem {
                            text: L10n.text(qsTrId("ui.Main.preview_settings_content"))
                            checkable: true
                            checked: root.dockController.state.panels[9].visible
                            onTriggered: checked ? root.dockController.showPanel(9) : root.dockController.hidePanel(9)
                        }
                        UiMenuItem {
                            text: L10n.text(qsTrId("ui.DataPreview.original_title"))
                            checkable: true
                            checked: root.dockController.state.panels[10].visible
                            onTriggered: checked ? root.dockController.showPanel(10) : root.dockController.hidePanel(10)
                        }
                    }
                    MenuSeparator {}
                    Action {
                        text: L10n.text(qsTrId("ui.Main.restore_default_layout"))
                        onTriggered: root.restoreLayout()
                    }
                }
                UiMenu {
                    popupType: Popup.Item
                    title: L10n.text(qsTrId("ui.Main.help"))
                    Action {
                        text: L10n.text(qsTrId("ui.UpdateDialog.check"))
                        onTriggered: {
                            updateDialog.open();
                            if (root.updates.phase === "ui.UpdateDialog.idle")
                                root.updates.check();
                        }
                    }
                    Action {
                        text: L10n.text(qsTrId("ui.Main.about_qcodex"))
                        onTriggered: about.open()
                    }
                }
            }

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                MouseArea {
                    anchors.fill: parent
                    onPressed: root.windowHost.move()
                    onDoubleClicked: root.windowHost.maximize()
                }
            }
            UiToolButton {
                objectName: "themeToggle"
                text: L10n.text(root.darkTheme ? qsTrId("ui.Main.switch_to_light_theme") : qsTrId("ui.Main.switch_to_dark_theme"))
                iconName: root.darkTheme ? "sun" : "moon"
                onClicked: root.setTheme(!root.darkTheme)
            }
            UiToolButton {
                objectName: "windowMinimize"
                text: L10n.text(qsTrId("ui.Main.minimize"))
                iconName: "minimize"
                onClicked: root.windowHost.minimize()
            }
            UiToolButton {
                objectName: "windowMaximize"
                text: L10n.text(qsTrId("ui.Main.maximize_or_restore"))
                iconName: "maximize"
                onClicked: root.windowHost.maximize()
            }
            UiToolButton {
                objectName: "windowClose"
                text: L10n.text(qsTrId("ui.Main.close_window"))
                iconName: "close"
                onClicked: root.close()
            }
        }
    }

    Item {
        anchors.fill: parent
        DockWorkspace {
            id: dockWorkspace
            objectName: "dockWorkspace"
            anchors.fill: parent
            controller: root.dockController
            panelItems: [
                Item {
                    RowLayout {
                        anchors.fill: parent
                        spacing: 0
                        Rectangle {
                            Layout.preferredWidth: 44
                            Layout.fillHeight: true
                            color: Theme.background
                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 4
                                spacing: 4
                                Repeater {
                                    model: [
                                        {
                                            label: qsTrId("ui.AssetPane.asset"),
                                            icon: "list",
                                            tab: 1
                                        },
                                        {
                                            label: qsTrId("ui.AssemblyPane.assembly"),
                                            icon: "assembly",
                                            tab: 2
                                        },
                                        {
                                            label: qsTrId("ui.AssetPane.map"),
                                            icon: "map",
                                            tab: 3
                                        }
                                    ]
                                    delegate: UiToolButton {
                                        required property var modelData
                                        required property int index
                                        objectName: "browserCategory" + index
                                        Layout.fillWidth: true
                                        implicitHeight: 46
                                        text: L10n.text(modelData.label)
                                        iconName: modelData.icon
                                        checkable: true
                                        checked: assetTabs.currentIndex === modelData.tab
                                        contentItem: Column {
                                            spacing: 3
                                            UiIcon { anchors.horizontalCenter: parent.horizontalCenter; name: modelData.icon; ink: parent.parent.checked ? Theme.accent : Theme.secondary; width: 17; height: 17 }
                                            Text { anchors.horizontalCenter: parent.horizontalCenter; text: L10n.text(modelData.label); color: parent.parent.checked ? Theme.accent : Theme.secondary; font.pixelSize: 10 }
                                        }
                                        onClicked: assetTabs.currentIndex = modelData.tab
                                    }
                                }
                                Item {
                                    Layout.fillHeight: true
                                }
                                UiToolButton {
                                    objectName: "openSettings"
                                    Layout.fillWidth: true
                                    text: L10n.text(qsTrId("ui.Main.settings_2"))
                                    iconName: "settings"
                                    onClicked: root.openSettings(0)
                                }
                            }
                        }
                        ColumnLayout {
                            id: assetTabs
                            property int currentIndex: 1
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            spacing: 0
                            onCurrentIndexChanged: if (root.sequenceEditor)
                                root.sequenceEditor.setAssetBrowserActive(currentIndex === 1)
                            Component.onCompleted: if (root.sequenceEditor)
                                root.sequenceEditor.setAssetBrowserActive(currentIndex === 1)
                            StackLayout {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                currentIndex: assetTabs.currentIndex
                                Item {}
                                AssetPane {
                                    id: assetBrowser
                                    modelConfiguration: root.modelConfiguration
                                    controller: root.catalogController
                                    editor: root.sequenceEditor
                                    graphics: root.graphics
                                    viewportPreferences: root.viewportPreferences
                                    onPreviewSettingsRequested: root.dockController.showPanel(9)
                                }
                                AssemblyPane {
                                    id: assemblyBrowser
                                    characters: root.characterRoster
                                    weapons: root.weaponRoster
                                    catalog: root.assemblyCatalogController
                                    sequenceEditor: root.sequenceEditor
                                    modelConfiguration: root.modelConfiguration
                                    onProjectRequested: root.openAnimationConfiguration()
                                }
                                AssetPane {
                                    id: mapsBrowser
                                    controller: root.mapCatalogController
                                    editor: root.sequenceEditor
                                    graphics: root.graphics
                                    viewportPreferences: root.viewportPreferences
                                    onPreviewSettingsRequested: root.dockController.showPanel(9)
                                }
                            }
                        }
                    }
                },
                Item {
                    objectName: "renderPreview"
                    RenderWorkspace {
                        id: renderWorkspace
                        anchors.fill: parent
                        objectName: "renderWorkspace"
                        catalog: root.catalogController
                        graphics: root.graphics
                        viewportPreferences: root.viewportPreferences
                        modelConfiguration: root.modelConfiguration
                        sequenceEditor: root.sequenceEditor
                        onAssemblyRequested: { assetTabs.currentIndex = 2; root.dockController.showPanel(0) }
                        onConfigurationCloseReady: root.close()
                    }

                },
                MaterialPreviewPane {
                    id: materialPreview
                    objectName: "materialPreview"
                    controller: root.catalogController ? root.catalogController.media.material : null
                    graphics: root.graphics
                    viewportPreferences: root.viewportPreferences
                    onOriginalAssetRequested: root.catalogController.openOriginalAsset("material")
                },
                MediaPane {
                    id: imagePreview
                    objectName: "imageDocument"
                    controller: root.catalogController ? root.catalogController.media.image : null
                    graphics: root.graphics
                    viewportPreferences: root.viewportPreferences
                    onOriginalAssetRequested: root.catalogController.openOriginalAsset("image")
                },
                Item {}, // Retired animation dock ID; content lives in renderWorkspace.
                MaterialRegistryView {
                    inspector: root.masterInspector
                    graphics: root.graphics
                    viewportPreferences: root.viewportPreferences
                    registryActive: root.dockController.state.panels[5].visible && root.dockController.state.active[root.dockController.state.panels[5].area] === 5
                },
                Pane {
                    objectName: "settingsPage"
                    padding: 20
                    background: Rectangle {
                        color: Theme.panel
                    }
                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 20
                        Label {
                            text: L10n.text(qsTrId("ui.Main.settings_2"))
                            font.pixelSize: 21
                            font.weight: Font.DemiBold
                            color: Theme.foreground
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            spacing: 24
                            ColumnLayout {
                                Layout.preferredWidth: 144
                                Layout.maximumWidth: 144
                                Layout.fillWidth: false
                                Layout.alignment: Qt.AlignTop
                                spacing: 4
                                Repeater {
                                    model: [
                                        { title: L10n.text(qsTrId("ui.GameLibraryPane.game_folders")), icon: "game" },
                                        { title: L10n.text(qsTrId("ui.DownloadSettingsPane.downloads")), icon: "download" },
                                        { title: L10n.text(qsTrId("ui.Main.name_dictionary_2")), icon: "names" },
                                        { title: L10n.text(qsTrId("localization.settings_title")), icon: "settings" },
                                        { title: L10n.text(qsTrId("ui.render.settings")), icon: "settings" }
                                    ]
                                    delegate: UiButton {
                                        id: categoryButton
                                        required property var modelData
                                        required property int index
                                        objectName: "settingsCategory" + index
                                        Layout.fillWidth: true
                                        text: L10n.text(modelData.title)
                                        flat: true
                                        implicitHeight: 38
                                        contentItem: RowLayout {
                                            spacing: 10
                                            UiIcon {
                                                name: categoryButton.modelData.icon
                                                ink: categoryButton.checked ? Theme.accent : Theme.secondary
                                            }
                                            Text {
                                                text: L10n.text(categoryButton.text)
                                                font: categoryButton.font
                                                color: categoryButton.checked ? Theme.accent : Theme.secondary
                                                Layout.fillWidth: true
                                            }
                                        }
                                        checkable: true
                                        checked: root.settingsCategory === index
                                        onClicked: {
                                            root.openSettings(index);
                                        }
                                    }
                                }
                            }
                            Rectangle {
                                Layout.preferredWidth: 1
                                Layout.fillHeight: true
                                color: Theme.border
                            }
                            StackLayout {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                currentIndex: root.settingsCategory
                                GameLibraryPane {
                                    controller: root.gameLibrary
                                    onAddRequested: {
                                        root.relocationId = "";
                                        libraryFile.open();
                                    }
                                    onRelocateRequested: function (id) {
                                        root.relocationId = id;
                                        libraryFile.open();
                                    }
                                }
                                ScrollView {
                                    id: dockDownloadScroll
                                    clip: true
                                    DownloadSettingsPane {
                                        width: dockDownloadScroll.availableWidth
                                        preferences: root.downloadPreferences
                                    }
                                }
                                ScrollView {
                                    id: namesSettingsScroll
                                    objectName: "namesSettingsScroll"
                                    clip: true
                                    contentWidth: availableWidth
                                    NameDictionaryPane {
                                        width: namesSettingsScroll.availableWidth
                                        height: Math.max(implicitHeight, namesSettingsScroll.availableHeight)
                                        controller: root.nameDictionary
                                    }
                                }
                                ScrollView {
                                    id: languageSettingsScroll
                                    clip: true
                                    contentWidth: availableWidth
                                    LanguageSettingsPane {
                                        width: languageSettingsScroll.availableWidth
                                    }
                                }
                                ScrollView {
                                    id: renderingSettingsScroll
                                    clip: true
                                    contentWidth: availableWidth
                                    RenderingSettingsPane {
                                        width: renderingSettingsScroll.availableWidth
                                        preferences: root.viewportPreferences
                                    }
                                }
                            }
                        }
                    }
                },
                Item {}, // Retired map dock ID; content lives in renderWorkspace.
                AudioPane {
                    id: audioPane
                    controller: root.catalogController ? root.catalogController.audioPreview : null
                    onOriginalAssetRequested: root.catalogController.openOriginalAsset("audio")
                },
                PreviewPane {
                    controller: root.browserController
                },
                DataPreviewPane {
                    controller: root.catalogController
                }
            ]
        }
    }

    Popup {
        id: taskPopup
        objectName: "tasksPane"
        parent: taskToggle
        x: parent.width - width
        y: -height - 8
        width: Math.min(440, root.width - 24)
        height: Math.min(Math.max(240, taskList.contentHeight + 140), 440, root.height - 90)
        padding: 16
        popupType: Popup.Item
        modal: false
        dim: false
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
        background: Rectangle {
            color: Theme.raised
            radius: 10
            border.color: Theme.border
            Rectangle {
                anchors.fill: parent
                anchors.margins: -4
                anchors.topMargin: 0
                z: -1
                radius: 12
                color: Theme.shadow
            }
        }
        contentItem: ColumnLayout {
            spacing: 12
            RowLayout {
                Layout.fillWidth: true
                UiIcon { name: "tasks"; ink: Theme.accent }
                Label {
                    text: L10n.text(qsTrId("ui.Main.background_tasks"))
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                    color: Theme.foreground
                    Layout.fillWidth: true
                }
                UiToolButton {
                    objectName: "collapseTasks"
                    text: L10n.text(qsTrId("ui.Main.close_background_tasks"))
                    iconName: "close"
                    onClicked: taskPopup.close()
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Label {
                    text: L10n.text(L10n.format("ui.TaskList.summary", [root.transferTasks.running, root.transferTasks.waiting, root.transferTasks.paused]))
                    color: Theme.secondary
                    font.pixelSize: 12
                    Layout.fillWidth: true
                }
                UiButton {
                    text: L10n.text(qsTrId("ui.Main.clear_finished"))
                    flat: true
                    visible: root.transferTasks.count > 0
                    onClicked: root.transferTasks.clearFinished()
                }
            }
            RowLayout {
                Layout.fillWidth: true
                UiButton { text: L10n.text(qsTrId("ui.TaskList.pause_all")); flat: true; enabled: root.transferTasks.canPause; onClicked: root.transferTasks.pauseActive() }
                UiButton { text: L10n.text(qsTrId("ui.TaskList.resume_all")); flat: true; enabled: root.transferTasks.canResume; onClicked: root.transferTasks.resumeActive() }
                UiButton { text: L10n.text(qsTrId("ui.TaskList.cancel_all")); flat: true; enabled: root.transferTasks.canCancel; onClicked: root.transferTasks.cancelActive() }
                Item { Layout.fillWidth: true }
            }
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.border }
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: root.transferTasks.count === 0
                Column {
                    anchors.centerIn: parent
                    spacing: 12
                    UiIcon { anchors.horizontalCenter: parent.horizontalCenter; name: "check"; width: 26; height: 26; ink: Theme.success }
                    Label { text: L10n.text(qsTrId("ui.Main.no_background_tasks")); color: Theme.secondary }
                }
            }
            TransferTasksPane {
                id: taskList
                objectName: "backgroundTaskList"
                tasks: root.transferTasks
                visible: root.transferTasks.count > 0
                Layout.fillWidth: true
                Layout.fillHeight: true
            }
        }
    }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: dockError.implicitHeight + 12
        visible: L10n.text(root.dockController.error).length > 0
        color: Theme.panel
        z: 200
        RowLayout {
            anchors.fill: parent
            anchors.margins: 6
            Label {
                id: dockError
                text: L10n.text(root.dockController.error)
                wrapMode: Text.WrapAnywhere
                color: Theme.accent
                Layout.fillWidth: true
            }
            UiButton {
                text: L10n.text(qsTrId("ui.Main.retry_saving_layout"))
                onClicked: root.dockController.retry()
            }
        }
    }
    footer: ToolBar {
        implicitHeight: 30
        padding: 0
        background: Rectangle {
            color: Theme.panel
            Rectangle {
                height: 1
                width: parent.width
                color: Theme.border
            }
        }
        contentItem: RowLayout {
            spacing: 8
            Rectangle {
                visible: !root.assemblyStatusVisible
                Layout.leftMargin: 12
                implicitWidth: 6
                implicitHeight: 6
                radius: 3
                color: root.previewFailed || (root.browserController && L10n.text(root.browserController.loadError).length) || root.gameLibrary.errorCode.length ? Theme.error : root.loading ? Theme.accent : Theme.success
            }
            LoadingFeedback {
                id: assemblyCharactersLoading
                objectName: "assemblyCharactersLoading"
                Layout.leftMargin: 12
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.maximumHeight: 22
                visible: root.assemblyStatusVisible && hasStatus
                progress: root.characterRoster ? root.characterRoster.loadingProgress : ({})
                subjectText: assemblyBrowser.characterRequest.noticeId && assemblyBrowser.characterRequest.noticeId === progress.id ? assemblyBrowser.characterRequest.subject : ""
                busy: root.characterRoster !== null && root.characterRoster.busy
                errorText: L10n.text(root.characterRoster ? root.characterRoster.error : "")
                canCancel: busy
                onCancelRequested: root.characterRoster.cancel()
            }
            LoadingFeedback {
                id: assemblyWeaponsLoading
                objectName: "assemblyWeaponsLoading"
                Layout.leftMargin: 12
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.maximumHeight: 22
                visible: root.assemblyStatusVisible && hasStatus
                progress: root.weaponRoster ? root.weaponRoster.loadingProgress : ({})
                subjectText: assemblyBrowser.weaponRequest.noticeId && assemblyBrowser.weaponRequest.noticeId === progress.id ? assemblyBrowser.weaponRequest.subject : ""
                busy: root.weaponRoster !== null && root.weaponRoster.busy
                errorText: L10n.text(root.weaponRoster ? root.weaponRoster.error : "")
                canCancel: busy
                onCancelRequested: root.weaponRoster.cancel()
            }
            Label {
                objectName: "toolStatus"
                visible: !root.assemblyStatusVisible
                text: {
                    if (root.previewDocument) {
                        if (root.previewFailed) return L10n.text(qsTrId("ui.Main.preview_failed"))
                        return L10n.text(root.previewBusy ? qsTrId("ui.Main.loading") : qsTrId("ui.Main.ready"))
                    }
                    return L10n.text(root.gameLibrary.errorCode.length ? qsTrId("ui.Main.could_not_load_game") : root.browserController && root.browserController.loadState === "failed" ? qsTrId("ui.Main.could_not_load_assets") : root.browserController && root.browserController.backgroundUpdating ? qsTrId("ui.Main.updating_in_background") : root.loading ? qsTrId("ui.Main.loading") : root.browserController && root.browserController.loadState === "unbuilt" ? qsTrId("ui.Main.no_catalog") : qsTrId("ui.Main.ready"))
                }
                color: Theme.secondary
                font.pixelSize: 12
            }
            Label {
                objectName: "loadingInfo"
                visible: !root.assemblyStatusVisible
                text: L10n.text(root.loadingInfo)
                color: Theme.secondary
                font.pixelSize: 12
                elide: Text.ElideRight
                Layout.fillWidth: true
                ToolTip.visible: loadingHover.hovered && text.length > 0
                ToolTip.text: L10n.text(text)
                HoverHandler { id: loadingHover }
            }
            ProgressBar {
                objectName: "loadingProgress"
                Layout.preferredWidth: root.width >= 1100 ? 130 : 80
                visible: !root.assemblyStatusVisible && (root.gameLibrary.busy || (root.browserController && (root.browserController.busy || root.browserController.querying)))
                readonly property real fraction: root.gameLibrary.busy ? root.gameLibrary.progress : root.browserController && root.browserController.busy ? root.browserController.progress : -1
                indeterminate: fraction < 0
                value: Math.max(0, fraction)
                Accessible.name: L10n.text(qsTrId("ui.Main.progress_of_current_loading_stage"))
            }
            UiButton {
                objectName: "cancelLoading"
                implicitHeight: 26
                visible: !root.assemblyStatusVisible && (root.previewBusy || (root.gameLibrary.busy ? root.gameLibrary.cancellable : root.browserController && (root.browserController.busy || root.browserController.querying)))
                enabled: root.previewBusy || root.gameLibrary.busy || (root.browserController && !root.browserController.cancelRequested)
                text: L10n.text(root.browserController && root.browserController.cancelRequested ? qsTrId("ui.Main.cancelling") : qsTrId("ui.CharactersPane.cancel"))
                flat: true
                onClicked: {
                    if (root.previewBusy) { root.previewDocument.cancelText(); root.previewDocument.cancelImage(); root.previewDocument.cancelGeometry(); root.previewDocument.materialInspector.cancelPreparation() }
                    else if (root.gameLibrary.busy) root.gameLibrary.cancel();
                    else if (root.browserController) root.browserController.cancelLoading();
                }
                Accessible.name: L10n.text(qsTrId("ui.Main.cancel_current_load"))
            }
            UiToolButton {
                id: taskToggle
                objectName: "taskPanelToggle"
                Layout.rightMargin: 8
                implicitHeight: 26
                text: L10n.text(qsTrId("ui.Main.background_tasks"))
                implicitWidth: taskToggleContents.implicitWidth + 16
                contentItem: RowLayout {
                    id: taskToggleContents
                    spacing: 6
                    UiIcon { name: "tasks"; width: 16; height: 16; ink: taskToggle.checked ? Theme.accent : Theme.secondary }
                    Label { text: L10n.text(qsTrId("ui.Main.background_tasks")); font.pixelSize: 12; color: taskToggle.checked ? Theme.accent : Theme.secondary }
                    Label {
                        visible: root.transferTasks.running + root.transferTasks.waiting + root.transferTasks.paused > 0
                        text: L10n.text(root.transferTasks.running + root.transferTasks.waiting + root.transferTasks.paused)
                        font.pixelSize: 12
                        color: Theme.accent
                    }
                }
                checked: root.showTasks
                onClicked: root.setTasksVisible(!root.showTasks)
            }
        }
    }
    UpdateDialog {
        id: updateDialog
        parent: Overlay.overlay
        anchors.centerIn: parent
        controller: root.updates
        currentVersion: root.applicationVersion
        onInstallRequested: {
            root.updates.armInstall(true);
            root.close();
            root.updates.armInstall(false);
        }
    }

    AboutDialog {
        id: about
        anchors.centerIn: parent
        applicationVersion: root.applicationVersion
    }
    FolderDialog {
        id: libraryFile
        objectName: "gameFolderDialog"
        currentFolder: root.preferences.browseDirectory
        parentWindow: root.Window.window
        title: L10n.text(root.relocationId.length ? qsTrId("ui.Main.select_the_new_game_folder_location") : qsTrId("ui.Main.add_game_folder_2"))
        options: root.windowHost.offscreen ? FolderDialog.DontUseNativeDialog : 0
        onAccepted: {
            if (root.relocationId.length)
                root.gameLibrary.relocate(root.relocationId, selectedFolder);
            else
                root.gameLibrary.add(selectedFolder);
        }
    }
    ExportDialog {
        controller: root.catalogController ? root.catalogController.exporter : null
        offscreen: root.windowHost.offscreen
    }
    ReferenceDialog {
        controller: root.catalogController ? root.catalogController.references : null
    }
    ExportDialog {
        controller: root.mapCatalogController ? root.mapCatalogController.exporter : null
        offscreen: root.windowHost.offscreen
    }
    ReferenceDialog {
        controller: root.mapCatalogController ? root.mapCatalogController.references : null
    }
    UiDialog {
        id: settingsFailure
        objectName: "settingsFailure"
        anchors.centerIn: parent
        width: Math.min(560, root.width - 80)
        title: L10n.text(qsTrId("ui.Main.could_not_save_configuration"))
        modal: true
        standardButtons: Dialog.Ok
        ColumnLayout {
            width: parent.width
            Label {
                Layout.fillWidth: true
                text: L10n.text(root.catalogController && root.catalogController.exporter.savePending && L10n.text(root.catalogController.exporter.saveError).length ? root.catalogController.exporter.saveError : root.catalogController && root.catalogController.previewParameters.pending && L10n.text(root.catalogController.previewParameters.saveError).length ? root.catalogController.previewParameters.saveError : L10n.text(root.downloadPreferences.error).length ? root.downloadPreferences.error : L10n.text(root.viewportPreferences.error).length ? root.viewportPreferences.error : L10n.text(root.dockController.error).length ? root.dockController.error : root.preferences.error)
                wrapMode: Text.WrapAnywhere
            }
            UiButton {
                text: L10n.text(qsTrId("ui.DownloadSettingsPane.retry_saving"))
                visible: L10n.text(root.preferences.error).length > 0
                onClicked: {
                    if (root.preferences.retry())
                        settingsFailure.close();
                }
            }
        }
    }
    Repeater {
        model: root.windowHost.offscreen ? [] : [Qt.TopEdge, Qt.BottomEdge, Qt.LeftEdge, Qt.RightEdge]
        delegate: MouseArea {
            required property int modelData
            x: modelData === Qt.RightEdge ? root.width - 4 : 0
            y: modelData === Qt.BottomEdge ? root.height - 4 : 0
            width: modelData === Qt.LeftEdge || modelData === Qt.RightEdge ? 4 : root.width
            height: modelData === Qt.TopEdge || modelData === Qt.BottomEdge ? 4 : root.height
            z: 1000
            cursorShape: modelData === Qt.LeftEdge || modelData === Qt.RightEdge ? Qt.SizeHorCursor : Qt.SizeVerCursor
            onPressed: root.windowHost.resizeEdge(modelData)
        }
    }
}
