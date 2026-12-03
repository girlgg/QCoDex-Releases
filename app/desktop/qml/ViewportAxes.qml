import QtQuick
import QtQuick.Controls

Item {
    id: root
    required property var viewport
    readonly property var axes: viewport ? viewport.navigationAxes : []
    implicitWidth: 92
    implicitHeight: 92
    Accessible.name: L10n.text(qsTrId("ui.ViewportAxes.axis_navigation_drag_the_empty_area_to_rotate_the_view"))
    Canvas {
        id: lines
        anchors.fill: parent
        onPaint: {
            const context = getContext("2d")
            context.clearRect(0, 0, width, height)
            const ordered = root.axes.filter(axis => axis.axis % 2 === 0).slice().sort((a, b) => a.depth - b.depth)
            for (const axis of ordered) {
                context.beginPath()
                context.strokeStyle = [ViewportStyle.xAxis, ViewportStyle.yAxis, ViewportStyle.zAxis][Math.floor(axis.axis / 2)]
                context.lineWidth = 2
                context.moveTo(width / 2, height / 2)
                context.lineTo(width / 2 + axis.x * 31, height / 2 + axis.y * 31)
                context.stroke()
            }
        }
    }
    onAxesChanged: lines.requestPaint()
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton
        property point previous
        onPressed: mouse => { previous = Qt.point(mouse.x, mouse.y) }
        onPositionChanged: mouse => { if (pressed && root.viewport) { root.viewport.cameraInput("orbit", mouse.x - previous.x, mouse.y - previous.y); previous = Qt.point(mouse.x, mouse.y) } }
    }
    Repeater {
        model: root.axes
        delegate: UiToolButton {
            required property var modelData
            readonly property bool positive: modelData.axis % 2 === 0
            readonly property color axisColor: [ViewportStyle.xAxis, ViewportStyle.yAxis, ViewportStyle.zAxis][Math.floor(modelData.axis / 2)]
            x: root.width / 2 + modelData.x * 31 - width / 2
            y: root.height / 2 + modelData.y * 31 - height / 2
            z: modelData.depth + 2
            width: positive ? 24 : 19
            height: width
            text: L10n.text(modelData.label)
            Accessible.name: L10n.text(L10n.format("ui.ViewportAxes.view_along_axis", [modelData.label]))
            contentItem: Text { text: L10n.text(positive ? modelData.label.substring(1) : "−"); font.pixelSize: 12; font.weight: Font.DemiBold; color: "#182334"; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
            background: Rectangle { radius: width / 2; color: parent.axisColor; opacity: parent.positive || parent.hovered ? 1 : 0.7; border.color: parent.visualFocus || parent.hovered ? ViewportStyle.foreground : "#172033"; border.width: parent.visualFocus ? 2 : 1 }
            onClicked: if (root.viewport) { root.viewport.alignCamera(modelData.axis); root.viewport.forceActiveFocus() }
        }
    }
}
