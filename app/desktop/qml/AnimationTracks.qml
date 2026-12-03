import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Pane {
    id: root
    required property var controller
    required property real cursor
    required property real duration
    property string detailKey: ""
    property var eventOccurrences: []
    readonly property var detailRow: sequenceRows.find(row => row.key === detailKey)
    signal trackOpened()
    signal eventSelected()
    signal seekRequested(real position)
    property bool snap: true
    signal rowSelected()
    property real zoom: 80
    property real pendingEnd: 0
    property Item dragArea: null
    property real dragX: 0
    property real dragY: 0
    readonly property real labelWidth: 160
    readonly property real rowHeight: 26
    readonly property real rowSpacing: 2
    readonly property real eventMarkerWidth: 20
    readonly property bool ready: controller.ready
    readonly property bool editable: ready && !controller.busy
    readonly property var clipData: controller ? controller.selectedClip : ({})
    readonly property var trackData: controller ? controller.selectedTrack : ({})
    readonly property real extentWidth: Math.max(canvas.width, Math.max(duration, pendingEnd) * zoom + 16)
    readonly property real extentHeight: Math.max(0, rows.length * (rowHeight + rowSpacing) - rowSpacing)
    readonly property var sequenceRows: {
        const result = []
        const clips = controller.clips
        const tracks = controller.tracks
        const children = new Map()
        for (const track of tracks) {
            if (!children.has(track.parent)) children.set(track.parent, [])
            children.get(track.parent).push(track)
        }
        const stack = (children.get("0") || []).slice().reverse().map(track => ({track, depth: 0}))
        while (stack.length) {
            const {track, depth} = stack.pop()
            result.push({kind: 4, key: "track:" + track.id, id: track.id, label: track.label,
                track, depth, clips: clips.filter(clip => clip.track === track.id)})
            const nested = children.get(track.id) || []
            for (let n = nested.length - 1; n >= 0; --n)
                stack.push({track: nested[n], depth: depth + 1})
        }
        for (const clip of clips) {
            if (clip.track !== "0") continue
            result.push({kind: 1, key: "clip:" + clip.id, id: clip.id,
                label: clip.label, clip, clips: [clip]})
        }
        return result
    }
    readonly property var rows: detailRow
        ? [detailRow, {kind: 6, key: "events", label: qsTrId("ui.AnimationPanel.events")}]
        : sequenceRows
    readonly property var eventSeries: {
        const row = detailRow
        if (!row) return []
        if (!controller.playback.ready) return []
        const events = []
        for (const clip of row.clips) {
            for (const event of controller.playback.clipEvents(clip.id))
                events.push(event)
        }
        return events
    }
    readonly property var markers: {
        if (!detailRow || zoom <= 0) return []
        const left = Math.max(0, Math.floor(canvas.contentX / eventMarkerWidth) * eventMarkerWidth)
        const right = Math.ceil((canvas.contentX + canvas.width) / eventMarkerWidth) * eventMarkerWidth
        const first = left / zoom
        const last = right / zoom
        const groups = new Map()
        function append(event, time) {
            const x = time * zoom
            const key = Math.floor(x / eventMarkerWidth)
            if (!groups.has(key)) groups.set(key, {x: key * eventMarkerWidth, events: []})
            groups.get(key).events.push(Object.assign({}, event, {time}))
        }
        for (const event of eventSeries) {
            const end = Math.min(last, event.end)
            if (event.position > end) continue
            if (!(event.repeat > 0)) {
                if (event.position >= first) append(event, event.position)
                continue
            }
            // 一个重复事件在每个像素区间只需要一个标记，缩放后可区分相邻周期。
            const index = Math.max(0, Math.ceil((first - event.position) / event.repeat - 1e-8))
            const step = Math.max(1, Math.ceil(eventMarkerWidth / (zoom * event.repeat)))
            const count = Math.min(Math.ceil((right - left) / eventMarkerWidth) + 2,
                Math.max(0, Math.floor(((end - event.position) / event.repeat - index) / step) + 1))
            for (let n = 0; n < count; ++n)
                append(event, Math.min(event.end, event.position + (index + n * step) * event.repeat))
        }
        const buckets = [...groups.values()]
        for (const bucket of buckets)
            bucket.events.sort((a, b) => a.time - b.time || a.index - b.index)
        return buckets.sort((a, b) => a.x - b.x)
    }
    onDetailRowChanged: if (!detailRow && detailKey.length) closeTrack()
    onEventSeriesChanged: eventOccurrences = []

    function openTrack(row) {
        if (row.kind === 6) return
        if (detailKey === row.key) return
        detailKey = row.key
        eventOccurrences = []
        trackOpened()
    }
    function closeTrack() {
        detailKey = ""
        eventOccurrences = []
    }
    function selectRow(row) {
        if (row.kind === 4) {
            if (row.clips.length === 1) controller.selectClip(row.clips[0].id)
            else controller.selectTrack(row.id)
        }
        else if (row.kind === 1) controller.selectClip(row.id)
        rowSelected()
    }
    function removeRow(row) {
        if (!editable || !row || row.kind === 6) return
        selectRow(row)
        if (row.kind === 4) controller.removeTrack()
        else if (row.kind === 1) controller.removeClip()
    }
    function showRowMenu(row, item, x, y) {
        selectRow(row)
        item.forceActiveFocus(Qt.MouseFocusReason)
        trackMenu.row = row
        const point = item.mapToItem(root, x, y)
        trackMenu.popup(point.x, point.y)
    }
    Keys.onDeletePressed: event => {
        const row = rows.find(row => row.kind === 4 ? row.id === trackData.id : row.kind === 1 && row.id === clipData.id)
        if (!editable || !row) return
        removeRow(row)
        event.accepted = true
    }
    UiMenu {
        id: trackMenu
        parent: root
        property var row
        UiMenuItem {
            objectName: "animationRemoveTrack"
            text: L10n.text(qsTrId("ui.AnimationTracks.remove_track"))
            onTriggered: root.removeRow(trackMenu.row)
        }
    }
    Layout.fillWidth: true
    Layout.fillHeight: true
    Layout.minimumHeight: 0
    function scrollX(x) {
        canvas.contentX = Math.max(0, Math.min(Math.max(0, extentWidth - canvas.width), x))
    }
    function scrollY(y) {
        canvas.contentY = Math.max(0, Math.min(Math.max(0, extentHeight - canvas.height), y))
    }
    function fit() {
        zoom = Math.max(0.00001, Math.min(1000, (canvas.width - 16) / Math.max(0.01, duration)))
        scrollX(0)
    }
    function rescale(factor, anchor = Math.max(0, Math.min(canvas.width, cursor * zoom - canvas.contentX))) {
        const time = (canvas.contentX + anchor) / zoom
        zoom = Math.max(0.00001, Math.min(1000, zoom * factor))
        scrollX(time * zoom - anchor)
    }
    function scrollWheel(wheel) {
        const x = wheel.x - labelWidth
        const dx = wheel.pixelDelta.x || wheel.angleDelta.x / 120 * 60
        const rowStep = (rowHeight + rowSpacing) * 3
        const steps = wheel.pixelDelta.y ? wheel.pixelDelta.y / rowStep : wheel.angleDelta.y / 120
        if (wheel.modifiers & Qt.ShiftModifier) {
            scrollX(canvas.contentX - (dx || steps * rowStep))
        } else if (steps && (x >= 0 || (wheel.modifiers & Qt.ControlModifier))) {
            rescale(Math.pow(1.25, steps), Math.max(0, Math.min(canvas.width, x)))
        } else {
            if (dx) scrollX(canvas.contentX - dx)
            if (steps) scrollY(canvas.contentY - steps * rowStep)
        }
        wheel.accepted = true
    }
    WheelHandler {
        target: null
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        onWheel: wheel => root.scrollWheel(wheel)
    }
    Timer {
        interval: 16
        repeat: true
        running: root.dragArea !== null
        onTriggered: {
            const horizontal = root.dragArea.horizontalDrag
            const p = horizontal ? root.dragX : root.dragY
            const size = horizontal ? canvas.width : canvas.height
            const delta = p < 24 ? -Math.min(24, 24 - p) : p > size - 24 ? Math.min(24, p - size + 24) : 0
            if (!delta) return
            if (horizontal) {
                if (delta > 0)
                    root.pendingEnd = Math.max(root.pendingEnd, (canvas.contentX + canvas.width + delta) / root.zoom)
                root.scrollX(canvas.contentX + delta)
            } else {
                root.scrollY(canvas.contentY + delta)
            }
            root.dragArea.updateDrag()
        }
    }
    padding: 0
    background: Rectangle { color: Theme.panel; border.color: Theme.border }
    function seekAt(x) {
        if (root.ready)
            root.seekRequested(Math.max(0, Math.min(root.duration, (canvas.contentX + x) / root.zoom)))
    }
    MouseArea {
        id: timePan
        objectName: "animationTimelinePan"
        x: root.labelWidth
        width: canvas.width
        height: ruler.height + canvas.height
        z: 1
        enabled: root.ready
        acceptedButtons: Qt.RightButton
        preventStealing: true
        cursorShape: panning ? Qt.ClosedHandCursor : Qt.ArrowCursor
        property point pressPoint
        property point initialScroll
        property bool panning: false
        onPressed: mouse => {
            pressPoint = Qt.point(mouse.x, mouse.y)
            initialScroll = Qt.point(canvas.contentX, canvas.contentY)
        }
        onPositionChanged: mouse => {
            if (!pressed) return
            const dx = mouse.x - pressPoint.x
            const dy = mouse.y - pressPoint.y
            if (!panning && Math.abs(dx) + Math.abs(dy) < Qt.styleHints.startDragDistance) return
            panning = true
            root.scrollX(initialScroll.x - dx)
            if (pressPoint.y >= ruler.height) root.scrollY(initialScroll.y - dy)
        }
        onReleased: mouse => {
            const shouldOpenMenu = !panning && root.editable && mouse.x >= 0 && mouse.x < width &&
                mouse.y >= ruler.height && mouse.y < height
            panning = false
            if (!shouldOpenMenu) return
            const y = mouse.y - ruler.height + canvas.contentY
            const row = root.rows[Math.floor(y / (root.rowHeight + root.rowSpacing))]
            if (row && row.kind !== 6) root.showRowMenu(row, timePan, mouse.x, mouse.y)
        }
        onCanceled: panning = false
    }
    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 30
            Layout.minimumHeight: 30
            Layout.maximumHeight: 30
            spacing: 0
            Label { text: L10n.text(qsTrId("ui.AnimationTracks.track")); Layout.preferredWidth: root.labelWidth; Layout.fillHeight: true; leftPadding: 6; verticalAlignment: Text.AlignVCenter; color: Theme.secondary }
            Rectangle {
                id: ruler
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: Theme.background
                clip: true
                readonly property real tickStep: Math.max(1, Math.ceil(45 * 30 / root.zoom / 5) * 5) / 30
                readonly property int firstTick: Math.floor(canvas.contentX / root.zoom / tickStep)
                Repeater {
                    model: Math.ceil(ruler.width / root.zoom / ruler.tickStep) + 2
                    delegate: Item {
                        required property int index
                        readonly property real tick: (ruler.firstTick + index) * ruler.tickStep
                        x: tick * root.zoom - canvas.contentX
                        width: 1
                        height: ruler.height
                        Rectangle { anchors.bottom: parent.bottom; width: 1; height: 7; color: Theme.border }
                        Label { x: 3; text: String(Math.round(parent.tick * 30)); color: Theme.secondary; font.pixelSize: 11 }
                    }
                }
                Rectangle { x: root.cursor * root.zoom - canvas.contentX; width: 2; height: parent.height; color: Theme.accent }
                MouseArea {
                    objectName: "animationTimelineRuler"
                    anchors.fill: parent
                    enabled: root.ready
                    cursorShape: Qt.SizeHorCursor
                    preventStealing: true
                    Accessible.name: L10n.text(qsTrId("ui.SequenceTimeline.drag_the_timeline_ruler_to_seek"))
                    onPressed: mouse => { root.forceActiveFocus(Qt.MouseFocusReason); root.seekAt(mouse.x) }
                    onPositionChanged: mouse => { if (pressed) root.seekAt(mouse.x) }
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0
            ListView {
                id: labels
                Layout.preferredWidth: root.labelWidth
                Layout.fillHeight: true
                model: root.rows
                spacing: root.rowSpacing
                interactive: false
                clip: true
                contentY: canvas.contentY
                contentHeight: root.extentHeight
                delegate: ItemDelegate {
                    id: rowLabel
                    required property int index
                    required property var modelData
                    width: labels.width
                    height: root.rowHeight
                    enabled: root.ready && modelData.kind !== 6
                    leftPadding: 6 + Math.min(5, modelData.depth || 0) * 12
                    topPadding: 0
                    bottomPadding: 0
                    highlighted: modelData.kind === 1 ? modelData.id === root.clipData.id
                        : modelData.kind === 4 && modelData.id === root.trackData.id
                    objectName: "animationTrackRow-" + modelData.key
                    onClicked: root.selectRow(modelData)
                    onDoubleClicked: root.openTrack(modelData)
                    Keys.onReturnPressed: root.openTrack(modelData)
                    MouseArea {
                        id: rowDrag
                        anchors.fill: parent
                        z: 1
                        enabled: root.editable && !root.detailRow && rowLabel.modelData.kind === 4
                        cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                        preventStealing: true
                        property real pressY: 0
                        readonly property bool horizontalDrag: false
                        function updateDrag() {}
                        onPressed: mouse => {
                            root.dragY = mapToItem(labels, mouse.x, mouse.y).y
                            pressY = root.dragY + canvas.contentY
                            rowLabel.forceActiveFocus()
                            root.selectRow(rowLabel.modelData)
                        }
                        onPositionChanged: mouse => {
                            if (!pressed) return
                            root.dragY = mapToItem(labels, mouse.x, mouse.y).y
                            if (Math.abs(root.dragY + canvas.contentY - pressY) > Qt.styleHints.startDragDistance)
                                root.dragArea = rowDrag
                        }
                        onReleased: mouse => {
                            const index = Math.max(0, Math.min(root.rows.length - 1, Math.floor(
                                (mapToItem(labels, mouse.x, mouse.y).y + canvas.contentY) / (root.rowHeight + root.rowSpacing))))
                            const row = root.rows[index]
                            if (root.dragArea === rowDrag && index !== rowLabel.index && row?.kind === 4)
                                root.controller.moveTrack(rowLabel.modelData.id, row.id)
                            root.dragArea = null
                        }
                        onDoubleClicked: root.openTrack(rowLabel.modelData)
                        onCanceled: root.dragArea = null
                    }
                    MouseArea {
                        anchors.fill: parent
                        z: 2
                        acceptedButtons: Qt.RightButton
                        enabled: root.editable && rowLabel.modelData.kind !== 6
                        onClicked: mouse => root.showRowMenu(rowLabel.modelData, rowLabel, mouse.x, mouse.y)
                    }
                    Accessible.name: L10n.text(modelData.label)
                    contentItem: RowLayout {
                        spacing: 2
                        Label { text: L10n.text(rowLabel.modelData.label); font.pixelSize: 11; textFormat: Text.PlainText; elide: Text.ElideMiddle; Layout.fillWidth: true }
                        UiIcon { name: "grip"; visible: root.editable && !root.detailRow && rowLabel.modelData.kind === 4; width: 12; height: 12 }
                        UiToolButton {
                            visible: rowLabel.modelData.kind === 1
                            text: L10n.text("M")
                            checkable: true
                            checked: rowLabel.modelData.kind === 1 && rowLabel.modelData.clip.muted
                            enabled: root.editable
                            Layout.preferredWidth: 22
                            Layout.fillHeight: true
                            Accessible.name: L10n.text(rowLabel.modelData.kind === 1 ? L10n.format("ui.SequenceTimeline.mute", [rowLabel.modelData.clip.label]) : qsTrId("ui.SequencePane.mute"))
                            onClicked: root.controller.toggleClipById(rowLabel.modelData.id, false)
                        }
                        UiToolButton {
                            visible: rowLabel.modelData.kind === 1
                            text: L10n.text("S")
                            checkable: true
                            checked: rowLabel.modelData.kind === 1 && rowLabel.modelData.clip.solo
                            enabled: root.editable
                            Layout.preferredWidth: 22
                            Layout.fillHeight: true
                            Accessible.name: L10n.text(rowLabel.modelData.kind === 1 ? L10n.format("ui.SequenceTimeline.solo", [rowLabel.modelData.clip.label]) : qsTrId("ui.SequencePane.solo"))
                            onClicked: root.controller.toggleClipById(rowLabel.modelData.id, true)
                        }
                    }
                }
            }
            Item {
                id: trackViewport
                Layout.fillWidth: true
                Layout.fillHeight: true
                readonly property bool overflowsWidth: Math.max(root.duration, root.pendingEnd) * root.zoom + 16 >
                    width - (root.extentHeight > height ? verticalBar.width : 0)
                ListView {
                    id: canvas
                    objectName: "animationTimelineCanvas"
                    anchors.fill: parent
                    anchors.rightMargin: verticalBar.visible ? verticalBar.width : 0
                    anchors.bottomMargin: horizontalBar.visible ? horizontalBar.height : 0
                    model: root.rows
                    contentWidth: root.extentWidth
                    contentHeight: root.extentHeight
                    spacing: root.rowSpacing
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    flickableDirection: Flickable.HorizontalAndVerticalFlick
                    ScrollBar.horizontal: ScrollBar {
                        id: horizontalBar
                        parent: canvas.parent
                        anchors.left: canvas.left
                        anchors.right: canvas.right
                        anchors.bottom: parent.bottom
                        visible: trackViewport.overflowsWidth
                        policy: ScrollBar.AlwaysOn
                    }
                    ScrollBar.vertical: ScrollBar {
                        id: verticalBar
                        parent: canvas.parent
                        anchors.left: canvas.right
                        anchors.top: canvas.top
                        anchors.bottom: canvas.bottom
                        visible: root.extentHeight > canvas.parent.height - (horizontalBar.visible ? horizontalBar.height : 0)
                        policy: ScrollBar.AlwaysOn
                    }
                    delegate: Rectangle {
                        id: track
                        required property var modelData
                        width: root.extentWidth
                        height: root.rowHeight
                        color: modelData.kind === 0 ? Theme.raised : Theme.background
                        MouseArea {
                            objectName: "animationTimelineScrub-" + track.modelData.key
                            anchors.fill: parent
                            z: 1
                            enabled: root.ready
                            cursorShape: Qt.SizeHorCursor
                            preventStealing: true
                            onPressed: mouse => {
                                root.forceActiveFocus(Qt.MouseFocusReason)
                                if (track.modelData.kind !== 6) root.selectRow(track.modelData)
                                root.seekAt(mapToItem(canvas, mouse.x, mouse.y).x)
                            }
                            onPositionChanged: mouse => {
                                if (pressed)
                                    root.seekAt(mapToItem(canvas, mouse.x, mouse.y).x)
                            }
                            onDoubleClicked: root.openTrack(track.modelData)
                        }
                        Repeater {
                            model: track.modelData.kind === 6 ? root.markers : []
                            delegate: UiButton {
                                required property var modelData
                                required property int index
                                objectName: "animationEventMarker-" + index
                                width: root.eventMarkerWidth
                                height: track.height
                                x: Math.min(modelData.x, track.width - width)
                                y: 0
                                z: 3
                                padding: 0
                                flat: true
                                text: modelData.events.length > 1 ? String(modelData.events.length) : "◆"
                                Accessible.name: modelData.events.map(event => L10n.text(event.name)).join(" / ")
                                ToolTip.visible: hovered
                                ToolTip.text: Accessible.name
                                onClicked: {
                                    root.eventOccurrences = modelData.events
                                    root.eventSelected()
                                    root.seekRequested(modelData.events[0].time)
                                }
                            }
                        }
                        Label {
                            visible: track.modelData.kind === 6 && root.eventSeries.length === 0
                            x: canvas.contentX + 8
                            height: parent.height
                            verticalAlignment: Text.AlignVCenter
                            text: L10n.text(qsTrId("ui.ViewportAnimationDetails.this_animation_has_no_events"))
                            color: Theme.secondary
                        }
                        Repeater {
                            model: track.modelData.clips || []
                            delegate: Rectangle {
                                id: block
                                objectName: "animationStrip-" + modelData.id
                                z: 2
                                required property var modelData
                                readonly property var sourceClip: modelData
                                property real dragOffset: 0
                                x: sourceClip ? sourceClip.start * root.zoom + dragOffset : 0
                                y: 3
                                width: sourceClip ? Math.max(12, sourceClip.duration * root.zoom) : 0
                                height: root.rowHeight - 6
                                color: sourceClip && sourceClip.id === root.clipData.id ? Theme.selection : Theme.hover
                                border.color: sourceClip && sourceClip.id === root.clipData.id ? Theme.accent : Theme.border
                                opacity: sourceClip && sourceClip.muted ? 0.45 : 1
                                activeFocusOnTab: visible
                                Accessible.role: Accessible.Button
                                Accessible.name: L10n.text(sourceClip ? L10n.format("ui.SequenceTimeline.select_animation", [sourceClip.label]) : "")
                                Accessible.onPressAction: if (sourceClip) root.controller.selectClip(sourceClip.id)
                                Keys.onReturnPressed: root.openTrack(track.modelData)
                                Label { x: 8; width: parent.width - 16; height: parent.height; text: block.sourceClip ? block.sourceClip.label : ""; textFormat: Text.PlainText; elide: Text.ElideRight; verticalAlignment: Text.AlignVCenter; font.pixelSize: 11 }
                                MouseArea {
                                    anchors.fill: parent
                                    enabled: root.editable && block.sourceClip !== null
                                    id: stripDrag
                                    cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                                    preventStealing: true
                                    property real origin: 0
                                    readonly property bool horizontalDrag: true
                                    function updateDrag() {
                                        block.dragOffset = Math.max(-block.sourceClip.start * root.zoom, root.dragX + canvas.contentX - origin)
                                        root.pendingEnd = Math.max(root.pendingEnd, block.sourceClip.start +
                                            block.dragOffset / root.zoom + block.sourceClip.duration)
                                    }
                                    onPressed: mouse => {
                                        root.dragX = mapToItem(canvas, mouse.x, mouse.y).x
                                        origin = root.dragX + canvas.contentX
                                        block.forceActiveFocus()
                                        root.selectRow(track.modelData)
                                        root.controller.selectClip(block.sourceClip.id)
                                    }
                                    onPositionChanged: mouse => {
                                        if (!pressed) return
                                        root.dragX = mapToItem(canvas, mouse.x, mouse.y).x
                                        if (root.dragArea === stripDrag || Math.abs(root.dragX + canvas.contentX - origin) > Qt.styleHints.startDragDistance) {
                                            root.dragArea = stripDrag
                                            updateDrag()
                                        }
                                    }
                                    onReleased: mouse => {
                                        const id = block.sourceClip.id
                                        const start = block.sourceClip.start + block.dragOffset / root.zoom
                                        const moved = root.dragArea === stripDrag
                                        root.dragArea = null
                                        block.dragOffset = 0
                                        if (moved) root.controller.moveClip(id, start, root.snap)
                                        root.pendingEnd = 0
                                        root.scrollX(canvas.contentX)
                                    }
                                    onDoubleClicked: root.openTrack(track.modelData)
                                    onCanceled: {
                                        root.dragArea = null
                                        root.pendingEnd = 0
                                        block.dragOffset = 0
                                        root.scrollX(canvas.contentX)
                                    }
                                }
                                Repeater {
                                    model: root.controller.transientSession ? [] : [true, false]
                                    delegate: Rectangle {
                                        id: handle
                                        required property bool modelData
                                        x: modelData ? 0 : block.width - width
                                        width: 6
                                        height: parent.height
                                        color: Theme.accent
                                        MouseArea {
                                            anchors.fill: parent
                                            enabled: root.editable && block.sourceClip !== null
                                            cursorShape: Qt.SizeHorCursor
                                            preventStealing: true
                                            property real origin: 0
                                            onPressed: mouse => { origin = mapToItem(canvas.contentItem, mouse.x, mouse.y).x; block.forceActiveFocus(); root.controller.selectClip(block.sourceClip.id); root.rowSelected() }
                                            onReleased: mouse => root.controller.trimClip(block.sourceClip.id, handle.modelData, (mapToItem(canvas.contentItem, mouse.x, mouse.y).x - origin) / root.zoom, root.snap)
                                        }
                                    }
                                }
                            }
                        }
                    }
                    Rectangle { parent: canvas.contentItem; x: root.cursor * root.zoom; y: 0; width: 1; height: Math.max(canvas.height, canvas.contentHeight); color: Theme.accent; z: 5 }
                    Label {
                        parent: canvas
                        anchors.centerIn: parent
                        width: Math.max(0, parent.width - 16)
                        visible: root.rows.length === 0
                        text: L10n.text(qsTrId("ui.AnimationPanel.right_click_xanim"))
                        color: Theme.secondary
                        wrapMode: Text.WordWrap
                        horizontalAlignment: Text.AlignHCenter
                    }
                }
            }
        }
    }
}
