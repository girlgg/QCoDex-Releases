import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    spacing: 16
    Label {
        text: L10n.text(qsTrId("localization.settings_title"))
        font.pixelSize: 17
        font.weight: Font.DemiBold
        color: Theme.foreground
    }
    Label {
        id: languageLabel
        text: L10n.text(qsTrId("localization.language_label"))
        color: Theme.foreground
    }
    UiComboBox {
        objectName: "languageChoice"
        Layout.fillWidth: true
        Layout.maximumWidth: 360
        model: L10n.languages
        textRole: "name"
        valueRole: "id"
        currentIndex: {
            const choices = L10n.languages;
            for (let i = 0; i < choices.length; ++i)
                if (choices[i].id === L10n.requestedLanguage) return i;
            return -1;
        }
        onActivated: L10n.requestedLanguage = currentValue
        Accessible.name: L10n.text(languageLabel.text)
    }
    Label {
        objectName: "languageExplanation"
        Layout.fillWidth: true
        text: L10n.text(qsTrId("localization.immediate_hint"))
        wrapMode: Text.Wrap
        color: Theme.secondary
    }
    Label {
        Layout.fillWidth: true
        visible: L10n.text(L10n.error).length > 0
        text: L10n.text(L10n.error)
        wrapMode: Text.WrapAnywhere
        color: Theme.error
        Accessible.role: Accessible.AlertMessage
    }
}
