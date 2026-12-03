import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/** @brief 动画编辑器右侧属性。骨架与读值来自同一份已发布姿态。 */
StackLayout {
    id: root
    required property var configuration
    property alias selectedBone: mergedSkeleton.selectedBone
    readonly property string selectedBoneName: mergedSkeleton.currentItem ? mergedSkeleton.currentItem.boneName : ""
    readonly property var playback: configuration.playback
    readonly property var clipData: configuration.selectedClip
    readonly property var trackData: configuration.selectedTrack
    readonly property bool hasTrack: trackData.id !== undefined
    readonly property var blendModes: [qsTrId("ui.AnimationTracks.accumulate"), qsTrId("ui.AnimationTracks.blend_to_pose"), qsTrId("ui.AnimationTracks.quaternion_multiply")]
    property string traceTrack: ""
    property string openedContribution: ""
    function sourceEventChoices(clipId) {
        if (!root.playback.ready || !clipId) return []
        return root.playback.sourceEventMarkers(clipId).map(event => ({
            id: event.identifier,
            label: (event.name || event.identifier) + " · " + Number(event.frame).toFixed(2) + " f"
        }))
    }
    readonly property var clipTracks: configuration.tracks
    readonly property var parentTracks: {
        const tracks = configuration.tracks
        return tracks.filter(candidate => {
            for (let node = candidate; node; node = tracks.find(item => item.id === node.parent)) {
                if (node.id === trackData.id) return false
            }
            return true
        })
    }
    readonly property var selectedParent: configuration.tracks.find(track => track.id === trackData.parent)
    readonly property bool hasClip: clipData.id !== undefined
    readonly property bool editable: configuration.ready && !configuration.busy
    readonly property var trace: playback.boneTrace
    readonly property var contributions: {
        const tracks = new Map(configuration.tracks.map(track => [track.id, track.label]))
        const clips = new Map(configuration.clips.map(clip => [clip.id, clip.label]))
        const groups = new Map()
        for (const step of (trace.layers || [])) {
            const track = tracks.get(step.track)
            const clip = clips.get(step.clip)
            const key = track ? "track:" + step.track : "clip:" + step.clip
            if (!groups.has(key))
                groups.set(key, {key, label: track || clip || "", steps: [], clipCount: 0, frame: undefined, weight: undefined})
            const group = groups.get(key)
            group.steps.push({step, clip})
            if (clip) {
                if (++group.clipCount === 1)
                    group.frame = step.sourceFrame
                else if (group.frame !== step.sourceFrame)
                    group.frame = undefined
            }
            if (step.branch || !track)
                group.weight = step.weight
        }
        return [...groups.values()]
    }
    readonly property var contributionFilters: [
        {id: "", label: L10n.text(qsTrId("ui.AnimationTracks.all_tracks"))},
        ...configuration.tracks.map(track => ({id: "track:" + track.id, label: track.label})),
        ...configuration.clips.filter(clip => clip.track === "0").map(clip => ({id: "clip:" + clip.id, label: clip.label}))
    ]
    readonly property var filteredContributions: {
        const filter = contributionFilters.find(entry => entry.id === traceTrack)
        return filter?.id ? contributions.filter(group => group.key === filter.id) : contributions
    }
    readonly property bool validTrace: selectedBone >= 0 && trace.finalLocal !== undefined
    onSelectedBoneChanged: {
        openedContribution = ""
        traceTrack = ""
    }

    function vectorText(values) { return values ? values.map(value => Number(value).toFixed(4)).join("  ") : "—" }
    function transformText(value) { return value ? "T  " + vectorText(value.translation) + "\nQ  " + vectorText(value.rotation) : "" }
    function contributionSummary(group) {
        const pieces = []
        if (group.frame !== undefined)
            pieces.push(group.frame.toFixed(2) + " f")
        if (group.weight !== undefined)
            pieces.push(Math.round(group.weight * 1000) / 10 + "%")
        return pieces.join("  ·  ")
    }
    function componentText(values, index) {
        if (!values || index >= values.length)
            return "—"
        const component = Number(values[index])
        return Math.abs(component) >= 1000 ? component.toExponential(3)
            : Math.abs(component) < 0.00005 ? "0.0000" : component.toFixed(4)
    }

    component PoseReadout: GridLayout {
        id: coordinates
        required property var value
        columns: 5
        columnSpacing: 3
        rowSpacing: 2
        Layout.fillWidth: true
        Label { text: " "; Layout.preferredWidth: 50 }
        Repeater {
            model: ["X", "Y", "Z", "W"]
            delegate: Label {
                required property string modelData
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                horizontalAlignment: Text.AlignHCenter
                color: Theme.secondary
                text: modelData
            }
        }
        Label { text: L10n.text(qsTrId("ui.AnimationTracks.position")); color: Theme.secondary }
        Repeater {
            model: 4
            delegate: CoordinateValue {
                required property int index
                text: root.componentText(coordinates.value.translation, index)
            }
        }
        Label { text: L10n.text(qsTrId("ui.AnimationTracks.rotation_quaternion")); color: Theme.secondary }
        Repeater {
            model: 4
            delegate: CoordinateValue {
                required property int index
                text: root.componentText(coordinates.value.rotation, index)
            }
        }
    }
    component CoordinateValue: Label {
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        Layout.preferredWidth: 1
        Layout.topMargin: 3
        Layout.bottomMargin: 3
        horizontalAlignment: Text.AlignHCenter
        elide: Text.ElideRight
        font.family: "Consolas"
        font.pixelSize: 12
        background: Rectangle { color: Theme.raised }
    }
    component TraceText: Label {
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        wrapMode: Text.WrapAnywhere
        font.family: "Consolas"
        font.pixelSize: 12
        textFormat: Text.PlainText
    }

    component NumberEdit: RowLayout {
        id: line
        required property var label
        required property real value
        property string inputName: ""
        property real minimum: -Infinity
        property real maximum: Infinity
        readonly property string displayValue: String(Number(value.toFixed(4)))
        signal edited(real number)
        Layout.fillWidth: true
        Label { text: L10n.text(line.label); Layout.preferredWidth: 90; wrapMode: Text.WordWrap }
        UiTextField {
            objectName: line.inputName
            text: line.displayValue
            Layout.fillWidth: true
            selectByMouse: true
            validator: DoubleValidator { locale: "C"; bottom: line.minimum; top: line.maximum }
            Accessible.name: L10n.text(line.label)
            onEditingFinished: {
                if (acceptableInput && text.trim().length && Number(text) !== Number(line.displayValue))
                    line.edited(Number(text))
            }
        }
    }
    component BlendCoordinate: RowLayout {
        id: line
        required property string label
        required property bool point
        readonly property var value: point ? root.trackData.blendPosition : root.trackData.blendInput
        Layout.fillWidth: true
        Label { text: L10n.text(line.label); Layout.fillWidth: true; wrapMode: Text.WordWrap }
        UiTextField {
            Layout.preferredWidth: 86
            text: line.value === undefined ? "" : String(line.value)
            placeholderText: "—"
            validator: DoubleValidator { locale: "C" }
            Accessible.name: L10n.text(line.label)
            onEditingFinished: root.configuration.setTrackBlendValue(line.point, text)
        }
    }
    component ClipProperties: ViewportDetailsSection {
        readonly property bool eventSampled: !!root.clipData.eventSample?.sourceClip
        title: root.clipData.label || ""
        Layout.fillWidth: true
        available: root.hasClip
        enabled: root.editable
        Label { text: L10n.text(root.configuration ? root.configuration.selectedClipInfo : ""); textFormat: Text.PlainText; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: Theme.secondary }
        Label { text: L10n.text(qsTrId("ui.AnimationTracks.track")) }
        UiComboBox {
            Layout.fillWidth: true
            model: [{id: "0", label: L10n.text(qsTrId("ui.AnimationTracks.direct_clip"))}, ...root.clipTracks]
            textRole: "label"
            currentIndex: model.findIndex(row => row.id === root.clipData.track)
            onActivated: root.configuration.moveClip(root.clipData.id, root.clipData.start, false, model[currentIndex].id)
        }
        NumberEdit { label: qsTrId("ui.SequencePane.start_seconds"); value: root.clipData.start || 0; onEdited: value => root.configuration.editClip(0, value) }
        NumberEdit { label: qsTrId("ui.SequencePane.duration_seconds"); value: root.clipData.duration || 0; onEdited: value => root.configuration.editClip(1, value) }
        NumberEdit { label: qsTrId("ui.SequencePane.source_start_seconds"); value: root.clipData.sourceIn || 0; enabled: !eventSampled; onEdited: value => root.configuration.editClip(2, value) }
        NumberEdit { label: qsTrId("ui.SequencePane.speed"); value: root.clipData.speed || 1; enabled: !eventSampled; onEdited: value => root.configuration.editClip(3, value) }
        NumberEdit { label: qsTrId("ui.SequencePane.weight"); value: root.configuration ? root.configuration.selectedClipWeight : 0; onEdited: value => root.configuration.editClip(4, value) }
        UiComboBox { model: root.blendModes; currentIndex: root.hasClip ? root.clipData.mode : 1; Accessible.name: L10n.text(qsTrId("ui.SequencePane.clip_blend_mode")); onActivated: root.configuration.editClip(5, currentIndex) }
        RowLayout {
            Layout.fillWidth: true
            spacing: 5
            UiCheckBox { text: L10n.text(qsTrId("ui.SequencePane.loop_source")); checked: root.hasClip && root.clipData.looping; enabled: !eventSampled; onToggled: root.configuration.editClip(6, checked ? 1 : 0) }
            UiCheckBox { text: L10n.text(qsTrId("ui.SequencePane.mute")); checked: root.hasClip && root.clipData.muted; onToggled: root.configuration.toggleClip(false) }
            UiCheckBox { text: L10n.text(qsTrId("ui.SequencePane.solo")); checked: root.hasClip && root.clipData.solo; onToggled: root.configuration.toggleClip(true) }
            Item { Layout.fillWidth: true }
            UiToolButton { text: L10n.text(qsTrId("ui.SequencePane.move_layer_up")); iconName: "up"; onClicked: root.configuration.reorderClip(-1) }
            UiToolButton { text: L10n.text(qsTrId("ui.SequencePane.move_layer_down")); iconName: "down"; onClicked: root.configuration.reorderClip(1) }
        }
        RowLayout { UiButton { text: L10n.text(qsTrId("ui.SequencePane.add_weight_keyframe_at_cursor")); onClicked: root.configuration.weightKey(false) } UiButton { text: L10n.text(qsTrId("ui.SequencePane.clear_weight_keyframes")); onClicked: root.configuration.weightKey(true) } }
        Repeater { model: root.hasClip ? root.clipData.keys : []; delegate: Label { required property var modelData; text: L10n.text(Number(modelData.time).toFixed(4) + "s → " + Number(modelData.value).toFixed(4)); color: Theme.secondary } }
        ViewportDetailsSection {
            id: eventWeight
            objectName: "animationEventWeight"
            title: L10n.text(qsTrId("ui.AnimationTracks.event_weight"))
            expanded: false
            property string sourceClip: ""
            property var markers: ["", "", "", ""]
            readonly property var sourceEvents: root.sourceEventChoices(sourceClip)

            function restore() {
                const saved = root.clipData.eventWeight || ({})
                sourceClip = saved.sourceClip || ""
                markers = saved.markers || ["", "", "", ""]
            }
            Component.onCompleted: restore()
            Connections {
                target: root
                function onClipDataChanged() { eventWeight.restore() }
            }
            UiComboBox {
                objectName: "animationEventWeightSource"
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                model: root.configuration.clips
                textRole: "label"
                currentIndex: model.findIndex(row => row.id === eventWeight.sourceClip)
                displayText: currentIndex >= 0 ? currentText : L10n.text(qsTrId("ui.AnimationTracks.event_weight_source"))
                Accessible.name: L10n.text(qsTrId("ui.AnimationTracks.event_weight_source"))
                onActivated: {
                    eventWeight.sourceClip = model[currentIndex].id
                    eventWeight.markers = ["", "", "", ""]
                }
            }
            Repeater {
                model: [qsTrId("ui.AnimationTracks.fade_in_start"), qsTrId("ui.AnimationTracks.fade_in_end"),
                    qsTrId("ui.AnimationTracks.fade_out_start"), qsTrId("ui.AnimationTracks.fade_out_end")]
                delegate: ColumnLayout {
                    id: markerField
                    required property int index
                    required property string modelData
                    visible: !!eventWeight.sourceClip
                    Layout.fillWidth: true
                    spacing: 3
                    Label { text: L10n.text(markerField.modelData); color: Theme.secondary }
                    UiComboBox {
                        objectName: "animationEventWeightMarker-" + markerField.index
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        model: eventWeight.sourceEvents
                        textRole: "label"
                        currentIndex: model.findIndex(event => event.id === eventWeight.markers[markerField.index])
                        Accessible.name: L10n.text(markerField.modelData)
                        onActivated: {
                            const edited = Array.from(eventWeight.markers)
                            edited[markerField.index] = model[currentIndex].id
                            eventWeight.markers = edited
                        }
                    }
                }
            }
            RowLayout {
                UiButton {
                    objectName: "animationApplyEventWeight"
                    text: L10n.text(qsTrId("ui.AnimationTracks.apply_event_weight"))
                    enabled: eventWeight.markers.every(key => eventWeight.sourceEvents.some(event => event.id === key))
                        && new Set(eventWeight.markers).size === 4
                    onClicked: root.configuration.setClipEventWeight(eventWeight.sourceClip, eventWeight.markers)
                }
                UiButton {
                    objectName: "animationClearEventWeight"
                    text: L10n.text(qsTrId("ui.AnimationTracks.clear_event_weight"))
                    enabled: !!root.clipData.eventWeight?.sourceClip
                    onClicked: root.configuration.setClipEventWeight("", [])
                }
            }
        }
        ViewportDetailsSection {
            id: eventSample
            objectName: "animationEventSample"
            title: L10n.text(qsTrId("ui.AnimationTracks.event_sample"))
            expanded: false
            property string sourceClip: ""
            property string marker: ""
            property real before: 0
            property real after: 1
            readonly property var sourceEvents: root.sourceEventChoices(sourceClip)

            function restore() {
                const saved = root.clipData.eventSample || ({})
                sourceClip = saved.sourceClip || ""
                marker = saved.marker || ""
                before = saved.before ?? 0
                after = saved.after ?? 1
            }
            Component.onCompleted: restore()
            Connections {
                target: root
                function onClipDataChanged() { eventSample.restore() }
            }
            UiComboBox {
                objectName: "animationEventSampleSource"
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                model: root.configuration.clips.filter(row => row.id !== root.clipData.id)
                textRole: "label"
                currentIndex: model.findIndex(row => row.id === eventSample.sourceClip)
                displayText: currentIndex >= 0 ? currentText : L10n.text(qsTrId("ui.AnimationTracks.event_weight_source"))
                Accessible.name: L10n.text(qsTrId("ui.AnimationTracks.event_weight_source"))
                onActivated: {
                    eventSample.sourceClip = model[currentIndex].id
                    eventSample.marker = ""
                }
            }
            UiComboBox {
                objectName: "animationEventSampleMarker"
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                enabled: eventSample.sourceEvents.length > 0
                model: eventSample.sourceEvents
                textRole: "label"
                currentIndex: model.findIndex(event => event.id === eventSample.marker)
                displayText: currentIndex >= 0 ? currentText : L10n.text(qsTrId("ui.AnimationTracks.sample_marker"))
                Accessible.name: L10n.text(qsTrId("ui.AnimationTracks.sample_marker"))
                onActivated: eventSample.marker = model[currentIndex].id
            }
            NumberEdit {
                inputName: "animationBeforeEventSample"
                label: qsTrId("ui.AnimationTracks.before_event_phase")
                value: eventSample.before
                minimum: 0
                maximum: 1
                onEdited: value => eventSample.before = value
            }
            NumberEdit {
                inputName: "animationAfterEventSample"
                label: qsTrId("ui.AnimationTracks.after_event_phase")
                value: eventSample.after
                minimum: 0
                maximum: 1
                onEdited: value => eventSample.after = value
            }
            RowLayout {
                UiButton {
                    objectName: "animationApplyEventSample"
                    text: L10n.text(qsTrId("ui.AnimationTracks.apply_event_sample"))
                    enabled: eventSample.sourceEvents.some(event => event.id === eventSample.marker)
                    onClicked: root.configuration.setClipEventSample(
                        eventSample.sourceClip, eventSample.marker, eventSample.before, eventSample.after)
                }
                UiButton {
                    objectName: "animationClearEventSample"
                    text: L10n.text(qsTrId("ui.AnimationTracks.clear_event_weight"))
                    enabled: !!root.clipData.eventSample?.sourceClip
                    onClicked: root.configuration.setClipEventSample("", "", 0, 0)
                }
            }
        }
    }
    ScrollView {
        id: trackScroll
        objectName: "animationTrackProperties"
        clip: true
        contentWidth: availableWidth
        ColumnLayout {
            width: trackScroll.availableWidth
            spacing: 4
            Loader {
                Layout.fillWidth: true
                active: !root.configuration.transientSession
                visible: active
                sourceComponent: ClipProperties {}
            }
            ViewportDetailsSection {
                available: root.hasTrack && root.hasClip && root.configuration.transientSession
                title: L10n.text(root.trackData.label || "")
                Layout.fillWidth: true
                Label { text: L10n.text(root.configuration.selectedClipInfo); Layout.fillWidth: true; Layout.minimumWidth: 0; wrapMode: Text.WrapAnywhere; color: Theme.secondary }
                Label { text: L10n.text(qsTrId("ui.AnimationTracks.blend_rule")); color: Theme.secondary }
                UiComboBox {
                    objectName: "animationTrackBlend"
                    Layout.fillWidth: true
                    model: root.blendModes
                    currentIndex: root.trackData.mode ?? 1
                    onActivated: root.configuration.editTrack(currentIndex, root.trackData.weight, root.trackData.muted)
                }
                NumberEdit { label: qsTrId("ui.SequencePane.weight"); value: root.trackData.weight ?? 1; onEdited: value => root.configuration.editTrack(root.trackData.mode, value, root.trackData.muted) }
            }
            ViewportDetailsSection {
                title: L10n.text(qsTrId("ui.AnimationTracks.track"))
                Layout.fillWidth: true
                available: root.hasTrack && !root.hasClip && !root.configuration.transientSession
                enabled: root.editable
                UiTextField {
                    Layout.fillWidth: true
                    text: root.trackData.label || ""
                    Accessible.name: L10n.text(qsTrId("ui.AnimationTracks.track_name"))
                    onEditingFinished: root.configuration.renameTrack(text)
                }
                Label { text: L10n.text(qsTrId("ui.AnimationTracks.blend_rule")) }
                UiComboBox {
                    Layout.fillWidth: true
                    model: root.blendModes
                    currentIndex: root.trackData.mode ?? 1
                    enabled: root.selectedParent?.blendInput === undefined
                    onActivated: root.configuration.editTrack(currentIndex, root.trackData.weight, root.trackData.muted)
                }
                NumberEdit {
                    label: qsTrId("ui.SequencePane.weight")
                    value: root.trackData.weight ?? 1
                    onEdited: value => root.configuration.editTrack(root.trackData.mode, value, root.trackData.muted)
                }
                Label { text: L10n.text(qsTrId("ui.AnimationTracks.parent_track")) }
                UiComboBox {
                    Layout.fillWidth: true
                    model: [{id: "0", label: L10n.text(qsTrId("ui.AnimationTracks.root_pose"))}, ...root.parentTracks]
                    textRole: "label"
                    currentIndex: model.findIndex(row => row.id === root.trackData.parent)
                    onActivated: root.configuration.setTrackParent(model[currentIndex].id)
                }
                BlendCoordinate { label: qsTrId("ui.AnimationTracks.blend_input"); point: false }
                BlendCoordinate {
                    visible: root.trackData.parent !== "0" && root.hasTrack
                    label: qsTrId("ui.AnimationTracks.blend_position")
                    point: true
                }
                RowLayout {
                    Layout.fillWidth: true
                    UiCheckBox {
                        text: L10n.text(qsTrId("ui.SequencePane.mute"))
                        checked: root.trackData.muted === true
                        onToggled: root.configuration.editTrack(root.trackData.mode, root.trackData.weight, checked)
                    }
                    Item { Layout.fillWidth: true }
                    UiToolButton { text: L10n.text(qsTrId("ui.SequencePane.move_layer_up")); iconName: "up"; onClicked: root.configuration.reorderTrack(-1) }
                    UiToolButton { text: L10n.text(qsTrId("ui.SequencePane.move_layer_down")); iconName: "down"; onClicked: root.configuration.reorderTrack(1) }
                }
                ViewportDetailsSection {
                    title: L10n.text(qsTrId("ui.AnimationTracks.binding_scope"))
                    expanded: false
                    Label {
                        Layout.fillWidth: true
                        text: root.configuration.selectedObject.label || L10n.text(qsTrId("ui.AnimationTracks.whole_assembly"))
                        elide: Text.ElideRight
                    }
                    UiButton {
                        text: L10n.text(qsTrId("ui.AnimationTracks.clear_bone_mask"))
                        enabled: root.trackData.hasMask === true
                        onClicked: root.configuration.clearMask()
                    }
                    RigBonesPane {
                        Layout.fillWidth: true
                        bones: root.configuration.maskBones
                        mask: true
                        onBoneActivated: identifier => root.configuration.toggleMaskBone(identifier)
                    }
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: 4
                    UiButton { text: L10n.text(qsTrId("ui.SequencePane.select_animation_source")); onClicked: root.configuration.chooseReference(1) }
                    UiButton { text: L10n.text(qsTrId("ui.SequencePane.add_selected_animation")); enabled: root.configuration.canAddSelectedAnimation; onClicked: root.configuration.useSelectedAnimation(false) }
                }
            }
            Flow {
                visible: root.hasClip && !root.configuration.transientSession
                Layout.fillWidth: true
                spacing: 4
                UiButton { text: L10n.text(qsTrId("ui.SequencePane.remove_clip")); enabled: root.editable; onClicked: root.configuration.removeClip() }
                UiButton { text: L10n.text(qsTrId("ui.SequencePane.select_animation_source")); enabled: root.editable; onClicked: root.configuration.chooseReference(1) }
                UiButton { text: L10n.text(qsTrId("ui.SourceReferencePane.use_selected")); enabled: root.editable && root.configuration.canUseAnimation; onClicked: root.configuration.useSelectedAnimation(true) }
                UiButton { text: L10n.text(qsTrId("ui.SequencePane.add_selected_animation")); enabled: root.configuration.canAddSelectedAnimation; onClicked: root.configuration.useSelectedAnimation(false) }
            }
            ColumnLayout {
                visible: !root.hasClip && !root.hasTrack && !root.configuration.transientSession
                Layout.fillWidth: true
                Label { text: L10n.text(qsTrId("ui.SequencePane.choose_timeline_clip")); color: Theme.secondary; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                UiComboBox {
                    Layout.fillWidth: true
                    model: root.configuration.objects
                    textRole: "label"
                    currentIndex: model.findIndex(row => row.id === root.configuration.selectedObject.id)
                    Accessible.name: L10n.text(qsTrId("ui.SequencePane.current_scene_object"))
                    onActivated: root.configuration.selectObject(model[currentIndex].id)
                }
                UiComboBox {
                    Layout.fillWidth: true
                    model: root.configuration.scopeChoices
                    textRole: "label"
                    currentIndex: model.findIndex(row => row.id === root.configuration.selectedScope)
                    Accessible.name: L10n.text(qsTrId("ui.SequencePane.target_component"))
                    onActivated: root.configuration.selectScope(model[currentIndex].id)
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: 4
                    UiButton { text: L10n.text(qsTrId("ui.SequencePane.select_model_source")); onClicked: root.configuration.chooseReference(0) }
                    UiButton { text: L10n.text(qsTrId("ui.SequencePane.select_animation_source")); onClicked: root.configuration.chooseReference(1) }
                    UiButton { text: L10n.text(qsTrId("ui.SequencePane.add_selected_model")); enabled: root.configuration.canAddSelectedModel; onClicked: root.configuration.useSelectedModel(false, 0) }
                    UiButton { text: L10n.text(qsTrId("ui.SequencePane.add_selected_animation")); enabled: root.configuration.canAddSelectedAnimation; onClicked: root.configuration.useSelectedAnimation(false) }
                    UiButton { text: L10n.text(qsTrId("ui.SequencePane.remove_object")); enabled: root.editable && root.configuration.selectedObject.id !== undefined; onClicked: root.configuration.removeObject() }
                }
                UiComboBox {
                    Layout.fillWidth: true
                    model: root.configuration.mountTargets
                    textRole: "label"
                    currentIndex: root.configuration.mountTarget
                    Accessible.name: L10n.text(qsTrId("ui.SequencePane.attachment_parent_component"))
                    onActivated: root.configuration.selectMountTarget(currentIndex)
                }
                RigBonesPane { Layout.fillWidth: true; bones: root.configuration.mountBones; onBoneActivated: identifier => root.configuration.mountBone(identifier) }
            }
        }
    }
    SplitView {
        id: boneSplit
        orientation: Qt.Vertical
        handle: Rectangle {
            implicitHeight: 5
            color: SplitHandle.pressed || SplitHandle.hovered ? Theme.accent : Theme.border
        }
        ColumnLayout {
            objectName: "animationBoneTreePane"
            SplitView.preferredHeight: Math.min(300, boneSplit.height * 0.43)
            SplitView.minimumHeight: Math.min(125, boneSplit.height * 0.4)
            spacing: 0
            Label {
                Layout.fillWidth: true
                Layout.leftMargin: 10
                Layout.topMargin: 8
                Layout.bottomMargin: 4
                text: L10n.text(qsTrId("ui.AnimationTracks.merged_skeleton"))
                color: Theme.foreground
                font.weight: Font.DemiBold
            }
            SkeletonTree {
                id: mergedSkeleton
                objectName: "animationMergedSkeleton"
                Layout.fillWidth: true
                Layout.fillHeight: true
                bones: root.playback.geometryPreview.skeletonModel
                onSelectedBoneChanged: root.playback.inspectBone(selectedBone)
            }
        }
        ScrollView {
            id: boneValues
            objectName: "animationBoneValuesPane"
            SplitView.fillHeight: true
            SplitView.minimumHeight: Math.min(145, boneSplit.height * 0.48)
            contentWidth: availableWidth
            clip: true
            Pane {
                width: boneValues.availableWidth
                padding: 9
                background: Rectangle { color: Theme.panel }
                contentItem: ColumnLayout {
                    spacing: 5
                    RowLayout {
                        visible: root.selectedBone >= 0
                        Layout.fillWidth: true
                        Label {
                            objectName: "animationInspectedBone"
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            text: root.selectedBoneName
                            font.weight: Font.DemiBold
                            font.pixelSize: 14
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                        }
                        Label {
                            objectName: "animationInspectedTime"
                            visible: root.validTrace && typeof root.playback.evaluatedTime === "number"
                            text: visible ? Number(root.playback.evaluatedTime).toFixed(3) + " s" : ""
                            color: Theme.secondary
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: !root.validTrace
                        text: L10n.text(root.selectedBone < 0 ? qsTrId("ui.AnimationTracks.select_bone")
                            : qsTrId("ui.AnimationTracks.bone_values_unavailable"))
                        color: Theme.secondary
                        wrapMode: Text.WordWrap
                    }
                    ColumnLayout {
                        visible: root.validTrace
                        Layout.fillWidth: true
                        spacing: 5
                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                text: L10n.text(qsTrId("ui.AnimationTracks.final_pose"))
                                elide: Text.ElideRight
                                font.weight: Font.DemiBold
                            }
                            UiComboBox {
                                id: poseSpace
                                objectName: "animationBonePoseSpace"
                                model: [qsTrId("ui.AnimationTracks.relative_to_parent"),
                                    qsTrId("ui.AnimationTracks.scene_coordinates")]
                                Accessible.name: L10n.text(qsTrId("ui.AnimationTracks.pose_space"))
                            }
                        }
                        PoseReadout {
                            objectName: "animationFinalBonePose"
                            value: (poseSpace.currentIndex === 1 ? root.trace.finalWorld : root.trace.finalLocal) || ({})
                        }
                        Label {
                            Layout.fillWidth: true
                            visible: root.trace.geometryHidden === true
                            text: L10n.text(qsTrId("ui.AnimationTracks.bone_geometry_hidden"))
                            color: Theme.secondary
                            wrapMode: Text.WordWrap
                        }
                        Repeater {
                            model: root.trace.ik?.length || 0
                            delegate: ViewportDetailsSection {
                                id: ikDetails
                                required property int index
                                readonly property var step: root.trace.ik ? root.trace.ik[index] : undefined
                                objectName: "animationBoneIk" + (index > 0 ? "-" + index : "")
                                expanded: false
                                title: L10n.text(qsTrId("ui.AnimationTracks.ik_weight"))
                                    + "  " + Number(step?.weight || 0).toFixed(3)
                                Label {
                                    text: L10n.text(qsTrId("ui.AnimationTracks.ik_before_world"))
                                    color: Theme.secondary
                                }
                                PoseReadout { value: ikDetails.step?.beforeWorld || ({}) }
                                Label {
                                    text: L10n.text(qsTrId("ui.AnimationTracks.ik_target_world"))
                                        + "  " + Array.from(ikDetails.step?.targetWeights || [], value => Number(value).toFixed(3)).join(" / ")
                                    color: Theme.secondary
                                }
                                PoseReadout { value: ikDetails.step?.targetWorld || ({}) }
                            }
                        }
                        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.border }
                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                text: L10n.text(qsTrId("ui.AnimationTracks.track_contributions"))
                                elide: Text.ElideRight
                                font.weight: Font.DemiBold
                            }
                            UiComboBox {
                                objectName: "animationBoneTrackFilter"
                                Layout.preferredWidth: Math.min(158, boneValues.width * 0.52)
                                Layout.minimumWidth: 0
                                model: root.contributionFilters
                                textRole: "label"
                                Accessible.name: L10n.text(qsTrId("ui.AnimationTracks.track_contributions"))
                                currentIndex: Math.max(0, model.findIndex(row => row.id === root.traceTrack))
                                onActivated: root.traceTrack = model[currentIndex].id
                            }
                        }
                        Label {
                            visible: root.filteredContributions.length === 0
                            Layout.fillWidth: true
                            text: L10n.text(qsTrId("ui.AnimationTracks.no_bone_contribution"))
                            color: Theme.secondary
                            wrapMode: Text.WordWrap
                        }
                        Repeater {
                            model: root.filteredContributions.length
                            delegate: ColumnLayout {
                                id: contribution
                                required property int index
                                readonly property var group: root.filteredContributions[index]
                                readonly property bool expanded: !!group && group.key === root.openedContribution
                                Layout.fillWidth: true
                                spacing: 2
                                UiButton {
                                    objectName: "animationBoneContribution-" + (contribution.group ? contribution.group.key : "")
                                    Layout.fillWidth: true
                                    flat: true
                                    text: contribution.group?.label || ""
                                    onClicked: root.openedContribution = contribution.expanded ? "" : contribution.group.key
                                    contentItem: RowLayout {
                                        spacing: 6
                                        UiIcon { name: contribution.expanded ? "down" : "right"; width: 12; height: 12 }
                                        Label {
                                            Layout.fillWidth: true
                                            Layout.minimumWidth: 0
                                            text: contribution.group?.label || ""
                                            elide: Text.ElideRight
                                            textFormat: Text.PlainText
                                        }
                                        Label {
                                            text: contribution.group ? root.contributionSummary(contribution.group) : ""
                                            color: Theme.secondary
                                            font.pixelSize: 11
                                        }
                                    }
                                }
                                ColumnLayout {
                                    visible: contribution.expanded
                                    Layout.fillWidth: true
                                    Layout.leftMargin: 14
                                    spacing: 3
                                    Repeater {
                                        model: contribution.expanded ? contribution.group.steps.length : 0
                                        delegate: ColumnLayout {
                                            id: detail
                                            required property int index
                                            readonly property var entry: contribution.group?.steps[index]
                                            readonly property var step: entry?.step || ({})
                                            Layout.fillWidth: true
                                            spacing: 3
                                            Label {
                                                Layout.fillWidth: true
                                                Layout.minimumWidth: 0
                                                text: detail.entry?.clip
                                                    ? detail.entry.clip + "  ·  " + Number(detail.step.sourceFrame).toFixed(2) + " f"
                                                    : L10n.text(qsTrId("ui.AnimationTracks.track_merge"))
                                                elide: Text.ElideRight
                                                font.weight: Font.DemiBold
                                                textFormat: Text.PlainText
                                            }
                                            TraceText {
                                                text: L10n.text(qsTrId("ui.SequencePane.before_blend")) + "\n" + root.transformText(detail.step.before)
                                            }
                                            TraceText {
                                                visible: detail.step.branch !== undefined
                                                text: L10n.text(qsTrId("ui.AnimationTracks.branch_output")) + "\n"
                                                    + root.transformText(detail.step.branch) + "\nW  " + Number(detail.step.translationWeight ?? 0).toFixed(4)
                                            }
                                            Label {
                                                visible: (detail.step.samples || []).length > 0
                                                text: L10n.text(qsTrId("ui.AnimationTracks.source_sample"))
                                                color: Theme.secondary
                                            }
                                            Repeater {
                                                model: detail.step.samples || []
                                                delegate: TraceText {
                                                    required property var modelData
                                                    text: modelData.rotation ? "Q  " + root.vectorText(modelData.rotation) :
                                                        modelData.target ? "T  " + root.vectorText(modelData.target) + "\nΔT " + root.vectorText(modelData.additive)
                                                            : modelData.zeroRotation ? "Q  0  0  0  1" : "T  0  0  0"
                                                }
                                            }
                                            TraceText {
                                                text: L10n.text(qsTrId("ui.SequencePane.after_blend")) + "\n" + root.transformText(detail.step.after)
                                            }
                                        }
                                    }
                                }
                                Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.border }
                            }
                        }
                    }
                }
            }
        }
    }
}
