import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var preferences
    spacing: 16
    Label { text: L10n.text(qsTrId("ui.render.settings")); font.pixelSize: 17; font.weight: Font.DemiBold; color: Theme.foreground }
    UiCheckBox {
        objectName: "denoiseEnabled"
        text: L10n.text(qsTrId("ui.render.denoise_enabled"))
        checked: root.preferences.denoiseEnabled
        onToggled: root.preferences.denoiseEnabled = checked
    }
    Label { id: denoiserLabel; text: L10n.text(qsTrId("ui.render.denoiser")); color: Theme.foreground }
    UiComboBox {
        objectName: "denoiserChoice"
        Layout.fillWidth: true
        Layout.maximumWidth: 360
        model: ["OIDN", "OptiX"]
        currentIndex: root.preferences.denoiser === "optix" ? 1 : 0
        onActivated: root.preferences.denoiser = currentIndex === 1 ? "optix" : "oidn"
        Accessible.name: denoiserLabel.text
    }
    Label {
        Layout.fillWidth: true
        text: L10n.text(qsTrId("ui.render.denoise_hint"))
        wrapMode: Text.Wrap
        color: Theme.secondary
    }
}
