import QtQuick
import QtQuick.Shapes

Item {
    id: root
    property string name: ""
    property color ink: Theme.secondary
    readonly property var paths: ({
        eye: "M2 12Q12 0 22 12Q12 24 2 12ZM16 12A4 4 0 1 1 8 12A4 4 0 1 1 16 12",
        eyeOff: "M3 3L21 21M9 5Q16 3 22 12L18 16M6 7L2 12Q8 20 15 19M9 9A4 4 0 0 0 15 15",
        frame: "M3 9V3H9M15 3H21V9M21 15V21H15M9 21H3V15M8 8H16V16H8Z",
        inspector: "M3 4H21V20H3ZM15 4V20M17 8H19M17 12H19M17 16H19",
        info: "M21 12A9 9 0 1 1 3 12A9 9 0 1 1 21 12M12 11V17M12 7H12.01",
        event: "M12 3L21 12L12 21L3 12Z",
        check: "M5 12L9.5 16.5L19 7",
        close: "M6 6L18 18M18 6L6 18",
        minimize: "M5 12H19",
        maximize: "M5 5H19V19H5Z",
        left: "M14.5 6L8.5 12L14.5 18",
        right: "M9.5 6L15.5 12L9.5 18",
        down: "M6 9L12 15L18 9",
        up: "M6 15L12 9L18 15",
        search: "M17 10.5A6.5 6.5 0 1 1 4 10.5A6.5 6.5 0 1 1 17 10.5M15.5 15.5L20 20",
        filter: "M4 5H20L14 12V18L10 20V12Z",
        list: "M8 6H20M8 12H20M8 18H20M4 6H4.01M4 12H4.01M4 18H4.01",
        assembly: "M3 3H10V10H3ZM14 3H21V10H14ZM3 14H10V21H3ZM14 14H21V21H14Z",
        model: "M12 3L21 8V17L12 22L3 17V8ZM3 8L12 13L21 8M12 13V22",
        person: "M16 7A4 4 0 1 1 8 7A4 4 0 1 1 16 7M5 21V19A7 6 0 0 1 19 19V21",
        weapon: "M3 8H21V13H14L12 20H7L9 13H3ZM17 8V4",
        animation: "M4 4H20V20H4ZM4 8H20M4 16H20M10 10L14 12L10 14Z",
        camera: "M3 6H16V18H3ZM16 10L21 7V17L16 14",
        play: "M8 5L19 12L8 19Z",
        pause: "M9 5V19M15 5V19",
        repeat: "M4 11V8Q4 6 6 6H19M16 3L19 6L16 9M20 13V16Q20 18 18 18H5M8 15L5 18L8 21",
        map: "M3 6L9 3L15 6L21 3V18L15 21L9 18L3 21ZM9 3V18M15 6V21",
        sun: "M16 12A4 4 0 1 1 8 12A4 4 0 1 1 16 12M12 2V4M12 20V22M2 12H4M20 12H22M4.93 4.93L6.34 6.34M17.66 17.66L19.07 19.07M4.93 19.07L6.34 17.66M17.66 6.34L19.07 4.93",
        moon: "M20.5 13.1A8.5 8.5 0 0 1 10.9 3.5A8.5 8.5 0 1 0 20.5 13.1Z",
        settings: "M9.4 3L9 5.3L7.5 6.2L5.3 5.4L2.7 9.9L4.5 11.4V13L2.7 14.5L5.3 19L7.5 18.2L9 19.1L9.4 21.4H14.6L15 19.1L16.5 18.2L18.7 19L21.3 14.5L19.5 13V11.4L21.3 9.9L18.7 5.4L16.5 6.2L15 5.3L14.6 3ZM15.5 12.2A3.5 3.5 0 1 1 8.5 12.2A3.5 3.5 0 1 1 15.5 12.2",
        refresh: "M20 10A8 8 0 0 0 5.5 6L3 9M3 4V9H8M4 14A8 8 0 0 0 18.5 18L21 15M16 15H21V20",
        more: "M5 12H5.5M11.75 12H12.25M18.5 12H19",
        grip: "M9 5H9.1M15 5H15.1M9 12H9.1M15 12H15.1M9 19H9.1M15 19H15.1",
        tasks: "M8 6H20M8 12H20M8 18H16M3 6L4 7L6 4M3 12L4 13L6 10M3 18H5",
        game: "M7 7H17Q20 7 21 12L22 17Q22 20 19 19L15 16H9L5 19Q2 20 2 17L3 12Q4 7 7 7ZM6 11V15M4 13H8M16 11H16.1M19 14H19.1",
        memory: "M7 7H17V17H7ZM10 10H14V14H10ZM9 3V7M15 3V7M9 17V21M15 17V21M3 9H7M3 15H7M17 9H21M17 15H21",
        download: "M12 3V15M7 10L12 15L17 10M4 15V20H20V15",
        names: "M4 4H10Q12 4 12 6Q12 4 14 4H20V20H14Q12 20 12 22Q12 20 10 20H4ZM12 6V20M7 8H9M15 8H17M7 12H9M15 12H17",
        folder: "M3 7V5H10L12 7H21V20H3ZM3 10H21",
        plus: "M12 5V19M5 12H19",
        firstFrame: "M5 4V20M19 5L9 12L19 19Z",
        lastFrame: "M19 4V20M5 5L15 12L5 19Z"
    })
    implicitWidth: 18
    implicitHeight: 18
    width: 18
    height: 18
    Accessible.ignored: true
    Shape {
        anchors.fill: parent
        ShapePath {
            strokeColor: root.ink
            strokeWidth: 1.65
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            scale: Qt.size(root.width / 24, root.height / 24)
            PathSvg {
                path: root.paths[root.name] || "M5 5H19V19H5Z"
            }
        }
    }
}
