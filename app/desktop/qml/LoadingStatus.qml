import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    color: "transparent"
    property var progress: ({})
    property bool busy: false
    property bool singleLine: false
    property string errorText: ""
    property string fallbackText: ""
    property string subjectText: ""
    property bool canCancel: false
    property bool canRetry: false
    readonly property bool hasStatus: busy || errorText.length > 0 || progress.id !== undefined || fallbackText.length > 0
    readonly property string heading: {
        if (!hasStatus) return ""
        const operation = L10n.text(progress.title || fallbackText)
        const title = subjectText.length > 0 && !operation.includes(subjectText) ? subjectText + " · " + operation : operation
        const status = errorText.length > 0 && progress.state !== 3 ? L10n.text(qsTrId("ui.TransferTasksPane.failed")) : L10n.text(progress.status || "")
        return [title, status].filter(text => text.length > 0).join(" · ")
    }
    readonly property string detail: {
        if (errorText.length > 0) return errorText
        if (progress.failure) return L10n.text(progress.failure)
        if (!hasStatus) return ""
        const stage = busy ? L10n.text(progress.stageLabel || "") : ""
        const rawMessage = L10n.text(progress.detail || "")
        const message = rawMessage === L10n.text(progress.title || "") ? "" : rawMessage
        const parts = stage.length > 0 && stage !== message ? [stage, message] : [message]
        if (progress.total !== undefined && progress.total !== null || progress.unit && (busy || progress.completed > 0)) {
            const count = String(progress.completed || 0) + (progress.total !== undefined && progress.total !== null ? " / " + progress.total : " · " + L10n.text(qsTrId("ui.Loading.total_unknown")))
            parts.push(L10n.format("ui.Loading.current_count", [count, L10n.text(progress.unitLabel || progress.unit || "")]))
        }
        for (const step of progress.steps || []) {
            if (step.unit === "parts" && progress.unit !== "parts" && (busy || step.completed > 0 || step.total !== undefined && step.total !== null)) {
                parts.push(L10n.text(step.name) + " " + step.completed + (step.total !== undefined && step.total !== null ? " / " + step.total : " · " + L10n.text(qsTrId("ui.Loading.total_unknown"))))
            }
        }
        return parts.filter(text => text.length > 0).join(" · ")
    }
    signal cancelRequested()
    signal retryRequested()
    implicitHeight: singleLine ? 22 : 44
    height: implicitHeight
    Layout.minimumHeight: implicitHeight
    Layout.maximumHeight: implicitHeight
    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 8
        anchors.rightMargin: 8
        spacing: 8
        ColumnLayout {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            spacing: 2
            Label {
                objectName: root.objectName + ".title"
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Accessible.role: root.singleLine && (root.errorText.length > 0 || root.progress.state === 2) ? Accessible.AlertMessage : Accessible.StaticText
                text: root.singleLine ? [root.heading, root.detail].filter(text => text.length > 0).join(" · ") : root.heading
                textFormat: Text.PlainText
                elide: Text.ElideMiddle
                color: root.singleLine && (root.errorText.length > 0 || root.progress.state === 2) ? Theme.error : Theme.secondary
                font.pixelSize: 12
                ToolTip.visible: headingHover.hovered && truncated
                ToolTip.text: text
                HoverHandler { id: headingHover }
            }
            Label {
                objectName: root.objectName + ".detail"
                visible: !root.singleLine
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: root.detail
                textFormat: Text.PlainText
                elide: Text.ElideMiddle
                color: root.errorText.length > 0 || root.progress.state === 2 ? Theme.error : Theme.secondary
                font.pixelSize: 12
                Accessible.role: root.progress.state === 2 ? Accessible.AlertMessage : Accessible.StaticText
                ToolTip.visible: detailHover.hovered && truncated
                ToolTip.text: text
                HoverHandler { id: detailHover }
            }
        }
        UiToolButton {
            objectName: root.objectName + ".cancel"
            Layout.minimumHeight: 22
            Layout.maximumHeight: root.singleLine ? 22 : 32
            text: L10n.text(qsTrId("ui.CharactersPane.cancel"))
            visible: root.canCancel
            enabled: root.progress.cancellable === true && !root.progress.cancelRequested
            onClicked: root.cancelRequested()
        }
        UiToolButton {
            objectName: root.objectName + ".retry"
            Layout.minimumHeight: 22
            Layout.maximumHeight: root.singleLine ? 22 : 32
            text: L10n.text(qsTrId("ui.Loading.retry"))
            visible: root.canRetry
            onClicked: root.retryRequested()
        }
    }
}
