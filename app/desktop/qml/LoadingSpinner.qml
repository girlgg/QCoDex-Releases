import QtQuick

/** @brief 以渲染动画旋转圆弧，仅在所属提示可见且忙碌时运行。 */
Item {
    id: root
    property bool running: false
    property color color: Theme.accent
    implicitWidth: 28
    implicitHeight: 28
    Accessible.ignored: true
    Canvas {
        id: ring
        anchors.fill: parent
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            ctx.strokeStyle = root.color
            ctx.lineWidth = 2
            ctx.lineCap = "round"
            ctx.beginPath()
            ctx.arc(width / 2, height / 2, Math.max(0, Math.min(width, height) / 2 - 3), 0, Math.PI * 1.5)
            ctx.stroke()
        }
        Connections { target: root; function onColorChanged() { ring.requestPaint() } }
        RotationAnimator on rotation {
            from: 0
            to: 360
            duration: 900
            loops: Animation.Infinite
            running: root.running && root.visible
        }
    }
}
