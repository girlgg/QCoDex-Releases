#include "localization/message.hpp"
// Frozen animation_editor.rs mount_targets/sync_bones and edit callbacks.
#include "sequence_controller.hpp"
#include <algorithm>
#include <set>
#include <qcodex/sequences/editing.hpp>

namespace qcodex::desktop {
    void SequenceController::refresh_rig() {
        const auto scene = playback_controller.editor_scene();
        available_mount_targets.clear();
        mount_target_rows = {QVariantMap{{"label", qcodex::desktop::ui_message("message.editor-rig.no_attachment")},
            {"parent", QString{}},
            {"scope", QString{}}}};
        scope_rows = {QVariantMap{{"id", QString{}},
            {"label", qcodex::desktop::ui_message("message.editor-rig.object_default_component")},
            {"bones", 0}}};
        has_rig = false;
        mount_target_index = 0;
        const sequence::Object *selected = nullptr;
        const sequence::Clip *selected_clip = nullptr;
        const sequence::Track *selected_track = nullptr;
        if (this->edit.document()) {
            for (const auto &o : this->edit.document()->project.objects) {
                if (o.id == selected_object_id) {
                    selected = &o;
                }
            }
            for (const auto &c : this->edit.document()->project.clips) {
                if (c.id == selected_clip_id) {
                    selected_clip = &c;
                }
            }
            for (const auto &track : edit.document()->project.tracks) {
                if (track.id == selected_track_id) {
                    selected_track = &track;
                }
            }
        }
        if (scene && this->edit.document() && selected) {
            const auto owner = std::ranges::find(scene->objects, selected_object_id, &sequence::ObjectRig::id);
            if (owner != scene->objects.end()) {
                has_rig = !owner->scopes.empty();
                for (const auto &scope : owner->scopes) {
                    scope_rows.push_back(QVariantMap{{"id", QString::fromStdString(scope.id)},
                        {"label", QString::fromStdString(scope.label)},
                        {"bones", qulonglong(scope.bones.size())}});
                }
            }
            for (const auto &rig : scene->objects) {
                if (rig.id == selected_object_id) {
                    continue;
                }
                const auto instance =
                    std::ranges::find(this->edit.document()->project.objects, rig.id, &sequence::Object::id);
                if (instance == this->edit.document()->project.objects.end()) {
                    continue;
                }
                const sequence::Object *current = &*instance;
                bool descendant = false;
                std::set<std::uint64_t> seen;
                while (current) {
                    if (current->id == selected_object_id || !seen.insert(current->id).second) {
                        descendant = true;
                        break;
                    }
                    if (!current->mount) {
                        break;
                    }
                    const auto parent = std::ranges::find(
                        this->edit.document()->project.objects, current->mount->parent, &sequence::Object::id);
                    current = parent == this->edit.document()->project.objects.end() ? nullptr : &*parent;
                }
                if (descendant) {
                    continue;
                }
                for (const auto &scope : rig.scopes) {
                    MountTarget target{rig.id, scope.id, QString::fromStdString(instance->label + " · " + scope.label)};
                    mount_target_rows.push_back(QVariantMap{{"label", target.label},
                        {"parent", QString::number(target.object)},
                        {"scope", QString::fromStdString(target.scope)}});
                    available_mount_targets.push_back(std::move(target));
                }
            }
        }
        auto target = selected_mount_target;
        const auto mount = selected ? selected->mount : std::optional<sequence::Mount>{};
        if (!target && mount) {
            target = std::pair{mount->parent, mount->scope};
        }
        if (target) {
            for (std::size_t n = 0; n < available_mount_targets.size(); ++n) {
                if (available_mount_targets[n].object == target->first &&
                    available_mount_targets[n].scope == target->second) {
                    mount_target_index = static_cast<int>(n) + 1;
                    break;
                }
            }
        }
        if (target && mount_target_index > 0) {
            mount_bone_rows.publish(scene, target->first, target->second, false, {}, mount);
        } else {
            mount_bone_rows.publish({}, 0, {}, false);
        }
        if (selected_clip) {
            mask_bone_rows.publish(scene, selected_clip->object, selected_clip->scope, true, selected_clip->bone_mask);
        } else if (selected_track) {
            mask_bone_rows.publish(scene, selected_track->object, {}, true, selected_track->bone_mask, {}, true);
        } else {
            mask_bone_rows.publish({}, 0, {}, true);
        }
        refresh_rig_names();
        emit rigChanged();
    }
    void SequenceController::refresh_rig_names() {
        const auto names = playback_controller.preview()->name_view();
        mount_bone_rows.publish_names(names);
        mask_bone_rows.publish_names(names);
    }
    bool SequenceController::known_scope(const QString &value) const {
        return std::ranges::any_of(scope_rows, [&](const auto &row) {
            return row.toMap().value(QStringLiteral("id")).toString() == value;
        });
    }
    void SequenceController::selectScope(const QString &value) {
        if (!editable() || !known_scope(value)) {
            return;
        }
        this->scope = value.toStdString();
        selected_clip_id = 0;
        selected_mount_target.reset();
        emit selectionChanged();
        emit changed();
    }
    void SequenceController::selectMountTarget(int index) {
        if (!editable()) {
            return;
        }
        if (index == 0) {
            selected_mount_target.reset();
            auto project = this->edit.document()->project;
            if (auto *selected = object(project)) {
                sequence::set_mount(*selected, std::nullopt);
                apply(std::move(project));
            }
            refresh_rig();
            return;
        }
        if (index < 1 || static_cast<std::size_t>(index) > available_mount_targets.size()) {
            return;
        }
        const auto &target = available_mount_targets[index - 1];
        selected_mount_target = std::pair{target.object, target.scope};
        refresh_rig();
    }
    void SequenceController::mountBone(const QString &value) {
        if (!editable() || !mount_bone_rows.contains(value.toStdString())) {
            return;
        }
        std::optional<std::pair<std::uint64_t, std::string>> target = selected_mount_target;
        auto project = this->edit.document()->project;
        if (auto *selected = object(project)) {
            if (!target && selected->mount) {
                target = std::pair{selected->mount->parent, selected->mount->scope};
            }
            if (!target) {
                return;
            }
            sequence::set_mount(*selected, sequence::Mount{target->first, target->second, value.toStdString(),
                selected->mount ? selected->mount->driven_root : std::nullopt});
            apply(std::move(project));
        }
    }
    void SequenceController::toggleMaskBone(const QString &value) {
        if (!editable() || !mask_bone_rows.contains(value.toStdString())) {
            return;
        }
        auto project = this->edit.document()->project;
        if (auto *selected = clip(project)) {
            sequence::toggle_mask_bone(*selected, value.toStdString(), mask_bone_rows.identifiers());
            apply(std::move(project));
        } else if (auto *selected = track(project)) {
            sequence::toggle_mask_bone(selected->bone_mask, value.toStdString(), mask_bone_rows.identifiers());
            apply(std::move(project));
        }
    }
    void SequenceController::clearMask() {
        if (!editable()) {
            return;
        }
        auto project = this->edit.document()->project;
        if (auto *selected = clip(project)) {
            selected->binding_branch.reset();
            sequence::clear_bone_mask(*selected);
            apply(std::move(project));
        } else if (auto *selected = track(project)) {
            selected->bone_mask.reset();
            apply(std::move(project));
        }
    }
    void SequenceController::setClipBinding(const QString &object, const QString &component) {
        if (!editable() || !std::ranges::any_of(animation_target_rows, [&](const auto &target) {
            const auto row = target.toMap();
            return row.value("object").toString() == object && row.value("scope").toString() == component;
        })) {
            return;
        }
        auto project = this->edit.document()->project;
        if (auto *selected = clip(project)) {
            selected->object = object.toULongLong();
            selected->scope = component.toStdString();
            if (apply(std::move(project))) {
                selectClip(QString::number(selected_clip_id));
            }
        }
    }
    void SequenceController::setBindingPreference(const QString &object, const QString &component) {
        if (!editable() || !std::ranges::any_of(animation_target_rows, [&](const auto &target) {
            const auto row = target.toMap();
            return row.value("object").toString() == object && row.value("scope").toString() == component;
        })) {
            return;
        }
        auto project = edit.document()->project;
        if (auto *selected = clip(project)) {
            const auto target = object.toULongLong();
            selected->binding_preference =
                target ? std::optional(sequence::BindingPreference{target, component.toStdString()}) : std::nullopt;
            apply(std::move(project));
        }
    }
    void SequenceController::setMaskBranch(const QString &value, bool exclude) {
        const auto scene = playback_controller.editor_scene();
        if (!editable() || !transient || !scene) {
            return;
        }
        const auto identifier = value.toStdString();
        const auto root = std::ranges::find_if(scene->binding_bones, [&](auto bone) {
            return scene->skeleton.bones[bone].identifier == identifier;
        });
        if (root == scene->binding_bones.end()) {
            return;
        }
        auto project = edit.document()->project;
        auto *selected = clip(project);
        if (!selected) {
            return;
        }
        const auto owner = std::ranges::find_if(scene->objects, [&](const auto &rig) {
            return std::ranges::find(rig.bone_map, *root) != rig.bone_map.end();
        });
        if (owner == scene->objects.end()) {
            return;
        }
        selected->binding_branch = sequence::BindingBranch{owner->id, identifier, exclude};
        selected->bone_mask.reset();
        apply(std::move(project));
    }
}
