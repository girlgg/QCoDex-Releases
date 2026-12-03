import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/** @brief 轨道时间轴中选中事件的原生数据与可试听的音频绑定。 */
ScrollView {
    id: root
    required property var occurrences
    required property bool inSeconds
    required property var configuration
    signal locate(real time)
    property int eventIndex: 0
    readonly property var event: occurrences[eventIndex]
    readonly property var audio: configuration?.playback.ready && event?.clipId
        ? configuration.playback.eventAudio(event.clipId, event.index) : ({})
    onOccurrencesChanged: eventIndex = 0
    clip: true
    contentWidth: availableWidth

    component Field: RowLayout {
        id: field
        required property string label
        required property string value
        Layout.fillWidth: true
        Label {
            Layout.preferredWidth: 86
            text: L10n.text(field.label)
            color: Theme.secondary
            wrapMode: Text.WordWrap
        }
        Label {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            text: field.value
            textFormat: Text.PlainText
            wrapMode: Text.WrapAnywhere
        }
    }
    ColumnLayout {
        width: root.availableWidth
        spacing: 0
        ViewportDetailsSection {
            title: L10n.text(qsTrId("ui.AnimationEvents.event_details"))
            Label {
                visible: !root.event
                Layout.fillWidth: true
                text: L10n.text(qsTrId("ui.AnimationEvents.select_event"))
                color: Theme.secondary
                wrapMode: Text.WordWrap
            }
            UiComboBox {
                objectName: "animationEventChoice"
                visible: root.occurrences.length > 1
                Layout.fillWidth: true
                model: root.occurrences.map(item => L10n.text(item.name)
                    + " · " + item.frame.toFixed(2) + " f" + " · #" + item.index)
                currentIndex: root.eventIndex
                onActivated: {
                    root.eventIndex = currentIndex
                    if (root.event) root.locate(root.event.time)
                }
            }
            ColumnLayout {
                visible: !!root.event
                Layout.fillWidth: true
                spacing: 5
                Label {
                    objectName: "animationInspectedEvent"
                    Layout.fillWidth: true
                    text: root.event ? L10n.text(root.event.name) : ""
                    textFormat: Text.PlainText
                    wrapMode: Text.WrapAnywhere
                    font.weight: Font.DemiBold
                }
                Field { label: qsTrId("ui.AnimationEvents.clip"); value: root.event?.clip || "" }
                Field { label: qsTrId("ui.AnimationEvents.event_type"); value: root.event?.class || "" }
                Field { label: qsTrId("ui.AnimationEvents.source_frame"); value: root.event ? Number(root.event.frame).toFixed(2) : "" }
                Field {
                    label: qsTrId("ui.AnimationEvents.timeline_position")
                    value: root.event ? root.inSeconds ? Math.round(root.event.time * 30) + " f · " + root.event.time.toFixed(3) + " s"
                        : root.event.time.toFixed(2) + " f" : ""
                }
                Field {
                    label: qsTrId("ui.AnimationEvents.identifier")
                    value: root.event ? root.event.identifier || "#" + root.event.identifierIndex : ""
                }
                Field {
                    label: qsTrId("ui.AnimationEvents.source_index")
                    value: root.event ? String(root.event.index) : ""
                }
                UiButton {
                    objectName: "animationLocateEvent"
                    text: L10n.text(qsTrId("ui.AnimationTimeline.locate"))
                    enabled: !!root.event
                    onClicked: root.locate(root.event.time)
                }
            }
        }
        ViewportDetailsSection {
            title: L10n.text(qsTrId("ui.AnimationEvents.audio"))
            available: root.audio.alias !== undefined
            Field { label: qsTrId("ui.AnimationEvents.audio_alias"); value: root.audio.alias || "—" }
            Field {
                label: qsTrId("ui.AnimationEvents.audio_asset")
                value: root.audio.name || "—"
            }
            Field {
                visible: !!root.audio.bank
                label: qsTrId("ui.AnimationEvents.audio_bank")
                value: root.audio.bankSource + " · " + root.audio.bank
            }
            Field {
                visible: !!root.audio.source
                label: qsTrId("ui.AnimationEvents.audio_source")
                value: root.audio.source + (root.audio.key ? " · " + root.audio.key : "")
            }
            Label {
                Layout.fillWidth: true
                visible: text.length > 0
                text: L10n.text(root.audio.issue)
                color: Theme.secondary
                wrapMode: Text.WordWrap
            }
            Flow {
                Layout.fillWidth: true
                spacing: 4
                UiButton {
                    objectName: "sequenceAuditionAudio"
                    visible: !!root.audio.audition
                    text: L10n.text(qsTrId("ui.AnimationEvents.audition"))
                    onClicked: root.configuration.playback.auditionAudio(root.event.clipId, root.event.index)
                }
                UiButton {
                    visible: !!root.configuration
                    text: L10n.text(qsTrId("ui.AnimationEvents.choose_audio"))
                    onClicked: root.configuration.chooseReference(2)
                }
                UiButton {
                    visible: root.configuration?.canUseEventAudio === true
                    text: L10n.text(qsTrId("ui.AnimationEvents.use_selected_audio"))
                    onClicked: root.configuration.setEventAudio(root.event.clipId, root.event.index, false)
                }
                UiButton {
                    visible: !!root.audio.overridden
                    text: L10n.text(qsTrId("ui.AnimationEvents.restore_audio"))
                    onClicked: root.configuration.setEventAudio(root.event.clipId, root.event.index, true)
                }
            }
        }
        ViewportDetailsSection {
            title: L10n.text(qsTrId("ui.AnimationEvents.event_parameters"))
            available: !!root.event
            Label {
                visible: !(root.event?.parameters || []).length
                Layout.fillWidth: true
                text: L10n.text(qsTrId("ui.AnimationEvents.no_parameters"))
                color: Theme.secondary
            }
            Repeater {
                model: root.event?.parameters || []
                delegate: Field {
                    required property var modelData
                    label: modelData.kind
                    value: modelData.value
                }
            }
        }
    }
}
