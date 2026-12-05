import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var preferences
    required property var desktopPreferences
    spacing: 16
    Label { text: L10n.text(qsTrId("ui.DownloadSettingsPane.downloads")); font.pixelSize: 17; font.weight: Font.DemiBold; color: Theme.foreground }
    UiCheckBox {
        text: L10n.text(qsTrId("ui.DownloadSettingsPane.automatically_load_high_resolution_textures"))
        checked: root.preferences.automaticImages
        onToggled: root.preferences.automaticImages = checked
        Accessible.name: L10n.text(text)
    }
    GridLayout {
        columns: 2
        columnSpacing: Theme.gutter
        rowSpacing: Theme.gutter
        Label { id: exportQualityLabel; text: L10n.text(qsTrId("ui.DownloadSettingsPane.export_texture_quality")); color: Theme.foreground }
        UiComboBox {
            objectName: "exportTextureQuality"
            model: [
                qsTrId("message.configuration.highest_quality_may_require_downloading"),
                qsTrId("message.configuration.highest_local_quality")
            ]
            currentIndex: root.desktopPreferences.exportHighestTextures ? 0 : 1
            onActivated: root.desktopPreferences.exportHighestTextures = currentIndex === 0
            Accessible.name: L10n.text(exportQualityLabel.text)
        }
        Label { id: concurrencyLabel; text: L10n.text(qsTrId("ui.DownloadSettingsPane.concurrent_downloads")); color: Theme.foreground }
        UiSpinBox {
            from: 1; to: 32; editable: true
            value: root.preferences.concurrency
            onValueModified: root.preferences.concurrency = value
            Accessible.name: L10n.text(concurrencyLabel.text)
        }
        Label { id: speedLabel; text: L10n.text(qsTrId("ui.DownloadSettingsPane.download_limit_mib_s_0_means_unlimited")); color: Theme.foreground }
        UiSpinBox {
            from: 0; to: 1048576; editable: true
            value: root.preferences.speedLimitMiB
            onValueModified: root.preferences.speedLimitMiB = value
            Accessible.name: L10n.text(speedLabel.text)
        }
    }
    Label {
        Layout.fillWidth: true
        text: L10n.text(qsTrId("ui.DownloadSettingsPane.export_texture_quality_scope"))
        color: Theme.secondary
        wrapMode: Text.WordWrap
    }
    Label {
        text: L10n.text(qsTrId("ui.DownloadSettingsPane.network_proxy"))
        color: Theme.foreground
        font.weight: Font.DemiBold
    }
    ComboBox {
        Layout.fillWidth: true
        model: [L10n.text(qsTrId("ui.DownloadSettingsPane.system_proxy")), L10n.text(qsTrId("ui.DownloadSettingsPane.direct")), L10n.text(qsTrId("ui.DownloadSettingsPane.manual_proxy"))]
        currentIndex: root.preferences.proxyMode === "manual" ? 2 : root.preferences.proxyMode === "direct" ? 1 : 0
        onActivated: root.preferences.proxyMode = ["system", "direct", "manual"][currentIndex]
        Accessible.name: L10n.text(qsTrId("ui.DownloadSettingsPane.proxy_mode"))
    }
    Label {
        visible: root.preferences.proxyMode === "manual"
        text: L10n.text(qsTrId("ui.DownloadSettingsPane.proxy_server"))
        color: Theme.foreground
    }
    UiTextField {
        Layout.fillWidth: true
        visible: root.preferences.proxyMode === "manual"
        text: root.preferences.proxyAddress
        placeholderText: "127.0.0.1:7890"
        onTextEdited: root.preferences.proxyAddress = text
        Accessible.name: L10n.text(qsTrId("ui.DownloadSettingsPane.proxy_address"))
    }
    UiCheckBox {
        id: advancedProxy
        visible: root.preferences.proxyMode === "manual"
        text: L10n.text(qsTrId("ui.DownloadSettingsPane.advanced_proxy"))
    }
    UiTextField {
        Layout.fillWidth: true
        visible: advancedProxy.checked && root.preferences.proxyMode === "manual"
        text: root.preferences.proxyBypass
        placeholderText: "*.example.com;<local>"
        onTextEdited: root.preferences.proxyBypass = text
        Accessible.name: L10n.text(qsTrId("ui.DownloadSettingsPane.proxy_bypass"))
    }
    Label {
        Layout.fillWidth: true
        text: L10n.text(qsTrId("ui.DownloadSettingsPane.proxy_help"))
        wrapMode: Text.Wrap
        color: Theme.secondary
    }
    RowLayout {
        UiButton {
            text: L10n.text(qsTrId("ui.DownloadSettingsPane.apply_proxy"))
            enabled: root.preferences.proxyDirty && !root.preferences.testing
            onClicked: root.preferences.applyProxy()
        }
        UiButton {
            text: root.preferences.testing ? L10n.text(qsTrId("ui.DownloadSettingsPane.testing")) : L10n.text(qsTrId("ui.DownloadSettingsPane.test_connection"))
            enabled: !root.preferences.testing && !root.preferences.proxyDirty
            onClicked: root.preferences.testConnection()
        }
    }
    Label {
        Layout.fillWidth: true
        text: root.preferences.pending ? L10n.text(qsTrId("ui.DownloadSettingsPane.save_pending")) : L10n.text(qsTrId("ui.DownloadSettingsPane.saved"))
        color: Theme.secondary
        wrapMode: Text.Wrap
    }
    Label {
        Layout.fillWidth: true
        visible: text.length > 0
        text: root.preferences.connectionResult
        color: Theme.foreground
        wrapMode: Text.WrapAnywhere
        Accessible.role: Accessible.StaticText
    }
    Label {
        Layout.fillWidth: true
        visible: text.length > 0
        text: L10n.text(root.preferences.error)
        wrapMode: Text.WrapAnywhere
        color: Theme.error
        Accessible.role: Accessible.AlertMessage
    }
    UiButton {
        text: L10n.text(qsTrId("ui.DownloadSettingsPane.retry_saving"))
        visible: L10n.text(root.preferences.error).length > 0
        enabled: !root.preferences.saving
        onClicked: root.preferences.retry()
    }
}
