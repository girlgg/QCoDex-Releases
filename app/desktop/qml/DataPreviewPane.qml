import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQml.Models

Pane {
    id: root
    objectName: "dataPreviewPane"
    required property var controller
    readonly property var dataModel: controller ? controller.dataPreview : null
    property point activeCell: Qt.point(-1, -1)
    property point inspectedCell: Qt.point(-1, -1)
    property int bytePage: 0
    readonly property var inspectedField: inspectedCell.y >= 0 && dataModel
        ? dataModel.fieldLocation(inspectedCell.y, inspectedCell.x) : null
    readonly property var radixDetail: inspectedCell.y >= 0 && radixPicker.currentValue && dataModel
        ? dataModel.valueInBase(inspectedCell.y, inspectedCell.x, radixPicker.currentValue, bytePage) : null
    property bool noMatch: false
    property var savedViewports: []
    property var pendingViewport: null

    padding: 12
    background: Rectangle { color: Theme.panel }

    function applyViewport() {
        if (!pendingViewport || !visible || !dataModel || !dataModel.available)
            return
        const viewport = pendingViewport
        pendingViewport = null
        grid.forceLayout()
        const position = viewport.position ?? Qt.point(grid.originX, grid.originY)
        grid.contentX = grid.originX + Math.max(0, Math.min(position.x - grid.originX, grid.contentWidth - grid.width))
        grid.contentY = grid.originY + Math.max(0, Math.min(position.y - grid.originY, grid.contentHeight - grid.height))
        if (viewport.reveal.y >= 0)
            grid.positionViewAtCell(viewport.reveal, TableView.Contain)
        if (viewport.focus)
            grid.forceActiveFocus()
    }

    onVisibleChanged: if (visible && pendingViewport) Qt.callLater(applyViewport)

    function inspectValue(row, column) {
        if (dataModel && dataModel.canInspect(row, column)) {
            bytePage = 0
            inspectedCell = Qt.point(column, row)
            radixPicker.currentIndex = inspectedField && inspectedField.byteRange ? 1 : 0
        }
    }

    function findNext() {
        if (!dataModel)
            return
        const found = dataModel.findNext(search.text, activeCell.y, activeCell.x)
        noMatch = found.y < 0
        if (!noMatch) {
            activeCell = found
            grid.positionViewAtCell(found, TableView.Contain)
            inspectValue(found.y, found.x)
        }
    }

    Connections {
        target: root.dataModel
        function onSourceChanged() {
            root.savedViewports = []
        }
        function onViewAboutToEnter(parentLevel) {
            grid.cancelFlick()
            root.savedViewports = root.savedViewports.slice(0, parentLevel).concat([{
                position: Qt.point(grid.contentX, grid.contentY),
                selection: root.activeCell
            }])
        }
        function onViewChanged() {
            root.activeCell = Qt.point(-1, -1)
            root.noMatch = false
            root.pendingViewport = { position: null, reveal: Qt.point(-1, -1), focus: false }
            Qt.callLater(root.applyViewport)
        }
        function onAncestorOpened(level, cell, reveal) {
            const saved = root.savedViewports[level]
            root.savedViewports = root.savedViewports.slice(0, level)
            root.activeCell = reveal || !saved || saved.selection.y < 0 ? cell : saved.selection
            root.pendingViewport = {
                position: saved ? saved.position : null,
                reveal: reveal || !saved ? cell : Qt.point(-1, -1),
                focus: true
            }
            Qt.callLater(root.applyViewport)
        }
        function onLinkedCellOpened(cell) {
            root.activeCell = cell
            root.pendingViewport = { position: null, reveal: cell, focus: true }
            Qt.callLater(root.applyViewport)
        }
        function onModelReset() {
            root.activeCell = Qt.point(-1, -1)
            root.inspectedCell = Qt.point(-1, -1)
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 8

        GridLayout {
            id: navigationBar
            Layout.fillWidth: true
            columns: width >= 750 ? 2 : 1
            rowSpacing: 4
            columnSpacing: 8

            ColumnLayout {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                spacing: 2
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    UiToolButton {
                        objectName: "dataPreviewBack"
                        iconName: "left"
                        enabled: root.dataModel && root.dataModel.canBack
                        text: L10n.text(qsTrId("ui.DataPreview.back"))
                        onClicked: root.dataModel.back()
                    }
                    Row {
                        id: trail
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.preferredHeight: 32
                        readonly property int separatorWidth: 16
                        readonly property var links: root.dataModel ? root.dataModel.breadcrumbs : []
                        readonly property var widths: links.map(link => Math.ceil(metrics.advanceWidth(link.label)) + 12)
                        readonly property var fitting: fit()
                        clip: true

                        FontMetrics { id: metrics; font.pixelSize: 13; font.bold: true }

                        function fit() {
                            const last = widths.length - 1
                            if (last <= 0)
                                return { first: 0, currentWidth: Math.min(width, widths[0] ?? 0) }
                            const total = widths.reduce((sum, segment) => sum + segment, last * separatorWidth)
                            if (total <= width)
                                return { first: 0, currentWidth: widths[last] }

                            const room = Math.max(0, width - hiddenButton.implicitWidth - separatorWidth)
                            const parentWidth = widths[last - 1] + separatorWidth
                            const currentRoom = parentWidth + 64 <= room ? room - parentWidth : room
                            const currentWidth = Math.min(widths[last], currentRoom)
                            let remaining = room - currentWidth
                            let first = last
                            while (first > 0 && widths[first - 1] + separatorWidth <= remaining) {
                                remaining -= widths[--first] + separatorWidth
                            }
                            return { first: first, currentWidth: currentWidth }
                        }

                        UiToolButton {
                            id: hiddenButton
                            objectName: "dataPreviewHiddenCrumbs"
                            iconName: "more"
                            visible: trail.fitting.first > 0
                            text: L10n.text(qsTrId("ui.DataPreview.ancestor_menu"))
                            onClicked: ancestors.popup(0, height)
                            UiMenu {
                                id: ancestors
                                parent: hiddenButton
                                Instantiator {
                                    model: trail.links.slice(0, trail.fitting.first)
                                    delegate: UiMenuItem {
                                        required property int index
                                        required property var modelData
                                        objectName: "dataPreviewHiddenCrumb" + index
                                        text: modelData.label
                                        onTriggered: root.dataModel.goToAncestor(modelData.level, modelData.anchorRow)
                                    }
                                    onObjectAdded: (index, item) => ancestors.insertItem(index, item)
                                    onObjectRemoved: (index, item) => ancestors.removeItem(item)
                                }
                            }
                        }
                        Repeater {
                            model: trail.links.slice(trail.fitting.first)
                            delegate: Row {
                                id: segment
                                required property int index
                                required property var modelData
                                readonly property int linkIndex: trail.fitting.first + index
                                readonly property bool current: linkIndex === trail.links.length - 1
                                height: trail.height
                                UiIcon {
                                    visible: segment.linkIndex > 0
                                    width: trail.separatorWidth
                                    height: trail.separatorWidth
                                    anchors.verticalCenter: parent.verticalCenter
                                    name: "right"
                                }
                                UiButton {
                                    objectName: "dataPreviewCrumb" + segment.linkIndex
                                    visible: !segment.current
                                    width: trail.widths[segment.linkIndex] ?? 0
                                    leftPadding: 6
                                    rightPadding: 6
                                    flat: true
                                    text: segment.modelData.label
                                    onClicked: root.dataModel.goToAncestor(segment.modelData.level, segment.modelData.anchorRow)
                                }
                                Label {
                                    objectName: "dataPreviewCurrentCrumb"
                                    visible: segment.current
                                    width: trail.fitting.currentWidth
                                    height: segment.height
                                    leftPadding: 6
                                    rightPadding: 6
                                    text: segment.modelData.label
                                    textFormat: Text.PlainText
                                    elide: Text.ElideMiddle
                                    color: Theme.foreground
                                    font.pixelSize: 13
                                    font.bold: true
                                    verticalAlignment: Text.AlignVCenter
                                    ToolTip.visible: hoveredCrumb.hovered && truncated
                                    ToolTip.text: text
                                    HoverHandler { id: hoveredCrumb }
                                }
                            }
                        }
                    }
                }
                Label {
                    Layout.fillWidth: true
                    Layout.leftMargin: 36
                    visible: text.length > 0
                    text: root.dataModel ? root.dataModel.sourceLabel : ""
                    textFormat: Text.PlainText
                    color: Theme.secondary
                    elide: Text.ElideRight
                }
            }
            RowLayout {
                Layout.fillWidth: navigationBar.columns === 1
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                visible: root.dataModel && root.dataModel.available
                UiTextField {
                    id: search
                    Layout.fillWidth: navigationBar.columns === 1
                    Layout.preferredWidth: Math.min(240, root.width * 0.36)
                    placeholderText: L10n.text(qsTrId("ui.DataPreview.find"))
                    Accessible.name: placeholderText
                    onTextChanged: root.noMatch = false
                    onAccepted: root.findNext()
                }
                UiButton {
                    text: L10n.text(qsTrId("ui.DataPreview.next"))
                    enabled: search.text.length > 0
                    onClicked: root.findNext()
                }
                UiButton {
                    enabled: root.activeCell.y >= 0
                    text: L10n.text(qsTrId("ui.DataPreview.copy"))
                    onClicked: root.dataModel.copyValue(root.activeCell.y, root.activeCell.x)
                }
                UiButton {
                    visible: root.activeCell.y >= 0 && root.dataModel
                        && root.dataModel.canActivate(root.activeCell.y, root.activeCell.x)
                        && (root.dataModel.tabular || root.activeCell.x === 1)
                    text: L10n.text(qsTrId("ui.DataPreview.open"))
                    onClicked: root.dataModel.activate(root.activeCell.y, root.activeCell.x)
                }
            }
        }

        UiComboBox {
            objectName: "dataPreviewPresentation"
            visible: count > 1
            model: root.dataModel ? root.dataModel.presentations : []
            textRole: "label"
            valueRole: "value"
            currentIndex: root.dataModel ? indexOfValue(root.dataModel.presentation) : -1
            Accessible.name: L10n.text(qsTrId("ui.DataPreview.structure_view"))
            onActivated: root.dataModel.selectPresentation(currentValue)
        }

        Label {
            visible: root.noMatch
            text: L10n.text(qsTrId("ui.DataPreview.no_match"))
            color: Theme.secondary
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.dataModel && root.dataModel.available

            HorizontalHeaderView {
                id: header
                anchors.top: parent.top
                anchors.left: grid.left
                anchors.right: grid.right
                syncView: grid
                clip: true
                delegate: Rectangle {
                    required property string display
                    implicitWidth: 140
                    implicitHeight: 32
                    color: Theme.background
                    Label {
                        anchors.fill: parent
                        anchors.leftMargin: 9
                        anchors.rightMargin: 9
                        verticalAlignment: Text.AlignVCenter
                        text: parent.display
                        textFormat: Text.PlainText
                        color: Theme.foreground
                        font.bold: true
                        elide: Text.ElideRight
                    }
                }
            }
            TableView {
                id: grid
                objectName: "dataPreviewTable"
                anchors.top: header.bottom
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                clip: true
                rowSpacing: 1
                columnSpacing: 1
                model: root.dataModel
                boundsBehavior: Flickable.StopAtBounds
                columnWidthProvider: function(column) {
                    if (root.dataModel && !root.dataModel.tabular) {
                        const room = Math.max(720, width - 12)
                        const offsets = 88
                        const lengths = 76
                        const formats = Math.max(95, Math.round(room * 0.13))
                        const bytes = Math.max(174, Math.round(room * 0.24))
                        const values = room - offsets - lengths - formats - bytes
                        const fields = Math.round(values * 0.47)
                        return [fields, values - fields, offsets, lengths, formats, bytes][column]
                    }
                    if (root.dataModel && root.dataModel.directNavigation && columns === 5) {
                        const room = Math.max(620, width - 12)
                        const type = 76
                        const hash = 106
                        const declaration = 120
                        const names = room - type - hash - declaration
                        const resolved = Math.round(names * 0.56)
                        return [type, names - resolved, resolved, hash, declaration][column]
                    }
                    return Math.max(144, Math.floor((width - 12) / Math.max(1, Math.min(columns, 4))))
                }
                onWidthChanged: forceLayout()
                ScrollBar.horizontal: ScrollBar {}
                ScrollBar.vertical: ScrollBar {}

                delegate: Rectangle {
                    id: cell
                    required property int row
                    required property int column
                    required property string display
                    required property int nesting
                    required property var action
                    readonly property bool assetLink: action === "asset_link"
                    readonly property bool link: action === "table" || action === "object" || action === "local_link" || assetLink
                    implicitHeight: 30
                    implicitWidth: 144
                    color: root.activeCell.x === column && root.activeCell.y === row
                        ? Theme.selection : (row % 2 === 0 ? Theme.panel : Theme.background)

                    Accessible.name: display
                    Label {
                        anchors.fill: parent
                        anchors.leftMargin: 9 + cell.nesting * 14
                        anchors.rightMargin: 9
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        font.underline: cell.assetLink
                        color: cell.link
                            ? Theme.accent : !root.dataModel.tabular && cell.column >= 2 ? Theme.secondary : Theme.foreground
                        text: (cell.action === "expand" ? "▸  " : cell.action === "collapse" ? "▾  " : "") + cell.display
                    }
                    TapHandler {
                        onTapped: {
                            root.activeCell = Qt.point(cell.column, cell.row)
                            grid.forceActiveFocus()
                            if (cell.action === "expand" || cell.action === "collapse"
                                    || cell.link)
                                root.dataModel.activate(cell.row, cell.column)
                            else
                                root.inspectValue(cell.row, cell.column)
                        }
                    }
                    TapHandler {
                        acceptedButtons: Qt.RightButton
                        onTapped: root.inspectValue(cell.row, cell.column)
                    }
                    HoverHandler { id: hover }
                    ToolTip.visible: hover.hovered && cell.display.length > 0
                    ToolTip.delay: 700
                    ToolTip.text: cell.display.length > 240 ? cell.display.slice(0, 240) + "…" : cell.display
                }

                Shortcut {
                    sequences: [StandardKey.Copy]
                    enabled: grid.activeFocus && root.activeCell.y >= 0
                    onActivated: root.dataModel.copyValue(root.activeCell.y, root.activeCell.x)
                }
                Keys.onSpacePressed: root.inspectValue(root.activeCell.y, root.activeCell.x)
                Keys.onReturnPressed: {
                    if (root.activeCell.y < 0)
                        return
                    if (root.dataModel.canActivate(root.activeCell.y, root.activeCell.x))
                        root.dataModel.activate(root.activeCell.y, root.activeCell.x)
                    else
                        root.inspectValue(root.activeCell.y, root.activeCell.x)
                }
            }
            Label {
                anchors.centerIn: grid
                visible: grid.rows === 0
                text: L10n.text(qsTrId("ui.DataPreview.empty_rows"))
                color: Theme.secondary
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            visible: root.inspectedCell.y >= 0
            spacing: 0

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: valueTab.implicitHeight
                color: Theme.background

                RowLayout {
                    anchors.fill: parent
                    spacing: 4
                    UiTabButton {
                        id: valueTab
                        objectName: "dataPreviewFieldTab"
                        Layout.maximumWidth: Math.max(64, Math.min(240, root.width * 0.4))
                        checked: true
                        text: root.inspectedField ? root.inspectedField.name : ""
                        Accessible.name: text
                        ToolTip.visible: hovered && width < implicitWidth
                        ToolTip.text: text
                        onClicked: detail.forceActiveFocus()
                    }
                    UiToolButton {
                        objectName: "dataPreviewCloseDetail"
                        Layout.preferredWidth: 28
                        iconName: "close"
                        text: L10n.text(qsTrId("ui.DataPreview.close_detail_tab"))
                        onClicked: {
                            root.inspectedCell = Qt.point(-1, -1)
                            grid.forceActiveFocus()
                        }
                    }
                    Item { Layout.fillWidth: true }
                    UiComboBox {
                        id: radixPicker
                        objectName: "dataPreviewRadix"
                        Layout.rightMargin: 4
                        textRole: "label"
                        valueRole: "radix"
                        model: [
                            { label: qsTrId("ui.DataPreview.value"), radix: 0 },
                            { label: qsTrId("ui.DataPreview.hexadecimal"), radix: 16 },
                            { label: qsTrId("ui.DataPreview.decimal"), radix: 10 },
                            { label: qsTrId("ui.DataPreview.binary"), radix: 2 }
                        ]
                        Accessible.name: L10n.text(qsTrId("ui.DataPreview.value_representation"))
                        onCurrentValueChanged: root.bytePage = 0
                    }
                }
            }

            TextEdit {
                Layout.fillWidth: true
                Layout.leftMargin: 8
                Layout.rightMargin: 8
                Layout.topMargin: 4
                Layout.bottomMargin: 4
                objectName: "dataPreviewFieldPath"
                readOnly: true
                selectByMouse: true
                textFormat: TextEdit.PlainText
                wrapMode: TextEdit.Wrap
                text: {
                    const field = root.inspectedField
                    if (!field)
                        return ""
                    const encoding = [field.offset, field.position, field.format,
                        field.width ? L10n.text(qsTrId("ui.DataPreview.byte_count")).arg(field.width) : "",
                        field.state].filter(part => part)
                    const slot = field.sourceSlot ? L10n.text(qsTrId("ui.DataPreview.raw_bytes")) + "  " + field.sourceSlot : ""
                    return [field.path, encoding.join(" · "), field.rule, slot, field.target, field.targetSource, field.diagnostic]
                        .filter(part => part).join("\n")
                }
                Accessible.name: L10n.text(qsTrId("ui.DataPreview.field_path"))
                color: Theme.secondary
            }

            Flow {
                Layout.fillWidth: true
                Layout.leftMargin: 8
                Layout.rightMargin: 8
                Layout.bottomMargin: 4
                spacing: 6
                UiButton {
                    objectName: "dataPreviewCopyDetail"
                    text: L10n.text(root.dataModel && root.dataModel.tabular && !radixPicker.currentValue
                        ? qsTrId("ui.DataPreview.copy_row") : qsTrId("ui.DataPreview.copy_displayed"))
                    onClicked: root.dataModel.copyDetailText(detail.text)
                }
                UiButton {
                    objectName: "dataPreviewLocateField"
                    text: L10n.text(qsTrId("ui.DataPreview.locate_field"))
                    onClicked: {
                        root.activeCell = root.inspectedCell
                        grid.positionViewAtCell(root.inspectedCell, TableView.Contain)
                        grid.forceActiveFocus()
                    }
                }
                Row {
                    id: bytePager
                    readonly property int pageCount: root.radixDetail ? root.radixDetail.pages : 0
                    spacing: 4
                    visible: pageCount > 1
                    UiToolButton {
                        objectName: "dataPreviewPreviousBytes"
                        enabled: root.bytePage > 0
                        iconName: "left"
                        text: L10n.text(qsTrId("ui.AssemblyPane.previous_page"))
                        onClicked: root.bytePage--
                    }
                    Label {
                        anchors.verticalCenter: parent.verticalCenter
                        text: (root.bytePage + 1) + " / " + bytePager.pageCount
                        color: Theme.secondary
                    }
                    UiToolButton {
                        objectName: "dataPreviewNextBytes"
                        enabled: root.bytePage + 1 < bytePager.pageCount
                        iconName: "right"
                        text: L10n.text(qsTrId("ui.AssemblyPane.next_page"))
                        onClicked: root.bytePage++
                    }
                }
            }

            ScrollView {
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(118, detail.implicitHeight)
                clip: true
                contentWidth: availableWidth
                TextArea {
                    id: detail
                    objectName: "dataPreviewDetailValue"
                    readOnly: true
                    selectByMouse: true
                    textFormat: TextEdit.PlainText
                    wrapMode: root.radixDetail !== null ? TextEdit.Wrap : TextEdit.WrapAnywhere
                    text: root.radixDetail !== null ? root.radixDetail.text
                        : root.inspectedCell.y >= 0 && root.dataModel
                            ? root.dataModel.selectionText(root.inspectedCell.y, root.inspectedCell.x) : ""
                    font.family: root.radixDetail !== null ? "Consolas" : root.font.family
                    color: Theme.foreground
                    Accessible.name: valueTab.text
                    background: Rectangle { color: Theme.background }
                }
            }
        }

        Label {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: !root.dataModel || !root.dataModel.available
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            text: root.controller && root.controller.dataReading
                ? L10n.text(qsTrId("ui.DataPreview.reading"))
                : ((root.controller && L10n.text(root.controller.rawAssetError)) || L10n.text(qsTrId("ui.DataPreview.empty")))
            color: Theme.secondary
            wrapMode: Text.WordWrap
        }
        Label {
            Layout.fillWidth: true
            visible: root.dataModel && root.dataModel.available && text.length > 0
            text: root.controller ? L10n.text(root.controller.rawAssetError) : ""
            textFormat: Text.PlainText
            wrapMode: Text.WordWrap
            color: Theme.secondary
        }
        BusyIndicator {
            Layout.alignment: Qt.AlignHCenter
            running: root.controller && root.controller.dataReading
            visible: running
        }
    }
}
