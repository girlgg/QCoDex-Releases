import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Pane {
    id: root
    required property var details
    padding: Theme.gutter
    background: Rectangle { color: Theme.panel }
    ColumnLayout {
        anchors.fill: parent
        spacing: 16
        Label { text: L10n.text(qsTrId("ui.InspectorPane.details")); font.bold: true }
        Label {
            objectName: "providerTitle"
            text: L10n.text(root.details.title || qsTrId("ui.InspectorPane.select_a_source_to_view_details"))
            font.pixelSize: 18
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }
        Label {
            text: L10n.text(root.details.title
                ? L10n.format("ui.InspectorPane.status_supported_asset_formats", [root.details.status, root.details.formatCount]) : "")
            color: Theme.secondary
            Layout.fillWidth: true
        }
        Label {
            text: L10n.text(root.details.detail || "")
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
            color: Theme.secondary
        }
        Item { Layout.fillHeight: true }
    }
}
