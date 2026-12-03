import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Pane {
    id: root
    required property var providerModel
    property alias currentIndex: providerList.currentIndex
    padding: Theme.gutter
    background: Rectangle { color: Theme.panel }
    ColumnLayout {
        anchors.fill: parent
        spacing: 12
        Label { text: L10n.text(qsTrId("ui.ProviderPane.game")); font.bold: true }
        Label { text: L10n.text(qsTrId("ui.ProviderPane.select_a_provider_to_view_support_status")); color: Theme.secondary; font.pixelSize: 12 }
        ListView {
            id: providerList
            objectName: "providerList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 6
            model: root.providerModel
            currentIndex: -1
            keyNavigationEnabled: true
            focus: true
            activeFocusOnTab: true
            Accessible.name: L10n.text(qsTrId("ui.ProviderPane.game_support_status"))
            delegate: ItemDelegate {
                id: providerRow
                required property int index
                required property var title
                required property var status
                width: ListView.view.width
                height: 72
                highlighted: ListView.isCurrentItem
                Accessible.name: L10n.text(title + "，" + status)
                onClicked: {
                    providerList.currentIndex = index
                    providerList.forceActiveFocus()
                }
                background: Rectangle {
                    radius: 4
                    color: providerRow.highlighted ? Theme.selection
                        : providerRow.hovered ? Theme.raised : "transparent"
                    border.color: providerRow.activeFocus ? Theme.accent : "transparent"
                    border.width: 2
                }
                contentItem: Column {
                    spacing: 6
                    Label { text: L10n.text(providerRow.title); width: parent.width; elide: Text.ElideRight }
                    Label { text: L10n.text(providerRow.status); color: Theme.secondary; font.pixelSize: 12 }
                }
            }
        }
    }
}
