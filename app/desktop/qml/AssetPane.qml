import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Pane {
    id: root
    objectName: "assetBrowser"
    signal previewSettingsRequested()
    property var editor: null
    property var modelConfiguration: null
    required property var controller
    required property var viewportPreferences
    property var graphics: null
    readonly property bool connected: controller !== null && controller.available
    readonly property bool maps: controller !== null && controller.mapMode
    readonly property bool canExport: connected && (controller.checkedCount > 0 || controller.selected.assetId !== undefined) && !controller.exporter.busy
    property var filterTypeIds: []
    readonly property int filteredTypeCount: controller ? controller.filteredTypeCount : 0
    property int selectionAnchor: -1
    property string pendingPage: ""
    readonly property int rowHeight: 38
    padding: 12
    background: Rectangle { color: Theme.panel }

    function exportSelected() {
        if (canExport) {
            if (controller.checkedCount > 0) controller.exportChecked();
            else controller.exportSelection();
        }
    }
    function openSelected() {
        if (connected && controller.selected.assetId !== undefined && !controller.querying)
            controller.readConfiguredPreview(1024);
    }
    function choose(row, modifiers, context) {
        if (!connected || controller.querying || row < 0 || row >= assetList.count) return;
        controller.selectRows(row, selectionAnchor, modifiers, context);
        if (!(modifiers & Qt.ShiftModifier)) selectionAnchor = row;
        assetList.currentIndex = row;
        assetList.forceActiveFocus();
    }
    function showMenu(row, point) {
        if (row >= 0) choose(row, Qt.NoModifier, true);
        assetMenu.x = Math.max(0, Math.min(point.x, width - assetMenu.implicitWidth));
        assetMenu.y = point.y;
        assetMenu.open();
    }
    function applySearch() {
        pageDelay.stop(); pendingPage = "";
        if (connected) controller.search(searchField.text, filterTypeIds, "");
    }
    function updateCapacity() {
        if (connected && visible && (!controller.busy || root.maps) && !controller.querying)
            controller.setPageSize(Math.max(1, Math.floor(assetList.height / rowHeight)));
    }
    function jumpPage() {
        if (!connected || !pendingPage.length) return;
        if (!pageInput.acceptableInput) { pendingPage = ""; pageInput.text = String(controller.pageNumber); return }
        if (controller.querying && !controller.automaticQuery) { pageDelay.restart(); return }
        const requested = pendingPage;
        pendingPage = "";
        controller.jumpPage(requested);
    }
    function startAssetDrag(row, label, point) {
        if (!editor || controller.querying) return false;
        controller.select(row);
        const token = editor.beginAssetDrag();
        if (!token.length) return false;
        dragGhost.assetToken = token;
        dragGhost.label = label;
        dragGhost.x = point.x;
        dragGhost.y = point.y;
        dragGhost.dragging = true;
        return true;
    }
    function finishAssetDrag(cancelled) {
        if (!dragGhost.dragging) return;
        const token = dragGhost.assetToken;
        if (cancelled) dragGhost.Drag.cancel(); else dragGhost.Drag.drop();
        dragGhost.dragging = false;
        dragGhost.assetToken = "";
        if (editor) editor.endAssetDrag(token);
    }
    onVisibleChanged: if (visible) capacityDelay.restart()
    Timer { id: searchDelay; interval: 250; onTriggered: root.applySearch() }
    Timer { id: pageDelay; interval: 400; onTriggered: root.jumpPage() }
    Timer { id: capacityDelay; interval: 200; onTriggered: root.updateCapacity() }
    Item {
        id: dragGhost
        parent: Overlay.overlay
        property bool dragging: false
        property string assetToken: ""
        property string label: ""
        visible: dragging
        width: 180; height: 32
        Drag.active: dragging
        Drag.source: dragGhost
        Drag.keys: ["qcodex.native-asset"]
        Drag.supportedActions: Qt.CopyAction
        Drag.proposedAction: Qt.CopyAction
        Rectangle {
            x: 12; y: 12; width: 180; height: 32
            color: Theme.raised; border.color: Theme.accent
            Label { anchors.fill: parent; anchors.margins: 6; text: L10n.text(dragGhost.label); elide: Text.ElideRight; color: Theme.foreground }
        }
    }
    Shortcut { sequence: "Escape"; enabled: dragGhost.dragging; onActivated: root.finishAssetDrag(true) }
    Connections { target: root.editor; function onDragChanged() { if (root.editor && !root.editor.assetDragActive) root.finishAssetDrag(true) } }

    ColumnLayout {
        anchors.fill: parent
        spacing: 12
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Label { text: L10n.text(root.maps ? qsTrId("ui.AssetPane.map") : qsTrId("ui.AssetPane.asset")); font.pixelSize: 17; font.weight: Font.DemiBold; color: Theme.foreground }
            Label {
                text: L10n.text(!root.connected ? "" : controller.countExact ? L10n.format(root.maps ? "count.maps" : "count.assets", [], controller.matched) : L10n.format("count.loaded_assets", [], controller.loaded))
                font.pixelSize: 11; color: Theme.secondary
            }
            Item { Layout.fillWidth: true }
            Label { text: L10n.text(controller && controller.checkedCount > 0 ? L10n.format("count.selected_assets", [], controller.checkedCount) : ""); color: Theme.secondary; font.pixelSize: 11 }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            UiTextField {
                id: searchField
                objectName: "assetSearch"
                Layout.fillWidth: true
                implicitHeight: 36
                leftPadding: 32
                rightPadding: clearSearch.visible ? 30 : 10
                placeholderText: L10n.text(root.connected && !controller.searchReady ? qsTrId("ui.AssetPane.preparing_search") : root.maps ? qsTrId("ui.AssetPane.search_map_names") : qsTrId("ui.AssetPane.search_asset_names"))
                Accessible.name: L10n.text(root.maps ? qsTrId("ui.AssetPane.search_maps") : qsTrId("ui.AssetPane.search_assets"))
                enabled: root.connected && controller.searchReady
                onTextEdited: searchDelay.restart()
                onAccepted: { searchDelay.stop(); root.applySearch() }
                UiIcon { x: 9; anchors.verticalCenter: parent.verticalCenter; name: "search"; width: 16; height: 16 }
                UiToolButton {
                    id: clearSearch
                    anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                    width: 28; height: 28
                    iconName: "close"; text: L10n.text(qsTrId("ui.AssetPane.clear_search"))
                    visible: searchField.text.length > 0
                    onClicked: { searchField.clear(); searchDelay.stop(); root.applySearch(); searchField.forceActiveFocus() }
                }
            }
            UiButton {
                id: filterButton
                objectName: "openAssetFilters"
                text: L10n.text(L10n.format("ui.AssemblyPane.filter", [(root.filteredTypeCount ? " · " + root.filteredTypeCount : "")]))
                implicitHeight: 36
                rightPadding: 26
                visible: !root.maps
                enabled: root.connected
                checkable: true
                checked: filtersPopup.visible || root.filterTypeIds.length > 0
                onClicked: filtersPopup.visible ? filtersPopup.close() : filtersPopup.open()
                Accessible.name: L10n.text(qsTrId("ui.AssetPane.filter_asset_types"))
                UiIcon { anchors.right: parent.right; anchors.rightMargin: 7; anchors.verticalCenter: parent.verticalCenter; name: "down"; width: 12; height: 12 }
            }
        }
        Label {
            Layout.fillWidth: true
            visible: controller && L10n.text(controller.countError).length > 0
            text: controller ? L10n.text(controller.countError) : ""
            color: Theme.secondary
            wrapMode: Text.Wrap
            font.pixelSize: 12
        }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0
            RowLayout {
                Layout.fillWidth: true
                Layout.preferredHeight: 28
                spacing: 8
                UiCheckBox {
                    implicitWidth: 26
                    enabled: root.connected && assetList.count > 0 && !controller.querying
                    checked: controller && controller.pageChecked
                    Accessible.name: L10n.text(qsTrId("ui.AssetPane.select_all_assets_on_this_page"))
                    onClicked: {
                        if (checked) controller.checkPage();
                        else {
                            for (let row = 0; row < assetList.count; ++row) controller.setChecked(row, false);
                            if (controller.checkedCount === 0) controller.clearChecks();
                        }
                    }
                }
                Label { text: L10n.text(qsTrId("ui.AssemblyPane.name")); font.pixelSize: 11; color: Theme.secondary; Layout.fillWidth: true }
                Label { text: L10n.text(qsTrId("ui.AssemblyPane.type")); visible: !root.maps; Layout.preferredWidth: 64; font.pixelSize: 11; color: Theme.secondary }
            }
            Rectangle { Layout.fillWidth: true; height: 1; color: Theme.border }
            ListView {
                id: assetList
                objectName: "assetList"
                Layout.fillWidth: true
                Layout.fillHeight: true
                model: controller ? controller.assets : null
                clip: true
                currentIndex: -1
                activeFocusOnTab: true
                keyNavigationEnabled: false
                Accessible.name: L10n.text(root.maps ? qsTrId("ui.AssetPane.map_list") : qsTrId("ui.AssetPane.asset_list"))
                ScrollBar.vertical: ScrollBar {}
                onHeightChanged: capacityDelay.restart()
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) { root.openSelected(); event.accepted = true }
                    else if (event.key === Qt.Key_Menu || event.key === Qt.Key_F10 && (event.modifiers & Qt.ShiftModifier)) {
                        const item = itemAtIndex(currentIndex);
                        root.showMenu(currentIndex, item ? item.mapToItem(root, 32, item.height) : mapToItem(root, 16, 16));
                        event.accepted = true;
                    } else if ([Qt.Key_Up, Qt.Key_Down, Qt.Key_Home, Qt.Key_End].includes(event.key) && count > 0) {
                        const row = event.key === Qt.Key_Home ? 0 : event.key === Qt.Key_End ? count - 1 : Math.max(0, Math.min(count - 1, currentIndex + (event.key === Qt.Key_Down ? 1 : -1)));
                        root.choose(row, event.modifiers, false);
                        positionViewAtIndex(row, ListView.Contain);
                        event.accepted = true;
                    }
                }
                delegate: ItemDelegate {
                    id: assetRow
                    required property int index
                    required property string assetName
                    required property string chineseName
                    required property string englishName
                    required property var chineseNameError
                    required property var englishNameError
                    readonly property string nameError: L10n.text(L10n.effectiveLanguage.startsWith("zh") ? chineseNameError : englishNameError)
                    readonly property string displayName: L10n.assetName({assetName: assetName, internalName: internalName, chineseName: chineseName, englishName: englishName})
                    required property string internalName
                    required property var typeName
                    required property bool assetChecked
                    objectName: "assetRow" + index
                    width: assetList.width
                    height: root.rowHeight
                    padding: 0
                    highlighted: assetChecked || assetList.currentIndex === index && controller && controller.checkedCount === 0 && controller.selectedRow === index
                    Accessible.name: displayName + "，" + L10n.text(typeName)
                    background: Rectangle { color: assetRow.highlighted ? Theme.selection : rowMouse.containsMouse ? Theme.hover : Theme.panel }
                    contentItem: RowLayout {
                        spacing: 8
                        UiCheckBox {
                            implicitWidth: 26
                            checked: assetRow.assetChecked
                            enabled: root.connected && !controller.querying
                            Accessible.name: L10n.text(L10n.format("ui.AssetPane.select", [assetRow.assetName]))
                            onClicked: root.choose(assetRow.index, Qt.ControlModifier, false)
                        }
                        Item {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            RowLayout {
                                anchors.fill: parent
                                spacing: 7
                                UiIcon { name: "model"; width: 15; height: 15; visible: !root.maps }
                                Label { text: assetRow.displayName; textFormat: Text.PlainText; elide: Text.ElideRight; Layout.fillWidth: true; font.pixelSize: 13; color: Theme.foreground }
                                Label { text: L10n.text(assetRow.typeName); visible: !root.maps; Layout.preferredWidth: 72; font.pixelSize: 11; elide: Text.ElideRight; color: Theme.secondary }
                            }
                            MouseArea {
                                id: rowMouse
                                anchors.fill: parent
                                acceptedButtons: Qt.LeftButton | Qt.RightButton
                                hoverEnabled: true
                                preventStealing: true
                                property point start
                                property bool attempted: false
                                property bool draggingAsset: false
                                onPressed: mouse => {
                                    start = Qt.point(mouse.x, mouse.y); attempted = false; draggingAsset = false;
                                    root.choose(assetRow.index, mouse.modifiers, mouse.button === Qt.RightButton);
                                }
                                onClicked: mouse => { if (mouse.button === Qt.RightButton) root.showMenu(assetRow.index, mapToItem(root, mouse.x, mouse.y)) }
                                onDoubleClicked: mouse => { if (mouse.button === Qt.LeftButton) root.openSelected() }
                                onPositionChanged: mouse => {
                                    if (!pressed || !(pressedButtons & Qt.LeftButton)) return;
                                    const point = mapToItem(Overlay.overlay, mouse.x, mouse.y);
                                    if (!attempted && Math.abs(mouse.x - start.x) + Math.abs(mouse.y - start.y) > 8) { attempted = true; draggingAsset = root.startAssetDrag(assetRow.index, assetRow.assetName, point) }
                                    if (draggingAsset) { dragGhost.x = point.x; dragGhost.y = point.y }
                                }
                                onReleased: { if (draggingAsset) root.finishAssetDrag(false); draggingAsset = false }
                                onCanceled: { if (draggingAsset) root.finishAssetDrag(true); draggingAsset = false }
                            }
                            ToolTip.visible: rowMouse.containsMouse && assetRow.assetName.length > 0
                            ToolTip.text: assetRow.displayName + (assetRow.internalName.length > 0 && assetRow.internalName !== assetRow.displayName ? "\n" + assetRow.internalName : "") + (assetRow.nameError.length > 0 ? "\n" + assetRow.nameError : "")
                            ToolTip.delay: 700
                        }
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    z: -1
                    acceptedButtons: Qt.RightButton
                    onClicked: mouse => root.showMenu(-1, mapToItem(root, mouse.x, mouse.y))
                }
                ColumnLayout {
                    anchors.centerIn: parent
                    width: Math.max(0, parent.width - 24)
                    visible: assetList.count === 0
                    spacing: 12
                    Label {
                        objectName: "assetEmptyState"
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        color: Theme.secondary
                        text: L10n.text(!root.connected ? qsTrId("ui.AssetPane.select_an_asset_source_to_browse_assets") : controller.querying || controller.busy ? qsTrId("ui.AssetPane.loading_assets") : controller.loadState === "failed" ? qsTrId("ui.AssetPane.could_not_load_assets_try_again") : controller.loadState === "cancelled" ? qsTrId("ui.AssetPane.loading_cancelled") : controller.loadState === "unbuilt" ? qsTrId("ui.AssetPane.the_asset_list_has_not_been_built_yet") : root.maps ? qsTrId("ui.AssetPane.no_matching_maps") : qsTrId("ui.AssetPane.no_matching_assets"))
                    }
                    UiButton {
                        objectName: "retryCatalogLoad"
                        text: L10n.text(qsTrId("ui.AssemblyPane.reload"))
                        Layout.alignment: Qt.AlignHCenter
                        visible: root.connected && !controller.busy && !controller.querying && ["failed", "cancelled", "unbuilt", "empty"].includes(controller.loadState)
                        onClicked: controller.refreshAll()
                    }
                }
            }
        }
        Rectangle { Layout.fillWidth: true; height: 1; color: Theme.border }
        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 32
            spacing: 4
            UiToolButton { objectName: "assetPreviousPage"; text: L10n.text(qsTrId("ui.AssemblyPane.previous_page")); iconName: "left"; implicitWidth: 28; implicitHeight: 28; enabled: root.connected && controller.hasPrevious && (!controller.querying || controller.automaticQuery); onClicked: { pageDelay.stop(); root.pendingPage = ""; controller.previousPage() } }
            Label { text: L10n.text(qsTrId("ui.AssetPane.page")); color: Theme.secondary; font.pixelSize: 12 }
            UiTextField {
                id: pageInput
                objectName: "assetPageNumber"
                Layout.preferredWidth: 38
                implicitHeight: 28
                leftPadding: 3; rightPadding: 3
                horizontalAlignment: TextInput.AlignHCenter
                inputMethodHints: Qt.ImhDigitsOnly
                text: L10n.text("1")
                enabled: root.connected && (!controller.querying || controller.automaticQuery)
                validator: IntValidator { bottom: 1; top: root.controller && root.controller.countExact ? Math.min(2147483647, root.controller.totalPages) : 2147483647 }
                Accessible.name: L10n.text(qsTrId("ui.AssetPane.page_number_enter_a_value_to_jump_automatically"))
                onTextEdited: { root.pendingPage = text; pageDelay.restart() }
                onAccepted: { pageDelay.stop(); root.jumpPage() }
                onEditingFinished: { pageDelay.stop(); root.jumpPage() }
            }
            Label { text: L10n.text("/"); color: Theme.secondary; font.pixelSize: 12 }
            Label {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: L10n.text(controller && controller.countExact ? String(controller.totalPages) : controller && controller.counting ? qsTrId("ui.AssetPane.counting") : qsTrId("ui.AssetPane.count_incomplete"))
                color: Theme.secondary; font.pixelSize: 12
                elide: Text.ElideRight
                Accessible.name: text
                ToolTip.visible: hovered
                ToolTip.text: text
            }
            UiToolButton {
                visible: controller && controller.counting
                text: L10n.text(qsTrId("ui.AssetPane.cancel_count"))
                iconName: "close"
                implicitWidth: 28; implicitHeight: 28
                onClicked: controller.cancelCount()
            }
            UiToolButton {
                visible: controller && !controller.countExact && !controller.counting
                text: L10n.text(qsTrId("ui.AssetPane.retry_count"))
                iconName: "refresh"
                implicitWidth: 28; implicitHeight: 28
                onClicked: controller.retryCount()
                Accessible.name: text
                ToolTip.visible: hovered
                ToolTip.text: controller ? L10n.text(controller.countError) : ""
            }
            UiToolButton { objectName: "assetNextPage"; text: L10n.text(qsTrId("ui.AssemblyPane.next_page")); iconName: "right"; implicitWidth: 28; implicitHeight: 28; enabled: root.connected && controller.hasMore && (!controller.querying || controller.automaticQuery); onClicked: { pageDelay.stop(); root.pendingPage = ""; controller.nextPage() } }
            Item { Layout.fillWidth: true }
        }
    }
    Popup {
        id: filtersPopup
        objectName: "assetFilters"
        parent: filterButton
        x: filterButton.width - width
        y: filterButton.height + 6
        width: Math.min(260, root.width - 16)
        padding: 8
        modal: false; dim: false; focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
        onOpened: typeSearch.forceActiveFocus()
        onClosed: typeSearch.clear()
        background: Rectangle { color: Theme.raised; border.color: Theme.border; radius: 7 }
        contentItem: ColumnLayout {
            spacing: 6
            UiTextField {
                id: typeSearch
                objectName: "assetTypeSearch"
                Layout.fillWidth: true
                placeholderText: L10n.text(qsTrId("ui.AssetPane.search_types"))
                Accessible.name: placeholderText
                selectByMouse: true
                onTextChanged: typeChoices.positionViewAtBeginning()
            }
            ListView {
                id: typeChoices
                objectName: "assetTypeChoices"
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(280, count * 34)
                visible: count > 0
                clip: true
                model: {
                    if (!root.controller) return [];
                    const query = typeSearch.text.trim().toLowerCase();
                    const rows = [];
                    for (const type of root.controller.types) {
                        const name = L10n.text(type.name);
                        if (name.toLowerCase().includes(query) ||
                            type.keywords.some(keyword => keyword.toLowerCase().includes(query))) {
                            rows.push({ type: type, name: name });
                        }
                    }
                    return rows.sort((left, right) => left.type.priority - right.type.priority ||
                        left.name.localeCompare(right.name) || left.type.id.localeCompare(right.type.id));
                }
                ScrollBar.vertical: ScrollBar {}
                delegate: ItemDelegate {
                    id: typeRow
                    required property var modelData
                    required property int index
                    readonly property var type: modelData.type
                    readonly property bool chosen: type.ids.some(id => root.filterTypeIds.includes(id))
                    objectName: "assetTypeChoice" + index
                    width: typeChoices.width
                    height: 34
                    padding: 0
                    function chooseType(checked) {
                        const ids = root.filterTypeIds.filter(id => !type.ids.includes(id));
                        if (checked) for (const id of type.ids) ids.push(id);
                        root.filterTypeIds = ids;
                        root.applySearch();
                    }
                    onClicked: chooseType(!chosen)
                    background: Rectangle { color: typeRow.hovered ? Theme.hover : "transparent"; radius: 4 }
                    contentItem: RowLayout {
                        spacing: 7
                        UiCheckBox { implicitWidth: 26; checked: typeRow.chosen; Accessible.name: typeRow.modelData.name; onClicked: typeRow.chooseType(checked) }
                        Label { text: typeRow.modelData.name; Layout.fillWidth: true; elide: Text.ElideRight; color: Theme.foreground; font.pixelSize: 13 }
                        Label { text: L10n.text(typeRow.type.count); color: Theme.secondary; font.pixelSize: 11; Layout.rightMargin: 7 }
                    }
                }
            }
            Label {
                visible: typeChoices.count === 0
                Layout.fillWidth: true
                text: L10n.text(root.connected && controller.querying && controller.types.length === 0
                    ? qsTrId("ui.AssetPane.loading_assets") : qsTrId("ui.AssetPane.no_matching_types"))
                color: Theme.secondary
                wrapMode: Text.Wrap
            }
            UiButton { text: L10n.text(qsTrId("ui.AssetPane.clear_filters")); flat: true; Layout.fillWidth: true; enabled: root.filterTypeIds.length > 0; onClicked: { root.filterTypeIds = []; root.applySearch() } }
        }
    }
    UiMenu {
        id: assetMenu
        objectName: "assetContextMenu"
        parent: root
        Action { text: L10n.text(qsTrId("ui.AssemblyPane.open")); enabled: root.connected && controller.selected.assetId !== undefined && !controller.querying; onTriggered: root.openSelected() }
        Action { text: L10n.text(qsTrId("ui.ModelConfiguration.create")); enabled: root.modelConfiguration && controller.selected.modelAvailable === true && !root.modelConfiguration.busy; onTriggered: root.modelConfiguration.addSelected(controller, true) }
        UiMenuItem { objectName: "addAssetToModelConfiguration"; text: L10n.text(qsTrId("ui.ModelConfiguration.add_current")); enabled: root.modelConfiguration && controller.selected.modelAvailable === true && !root.modelConfiguration.busy; onTriggered: root.modelConfiguration.addSelected(controller, false) }
        Action { text: L10n.text(controller && controller.checkedCount > 1 ? L10n.format("ui.AssetPane.export_selected", [controller.checkedCount]) : qsTrId("ui.AssetPane.export_selected_2")); enabled: root.canExport; onTriggered: root.exportSelected() }
        UiMenuItem {
            objectName: "addXAnimToSequence"
            text: L10n.text(qsTrId("ui.AnimationPanel.add_to_sequence"))
            enabled: root.editor && root.connected && root.controller.selected.animationAvailable === true && root.controller.checkedCount <= 1
            onTriggered: root.editor.addSelectedToSequence()
        }
        MenuSeparator {}
        Action { text: L10n.text(qsTrId("ui.AssetPane.select_page")); enabled: root.connected && !controller.querying && assetList.count > 0; onTriggered: controller.checkPage() }
        Action { text: L10n.text(qsTrId("ui.AssetPane.clear_selection")); enabled: root.connected && controller.checkedCount > 0; onTriggered: controller.clearChecks() }
        Action { text: L10n.text(qsTrId("ui.AssemblyPane.refresh_list")); enabled: root.connected && !controller.busy; onTriggered: controller.refreshAll() }
    }
    Connections {
        target: root.controller
        ignoreUnknownSignals: true
        function onFiltersChanged() { searchDelay.stop(); pageDelay.stop(); root.pendingPage = ""; searchField.text = controller.searchText; root.filterTypeIds = controller.filteredTypes; root.selectionAnchor = -1 }
        function onSourceContextChanged() { searchDelay.stop(); pageDelay.stop(); root.pendingPage = ""; pageInput.text = "1"; searchField.text = ""; root.filterTypeIds = []; root.selectionAnchor = -1; capacityDelay.restart() }
        function onPageChanged() {
            if (root.pendingPage.length) pageDelay.restart();
            else { pageDelay.stop(); pageInput.text = String(controller.pageNumber) }
            assetList.currentIndex = controller.selectedRow; root.selectionAnchor = -1;
            if (controller.selectedRow >= 0) assetList.positionViewAtIndex(controller.selectedRow, ListView.Contain); else assetList.positionViewAtBeginning();
        }
        function onChanged() { if (root.connected && root.visible && (!controller.busy || root.maps) && !controller.querying && !capacityDelay.running && controller.pageSize !== Math.max(1, Math.floor(assetList.height / root.rowHeight))) capacityDelay.start() }
    }
}
