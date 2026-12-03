import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/** @brief 渲染预览下方的临时序列及同一轨道的事件时间轴。 */
Pane {
    id: root
    required property var configuration
    readonly property var playback: configuration.playback
    readonly property bool playbackBusy: configuration.busy || playback.busy
    readonly property bool canTogglePlayback: playback.ready && !playbackBusy && configuration.duration > 0
    readonly property bool trackDrilled: timeline.detailKey.length > 0
    readonly property var eventOccurrences: timeline.eventOccurrences
    property int previousTrackCount: 0
    property bool compact: false
    signal editingRequested()
    signal trackDetailRequested()
    signal resized(real delta)
    signal closeRequested()

    function seekTimeline(position) { configuration.seek(position) }
    function togglePlayback() { if (canTogglePlayback) playback.togglePlay() }
    onVisibleChanged: playback.setVisible(visible)
    Component.onCompleted: playback.setVisible(visible)
    padding: 5
    implicitHeight: actions.implicitHeight + topPadding + bottomPadding
    background: Rectangle { color: Theme.panel; border.color: Theme.border }
    MouseArea {
        parent: root
        anchors.top: parent.top
        width: parent.width
        height: 5
        z: 3
        cursorShape: Qt.SplitVCursor
        property real origin: 0
        onPressed: mouse => origin = mapToItem(root.parent, mouse.x, mouse.y).y
        onPositionChanged: mouse => {
            if (!pressed) return
            const y = mapToItem(root.parent, mouse.x, mouse.y).y
            root.resized(origin - y)
            origin = y
        }
    }
    Keys.onPressed: event => {
        if (!root.playback.ready || root.playbackBusy) return
        switch (event.key) {
        case Qt.Key_Left: root.seekTimeline(root.configuration.time - 1 / 30); break
        case Qt.Key_Right: root.seekTimeline(root.configuration.time + 1 / 30); break
        case Qt.Key_Home: root.playback.rewind(); break
        case Qt.Key_End: root.seekTimeline(root.configuration.duration); break
        default: return
        }
        event.accepted = true
    }
    contentItem: ColumnLayout {
        spacing: 3
        RowLayout {
            id: actions
            Layout.fillWidth: true
            spacing: 3
            UiButton {
                objectName: "animationTrackBack"
                visible: root.trackDrilled
                text: L10n.text(qsTrId("ui.AnimationEvents.back_to_tracks"))
                onClicked: timeline.closeTrack()
            }
            Label {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: root.trackDrilled ? timeline.detailRow?.label || "" : L10n.text(qsTrId("ui.AnimationPanel.sequence"))
                elide: Text.ElideRight
                textFormat: Text.PlainText
                font.weight: Font.DemiBold
            }
            UiToolButton {
                objectName: "animationPlay"
                iconName: root.playback.playing ? "pause" : "play"
                text: L10n.text(root.playback.playing ? qsTrId("ui.AnimationTimeline.pause") : qsTrId("ui.AnimationTimeline.play"))
                enabled: root.canTogglePlayback
                onClicked: root.togglePlayback()
            }
            UiToolButton {
                objectName: "animationLoop"
                iconName: "repeat"
                text: L10n.text(qsTrId("ui.AnimationTimeline.loop"))
                checkable: true
                checked: root.playback.looping
                onClicked: root.playback.looping = checked
            }
            UiToolButton { text: L10n.text(qsTrId("ui.AnimationPanel.fit")); iconName: "frame"; onClicked: timeline.fit() }
            UiToolButton { text: L10n.text(qsTrId("ui.AnimationPanel.zoom_out")); iconName: "minimize"; onClicked: timeline.rescale(0.8) }
            UiToolButton { text: L10n.text(qsTrId("ui.AnimationPanel.zoom_in")); iconName: "plus"; onClicked: timeline.rescale(1.25) }
            UiToolButton { text: L10n.text(qsTrId("ui.AnimationPanel.collapse")); iconName: root.compact ? "up" : "down"; onClicked: root.compact = !root.compact }
            UiToolButton { text: L10n.text(qsTrId("ui.AnimationPanel.close")); iconName: "close"; onClicked: root.closeRequested() }
        }
        Label {
            Layout.fillWidth: true
            visible: !root.compact && text.length > 0
            text: L10n.text(root.configuration.error || root.playback.error || root.playback.audioError ||
                (root.configuration.ready && root.configuration.objects.length === 0 ? qsTrId("ui.AnimationPanel.waiting_model") : ""))
            color: Theme.secondary
            wrapMode: Text.WordWrap
        }
        AnimationTracks {
            id: timeline
            objectName: "animationTracks"
            visible: !root.compact
            controller: root.configuration
            cursor: root.configuration.time
            duration: root.configuration.duration
            onRowSelected: if (!root.trackDrilled) root.editingRequested()
            onTrackOpened: root.trackDetailRequested()
            onEventSelected: root.trackDetailRequested()
            onSeekRequested: position => root.seekTimeline(position)
        }
    }
    Connections {
        target: root.configuration
        function onProjectChanged() {
            if (timeline.detailKey.length && !timeline.detailRow) timeline.closeTrack()
            const count = root.configuration.tracks.length
            if (count > 0 && root.previousTrackCount === 0) Qt.callLater(timeline.fit)
            root.previousTrackCount = count
        }
    }
}
