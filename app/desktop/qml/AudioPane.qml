import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Pane {
    id: root
    required property var controller
    signal originalAssetRequested()

    readonly property bool ready: controller !== null && controller.ready
    readonly property bool loading: controller !== null && controller.busy
    readonly property bool interactive: ready && !loading
    readonly property real duration: ready ? controller.duration : 0
    readonly property real viewStart: ready ? controller.viewStart : 0
    readonly property real viewEnd: ready ? controller.viewEnd : 0
    readonly property real span: viewEnd - viewStart
    readonly property bool zoomed: ready && span < duration
    readonly property bool hasSelection: ready && controller.selectionActive
    readonly property bool hasStartMark: ready && controller.selectionPending
    readonly property bool playheadVisible: ready && controller.position >= viewStart && controller.position <= viewEnd
    readonly property string durationText: ready ? controller.time(duration) : "0:00.000"
    readonly property color waveColor: Qt.tint(Theme.secondary, Qt.alpha(Theme.accent, 0.36))
    property bool detailsOpen: false

    padding: 0
    background: Rectangle { color: Theme.panel }

    function fraction(seconds) {
        return span > 0 ? Math.max(0, Math.min(1, (seconds - viewStart) / span)) : 0
    }

    function secondsAt(x, width) {
        return viewStart + Math.max(0, Math.min(1, x / Math.max(1, width))) * span
    }

    function audioSummary() {
        if (!ready)
            return ""
        const rate = controller.sampleRate
        const decimals = rate % 1000 === 0 ? 0 : rate % 100 === 0 ? 1 : rate % 10 === 0 ? 2 : 3
        const khz = (rate / 1000).toLocaleString(Qt.locale(), 'f', decimals)
        const channels = controller.channels
        const channelText = channels === 1 ? L10n.text(qsTrId("ui.AudioPane.mono"))
                                           : L10n.text(L10n.format("ui.AudioPane.channel_count", [channels]))
        return L10n.text(L10n.format("ui.AudioPane.audio_summary", [durationText, khz, channelText]))
    }

    function togglePlayback() {
        if (interactive) {
            if (controller.playing)
                controller.pause()
            else
                controller.play()
        }
    }

    function zoomToSelection() {
        const start = controller.selectionStart
        const end = controller.selectionEnd
        const margin = (end - start) * 0.12
        controller.setView(start - margin, end + margin)
    }

    function handleKey(event) {
        if (!interactive || event.modifiers & Qt.AltModifier)
            return
        const step = event.modifiers & Qt.ShiftModifier ? 0.1 : 1
        switch (event.key) {
        case Qt.Key_Space: togglePlayback(); break
        case Qt.Key_Escape: controller.stop(); break
        case Qt.Key_Left: controller.seek(controller.position - step); break
        case Qt.Key_Right: controller.seek(controller.position + step); break
        case Qt.Key_Home: controller.seek(0); break
        case Qt.Key_End: controller.seek(duration); break
        case Qt.Key_I: controller.markSelection(true); break
        case Qt.Key_O: controller.markSelection(false); break
        case Qt.Key_Plus: case Qt.Key_Equal: controller.zoom(1.5, controller.position); break
        case Qt.Key_Minus: controller.zoom(1 / 1.5, controller.position); break
        case Qt.Key_A:
            if (!(event.modifiers & Qt.ControlModifier))
                return
            controller.selectRange(0, duration, true)
            break
        default: return
        }
        event.accepted = true
    }

    onVisibleChanged: if (controller) controller.setVisible(visible)
    onControllerChanged: if (controller) controller.setVisible(visible)
    Component.onCompleted: if (controller) controller.setVisible(visible)

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Theme.gutter
            spacing: 6

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 3
                Label {
                    Layout.fillWidth: true
                    text: L10n.text(root.ready ? root.controller.name
                                               : root.loading ? root.controller.requestedName : qsTrId("ui.AudioPane.no_audio_open"))
                    textFormat: Text.PlainText
                    color: Theme.foreground
                    font.pixelSize: 21
                    font.weight: Font.DemiBold
                    elide: Text.ElideMiddle
                    ToolTip.visible: titleHover.hovered && truncated
                    ToolTip.text: text
                    HoverHandler { id: titleHover }
                }
                Label {
                    Layout.fillWidth: true
                    visible: root.ready
                    text: root.audioSummary()
                    color: Theme.secondary
                    elide: Text.ElideRight
                }
            }
            UiButton {
                id: detailsButton
                objectName: "audioPreviewDetails"
                text: L10n.text(qsTrId("ui.InspectorPane.details"))
                enabled: root.ready
                checkable: true
                checked: root.detailsOpen
                onClicked: root.detailsOpen = checked
            }
            UiButton {
                objectName: "audioPreviewExport"
                text: L10n.text(qsTrId("ui.AudioPane.export_whole"))
                enabled: root.interactive && !root.controller.exportBusy
                onClicked: root.controller.openExport()
            }
            UiToolButton {
                id: actionsButton
                iconName: "more"
                text: L10n.text(qsTrId("ui.MediaPane.document_actions"))
                enabled: root.ready || (root.controller !== null && root.controller.requestedName.length > 0)
                onClicked: actions.popup(actionsButton.width - actions.width, actionsButton.height + 4)
                UiMenu {
                    id: actions
                    parent: actionsButton
                    UiMenuItem {
                        text: L10n.text(qsTrId("ui.AudioPane.read_again"))
                        enabled: root.controller !== null && root.controller.requestedName.length > 0 && !root.loading
                        onTriggered: root.controller.reload()
                    }
                    UiMenuItem {
                        text: L10n.text(qsTrId("ui.AudioPane.close_audio"))
                        enabled: root.ready || root.loading
                        onTriggered: root.controller.clear()
                    }
                    MenuSeparator {}
                    UiMenuItem {
                        text: L10n.text(qsTrId("ui.AudioPane.mark_start_i"))
                        enabled: root.interactive
                        onTriggered: root.controller.markSelection(true)
                    }
                    UiMenuItem {
                        text: L10n.text(qsTrId("ui.AudioPane.mark_end_o"))
                        enabled: root.interactive
                        onTriggered: root.controller.markSelection(false)
                    }
                    UiMenuItem {
                        text: L10n.text(qsTrId("ui.AudioPane.follow_cursor"))
                        enabled: root.interactive
                        checkable: true
                        checked: root.ready && root.controller.following
                        onTriggered: root.controller.setFollow(checked)
                    }
                    UiMenuItem {
                        text: L10n.text(qsTrId("ui.AudioPane.zoom_in_waveform"))
                        enabled: root.interactive
                        onTriggered: root.controller.zoom(1.5, (root.viewStart + root.viewEnd) / 2)
                    }
                    UiMenuItem {
                        text: L10n.text(qsTrId("ui.AudioPane.zoom_out_waveform"))
                        enabled: root.interactive
                        onTriggered: root.controller.zoom(1 / 1.5, (root.viewStart + root.viewEnd) / 2)
                    }
                }
            }
        }

        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.border }

        GridLayout {
            id: audioBody
            Layout.fillWidth: true
            Layout.fillHeight: true
            readonly property bool showDetails: root.detailsOpen && root.ready
            readonly property bool dockDetails: width >= 640
            columns: showDetails && dockDetails ? 2 : 1
            columnSpacing: 0
            rowSpacing: 0

            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.margins: Theme.gutter
                spacing: 8

                FocusScope {
                    id: waveformFocus
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    activeFocusOnTab: root.interactive
                    Keys.onPressed: event => root.handleKey(event)
                    Accessible.role: Accessible.Pane
                    Accessible.name: L10n.text(qsTrId("ui.AudioPane.audio_waveform_space_plays_or_pauses_arrow_keys_seek_i_and_o_mark"))

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 0

                        Item {
                            id: ruler
                            Layout.fillWidth: true
                            Layout.preferredHeight: 24
                            visible: root.ready
                            onWidthChanged: if (root.controller) root.controller.setRulerWidth(width)
                            Component.onCompleted: if (root.controller) root.controller.setRulerWidth(width)

                            Repeater {
                                model: root.controller ? root.controller.ticks : []
                                delegate: Item {
                                    required property var modelData
                                    x: modelData.fraction * ruler.width
                                    height: ruler.height
                                    Rectangle {
                                        width: 1
                                        height: 5
                                        anchors.bottom: parent.bottom
                                        color: Theme.border
                                    }
                                    Label {
                                        x: Math.max(-parent.x, Math.min(-width / 2, ruler.width - parent.x - width))
                                        text: modelData.label
                                        font.family: "Consolas"
                                        font.pixelSize: 11
                                        color: Theme.secondary
                                    }
                                }
                            }
                            MouseArea {
                                anchors.fill: parent
                                enabled: root.interactive
                                preventStealing: true
                                cursorShape: Qt.SizeHorCursor
                                onPressed: mouse => {
                                    waveformFocus.forceActiveFocus()
                                    root.controller.scrub(root.secondsAt(mouse.x, width), false)
                                }
                                onPositionChanged: mouse => {
                                    if (pressed)
                                        root.controller.scrub(root.secondsAt(mouse.x, width), false)
                                }
                                onReleased: mouse => root.controller.scrub(root.secondsAt(mouse.x, width), true)
                                onCanceled: root.controller.scrub(root.secondsAt(mouseX, width), true)
                            }
                        }

                        Item {
                            id: plot
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            readonly property real startX: root.hasSelection ? root.fraction(root.controller.selectionStart) * width : 0
                            readonly property real endX: root.hasSelection ? root.fraction(root.controller.selectionEnd) * width : 0
                            readonly property bool visibleSelection: root.hasSelection && endX > startX
                            readonly property bool startHandle: visibleSelection && root.controller.selectionStart >= root.viewStart
                            readonly property bool endHandle: visibleSelection && root.controller.selectionEnd <= root.viewEnd

                            Rectangle { anchors.fill: parent; color: Theme.background }

                            Flickable {
                                id: channelScroll
                                anchors.fill: parent
                                contentHeight: channelColumn.height
                                contentWidth: width
                                clip: true
                                boundsBehavior: Flickable.StopAtBounds
                                ScrollBar.vertical: ScrollBar {}

                                Column {
                                    id: channelColumn
                                    width: channelScroll.width
                                    Repeater {
                                        model: root.ready ? root.controller.channels : 0
                                        delegate: Item {
                                            id: track
                                            required property int index
                                            width: channelColumn.width
                                            height: Math.max(64, channelScroll.height / Math.max(1, root.controller.channels))
                                            clip: true
                                            Rectangle {
                                                anchors.fill: parent
                                                color: track.index % 2 ? Theme.panel : Theme.background
                                            }
                                            Repeater {
                                                model: root.controller.ticks
                                                delegate: Rectangle {
                                                    required property var modelData
                                                    x: Math.min(track.width - 1, modelData.fraction * track.width)
                                                    width: 1
                                                    height: track.height
                                                    color: Theme.border
                                                }
                                            }
                                            Rectangle { width: parent.width; height: 1; y: parent.height / 2; color: Theme.border }
                                            AudioWaveform {
                                                anchors.fill: parent
                                                controller: root.controller
                                                channel: track.index
                                                color: root.waveColor
                                            }
                                            Rectangle {
                                                visible: track.index > 0
                                                width: parent.width
                                                height: 1
                                                color: Theme.border
                                            }
                                            Label {
                                                x: 8
                                                y: 5
                                                visible: root.controller.channels > 1
                                                text: L10n.text(L10n.format("ui.AudioPane.channel", [track.index + 1]))
                                                color: Theme.secondary
                                                font.pixelSize: 11
                                            }
                                        }
                                    }
                                }

                                MouseArea {
                                    id: waveInput
                                    objectName: "audioWaveformInput"
                                    anchors.fill: channelColumn
                                    enabled: root.interactive
                                    preventStealing: true
                                    hoverEnabled: true
                                    acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
                                    cursorShape: panning ? Qt.ClosedHandCursor
                                                        : edgeAt(mouseX) !== 0 ? Qt.SizeHorCursor : Qt.CrossCursor
                                    property bool panning: false
                                    property bool dragging: false
                                    property int edge: 0
                                    property real originX: 0
                                    property real anchorTime: 0
                                    property real originalStart: 0
                                    property real originalEnd: 0

                                    function edgeAt(x) {
                                        const fromStart = plot.startHandle ? Math.abs(x - plot.startX) : Infinity
                                        const fromEnd = plot.endHandle ? Math.abs(x - plot.endX) : Infinity
                                        return Math.min(fromStart, fromEnd) > 7 ? 0 : fromStart <= fromEnd ? -1 : 1
                                    }

                                    function updateRange(x, finished) {
                                        const seconds = root.secondsAt(x, width)
                                        const frame = 1 / root.controller.sampleRate
                                        if (edge < 0)
                                            root.controller.selectRange(Math.min(seconds, anchorTime - frame), anchorTime, finished)
                                        else if (edge > 0)
                                            root.controller.selectRange(anchorTime, Math.max(seconds, anchorTime + frame), finished)
                                        else
                                            root.controller.selectRange(anchorTime, seconds, finished)
                                    }

                                    onPressed: mouse => {
                                        waveformFocus.forceActiveFocus()
                                        originX = mouse.x
                                        panning = mouse.button !== Qt.LeftButton
                                        dragging = false
                                        edge = panning ? 0 : edgeAt(originX)
                                        anchorTime = edge < 0 ? root.controller.selectionEnd
                                                              : edge > 0 ? root.controller.selectionStart
                                                                         : root.secondsAt(originX, width)
                                        originalStart = root.viewStart
                                        originalEnd = root.viewEnd
                                    }
                                    onPositionChanged: mouse => {
                                        if (!pressed)
                                            return
                                        if (panning) {
                                            const shift = (originX - mouse.x) / width * (originalEnd - originalStart)
                                            root.controller.setView(originalStart + shift, originalEnd + shift)
                                        } else if (dragging || Math.abs(mouse.x - originX) >= 4) {
                                            dragging = true
                                            updateRange(mouse.x, false)
                                        }
                                    }
                                    onReleased: mouse => {
                                        if (dragging)
                                            updateRange(mouse.x, true)
                                        else if (!panning && edge === 0)
                                            root.controller.seek(root.secondsAt(mouse.x, width))
                                        dragging = false
                                        panning = false
                                    }
                                    onCanceled: {
                                        if (dragging)
                                            updateRange(mouseX, true)
                                        dragging = false
                                        panning = false
                                    }
                                    onWheel: wheel => {
                                        root.controller.zoom(Math.pow(1.2, wheel.angleDelta.y / 120),
                                                             root.secondsAt(wheel.x, width))
                                        wheel.accepted = true
                                    }
                                }
                            }

                            Rectangle {
                                x: plot.startX
                                width: plot.endX - plot.startX
                                height: parent.height
                                visible: plot.visibleSelection
                                color: Qt.alpha(Theme.accent, 0.15)
                            }
                            Repeater {
                                model: 2
                                delegate: Rectangle {
                                    required property int index
                                    x: Math.min(plot.width - 1, index === 0 ? plot.startX : plot.endX)
                                    visible: index === 0 ? plot.startHandle : plot.endHandle
                                    width: 1
                                    height: plot.height
                                    color: Theme.accent
                                    Rectangle { x: -2; y: 5; width: 5; height: 14; radius: 1; color: Theme.accent }
                                }
                            }
                            Rectangle {
                                x: root.ready ? Math.min(plot.width - 1, root.fraction(root.controller.position) * plot.width) : 0
                                width: 1
                                height: parent.height
                                visible: root.playheadVisible
                                color: Theme.warning
                                Rectangle { x: -3; y: 1; width: 7; height: 7; rotation: 45; color: Theme.warning }
                            }
                            Rectangle {
                                anchors.fill: parent
                                color: "transparent"
                                border.color: waveformFocus.activeFocus ? Theme.accent : Theme.border
                            }
                            Item {
                                anchors.fill: parent
                                visible: root.loading || !root.ready
                                ColumnLayout {
                                    anchors.centerIn: parent
                                    width: Math.min(parent.width - 24, 380)
                                    spacing: 8
                                    Label {
                                        Layout.fillWidth: true
                                        text: L10n.text(root.loading ? L10n.format("ui.AudioPane.opening", [root.controller.requestedName])
                                                                    : qsTrId("ui.AudioPane.select_audio_in_the_asset_list_and_choose_open_audio"))
                                        textFormat: Text.PlainText
                                        horizontalAlignment: Text.AlignHCenter
                                        wrapMode: Text.WrapAnywhere
                                        color: Theme.secondary
                                    }
                                    ProgressBar {
                                        Layout.fillWidth: true
                                        visible: root.loading
                                        indeterminate: visible
                                        Accessible.name: L10n.text(qsTrId("ui.AudioPane.audio_reading_progress"))
                                    }
                                    UiButton {
                                        Layout.alignment: Qt.AlignHCenter
                                        visible: root.loading
                                        text: L10n.text(qsTrId("ui.AudioPane.cancel_reading"))
                                        onClicked: root.controller.cancelLoad()
                                    }
                                }
                            }
                        }
                    }
                }

                Item {
                    id: overview
                    Layout.fillWidth: true
                    Layout.preferredHeight: 32
                    visible: root.zoomed
                    clip: true
                    Rectangle { anchors.fill: parent; color: Theme.background; border.color: Theme.border }
                    AudioWaveform { anchors.fill: parent; controller: root.controller; overview: true; color: Theme.secondary }
                    Rectangle {
                        x: root.duration > 0 ? root.viewStart / root.duration * parent.width : 0
                        width: root.duration > 0 ? root.span / root.duration * parent.width : 0
                        height: parent.height
                        color: Qt.alpha(Theme.accent, 0.10)
                        border.color: Theme.accent
                    }
                    Rectangle {
                        x: root.duration > 0 ? root.controller.position / root.duration * parent.width : 0
                        width: 1
                        height: parent.height
                        color: Theme.warning
                    }
                    MouseArea {
                        anchors.fill: parent
                        enabled: root.interactive
                        cursorShape: Qt.SizeHorCursor
                        property int edge: 0
                        property real originalStart: 0
                        property real originalEnd: 0
                        property real originX: 0
                        onPressed: mouse => {
                            waveformFocus.forceActiveFocus()
                            const left = root.viewStart / root.duration * width
                            const right = root.viewEnd / root.duration * width
                            edge = Math.abs(mouse.x - left) < 7 ? -1 : Math.abs(mouse.x - right) < 7 ? 1 : 0
                            if (edge === 0 && (mouse.x < left || mouse.x > right)) {
                                const center = mouse.x / width * root.duration
                                root.controller.setView(center - root.span / 2, center + root.span / 2)
                            }
                            originalStart = root.viewStart
                            originalEnd = root.viewEnd
                            originX = mouse.x
                        }
                        onPositionChanged: mouse => {
                            if (!pressed)
                                return
                            const delta = (mouse.x - originX) / width * root.duration
                            const minimum = root.controller.minimumViewSpan
                            if (edge < 0)
                                root.controller.setView(Math.min(originalStart + delta, originalEnd - minimum), originalEnd)
                            else if (edge > 0)
                                root.controller.setView(originalStart, Math.max(originalEnd + delta, originalStart + minimum))
                            else
                                root.controller.setView(originalStart + delta, originalEnd + delta)
                        }
                        onWheel: wheel => {
                            root.controller.zoom(Math.pow(1.2, wheel.angleDelta.y / 120), wheel.x / width * root.duration)
                            wheel.accepted = true
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.minimumHeight: 32
                    visible: root.ready
                    Label {
                        Layout.fillWidth: true
                        text: L10n.text(root.hasSelection
                            ? L10n.format("ui.AudioPane.selection_bounds", [root.controller.time(root.controller.selectionStart),
                                root.controller.time(root.controller.selectionEnd),
                                root.controller.time(root.controller.selectionEnd - root.controller.selectionStart)])
                            : root.hasStartMark ? L10n.format("ui.AudioPane.start_marked_at", [root.controller.time(root.controller.selectionStart)])
                                                : qsTrId("ui.AudioPane.drag_waveform_to_select"))
                        wrapMode: Text.WordWrap
                        color: root.hasSelection ? Theme.foreground : Theme.secondary
                        font.pixelSize: 12
                    }
                    UiButton {
                        objectName: "audioPreviewClearSelection"
                        visible: root.hasSelection || root.hasStartMark
                        enabled: root.interactive
                        flat: true
                        text: L10n.text(qsTrId("ui.AudioPane.clear_selection_range"))
                        onClicked: root.controller.clearSelection()
                    }
                }
            }

            Pane {
                id: detailsPane
                Layout.fillWidth: !audioBody.dockDetails
                Layout.preferredWidth: audioBody.dockDetails ? 240 : -1
                Layout.fillHeight: audioBody.dockDetails
                Layout.preferredHeight: audioBody.dockDetails ? -1 : 136
                visible: audioBody.showDetails
                padding: Theme.gutter
                background: Rectangle {
                    color: Theme.background
                    Rectangle {
                        width: audioBody.dockDetails ? 1 : parent.width
                        height: audioBody.dockDetails ? parent.height : 1
                        color: Theme.border
                    }
                }
                ColumnLayout {
                    anchors.fill: parent
                    spacing: 8
                    Label {
                        text: L10n.text(qsTrId("ui.AudioPane.source_details"))
                        font.weight: Font.DemiBold
                        color: Theme.foreground
                    }
                    ScrollView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        contentWidth: availableWidth
                        clip: true
                        TextArea {
                            text: detailsPane.visible ? [L10n.text(root.controller.info),
                                L10n.join(root.controller.diagnostics, "\n")].filter(value => value.length > 0).join("\n\n") : ""
                            textFormat: Text.PlainText
                            readOnly: true
                            selectByMouse: true
                            wrapMode: TextEdit.WrapAnywhere
                            color: Theme.secondary
                            background: null
                            padding: 0
                        }
                    }
                    UiButton {
                        objectName: "audioOriginalAsset"
                        enabled: root.interactive
                        text: L10n.text(qsTrId("ui.DataPreview.open_original"))
                        onClicked: root.originalAssetRequested()
                    }
                }
            }
        }

        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.border }

        Flow {
            id: footer
            Layout.fillWidth: true
            Layout.leftMargin: Theme.gutter
            Layout.rightMargin: Theme.gutter
            Layout.topMargin: 8
            Layout.bottomMargin: 8
            spacing: 8

            Row {
                id: transport
                spacing: 6
                UiButton {
                    objectName: "audioPreviewPlay"
                    width: Math.max(88, implicitWidth)
                    primary: true
                    text: L10n.text(root.ready && root.controller.playing ? qsTrId("ui.AnimationTimeline.pause")
                                                                      : root.hasSelection ? qsTrId("ui.AudioPane.play_selection")
                                                                                          : qsTrId("ui.AnimationTimeline.play"))
                    enabled: root.interactive
                    onClicked: root.togglePlayback()
                }
                UiButton {
                    objectName: "audioPreviewStop"
                    text: L10n.text(qsTrId("ui.AudioPane.stop"))
                    enabled: root.interactive
                    onClicked: root.controller.stop()
                }
                UiCheckBox {
                    objectName: "audioPreviewLoop"
                    anchors.verticalCenter: parent.verticalCenter
                    text: L10n.text(qsTrId("ui.AnimationTimeline.loop"))
                    enabled: root.interactive
                    checked: root.ready && root.controller.looping
                    onToggled: root.controller.setLoop(checked)
                }
            }
            Row {
                id: clockGroup
                spacing: 5
                UiTextField {
                    id: timeInput
                    width: Math.max(84, (root.durationText.length + 2) * 8)
                    enabled: root.interactive
                    horizontalAlignment: TextInput.AlignHCenter
                    font.family: "Consolas"
                    selectByMouse: true
                    Accessible.name: L10n.text(qsTrId("ui.AudioPane.go_to_time"))
                    ToolTip.visible: activeFocus
                    ToolTip.text: L10n.text(qsTrId("ui.AudioPane.seconds_minutes_seconds_hours_minutes_seconds"))
                    Binding on text {
                        when: !timeInput.activeFocus
                        value: root.ready ? root.controller.time(root.controller.position) : "0:00.000"
                        restoreMode: Binding.RestoreNone
                    }
                    onActiveFocusChanged: if (activeFocus) selectAll()
                    onAccepted: {
                        root.controller.seekText(text)
                        if (L10n.text(root.controller.timeError).length === 0)
                            waveformFocus.forceActiveFocus()
                    }
                }
                Label {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "/ " + root.durationText
                    font.family: "Consolas"
                    color: Theme.secondary
                }
            }
            Item {
                width: Math.max(zoom.width, Math.floor(footer.width - transport.width - clockGroup.width - 2 * footer.spacing))
                height: zoom.height
                Row {
                    id: zoom
                    anchors.right: parent.right
                    spacing: 6
                    UiButton {
                        objectName: "audioPreviewZoomSelection"
                        text: L10n.text(qsTrId("ui.AudioPane.zoom_selection"))
                        enabled: root.interactive && root.hasSelection
                        onClicked: root.zoomToSelection()
                    }
                    UiButton {
                        objectName: "audioPreviewFit"
                        text: L10n.text(qsTrId("ui.AudioPane.full_waveform"))
                        enabled: root.interactive && root.zoomed
                        onClicked: root.controller.fit()
                    }
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Theme.gutter
            Layout.rightMargin: Theme.gutter
            Layout.bottomMargin: visible ? 8 : 0
            visible: root.controller !== null && (L10n.text(root.controller.error).length > 0
                || L10n.text(root.controller.timeError).length > 0)
            spacing: 4

            Label {
                Layout.fillWidth: true
                visible: text.length > 0
                text: L10n.text(root.controller ? root.controller.error : "")
                textFormat: Text.PlainText
                wrapMode: Text.WrapAnywhere
                color: Theme.error
            }
            Label {
                Layout.fillWidth: true
                visible: text.length > 0
                text: L10n.text(root.controller ? root.controller.timeError : "")
                wrapMode: Text.WordWrap
                color: Theme.error
            }
        }
    }
}
