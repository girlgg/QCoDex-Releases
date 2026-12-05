import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

Item {
    id: root
    required property var controller
    required property var catalog
    required property var graphics
    required property var viewportPreferences
    property bool openingFile: false
    property bool closeAfterSave: false
    property var collapsed: ({})
    readonly property var nodes: controller.partTree
    readonly property var nodesByKey: indexNodes(nodes)
    readonly property var visibleParts: projectTree(nodes, collapsed)
    signal assemblyRequested()
    signal previewRequested()
    signal closeReady()
    function canRemove(part) { return part?.component === -1 && !controller.busy }
    function removePart(part) {
        if (!canRemove(part)) return
        controller.selectPart(part.index, part.component)
        controller.removeSelected()
    }
    UiMenu {
        id: partMenu
        parent: root
        property var part
        UiMenuItem {
            objectName: "configurationRemovePart"
            text: L10n.text(qsTrId("ui.ModelConfiguration.remove"))
            onTriggered: root.removePart(partMenu.part)
        }
    }
    function indexNodes(values) {
        const indexed = Object.create(null)
        for (const node of values) indexed[node.key] = node
        return indexed
    }
    function projectTree(values, folded) {
        const children = Object.create(null)
        const pending = []
        for (const node of values) {
            if (node.pending) pending.push(node)
            else (children[node.parentKey] || (children[node.parentKey] = [])).push(node)
        }
        const rows = []
        function append(roots) {
            const stack = roots.slice().reverse().map(node => ({node, depth: 0}))
            while (stack.length) {
                const item = stack.pop()
                const branches = children[item.node.key] || []
                rows.push({nodeKey: item.node.key, depth: item.depth, branch: branches.length > 0, section: false})
                if (folded[item.node.key]) continue
                for (let i = branches.length - 1; i >= 0; --i)
                    stack.push({node: branches[i], depth: item.depth + 1})
            }
        }
        append(children[""] || [])
        if (pending.length) {
            rows.push({nodeKey: "pending", depth: 0, branch: false, section: true})
            append(pending)
        }
        return rows
    }
    function syncTree() {
        for (let i = 0; i < visibleParts.length; ++i) {
            const row = visibleParts[i]
            if (i < partRows.count && partRows.get(i).nodeKey === row.nodeKey) {
                partRows.set(i, row)
                continue
            }
            let found = i + 1
            while (found < partRows.count && partRows.get(found).nodeKey !== row.nodeKey) ++found
            if (found < partRows.count) {
                partRows.move(found, i, 1)
                partRows.set(i, row)
            } else partRows.insert(i, row)
        }
        if (partRows.count > visibleParts.length) partRows.remove(visibleParts.length, partRows.count - visibleParts.length)
    }
    function toggleGroup(key) {
        const next = Object.assign({}, collapsed)
        if (next[key]) delete next[key]
        else next[key] = true
        collapsed = next
    }
    function revealPart(key) {
        const next = Object.assign({}, collapsed)
        for (let node = nodesByKey[key]; node && node.parentKey; node = nodesByKey[node.parentKey])
            delete next[node.parentKey]
        collapsed = next
        Qt.callLater(() => {
            const row = visibleParts.findIndex(value => value.nodeKey === key)
            if (row >= 0) partList.positionViewAtIndex(row, ListView.Contain)
        })
    }
    ListModel { id: partRows }
    onVisiblePartsChanged: syncTree()
    Component.onCompleted: syncTree()
    Connections {
        target: root.controller
        function onChanged() { if (!root.nodes.length) root.collapsed = ({}) }
        function onPartSettled(key) { root.revealPart(key) }
    }
    function newOrOpen(openFile) {
        openingFile = openFile
        if (controller.modified && controller.parts.length) discardDialog.open()
        else if (openFile) openPicker.open()
        else controller.newConfiguration()
    }
    function save(forClose = false) {
        closeAfterSave = forClose
        if (controller.fileName.length) {
            if (controller.saveFile(LocalFiles.url(controller.fileName, "")) && closeAfterSave) { closeAfterSave = false; root.closeReady() }
        } else savePicker.open()
    }
    UiDialog {
        id: discardDialog
        title: L10n.text(qsTrId("ui.ModelConfiguration.unsaved"))
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        standardButtons: Dialog.Yes | Dialog.No
        onAccepted: { if (root.openingFile) openPicker.open(); else root.controller.newConfiguration() }
    }
    UiFileDialog {
        id: savePicker
        objectName: "configurationSavePicker"
        title: L10n.text(qsTrId("ui.ModelConfiguration.save"))
        fileMode: FileDialog.SaveFile
        defaultSuffix: "qcmodels"
        nameFilters: ["QCoDex (*.qcmodels)"]
        onAccepted: { if (root.controller.saveFile(selectedFile) && root.closeAfterSave) { root.closeAfterSave = false; root.closeReady() } }
        onRejected: root.closeAfterSave = false
    }
    UiFileDialog {
        id: openPicker
        objectName: "configurationOpenPicker"
        title: L10n.text(qsTrId("ui.ModelConfiguration.open"))
        nameFilters: ["QCoDex (*.qcmodels)"]
        onAccepted: root.controller.openFile(selectedFile)
    }
    UiFolderDialog {
        id: configurationExportFolder
        objectName: "configurationExportFolder"
        property bool merged: true
        title: L10n.text(qsTrId("ui.ExportDialog.select_export_directory"))
        onAccepted: root.controller.exportConfiguration(selectedFolder, merged)
    }
    UiDialog {
        id: modelPicker
        objectName: "configurationModelPicker"
        title: L10n.text(qsTrId("ui.ModelConfiguration.select_model"))
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(850, parent ? parent.width - 32 : 850)
        height: Math.min(660, parent ? parent.height - 32 : 660)
        modal: true
        contentItem: ColumnLayout {
            Label { Layout.fillWidth: true; text: L10n.text(qsTrId("ui.ModelConfiguration.select_hint")); wrapMode: Text.Wrap; color: Theme.secondary }
            AssetPane { Layout.fillWidth: true; Layout.fillHeight: true; controller: root.catalog; graphics: root.graphics; viewportPreferences: root.viewportPreferences }
            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                UiButton { text: L10n.text(qsTrId("ui.CharactersPane.cancel")); onClicked: modelPicker.close() }
                UiButton {
                    objectName: "configurationAcceptModel"
                    text: L10n.text(qsTrId("ui.ModelConfiguration.use_selected"))
                    enabled: root.catalog && root.catalog.selected.modelAvailable === true && !root.catalog.querying
                    onClicked: {
                        root.controller.addSelected(root.catalog, false)
                        modelPicker.close()
                    }
                }
            }
        }
    }
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 8
        spacing: 8
        UiTextField { objectName: "configurationName"; Layout.fillWidth: true; text: root.controller.name; enabled: !root.controller.busy; selectByMouse: true; Accessible.name: L10n.text(qsTrId("ui.ModelConfiguration.name")); onEditingFinished: root.controller.name = text }
        Flow {
            Layout.fillWidth: true
            spacing: 6
            UiButton { text: L10n.text(qsTrId("ui.ModelConfiguration.new")); enabled: !root.controller.busy; onClicked: root.newOrOpen(false) }
            UiButton { text: L10n.text(qsTrId("ui.ModelConfiguration.open")); enabled: !root.controller.busy; onClicked: root.newOrOpen(true) }
            UiButton { objectName: "configurationSave"; text: L10n.text(qsTrId("ui.ModelConfiguration.save")); enabled: !root.controller.busy && root.controller.parts.length > 0; onClicked: root.save() }
            UiButton {
                id: exportButton
                objectName: "configurationExport"
                text: L10n.text(qsTrId("ui.ModelConfiguration.export"))
                enabled: root.controller.canExportParts
                onClicked: exportMenu.popup(0, exportButton.height + 4)
                UiMenu {
                    id: exportMenu
                    parent: exportButton
                    UiMenuItem {
                        objectName: "configurationExportMerged"
                        text: L10n.text(qsTrId("ui.ModelConfiguration.export_merged"))
                        enabled: root.controller.ready
                        onTriggered: {
                            configurationExportFolder.merged = true
                            configurationExportFolder.open()
                        }
                    }
                    UiMenuItem {
                        objectName: "configurationExportParts"
                        text: L10n.text(qsTrId("ui.ModelConfiguration.export_parts"))
                        onTriggered: {
                            configurationExportFolder.merged = false
                            configurationExportFolder.open()
                        }
                    }
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Label { Layout.fillWidth: true; text: L10n.text(qsTrId("ui.ModelConfiguration.parts")); color: Theme.foreground; font.weight: Font.DemiBold }
            UiButton {
                id: addButton
                objectName: "configurationAdd"
                text: L10n.text(qsTrId("ui.ModelConfiguration.add_part"))
                enabled: !root.controller.busy
                onClicked: addMenu.popup(addButton.width - addMenu.width, addButton.height + 4)
                UiMenu {
                    id: addMenu
                    parent: addButton
                    UiMenuItem { objectName: "configurationFromAssembly"; text: L10n.text(qsTrId("ui.ModelConfiguration.from_assembly")); onTriggered: root.assemblyRequested() }
                    UiMenuItem { objectName: "configurationAddModel"; text: L10n.text(qsTrId("ui.ModelConfiguration.add")); onTriggered: modelPicker.open() }
                }
            }
        }
        Label { Layout.fillWidth: true; visible: !root.nodes.length; text: L10n.text(qsTrId("ui.ModelConfiguration.assembly_hint")); wrapMode: Text.Wrap; color: Theme.secondary }
        ListView {
            id: partList
            objectName: "configurationParts"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            reuseItems: true
            activeFocusOnTab: root.nodes.length > 0
            keyNavigationEnabled: true
            model: partRows
            currentIndex: root.visibleParts.findIndex(row => row.nodeKey === root.controller.selectedPartKey)
            Accessible.name: L10n.text(qsTrId("ui.ModelConfiguration.parts"))
            Keys.onLeftPressed: if (currentItem && currentItem.branch && currentItem.expanded) root.toggleGroup(currentItem.nodeKey)
            Keys.onRightPressed: if (currentItem && currentItem.branch && !currentItem.expanded) root.toggleGroup(currentItem.nodeKey)
            Keys.onReturnPressed: if (currentItem && !currentItem.section) root.controller.selectPart(currentItem.part.index, currentItem.part.component)
            Keys.onDeletePressed: event => {
                if (!root.canRemove(root.controller.selectedPart)) return
                root.removePart(root.controller.selectedPart)
                event.accepted = true
            }
            ScrollBar.vertical: ScrollBar {}
            delegate: ItemDelegate {
                id: partRow
                objectName: "configurationPartRow-" + nodeKey
                required property string nodeKey
                required property int depth
                required property bool branch
                required property bool section
                readonly property var part: root.nodesByKey[nodeKey] || ({})
                readonly property bool expanded: !root.collapsed[nodeKey]
                width: ListView.view.width
                height: section ? 26 : 32
                topPadding: 0
                bottomPadding: 0
                leftPadding: 5
                rightPadding: 4
                enabled: !section && part.index !== undefined
                highlighted: nodeKey === root.controller.selectedPartKey
                text: section ? L10n.text(qsTrId("ui.ModelConfiguration.unattached")) : part.name || ""
                onClicked: {
                    partList.forceActiveFocus(Qt.MouseFocusReason)
                    root.controller.selectPart(part.index, part.component)
                }
                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.RightButton
                    enabled: root.canRemove(partRow.part)
                    onClicked: mouse => {
                        partList.forceActiveFocus(Qt.MouseFocusReason)
                        root.controller.selectPart(partRow.part.index, partRow.part.component)
                        partMenu.part = partRow.part
                        const point = mapToItem(root, mouse.x, mouse.y)
                        partMenu.popup(point.x, point.y)
                    }
                }
                background: Rectangle { color: partRow.highlighted ? Theme.selection : partRow.enabled && partRow.hovered ? Theme.hover : "transparent"; border.color: partRow.visualFocus ? Theme.accent : "transparent" }
                contentItem: RowLayout {
                    spacing: 3
                    Item { Layout.preferredWidth: Math.min(partRow.depth * 13, partList.width * 0.30) }
                    UiToolButton {
                        objectName: "configurationExpand-" + partRow.nodeKey
                        implicitWidth: 23
                        implicitHeight: 25
                        Layout.alignment: Qt.AlignVCenter
                        opacity: partRow.branch ? 1 : 0
                        enabled: partRow.branch
                        iconName: partRow.expanded ? "down" : "right"
                        text: L10n.text(qsTrId("ui.ModelConfiguration.components"))
                        onClicked: root.toggleGroup(partRow.nodeKey)
                    }
                    Label {
                        objectName: "configurationPartName-" + partRow.nodeKey
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.minimumWidth: 0
                        text: partRow.text
                        verticalAlignment: Text.AlignVCenter
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        color: partRow.part.failed ? Theme.error : partRow.section ? Theme.secondary : Theme.foreground
                        ToolTip.text: partRow.part.issue ? L10n.text(partRow.part.issue) : text
                        ToolTip.visible: (truncated || !!partRow.part.issue) && (partRow.hovered || partRow.visualFocus)
                    }
                    UiToolButton {
                        objectName: "configurationVisibility-" + partRow.nodeKey
                        implicitWidth: 26
                        implicitHeight: 26
                        Layout.alignment: Qt.AlignVCenter
                        opacity: partRow.part.canToggleVisibility === true ? 1 : 0
                        enabled: partRow.part.canToggleVisibility === true
                        iconName: partRow.part.drawableVisible ? "eye" : "eyeOff"
                        text: L10n.format(partRow.part.drawableVisible ? "ui.ModelConfiguration.hide_part" : "ui.ModelConfiguration.show_part", [partRow.text])
                        onClicked: root.controller.togglePartVisibility(partRow.part.index, partRow.part.component)
                    }
                }
            }
        }
        UiCheckBox {
            objectName: "configurationDualWield"
            visible: root.controller.selectedPart.dualWieldAvailable === true
            enabled: visible && !root.controller.busy
            text: L10n.text(qsTrId("ui.ModelConfiguration.dual_wield"))
            checked: root.controller.selectedPart.dualWield === true
            nextCheckState: function() { return checkState }
            onClicked: root.controller.setDualWield(!checked)
        }
        Label {
            Layout.fillWidth: true
            text: L10n.text(root.controller.error)
            visible: text.length > 0
            wrapMode: Text.WrapAnywhere
            color: Theme.error
            Accessible.role: Accessible.AlertMessage
        }
        UiButton {
            text: L10n.text(qsTrId("ui.AudioPane.read_again"))
            visible: !root.controller.busy && !root.controller.ready && L10n.text(root.controller.error).length > 0
            onClicked: root.controller.retry()
        }
        LoadingSpinner {
            visible: root.controller.busy
            running: visible
            implicitWidth: 16
            implicitHeight: 16
        }
    }
}
