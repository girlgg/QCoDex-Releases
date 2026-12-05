import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

/** @brief 呈现当前材质的原始来源、类型化参数及关联图像。 */
ColumnLayout {
    id: root
    required property var inspector
    required property var graphics
    required property var viewportPreferences
    property string filter: ""
    readonly property bool hasMatches: true
    spacing: 0
    ViewportDetailsSection {
        title: qsTrId("ui.ViewportAnimationDetails.information")
        Label { text: L10n.text(root.inspector ? root.inspector.title : ""); Layout.fillWidth: true; color: Theme.foreground; textFormat: Text.PlainText; wrapMode: Text.WrapAnywhere }
    }
    ViewportDetailsSection {
        objectName: "materialOriginalSources"
        title: qsTrId("message.material-inspector.source")
        available: originalAssets.count > 0
        Repeater {
            id: originalAssets
            model: root.inspector ? root.inspector.originalAssetLinks : []
            delegate: RowLayout {
                required property int index
                required property var modelData
                Layout.fillWidth: true
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Label {
                        text: L10n.text(modelData.label)
                        color: Theme.foreground
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        textFormat: Text.PlainText
                    }
                    Label {
                        text: L10n.text(modelData.content)
                        color: Theme.secondary
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        textFormat: Text.PlainText
                    }
                }
                UiToolButton {
                    objectName: "openMaterialOriginalSource" + index
                    text: qsTrId("ui.AssemblyPane.open")
                    Accessible.name: L10n.text(text) + " " + L10n.text(modelData.label)
                    onClicked: root.inspector.openRow(modelData.row)
                }
            }
        }
    }
    ViewportDetailsSection {
        title: qsTrId("ui.Preview.parameters")
        available: parameterList.count > 0
        Repeater {
            id: parameterList
            model: root.inspector ? root.inspector.parameters : null
            delegate: ColumnLayout {
                id: parameter
                required property string pId
                required property var pLabel
                required property var pValues
                required property var pLabels
                required property string pToken
                required property var pMinimum
                required property var pMaximum
                required property string pUi
                required property bool pInteger
                required property bool pSlider
                required property bool pModified
                Layout.fillWidth: true
                spacing: 4
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: L10n.text(parameter.pLabel); Layout.fillWidth: true; Layout.minimumWidth: 0; color: Theme.foreground; wrapMode: Text.WrapAnywhere; textFormat: Text.PlainText }
                    UiToolButton { objectName: "resetParameter." + parameter.pId; text: qsTrId("ui.Preview.reset"); iconName: "refresh"; implicitWidth: 26; implicitHeight: 26; enabled: parameter.pModified; Accessible.name: L10n.text(text) + " " + L10n.text(parameter.pLabel); onClicked: root.inspector.resetParameter(parameter.pToken, parameter.pId) }
                }
                UiCheckBox {
                    visible: parameter.pUi === "toggle"
                    checked: Number(parameter.pValues[0]) !== 0
                    Accessible.name: L10n.text(parameter.pLabel)
                    onToggled: { root.inspector.editParameter(parameter.pToken, parameter.pId, 0, checked ? "1" : "0"); root.inspector.flushParameters() }
                }
                UiButton {
                    visible: parameter.pUi === "color"
                    Layout.fillWidth: true
                    implicitHeight: 28
                    text: qsTrId("ui.Preview.choose_color")
                    Accessible.name: L10n.text(text) + " " + L10n.text(parameter.pLabel)
                    background: Rectangle { radius: 4; color: Qt.rgba(Number(parameter.pValues[0]), Number(parameter.pValues[1]), Number(parameter.pValues[2]), 1); border.color: parent.visualFocus ? Theme.accent : Theme.border }
                    onClicked: { colorPicker.selectedColor = Qt.rgba(Number(parameter.pValues[0]), Number(parameter.pValues[1]), Number(parameter.pValues[2]), parameter.pValues.length > 3 ? Number(parameter.pValues[3]) : 1); colorPicker.open() }
                }
                ColorDialog {
                    id: colorPicker
                    options: ColorDialog.NoButtons | (parameter.pValues.length > 3 ? ColorDialog.ShowAlphaChannel : 0)
                    onSelectedColorChanged: if (visible) { root.inspector.editParameterValues(parameter.pToken, parameter.pId, parameter.pValues.length > 3 ? [selectedColor.r, selectedColor.g, selectedColor.b, selectedColor.a] : [selectedColor.r, selectedColor.g, selectedColor.b]) }
                    onVisibleChanged: if (!visible) root.inspector.flushParameters()
                }
                GridLayout {
                    visible: parameter.pUi !== "toggle"
                    Layout.fillWidth: true
                    columns: parameter.pValues.length === 1 ? 1 : 2
                    columnSpacing: 4
                    rowSpacing: 4
                    Repeater {
                        model: parameter.pValues.length
                        PreviewNumberEditor {
                            required property int index
                            objectName: "materialParameter." + parameter.pId + "." + index
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            valueText: parameter.pValues[index]
                            label: parameter.pValues.length > 1 ? L10n.text(parameter.pLabels[index]) : ""
                            minimum: parameter.pMinimum
                            maximum: parameter.pMaximum
                            integer: parameter.pInteger
                            sliderEnabled: parameter.pSlider
                            Accessible.name: L10n.text(parameter.pLabel) + " " + label
                            onValueEdited: value => root.inspector.editParameter(parameter.pToken, parameter.pId, index, value)
                            onEditFinished: root.inspector.flushParameters()
                        }
                    }
                }
                Item { implicitHeight: 4 }
            }
        }
    }
    ViewportDetailsSection {
        title: qsTrId("ui.Preview.textures")
        available: textures.count > 0
        Repeater {
            id: textures
            model: root.inspector ? root.inspector.textures : null
            delegate: RowLayout {
                required property int index
                required property var label
                required property string resolvedName
                required property string thumbnail
                required property string textureName
                Layout.fillWidth: true
                Image { source: thumbnail; Layout.preferredWidth: 44; Layout.preferredHeight: 44; fillMode: Image.PreserveAspectFit; Accessible.ignored: true }
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Label { text: resolvedName || textureName; color: Theme.foreground; Layout.fillWidth: true; elide: Text.ElideMiddle; textFormat: Text.PlainText }
                }
                UiToolButton { objectName: "openMaterialTexture" + index; text: qsTrId("ui.AssemblyPane.open"); onClicked: root.inspector.openTexture(index) }
            }
        }
    }
}
