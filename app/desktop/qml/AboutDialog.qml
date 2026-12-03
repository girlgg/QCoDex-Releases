import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

UiDialog {
    id: root
    objectName: "aboutDialog"
    required property string applicationVersion
    title: L10n.text(qsTrId("ui.Main.about_qcodex"))
    modal: true
    focus: true
    width: Math.min(720, parent ? parent.width - 32 : 720)
    height: Math.min(600, parent ? parent.height - 32 : 600)
    standardButtons: Dialog.Close
    AboutInformation { id: information }
    contentItem: ColumnLayout {
        spacing: 16
        RowLayout {
            spacing: 16
            Image {
                source: "qrc:/qcodex/qcodex.svg"
                Layout.preferredWidth: 48
                Layout.preferredHeight: 48
                fillMode: Image.PreserveAspectFit
                Accessible.ignored: true
            }
            ColumnLayout {
                spacing: 4
                Layout.fillWidth: true
                Label { text: "QCoDex"; font.pixelSize: 24; font.weight: Font.DemiBold; color: Theme.foreground }
                Label { text: L10n.text(L10n.format("ui.AboutDialog.version", [root.applicationVersion])); color: Theme.secondary }
            }
            UiButton { text: L10n.text(qsTrId("ui.AboutDialog.copy_version")); onClicked: information.copyVersion() }
        }
        TabBar {
            id: pages
            objectName: "aboutTabs"
            Layout.fillWidth: true
            UiTabButton { text: L10n.text(qsTrId("ui.AboutDialog.product")) }
            UiTabButton { text: L10n.text(qsTrId("ui.AboutDialog.third_party")) }
        }
        StackLayout {
            currentIndex: pages.currentIndex
            Layout.fillWidth: true
            Layout.fillHeight: true
            ScrollView {
                clip: true
                contentWidth: availableWidth
                ColumnLayout {
                    width: parent.width
                    spacing: 16
                    Label { text: L10n.text(qsTrId("ui.AboutDialog.workbench")); font.pixelSize: 18; font.weight: Font.DemiBold; color: Theme.foreground; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                    Label { text: L10n.text(qsTrId("ui.AboutDialog.description")); color: Theme.foreground; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.border }
                    Label { text: L10n.text(qsTrId("ui.AboutDialog.third_party_summary")); color: Theme.secondary; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                    UiButton { text: L10n.text(qsTrId("ui.AboutDialog.view_notices")); onClicked: pages.currentIndex = 1 }
                    Item { Layout.fillHeight: true }
                }
            }
            ColumnLayout {
                id: licensesPage
                spacing: 10
                readonly property var component: componentChoice.currentIndex >= 0 ? information.components[componentChoice.currentIndex] : null
                RowLayout {
                    Layout.fillWidth: true
                    UiComboBox {
                        id: componentChoice
                        objectName: "aboutComponentChoice"
                        Layout.fillWidth: true
                        model: information.components
                        textRole: "name"
                        Accessible.name: L10n.text(qsTrId("ui.AboutDialog.component"))
                        onCurrentIndexChanged: if (noticeChoice) noticeChoice.currentIndex = 0
                    }
                    UiButton { text: L10n.text(qsTrId("ui.AboutDialog.open_directory")); onClicked: information.openDirectory() }
                }
                Label { text: licensesPage.component ? licensesPage.component.license : ""; color: Theme.secondary; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                UiComboBox {
                    id: noticeChoice
                    objectName: "aboutNoticeChoice"
                    Layout.fillWidth: true
                    model: licensesPage.component ? licensesPage.component.files : []
                    Accessible.name: L10n.text(qsTrId("ui.AboutDialog.notice_file"))
                }
                ScrollView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    TextArea {
                        objectName: "aboutNoticeText"
                        text: L10n.text(information.notice(componentChoice.currentIndex, noticeChoice.currentIndex))
                        textFormat: TextEdit.PlainText
                        readOnly: true
                        selectByMouse: true
                        wrapMode: TextEdit.WrapAnywhere
                        color: Theme.foreground
                        selectionColor: Theme.selection
                        selectedTextColor: Theme.foreground
                        background: Rectangle { color: Theme.raised; border.color: Theme.border; radius: 6 }
                        Accessible.name: L10n.text(qsTrId("ui.AboutDialog.license_text"))
                    }
                }
                UiButton {
                    text: L10n.text(qsTrId("ui.AboutDialog.open_original"))
                    enabled: noticeChoice.currentIndex >= 0
                    onClicked: information.openFile(componentChoice.currentIndex, noticeChoice.currentIndex)
                }
            }
        }
    }
}
