import QtQuick

/** @brief 仅解释当前拥有者交付的事件进度，整体与局部计数保持各自单位，不查询任务或读取资产。 */
QtObject {
    property var progress: ({})
    property bool busy: false
    property string errorText: ""
    property string fallbackText: ""
    property string subjectText: ""
    property bool normalOnly: false
    readonly property var current: normalOnly && progress.active !== true ? ({}) : progress
    readonly property bool hasStatus: busy || (!normalOnly && (errorText.length > 0 || progress.state === 2 || progress.state === 3))

    function byteSize(bytes) {
        const units = ["B", "KiB", "MiB", "GiB"]
        let unit = 0
        while (bytes >= 1024 && unit < units.length - 1) {
            bytes /= 1024
            ++unit
        }
        return bytes.toFixed(unit === 0 ? 0 : 1) + " " + units[unit]
    }

    function readableCount(step) {
        const completed = step.completed || 0
        const knownTotal = step.total !== undefined && step.total !== null
        if (step.unit === "bytes") {
            if (knownTotal) return byteSize(completed) + " / " + byteSize(step.total)
            return completed > 0 ? byteSize(completed) : ""
        }
        const unit = L10n.text(step.unitLabel || step.unit || "")
        if (knownTotal) {
            return L10n.format("ui.Loading.current_count", [String(completed) + " / " + step.total, unit]).trim()
        }
        return completed > 0 && unit.length > 0 ? L10n.format("ui.Loading.completed_count", [String(completed), unit]) : ""
    }
    readonly property string heading: {
        if (!hasStatus) return ""
        const operation = L10n.text(current.title || fallbackText)
        const title = subjectText.length > 0 && !operation.includes(subjectText) ? subjectText + " · " + operation : operation
        const status = busy ? "" : errorText.length > 0 && progress.state !== 3 ? L10n.text(qsTrId("ui.TransferTasksPane.failed")) : L10n.text(progress.status || "")
        return [title, status].filter(text => text.length > 0).join(" · ")
    }
    readonly property string detail: {
        if (!normalOnly && errorText.length > 0) return errorText
        if (!normalOnly && current.failure) return L10n.text(current.failure)
        if (!hasStatus) return ""
        const stage = busy ? L10n.text(current.stageLabel || "") : ""
        const rawMessage = L10n.text(current.detail || "")
        const message = rawMessage === L10n.text(current.title || "") ? "" : rawMessage
        const parts = stage.length > 0 && stage !== message ? [stage, message] : [message]
        parts.push(readableCount(current))
        for (const step of current.steps || []) {
            if (step.id === current.stage + ".stream" || (step.unit === "parts" && current.unit !== "parts")) {
                const count = readableCount(step)
                if (count.length > 0) parts.push(L10n.text(step.name) + " " + count)
            }
        }
        return parts.filter(text => text.length > 0).join(" · ")
    }
}
