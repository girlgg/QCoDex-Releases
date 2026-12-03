import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Pane {
    id: root
    required property var controller
    signal browseRequested()
    padding: 24
    background: Rectangle { color: Theme.background }
    ScrollView {
        anchors.fill: parent
        contentWidth: availableWidth
        ColumnLayout {
            width: parent.width
            spacing: 16
            Label { text: L10n.text(qsTrId("ui.GameProbePane.open_temporary_asset_source")); font.pixelSize: 18; font.bold: true; Layout.fillWidth: true }
            Label {
                text: L10n.text(qsTrId("ui.GameProbePane.select_an_ff_fp_file_to_browse_its_format_is_detected_automatically"))
                color: Theme.secondary
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
            UiButton {
                objectName: "identifyGame"
                text: L10n.text(qsTrId("ui.GameProbePane.select_ff_fp"))
                enabled: !root.controller.busy
                onClicked: root.browseRequested()
                Accessible.name: L10n.text(qsTrId("ui.GameProbePane.select_ff_fp_asset_file"))
            }
            Label {
                objectName: "probeMessage"
                text: L10n.text(L10n.text(root.controller.message) || qsTrId("ui.GameProbePane.see_the_providers_page_in_settings_for_support_status"))
                wrapMode: Text.Wrap
                Layout.fillWidth: true
                color: Theme.secondary
            }
            Label {
                text: L10n.text(root.controller.errorCode ? L10n.format("ui.GameProbePane.error", [root.controller.errorCode]) : "")
                visible: text.length > 0
                wrapMode: Text.WrapAnywhere
                Layout.fillWidth: true
            }
            ColumnLayout {
                visible: !!root.controller.installation.build
                Layout.fillWidth: true
                spacing: 12
                Label { text: L10n.text(qsTrId("ui.GameProbePane.asset_information")); font.bold: true }
                TextEdit {
                    objectName: "installationDetails"
                    Layout.fillWidth: true
                    readOnly: true
                    selectByMouse: true
                    wrapMode: TextEdit.WrapAnywhere
                    color: Theme.foreground
                    font: root.font
                    text: L10n.text(root.controller.installation.build
                        ? L10n.format("ui.GameProbePane.format_family_ff_version_source_asset_directory", [root.controller.installation.game, root.controller.installation.build, root.controller.installation.input, root.controller.installation.assetRoot])
                          : "")
                    Accessible.name: L10n.text(qsTrId("ui.GameProbePane.identified_asset_information"))
                }
                Label {
                    text: L10n.text(qsTrId("ui.GameProbePane.after_identification_build_the_catalog_in_the_asset_browser_the_provider_reports_capabilities"))
                    color: Theme.secondary
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }
            }
            Item { implicitHeight: 16 }
        }
    }
}
