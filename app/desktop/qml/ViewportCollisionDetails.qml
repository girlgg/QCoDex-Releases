import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var viewport
    property string filter: ""
    signal sourceRequested()
    readonly property var rows: viewport ? viewport.collisionRows : []
    readonly property var selected: viewport && viewport.collisionSelection
        ? rows[viewport.collisionSelection - 1] : null
    readonly property string query: filter.trim().toLowerCase()
    spacing: 4

    Component {
        id: entries
        ListView {
            id: list
            property bool constraints: false
            readonly property var selectedId: root.viewport ? root.viewport.collisionSelection : 0
            Layout.fillWidth: true
            implicitHeight: Math.min(208, count * 32)
            clip: true
            reuseItems: true
            model: root.rows.filter(row => row.constraint === list.constraints &&
                (!root.query || (row.name + " " + row.type).toLowerCase().includes(root.query)))
            onSelectedIdChanged: {
                let index = model.findIndex(row => row.id === selectedId)
                if (index >= 0)
                    positionViewAtIndex(index, ListView.Contain)
            }
            delegate: ItemDelegate {
                required property var modelData
                width: ListView.view.width
                height: 32
                highlighted: list.selectedId === modelData.id
                text: modelData.name + (modelData.type ? "  ·  " + modelData.type : "")
                Accessible.name: text
                onClicked: root.viewport.collisionSelection = modelData.id
                contentItem: Text {
                    text: parent.text
                    color: parent.highlighted ? Theme.accent : Theme.foreground
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                }
                background: Rectangle {
                    color: parent.highlighted ? Theme.selection : parent.hovered ? Theme.hover : "transparent"
                    border.width: parent.visualFocus ? 1 : 0
                    border.color: Theme.accent
                }
            }
            ScrollBar.vertical: ScrollBar {}
        }
    }
    ViewportDetailsSection {
        title: qsTrId("ui.Collision.geometry")
        available: root.rows.some(row => !row.constraint)
        Loader {
            Layout.fillWidth: true
            sourceComponent: entries
            Layout.preferredHeight: item ? item.implicitHeight : 0
        }
    }
    ViewportDetailsSection {
        title: qsTrId("ui.Collision.constraints")
        available: root.rows.some(row => row.constraint)
        Loader {
            Layout.fillWidth: true
            sourceComponent: entries
            Layout.preferredHeight: item ? item.implicitHeight : 0
            onLoaded: item.constraints = true
        }
    }
    ViewportDetailsSection {
        title: qsTrId("ui.Collision.selection")
        available: !!root.selected
        Label {
            Layout.fillWidth: true
            text: root.selected ? root.selected.name : ""
            color: Theme.foreground
            wrapMode: Text.WrapAnywhere
        }
        Repeater {
            model: root.selected ? [
                [qsTrId("ui.Collision.type"), root.selected.type],
                [qsTrId("ui.Collision.bodyA"), root.selected.bodyA],
                [qsTrId("ui.Collision.bodyB"), root.selected.bodyB],
                [qsTrId("ui.Collision.limits"), root.selected.limits],
                [qsTrId("ui.Collision.position"), root.selected.position],
                [qsTrId("ui.Collision.radius"), root.selected.radius]
            ].filter(row => row[1] !== undefined && row[1] !== null && row[1] !== "") : []
            RowLayout {
                required property var modelData
                Layout.fillWidth: true
                Label {
                    text: L10n.text(modelData[0])
                    color: Theme.secondary
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                }
                Label {
                    text: String(modelData[1])
                    color: Theme.foreground
                    Layout.maximumWidth: Math.max(80, parent.width * 0.66)
                    horizontalAlignment: Text.AlignRight
                    wrapMode: Text.WrapAnywhere
                }
            }
        }
        Label {
            Layout.fillWidth: true
            visible: !!root.selected && !root.selected.drawable
            text: L10n.text(qsTrId("ui.Collision.geometry_unavailable"))
            color: Theme.secondary
            wrapMode: Text.WordWrap
        }
    }
    Label {
        Layout.fillWidth: true
        Layout.margins: 6
        visible: root.viewport && !root.viewport.collisionAligned && root.rows.length > 0
        text: L10n.text(qsTrId("ui.Collision.unaligned"))
        color: Theme.secondary
        wrapMode: Text.WordWrap
    }
    UiButton {
        Layout.margins: 6
        text: qsTrId("ui.Collision.original")
        visible: root.rows.length > 0
        onClicked: root.sourceRequested()
    }
}
