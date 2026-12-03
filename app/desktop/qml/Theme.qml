pragma Singleton
import QtQuick

QtObject {
    property bool dark: false
    readonly property color background: dark ? "#17191e" : "#f3f4f7"
    readonly property color panel: dark ? "#1e2026" : "#fcfcfd"
    readonly property color raised: dark ? "#262930" : "#ffffff"
    readonly property color hover: dark ? "#30343d" : "#eef0f5"
    readonly property color foreground: dark ? "#ebeef5" : "#242936"
    readonly property color secondary: dark ? "#a6adbd" : "#626b7c"
    readonly property color disabled: dark ? "#737d8f" : "#8a93a3"
    readonly property color border: dark ? "#323640" : "#e2e5ec"
    readonly property color inputBorder: dark ? "#555e70" : "#98a1b2"
    readonly property color accent: dark ? "#a4b5ff" : "#405dce"
    readonly property color accentText: dark ? "#171e39" : "#ffffff"
    readonly property color selection: dark ? "#303a59" : "#e9edff"
    readonly property color success: dark ? "#6ecb9c" : "#27815a"
    readonly property color warning: dark ? "#e6ba70" : "#8a5f19"
    readonly property color error: dark ? "#ff8d97" : "#c0394b"
    readonly property color errorSurface: dark ? "#482a33" : "#fdecef"
    readonly property color shadow: dark ? "#50000000" : "#160e172b"
    readonly property int gutter: 12
}
