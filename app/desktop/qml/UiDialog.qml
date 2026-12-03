import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as Basic

Basic.Dialog {
    id: control
    popupType: Basic.Popup.Item
    font.pixelSize: 13
    font.family: Qt.platform.os === "windows" ? "Microsoft YaHei UI" : "sans-serif"
    palette.window: Theme.panel
    palette.base: Theme.raised
    palette.windowText: Theme.foreground
    palette.text: Theme.foreground
    palette.button: Theme.panel
    palette.buttonText: Theme.foreground
    palette.highlight: Theme.selection
    palette.highlightedText: Theme.foreground
    palette.placeholderText: Theme.secondary
    palette.disabled.text: Theme.disabled
    palette.disabled.windowText: Theme.disabled
    palette.disabled.buttonText: Theme.disabled
    padding: 12
    function buttonLabel(text) {
        const value = String(text).replace(/&/g, "");
        const labels = {
            "OK": qsTrId("ui.UiDialog.ok"),
            "Cancel": qsTrId("ui.CharactersPane.cancel"),
            "Open": qsTrId("ui.AssemblyPane.open"),
            "Save": qsTrId("ui.SequencePane.save"),
            "Close": qsTrId("ui.ExportDialog.close"),
            "Yes": qsTrId("ui.UiDialog.yes"),
            "No": qsTrId("ui.UiDialog.no"),
            "Apply": qsTrId("ui.MaterialInspectorView.apply"),
            "Reset": qsTrId("ui.LightingPane.reset"),
            "Discard": qsTrId("ui.UiDialog.discard"),
            "Save All": qsTrId("ui.UiDialog.save_all"),
            "Yes to All": qsTrId("ui.UiDialog.yes_to_all"),
            "No to All": qsTrId("ui.UiDialog.no_to_all")
        };
        return labels[value] || value;
    }
    background: Rectangle {
        color: Theme.panel
        radius: 10
        border.width: 1
        border.color: Theme.border
    }
    header: Item {
        implicitHeight: 52
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 18
            anchors.rightMargin: 10
            Text {
                text: L10n.text(control.title)
                color: Theme.foreground
                font.pixelSize: 15
                font.weight: Font.DemiBold
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            UiToolButton {
                text: L10n.text(L10n.format("ui.UiDialog.close", [control.title]))
                iconName: "close"
                onClicked: control.reject()
            }
        }
    }
    footer: Basic.DialogButtonBox {
        standardButtons: control.standardButtons
        visible: count > 0
        alignment: Qt.AlignRight
        spacing: 8
        padding: 12
        background: Rectangle {
            color: Theme.panel
        }
        delegate: UiButton {
            displayText: control.buttonLabel(text)
            primary: Basic.DialogButtonBox.buttonRole === Basic.DialogButtonBox.AcceptRole || Basic.DialogButtonBox.buttonRole === Basic.DialogButtonBox.YesRole
        }
    }
}
