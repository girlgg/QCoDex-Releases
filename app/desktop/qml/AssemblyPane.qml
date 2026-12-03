import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Pane {
    id: root
    objectName: "assemblyBrowser"
    required property var characters
    required property var weapons
    required property var catalog
    property var sequenceEditor: null
    property var modelConfiguration: null
    signal projectRequested()
    property var expanded: ({})
    property string selectedId: ""
    // 条目、标题与实际通知身份一起冻结，选择或名称刷新不改写在途提示。
    property var characterRequest: ({})
    property var weaponRequest: ({})
    property var typeFilter: []
    readonly property bool busy: (catalog && catalog.querying) || (characters && characters.busy) || (weapons && weapons.busy)
    readonly property var rows: buildRows()
    readonly property var selected: rows.find(row => row.id === selectedId) || ({})
    padding: 12
    background: Rectangle { color: Theme.panel }
    function refresh() { if (catalog) catalog.retryDisplayNames() }
    function applySearch() { if (catalog) catalog.searchAssembly(search.text, !typeFilter.length || typeFilter.includes("character"), !typeFilter.length || typeFilter.includes("weapon")) }
    Timer { id: searchDelay; interval: 200; onTriggered: root.applySearch() }
    function isLoading(row) {
        const controller = row.kind === "characterRoot" ? characters : weapons;
        const request = row.kind === "characterRoot" ? characterRequest : weaponRequest;
        return !!controller && controller.busy && request.assetId === row.id && request.noticeId === controller.loadingProgress.id;
    }
    function toggle(row) {
        if (!expanded[row.id] && ((row.kind === "characterRoot" && characters && characters.busy) || ((row.kind === "weaponRoot" || row.kind === "weapon" && row.available) && weapons && weapons.busy))) return;
        const next = Object.assign({}, expanded);
        next[row.id] = !expanded[row.id];
        expanded = next;
        if (next[row.id] && row.kind === "characterRoot" && characters && !characters.busy) {
            characters.loadAsset(catalog.assemblyReference(row.id));
            characterRequest = {assetId: row.id, noticeId: characters.loadingProgress.id, subject: L10n.text(row.title)};
        }
        if (next[row.id] && row.kind === "weaponRoot" && weapons && !weapons.busy) {
            weapons.loadAsset(catalog.assemblyReference(row.id));
            weaponRequest = {assetId: row.id, noticeId: weapons.loadingProgress.id, subject: L10n.text(row.title)};
        }
        if (next[row.id] && row.kind === "weapon" && row.available && weapons && !weapons.busy) {
            weapons.selectAppearance(row.appearance, L10n.effectiveLanguage);
            if (!weapons.optionsReady) {
                weapons.loadOptions();
                weaponRequest = {assetId: row.id, noticeId: weapons.loadingProgress.id, subject: L10n.text(row.title)};
            }
        }
    }
    function buildRows() {
        const result = [], query = search.text.trim().toLowerCase();
        function append(row, children) {
            row.children = children || [];
            row.expandable = !row.leaf && (row.depth === 0 || row.children.length > 0 || row.kind === "weapon" && row.available);
            row.ownMatch = L10n.text(row.searchText || row.title).toLowerCase().includes(query);
            row.matches = row.ownMatch || row.children.some(child => child.matches);
            return row;
        }
        const roots = [];
        for (const entry of catalog ? catalog.rootRows : []) {
            const isCharacter = entry.kind === "characterRoot";
            const character = isCharacter && characters ? characters.characters.find(row => row.id === entry.id && row.revision === entry.revision && row.generation === entry.generation) : null;
            const weapon = !isCharacter && weapons ? weapons.weapons.find(row => row.id === entry.id && row.revision === entry.revision && row.generation === entry.generation) : null;
            const children = [], loaded = isCharacter ? character : weapon;
            if (character) for (const skin of character.skins) {
                const id = entry.id + "/" + skin.id, parts = [];
                parts.push(append({id: id + "/standard", title: L10n.text(qsTrId("ui.AssemblyPane.full_character")), type: qsTrId("ui.AssemblyPane.model"), depth: 2, kind: "character", skin: skin.id, frontend: false, available: skin.standard, leaf: true}));
                if (skin.frontendConfigured) parts.push(append({id: id + "/frontend", title: qsTrId("ui.AssemblyPane.frontend"), type: qsTrId("ui.AssemblyPane.full_character"), depth: 2, kind: "character", skin: skin.id, frontend: true, available: skin.frontend, leaf: true}));
                for (const part of skin.parts) if (!part.paired) {
                    parts.push(append({id: id + "/part/" + part.slot, title: L10n.text(part.title), searchText: [part.title, part.name, part.reference].join(" "), description: [part.name, part.diagnostic].filter(Boolean).join("\n"), type: part.available ? qsTrId("ui.AssemblyPane.model") : part.status, depth: 2, kind: "part", skin: skin.id, asset: part.asset, available: part.available, leaf: true}));
                }
                children.push(append({id: id, title: L10n.assetName(skin), searchText: [skin.title, skin.chineseName, skin.englishName, skin.internalName].join(" "), type: qsTrId("ui.AssemblyPane.skin"), depth: 1, kind: "group", available: false}, parts));
            }
            if (weapon) for (const appearance of weapon.appearances) {
                const id = entry.id + "/" + appearance.id;
                const parts = appearance.parts.map((part, i) => append({id: id + "/part/" + i, title: L10n.text(part.title), type: qsTrId("ui.AssemblyPane.part"), depth: 2, kind: "weapon", appearance: appearance.id, available: appearance.available && part.available, leaf: true}));
                if (weapons.selectedIdentity === appearance.id && weapons.optionsReady) for (const slot of weapons.attachmentSlots) {
                    const options = slot.options.map(option => append({id: id + "/slot/" + slot.id + "/" + option.id, title: L10n.text(option.title), type: option.id === slot.selected ? qsTrId("ui.AssemblyPane.selected") : qsTrId("ui.AssemblyPane.attachment"), depth: 3, kind: "option", appearance: appearance.id, slot: slot.id, option: option.id, available: slot.available && option.available}));
                    parts.push(append({id: id + "/slot/" + slot.id, title: L10n.text(slot.title), type: qsTrId("ui.AssemblyPane.attachment"), depth: 2, kind: "group", available: false}, options));
                }
                children.push(append({id: id, title: L10n.assetName(appearance), type: qsTrId("ui.AssemblyPane.composition"), depth: 1, kind: "weapon", appearance: appearance.id, available: appearance.available}, parts));
            }
            if (!loaded && expanded[entry.id] && !isLoading(entry)) {
                const controller = isCharacter ? characters : weapons;
                const request = isCharacter ? characterRequest : weaponRequest;
                const progress = controller ? controller.loadingProgress : ({});
                const current = request.assetId === entry.id && request.noticeId === progress.id;
                const message = current && progress.cancelled ? progress.status : current && L10n.text(controller.error).length ? controller.error : qsTrId("ui.AssemblyPane.this_asset_has_no_available_assembly_relationships");
                children.push(append({id: entry.id + "/pending", title: L10n.text(message), type: "", depth: 1, kind: "group", available: false, leaf: true}));
            }
            roots.push(append({id: entry.id, title: L10n.assetName(entry), searchText: [entry.title, entry.chineseName, entry.englishName, entry.internalName].join(" "), source: entry.source, type: isCharacter ? qsTrId("ui.AssemblyPane.character") : qsTrId("ui.AssemblyPane.weapon"), depth: 0, kind: entry.kind, available: false}, children));
        }
        function visit(row, showAll) {
            // The catalog already applied the root query; loaded descendants
            // remain available when the root matched its retained names.
            result.push(row);
            if (expanded[row.id] || query) for (const child of row.children) visit(child, showAll || row.ownMatch);
        }
        for (const row of roots) visit(row, false);
        return result;
    }
    function open(row) {
        if (!row.available) { if (row.expandable) toggle(row); return }
        if (row.kind === "character" || row.kind === "part") {
            if (!characters || characters.busy) return;
            if (row.kind === "part") characters.previewPart(row.asset, 0, row.skin);
            else characters.previewCharacter(row.skin, row.frontend, 0, L10n.effectiveLanguage);
        } else if (row.kind === "weapon" || row.kind === "option") {
            if (!weapons || weapons.busy) return;
            if (row.kind === "option" && weapons.selectedIdentity !== row.appearance) return;
            weapons.selectAppearance(row.appearance, L10n.effectiveLanguage);
            if (row.kind === "option") weapons.selectOption(row.slot, row.option);
            weapons.previewWeapon(row.kind === "option");
        }
    }
    function add(row) {
        let added = false;
        if (row.kind === "character" && !characters.busy) added = characters.addToSequence(row.skin, row.frontend, 0, false, L10n.effectiveLanguage);
        else if ((row.kind === "weapon" || row.kind === "option") && !weapons.busy) {
            weapons.selectAppearance(row.appearance, L10n.effectiveLanguage);
            if (row.kind === "option") weapons.selectOption(row.slot, row.option);
            added = weapons.addToSequence(row.kind === "option");
        }
        if (added) projectRequested();
    }
    function configure(row, replace) {
        if (row.kind === "character" && !characters.busy) characters.configureCharacter(row.skin, row.frontend, 0, L10n.effectiveLanguage, replace)
        else if ((row.kind === "weapon" || row.kind === "option") && !weapons.busy) {
            weapons.selectAppearance(row.appearance, L10n.effectiveLanguage)
            if (row.kind === "option") weapons.selectOption(row.slot, row.option)
            weapons.configureWeapon(row.kind === "option", replace)
        }
    }
    function showMenu(row, point) {
        selectedId = row.id;
        contextMenu.x = Math.max(0, Math.min(point.x, width - contextMenu.implicitWidth));
        contextMenu.y = point.y;
        contextMenu.open();
    }
    onTypeFilterChanged: applySearch()
    property string scrollAnchor: ""
    property real scrollOffset: 0
    property real previousContentY: 0
    function rememberScroll() {
        previousContentY = list.contentY;
        const index = list.indexAt(1, list.contentY + 1), item = list.itemAtIndex(index);
        scrollAnchor = visibleRows.idAt(index); scrollOffset = item ? item.y - list.contentY : 0;
    }
    function restoreScroll() {
        list.currentIndex = visibleRows.indexOf(root.selectedId);
        list.forceLayout();
        let id = scrollAnchor, index = visibleRows.indexOf(id);
        while (index < 0 && id.includes("/")) { id = id.substring(0, id.lastIndexOf("/")); index = visibleRows.indexOf(id) }
        if (index >= 0) {
            let item = list.itemAtIndex(index);
            if (!item) { list.positionViewAtIndex(index, ListView.Beginning); list.forceLayout(); item = list.itemAtIndex(index) }
            if (item) list.contentY = Math.max(list.originY, Math.min(item.y - scrollOffset, Math.max(list.originY, list.contentHeight - list.height)));
        } else if (scrollAnchor.length) list.positionViewAtBeginning();
        else list.contentY = Math.max(list.originY, Math.min(previousContentY, Math.max(list.originY, list.contentHeight - list.height)));
    }
    AssemblyRows { id: visibleRows; rows: root.rows; onUpdating: root.rememberScroll(); onUpdated: Qt.callLater(root.restoreScroll) }
    Connections { target: root.catalog; function onInstallationChanged() { root.expanded = ({}); root.selectedId = ""; root.characterRequest = ({}); root.weaponRequest = ({}) } }
    ColumnLayout {
        anchors.fill: parent
        spacing: 12
        RowLayout {
            Layout.fillWidth: true
            Label { text: L10n.text(qsTrId("ui.AssemblyPane.assembly")); font.pixelSize: 17; font.weight: Font.DemiBold; color: Theme.foreground }
            Label { text: L10n.text(L10n.format("ui.AssemblyPane.items", [(root.catalog ? root.catalog.matched : 0)])); font.pixelSize: 11; color: Theme.secondary }
            Item { Layout.fillWidth: true }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            UiTextField { id: search; objectName: "assemblySearch"; Layout.fillWidth: true; implicitHeight: 36; placeholderText: L10n.text(qsTrId("ui.AssemblyPane.search_characters_weapons_or_attachments")); onTextChanged: searchDelay.restart(); Accessible.name: L10n.text(qsTrId("ui.AssemblyPane.search_assemblies")) }
            UiButton {
                id: filterButton
                objectName: "openAssemblyFilters"
                text: L10n.text(L10n.format("ui.AssemblyPane.filter", [(root.typeFilter.length ? " · " + root.typeFilter.length : "")]))
                implicitHeight: 36; rightPadding: 26
                onClicked: filters.visible ? filters.close() : filters.open()
                UiIcon { anchors.right: parent.right; anchors.rightMargin: 7; anchors.verticalCenter: parent.verticalCenter; name: "down"; width: 12; height: 12 }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Label { text: L10n.text(qsTrId("ui.AssemblyPane.name")); Layout.fillWidth: true; font.pixelSize: 11; color: Theme.secondary }
            Label { text: L10n.text(qsTrId("ui.AssemblyPane.type")); Layout.preferredWidth: 60; font.pixelSize: 11; color: Theme.secondary }
        }
        Rectangle { Layout.fillWidth: true; height: 1; color: Theme.border }
        ListView {
            id: list
            objectName: "assemblyList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            model: visibleRows
            clip: true
            spacing: 0
            activeFocusOnTab: true
            keyNavigationEnabled: false
            Accessible.name: L10n.text(qsTrId("ui.AssemblyPane.assembly_asset_list"))
            ScrollBar.vertical: ScrollBar {}
            Keys.onPressed: event => {
                if ([Qt.Key_Up, Qt.Key_Down, Qt.Key_Home, Qt.Key_End].includes(event.key) && root.rows.length > 0) {
                    currentIndex = event.key === Qt.Key_Home ? 0 : event.key === Qt.Key_End ? root.rows.length - 1 : Math.max(0, Math.min(root.rows.length - 1, currentIndex + (event.key === Qt.Key_Down ? 1 : -1)));
                    root.selectedId = root.rows[currentIndex].id;
                    positionViewAtIndex(currentIndex, ListView.Contain);
                    event.accepted = true;
                    return;
                }
                const row = root.rows[currentIndex];
                if (!row) return;
                if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) { root.open(row); event.accepted = true }
                else if (event.key === Qt.Key_Right && row.expandable && !root.expanded[row.id] || event.key === Qt.Key_Left && root.expanded[row.id]) { root.toggle(row); event.accepted = true }
                else if (event.key === Qt.Key_Menu || event.key === Qt.Key_F10 && (event.modifiers & Qt.ShiftModifier)) { const item = itemAtIndex(currentIndex); root.showMenu(row, item ? item.mapToItem(root, 24, item.height) : mapToItem(root, 12, 12)); event.accepted = true }
            }
            delegate: ItemDelegate {
                id: rowItem
                required property var modelData
                required property int index
                readonly property bool loading: root.isLoading(modelData)
                width: list.width; height: modelData.depth === 0 ? 52 : 38
                padding: 0
                highlighted: root.selectedId === modelData.id
                Accessible.name: L10n.text(modelData.title + "，" + modelData.type + (!modelData.available && modelData.depth > 0 && modelData.kind !== "group" ? qsTrId("ui.AssemblyPane.preview_unavailable") : ""))
                ToolTip.visible: rowMouse.containsMouse && !!modelData.description
                ToolTip.text: L10n.text(modelData.description || "")
                background: Rectangle { color: rowItem.highlighted ? Theme.selection : rowMouse.containsMouse ? Theme.hover : Theme.panel }
                contentItem: RowLayout {
                    spacing: 6
                    Item { Layout.preferredWidth: rowItem.modelData.depth * 12 }
                    UiToolButton {
                        id: expandButton
                        objectName: "assemblyExpand-" + rowItem.modelData.id
                        implicitWidth: 20; implicitHeight: 28
                        iconName: root.expanded[rowItem.modelData.id] || search.text.length ? "down" : "right"
                        opacity: rowItem.modelData.expandable && !rowItem.modelData.leaf ? 1 : 0
                        enabled: rowItem.modelData.expandable && !rowItem.modelData.leaf
                        text: rowItem.loading ? L10n.text(rowItem.modelData.title) + " · " + L10n.text(qsTrId("ui.AssemblyPane.reading_relationships")) : L10n.text(L10n.format("ui.AssemblyPane.expand_or_collapse", [rowItem.modelData.title]))
                        contentItem: Item {
                            implicitWidth: 18; implicitHeight: 18
                            UiIcon { anchors.centerIn: parent; name: expandButton.iconName; width: 18; height: 18; visible: !rowItem.loading }
                            LoadingSpinner { objectName: "assemblyLoading-" + rowItem.modelData.id; anchors.centerIn: parent; width: 18; height: 18; visible: rowItem.loading; running: visible }
                        }
                        onClicked: root.toggle(rowItem.modelData)
                    }
                    Item {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        RowLayout {
                            anchors.fill: parent
                            spacing: 7
                            UiIcon { name: rowItem.modelData.kind === "characterRoot" ? "person" : rowItem.modelData.kind === "weaponRoot" ? "weapon" : "model"; width: 15; height: 15 }
                            ColumnLayout { Layout.fillWidth: true; spacing: 1
                                Label { text: L10n.text(rowItem.modelData.title); textFormat: Text.PlainText; elide: Text.ElideRight; color: rowItem.modelData.available || rowItem.modelData.depth === 0 || rowItem.modelData.kind === "group" ? Theme.foreground : Theme.secondary; Layout.fillWidth: true; font.pixelSize: 13 }
                                Label { visible: rowItem.modelData.depth === 0; text: L10n.text(rowItem.modelData.source || ""); textFormat: Text.PlainText; elide: Text.ElideMiddle; color: Theme.secondary; Layout.fillWidth: true; font.pixelSize: 10 }
                            }
                            Label { text: L10n.text(rowItem.modelData.type); Layout.preferredWidth: 60; color: Theme.secondary; font.pixelSize: 11 }
                        }
                        MouseArea {
                            id: rowMouse
                            anchors.fill: parent
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            hoverEnabled: true
                            onClicked: mouse => {
                                root.selectedId = rowItem.modelData.id; list.currentIndex = rowItem.index; list.forceActiveFocus();
                                if (mouse.button === Qt.RightButton) root.showMenu(rowItem.modelData, mapToItem(root, mouse.x, mouse.y));
                                else if (rowItem.modelData.kind === "group") root.toggle(rowItem.modelData);
                            }
                            onDoubleClicked: mouse => { if (mouse.button === Qt.LeftButton && rowItem.modelData.kind !== "group") root.open(rowItem.modelData) }
                        }
                    }
                }
            }
            ColumnLayout {
                anchors.centerIn: parent
                width: Math.max(0, parent.width - 24)
                visible: list.count === 0 && !root.busy
                Label { text: L10n.text(root.busy ? qsTrId("ui.AssemblyPane.loading_assemblies") : !root.catalog || !root.catalog.available ? qsTrId("ui.AssemblyPane.select_an_asset_source_to_browse_assemblies") : (root.characters && L10n.text(root.characters.error).length || root.weapons && L10n.text(root.weapons.error).length) ? qsTrId("ui.AssemblyPane.could_not_load_assemblies_try_again") : qsTrId("ui.AssemblyPane.no_matching_assemblies")); Layout.fillWidth: true; wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter; color: Theme.secondary }
                UiButton { text: L10n.text(qsTrId("ui.AssemblyPane.reload")); Layout.alignment: Qt.AlignHCenter; visible: root.catalog && root.catalog.available && !root.busy; onClicked: root.refresh() }
            }
        }
        RowLayout { Layout.fillWidth: true
            UiButton { text: L10n.text(qsTrId("ui.AssemblyPane.previous_page")); enabled: root.catalog && root.catalog.hasPrevious && (!root.catalog.querying || root.catalog.automaticQuery); onClicked: root.catalog.previousPage() }
            Label { text: L10n.text(root.catalog ? L10n.format("ui.AssemblyPane.page", [root.catalog.pageNumber]) : ""); Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter; color: Theme.secondary }
            UiButton { text: L10n.text(qsTrId("ui.AssemblyPane.next_page")); enabled: root.catalog && root.catalog.hasMore && (!root.catalog.querying || root.catalog.automaticQuery); onClicked: root.catalog.nextPage() }
        }
        UiButton {
            objectName: "assemblyAddToConfiguration"
            Layout.fillWidth: true
            visible: !!root.modelConfiguration
            text: L10n.text(qsTrId("ui.ModelConfiguration.add_current"))
            enabled: root.selected.available === true && ["character", "weapon", "option"].includes(root.selected.kind) && !root.busy && !root.modelConfiguration.busy
            onClicked: root.configure(root.selected, false)
        }
    }
    Popup {
        id: filters
        parent: filterButton
        x: filterButton.width - width; y: filterButton.height + 6; width: 180
        modal: false; dim: false; focus: true; padding: 8
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
        background: Rectangle { color: Theme.raised; border.color: Theme.border; radius: 7 }
        contentItem: ColumnLayout {
            Repeater {
                model: [{id: "character", label: qsTrId("ui.AssemblyPane.character")}, {id: "weapon", label: qsTrId("ui.AssemblyPane.weapon")}]
                delegate: UiCheckBox {
                    required property var modelData
                    text: L10n.text(modelData.label); checked: root.typeFilter.includes(modelData.id)
                    onClicked: root.typeFilter = checked ? root.typeFilter.concat([modelData.id]) : root.typeFilter.filter(kind => kind !== modelData.id)
                }
            }
        }
    }
    UiMenu {
        id: contextMenu
        objectName: "assemblyContextMenu"
        parent: root
        Action { text: L10n.text(qsTrId("ui.AssemblyPane.open")); enabled: root.selected.available === true && !root.busy; onTriggered: root.open(root.selected) }
        Action { text: L10n.text(qsTrId("ui.ModelConfiguration.create")); enabled: root.modelConfiguration && root.selected.available === true && ["character", "weapon", "option"].includes(root.selected.kind) && !root.busy; onTriggered: root.configure(root.selected, true) }
        Action { text: L10n.text(qsTrId("ui.ModelConfiguration.add_current")); enabled: root.modelConfiguration && root.selected.available === true && ["character", "weapon", "option"].includes(root.selected.kind) && !root.busy; onTriggered: root.configure(root.selected, false) }
        Action { text: L10n.text(qsTrId("ui.AssemblyPane.add_to_animation_project")); enabled: root.selected.available === true && ["character", "weapon", "option"].includes(root.selected.kind) && !root.busy && root.sequenceEditor && root.sequenceEditor.currentGameCompatible; onTriggered: root.add(root.selected) }
        UiMenuItem { text: L10n.text(root.expanded[root.selectedId] ? qsTrId("ui.AssemblyPane.collapse") : qsTrId("ui.AssemblyPane.expand")); visible: root.selected.expandable === true && !root.selected.leaf; onTriggered: root.toggle(root.selected) }
        MenuSeparator {}
        Action { text: L10n.text(qsTrId("ui.AssemblyPane.refresh_list")); enabled: !root.busy; onTriggered: root.refresh() }
    }
}
