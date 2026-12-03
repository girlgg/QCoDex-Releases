import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    property string title: L10n.text("")
    property string keywords: ""
    property string filter: ""
    property bool available: true
    property bool expanded: true
    readonly property bool matches: filter.trim().length === 0 || (title + " " + keywords).toLowerCase().includes(filter.trim().toLowerCase())
    default property alias content: body.data
    visible: available && matches
    spacing: 0
    Layout.fillWidth: true
    UiButton {
        Layout.fillWidth: true
        implicitHeight: 29
        padding: 5
        flat: true
        text: L10n.text(root.title)
        Accessible.name: L10n.text(root.title + (root.expanded ? qsTrId("ui.ViewportDetailsSection.collapse") : qsTrId("ui.ViewportDetailsSection.expand")))
        onClicked: root.expanded = !root.expanded
        contentItem: RowLayout {
            spacing: 6
            UiIcon { name: root.expanded || root.filter.length > 0 ? "down" : "right"; width: 12; height: 12 }
            Label { text: L10n.text(root.title); font.pixelSize: 12; font.weight: Font.DemiBold; color: Theme.foreground; Layout.fillWidth: true }
        }
        background: Rectangle { color: Theme.hover; border.color: parent.visualFocus ? Theme.accent : "transparent" }
    }
    ColumnLayout {
        id: body
        visible: root.expanded || root.filter.length > 0
        Layout.fillWidth: true
        Layout.margins: 8
        spacing: 6
    }
    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.border }
}
