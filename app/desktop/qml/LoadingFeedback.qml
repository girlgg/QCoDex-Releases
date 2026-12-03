import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/** @brief 在现有栏内或视口中央呈现当前请求，不改变文档与资源。 */
Item {
    id: root
    property var progress: ({})
    property bool busy: false
    property string errorText: ""
    property string fallbackText: ""
    property string subjectText: ""
    property bool central: false
    property bool normalOnly: false
    property color foreground: Theme.foreground
    property color errorColor: Theme.error
    property bool canCancel: false
    property bool canRetry: false
    readonly property bool hasStatus: presentation.hasStatus
    signal cancelRequested()
    signal retryRequested()
    visible: root.normalOnly ? root.busy : hasStatus
    implicitHeight: central ? body.implicitHeight + 24 : 22
    implicitWidth: central ? 360 : 220
    LoadingState {
        id: presentation
        progress: root.progress
        busy: root.busy
        errorText: root.errorText
        fallbackText: root.fallbackText
        subjectText: root.subjectText
        normalOnly: root.normalOnly
    }
    GridLayout {
        id: body
        anchors.fill: parent
        anchors.margins: root.central ? 12 : 0
        columns: root.central ? 1 : 3
        rowSpacing: 8
        columnSpacing: 6
        LoadingSpinner {
            objectName: root.objectName + ".spinner"
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: root.central ? 32 : 16
            Layout.preferredHeight: root.central ? 32 : 16
            visible: root.busy
            running: root.busy
        }
        Label {
            objectName: root.objectName + ".title"
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            text: [presentation.heading, presentation.detail].filter(value => value.length > 0).join(root.central ? "\n" : " · ")
            textFormat: Text.PlainText
            color: !root.normalOnly && (root.errorText.length > 0 || root.progress.state === 2) ? root.errorColor : root.foreground
            font.pixelSize: 12
            horizontalAlignment: root.central ? Text.AlignHCenter : Text.AlignLeft
            wrapMode: root.central ? Text.WrapAnywhere : Text.NoWrap
            elide: root.central ? Text.ElideNone : Text.ElideMiddle
            maximumLineCount: root.central ? 8 : 1
            Accessible.role: !root.normalOnly && (root.errorText.length > 0 || root.progress.state === 2) ? Accessible.AlertMessage : Accessible.StaticText
            ToolTip.visible: hover.hovered && (truncated || !root.central)
            ToolTip.text: text
            HoverHandler { id: hover }
        }
        RowLayout {
            Layout.alignment: Qt.AlignHCenter
            spacing: 4
            visible: root.canCancel || root.canRetry
            UiToolButton {
                objectName: root.objectName + ".cancel"
                implicitHeight: 22
                contentItem: Label {
                    text: L10n.text(parent.text)
                    color: root.foreground
                    font.pixelSize: 12
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                text: L10n.text(qsTrId("ui.CharactersPane.cancel"))
                visible: root.canCancel
                enabled: root.progress.cancellable === true && !root.progress.cancelRequested
                onClicked: root.cancelRequested()
            }
            UiToolButton {
                objectName: root.objectName + ".retry"
                implicitHeight: 22
                contentItem: Label {
                    text: L10n.text(parent.text)
                    color: root.foreground
                    font.pixelSize: 12
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                text: L10n.text(qsTrId("ui.Loading.retry"))
                visible: root.canRetry
                onClicked: root.retryRequested()
            }
        }
    }
}
