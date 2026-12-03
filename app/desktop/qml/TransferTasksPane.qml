import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ListView {
    id: root
    required property var tasks
    model: tasks
    clip: true
    reuseItems: true
    spacing: 8
    ScrollBar.vertical: ScrollBar {}
    delegate: Rectangle {
        id: row
        required property int index
        required property string taskId
        required property bool taskPausable
        required property bool taskPaused
        required property bool taskPauseRequested
        required property real taskElapsed
        required property real taskCompleted
        required property var taskTotal
        required property var taskUnit
        required property var taskStageId
        required property var taskStage
        required property int taskStageNumber
        required property int taskStageCount
        required property var taskTiming
        required property var taskSteps
        required property var taskTitle
        required property var taskDetail
        required property var taskState
        required property var taskStateCode
        required property bool taskActive
        required property bool taskCancelRequested
        required property bool taskCancellable
        required property real taskProgress
        required property bool noticeHasProgress
        required property var taskWires
        property bool expanded: false
        width: root.width
        implicitHeight: contents.implicitHeight + 24
        radius: 7
        color: Theme.panel
        ListView.onReused: expanded = false
        ColumnLayout {
            id: contents
            x: 12
            y: 12
            width: parent.width - 24
            spacing: 8
            RowLayout {
                Layout.fillWidth: true
                Label { text: L10n.text(row.taskTitle); font.weight: Font.DemiBold; color: Theme.foreground; wrapMode: Text.WrapAnywhere; Layout.fillWidth: true }
                Label { text: L10n.text(row.taskState); font.pixelSize: 12; color: row.taskStateCode === "failed" ? Theme.error : row.taskStateCode === "warning" ? Theme.warning : row.taskStateCode === "succeeded" ? Theme.success : row.taskActive ? Theme.accent : Theme.secondary }
                UiButton {
                    text: L10n.text(row.taskPaused ? qsTrId("ui.TaskList.resume") : row.taskPauseRequested ? qsTrId("ui.TaskList.pausing") : qsTrId("ui.TaskList.pause"))
                    flat: true
                    visible: row.taskPausable
                    enabled: !row.taskPauseRequested || row.taskPaused
                    onClicked: row.taskPaused ? root.tasks.resume(row.taskId) : root.tasks.pause(row.taskId)
                }
                UiButton {
                    text: L10n.text(row.taskCancelRequested ? qsTrId("ui.Main.cancelling") : qsTrId("ui.CharactersPane.cancel"))
                    flat: true
                    visible: row.taskActive && row.taskCancellable
                    enabled: !row.taskCancelRequested
                    Accessible.name: L10n.text(L10n.format("ui.TransferTasksPane.cancel", [row.taskTitle]))
                    onClicked: root.tasks.cancel(row.taskId)
                }
                UiToolButton {
                    iconName: "close"
                    text: L10n.text(qsTrId("ui.Notifications.dismiss"))
                    Accessible.name: L10n.text(L10n.format("ui.Notifications.dismiss_title", [row.taskTitle]))
                    onClicked: root.tasks.dismiss(row.taskId)
                }
            }
            Label { visible: text.length > 0; text: (row.taskStage.length ? L10n.text(row.taskStage) + " · " : "") + L10n.text(row.taskDetail); font.pixelSize: 12; color: Theme.secondary; Layout.fillWidth: true; wrapMode: Text.WrapAnywhere }
            Label {
                visible: row.noticeHasProgress
                text: (row.taskStageCount ? L10n.text(L10n.format("ui.TaskList.stageCount", [row.taskStageNumber, row.taskStageCount])) + " · " : "") + row.taskCompleted + (row.taskTotal !== undefined && row.taskTotal !== null ? " / " + row.taskTotal : "") + " " + L10n.text(row.taskUnit) + " · " + row.taskElapsed.toFixed(1) + " s"
                color: Theme.secondary
                font.pixelSize: 12
                wrapMode: Text.WrapAnywhere
                Layout.fillWidth: true
            }
            ProgressBar {
                Layout.fillWidth: true
                visible: row.noticeHasProgress && (row.taskActive || row.taskProgress >= 0)
                indeterminate: row.taskProgress < 0 && !row.taskPaused && !row.taskPauseRequested
                value: Math.max(0, row.taskProgress)
                Accessible.name: L10n.text(L10n.format("ui.TransferTasksPane.asset_reading_progress", [row.taskTitle]))
            }
            UiToolButton {
                visible: row.noticeHasProgress
                text: L10n.text(qsTrId("ui.TaskList.details"))
                onClicked: row.expanded = !row.expanded
                Accessible.name: L10n.text(text)
            }
            Label {
                visible: row.expanded
                text: L10n.text(L10n.format("ui.TaskList.timing", [(row.taskTiming.queueMs / 1000).toFixed(1), (row.taskTiming.dependencyMs / 1000).toFixed(1), (row.taskTiming.quotaMs / 1000).toFixed(1), (row.taskTiming.activeMs / 1000).toFixed(1), (row.taskTiming.pausedMs / 1000).toFixed(1)]))
                color: Theme.secondary
                wrapMode: Text.WrapAnywhere
                Layout.fillWidth: true
            }
            Repeater {
                model: row.expanded ? row.taskSteps : []
                Label { required property var modelData; text: L10n.text(modelData.name) + " · " + L10n.text(modelData.detail); color: Theme.secondary; wrapMode: Text.WrapAnywhere; Layout.fillWidth: true }
            }
            Repeater {
                model: row.expanded ? row.taskWires : row.taskWires.slice(0, 1)
                ColumnLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    Label { text: L10n.text(modelData.name + " · " + modelData.key + "\n" + modelData.detail); color: Theme.secondary; wrapMode: Text.WrapAnywhere; Layout.fillWidth: true }
                    ProgressBar { Layout.fillWidth: true; indeterminate: modelData.progress < 0; value: Math.max(0, modelData.progress); Accessible.name: L10n.text(L10n.format("ui.TransferTasksPane.received_byte_progress", [modelData.key])) }
                }
            }
        }
    }
}
