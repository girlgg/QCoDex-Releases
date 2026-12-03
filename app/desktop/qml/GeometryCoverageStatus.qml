import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var info
    readonly property var missing: (info.coverage || []).filter(unit => !unit.available)
    visible: info.geometryState === "partial" || info.geometryState === "unavailable"
    spacing: 6
    Label {
        Layout.fillWidth: true
        text: L10n.text(root.info.geometryState === "unavailable"
            ? qsTrId("ui.GeometryCoverageStatus.unavailable")
            : L10n.format("ui.GeometryCoverageStatus.partial", [root.info.verifiedUnits || 0, root.info.unavailableUnits || 0]))
        textFormat: Text.PlainText
        wrapMode: Text.WordWrap
        color: Theme.warning
        Accessible.role: Accessible.AlertMessage
    }
    UiCheckBox {
        id: showDetails
        text: L10n.text(qsTrId("ui.GeometryCoverageStatus.missing_details"))
    }
    ListView {
        Layout.fillWidth: true
        Layout.preferredHeight: Math.min(contentHeight, 200)
        visible: showDetails.checked
        clip: true
        reuseItems: true
        model: root.missing
        ScrollBar.vertical: ScrollBar {}
        delegate: Label {
            required property var modelData
            width: ListView.view.width
            padding: 4
            text: L10n.text(modelData.object + (modelData.surface !== undefined ? " · surface " + modelData.surface : "")
                + " · " + modelData.capability + "\n" + modelData.code + ": " + modelData.message)
            textFormat: Text.PlainText
            wrapMode: Text.WrapAnywhere
            color: Theme.secondary
        }
    }
}
