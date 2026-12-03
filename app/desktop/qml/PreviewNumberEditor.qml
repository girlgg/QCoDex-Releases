import QtQuick
import QtQuick.Controls

/** @brief 单一数值输入，范围填充、拖动及键盘输入共享同一当前值。 */
Item {
    id: root
    property string valueText: "0"
    property string label: ""
    property var minimum: null
    property var maximum: null
    property bool integer: false
    property bool sliderEnabled: false
    readonly property bool ranged: sliderEnabled && minimum !== null && maximum !== null && Number(maximum) > Number(minimum)
    readonly property real step: integer ? 1 : ranged ? (Number(maximum) - Number(minimum)) / 200 : Math.max(0.001, Math.abs(Number(valueText)) * 0.01)
    signal valueEdited(string text)
    signal editFinished()
    implicitHeight: 30
    implicitWidth: 110
    function valid(text) {
        if (!(integer ? /^[+-]?\d+$/.test(text) : /^[+-]?(?:\d+\.?\d*|\.\d+)(?:[eE][+-]?\d+)?$/.test(text))) return false
        const n = Number(text)
        return Number.isFinite(n) && (!integer || Number.isSafeInteger(n)) && (minimum === null || n >= Number(minimum)) && (maximum === null || n <= Number(maximum))
    }
    function change(n) {
        if (minimum !== null) n = Math.max(Number(minimum), n)
        if (maximum !== null) n = Math.min(Number(maximum), n)
        const text = integer ? String(Math.round(n)) : String(Number(n.toPrecision(9)))
        if (valid(text)) { entry.text = text; valueEdited(text) }
    }
    onValueTextChanged: if (!entry.activeFocus && !drag.pressed) entry.text = valueText
    Rectangle {
        anchors.fill: parent
        radius: 4
        color: Theme.raised
        border.color: entry.activeFocus || drag.pressed ? Theme.accent : Theme.border
        Rectangle {
            visible: root.ranged
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.margins: 1
            width: root.ranged ? Math.max(0, Math.min(1, (Number(entry.text) - Number(root.minimum)) / (Number(root.maximum) - Number(root.minimum)))) * (parent.width - 2) : 0
            color: Theme.selection
            radius: 3
        }
    }
    MouseArea {
        id: drag
        width: root.label.length ? 24 : 18
        height: parent.height
        cursorShape: Qt.SizeHorCursor
        property real startX
        property real startValue
        onPressed: mouse => { startX = mouse.x; startValue = Number(root.valueText) }
        onPositionChanged: mouse => { if (pressed) root.change(startValue + (mouse.x - startX) * root.step * (mouse.modifiers & Qt.ShiftModifier ? 0.1 : 1)) }
        onReleased: root.editFinished()
        onCanceled: root.editFinished()
        Label { anchors.centerIn: parent; text: root.label || "↔"; color: Theme.secondary; font.pixelSize: 11 }
        Accessible.ignored: true
    }
    TextInput {
        id: entry
        objectName: root.objectName + ".input"
        anchors.left: drag.right
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.rightMargin: 6
        text: root.valueText
        color: Theme.foreground
        font.pixelSize: 12
        selectByMouse: true
        clip: true
        activeFocusOnTab: true
        Accessible.name: root.Accessible.name
        onTextEdited: if (root.valid(text)) root.valueEdited(text)
        onEditingFinished: { if (!root.valid(text)) text = root.valueText; root.editFinished() }
        Keys.onUpPressed: { root.change(Number(text) + root.step); root.editFinished() }
        Keys.onDownPressed: { root.change(Number(text) - root.step); root.editFinished() }
        Keys.onEscapePressed: { text = root.valueText; focus = false }
    }
}
