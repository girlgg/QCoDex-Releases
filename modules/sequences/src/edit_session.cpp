#include <qcodex/localization/message.hpp>
#include <algorithm>
#include <cmath>
#include <qcodex/sequences/edit_session.hpp>
namespace qcodex::sequence {
    bool EditSession::load(Document document, diagnostics::Failure &operation_failure) {
        if (!document.project.validate(operation_failure)) {
            return false;
        }
        current_document = std::move(document);
        saved_project = current_document->project;
        undo_history.clear();
        redo_history.clear();
        is_dirty = false;
        this->next_id = 1;
        observe_ids(current_document->project);
        ++document_revision;
        return true;
    }
    void EditSession::observe_ids(const Project &project) {
        for (const auto &object : project.objects) {
            this->next_id = std::max(this->next_id, object.id == UINT64_MAX ? UINT64_MAX : object.id + 1);
        }
        for (const auto &clip : project.clips) {
            this->next_id = std::max(this->next_id, clip.id == UINT64_MAX ? UINT64_MAX : clip.id + 1);
        }
        for (const auto &track : project.tracks) {
            this->next_id = std::max(this->next_id, track.id == UINT64_MAX ? UINT64_MAX : track.id + 1);
        }
    }
    void EditSession::reset() {
        current_document.reset();
        undo_history.clear();
        redo_history.clear();
        saved_project = {};
        next_id = 1;
        is_dirty = false;
        ++document_revision;
    }
    bool EditSession::apply(Project project, bool &operation_output, diagnostics::Failure &operation_failure) {
        if (!current_document) {
            operation_failure = diagnostics::Failure{"document_closed", "No sequence document is open"};
            return false;
        }
        if (!project.validate(operation_failure)) {
            return false;
        }
        if (project == current_document->project) {
            operation_output = false;
            return true;
        }
        undo_history.push_back(current_document->project);
        if (undo_history.size() > 64) {
            undo_history.erase(undo_history.begin());
        }
        redo_history.clear();
        current_document->project = std::move(project);
        observe_ids(current_document->project);
        is_dirty = current_document->project != saved_project;
        operation_output = true;
        ++document_revision;
        return true;
    }
    bool EditSession::restore(std::vector<Project> &from, std::vector<Project> &to, bool &operation_output) {
        if (!current_document || from.empty()) {
            operation_output = false;
            return true;
        }
        to.push_back(current_document->project);
        current_document->project = std::move(from.back());
        from.pop_back();
        is_dirty = current_document->project != saved_project;
        operation_output = true;
        ++document_revision;
        return true;
    }
    bool EditSession::undo(bool &operation_output, diagnostics::Failure &) {
        return restore(undo_history, redo_history, operation_output);
    }
    bool EditSession::redo(bool &operation_output, diagnostics::Failure &) {
        return restore(redo_history, undo_history, operation_output);
    }
    bool EditSession::accept_saved(const Document &saved, diagnostics::Failure &operation_failure) {
        if (!current_document || current_document->id != saved.id) {
            operation_failure = diagnostics::Failure{"superseded", "The saved sequence is no longer the open document"};
            return false;
        }
        if (!saved.project.validate(operation_failure)) {
            return false;
        }
        current_document->name = saved.name;
        saved_project = saved.project;
        is_dirty = current_document->project != saved_project;
        ++document_revision;
        return true;
    }
    bool EditSession::accept_renamed(const Document &document, diagnostics::Failure &operation_failure) {
        if (!current_document || current_document->id != document.id) {
            operation_failure = {"superseded", "The renamed sequence is no longer the open document"};
            return false;
        }
        current_document->name = document.name;
        ++document_revision;
        return true;
    }
    bool EditSession::add(
        const AnimationEdit &input, SourceEditResult &operation_output, diagnostics::Failure &operation_failure) {
        if (!current_document || !input.source) {
            operation_failure = {"invalid_sequence", "An open document and animation source are required"};
            return false;
        }
        if (input.source->identity != current_document->project.identity) {
            operation_failure = {"identity_mismatch", "The addition source does not belong to this project"};
            return false;
        }
        if (!input.source->lease->verify(operation_failure)) {
            return false;
        }
        if (!input.replace_clip && (next_id == UINT64_MAX || (!input.track && next_id == UINT64_MAX - 1))) {
            operation_failure = {
                "sequence_limit", localization::message("message.additions.project_object_identifiers_exhausted")};
            return false;
        }
        auto project = current_document->project;
        std::uint64_t target = 0;
        const auto &animation = input.source->data.animation;
        const float source_duration = animation.duration_secs();
        const bool pose_source = animation.sample_count() == 1 && !animation.numframes &&
            std::ranges::any_of(animation.curves, [](const auto &curve) {
                return curve.bone.identifier.has_value();
            });
        const float default_duration = pose_source && source_duration == 0
            ? 1.f / (animation.framerate > 0 ? animation.framerate : 30.f)
            : source_duration;
        if ((!animation.numframes && !pose_source) || !std::isfinite(default_duration) || default_duration <= 0 ||
            animation.capabilities.playback_modes.empty()) {
            operation_failure = diagnostics::Failure{"animation_unavailable",
                qcodex::localization::message("message.additions.the_animation_has_no_playable_duration_or_mode")};
            return false;
        }
        if (!input.replace_clip && input.object &&
            std::ranges::find(project.objects, input.object, &sequence::Object::id) == project.objects.end()) {
            operation_failure = diagnostics::Failure{"object_missing",
                qcodex::localization::message(
                    "message.additions.the_target_object_was_removed_drop_the_animation_again")};
            return false;
        }
        target = input.replace_clip ? *input.replace_clip : next_id;
        auto found = std::ranges::find(project.clips, target, &sequence::Clip::id);
        const auto mode = std::ranges::find(animation.capabilities.playback_modes,
                              asset::AnimPlaybackMode::lerp_to_target) != animation.capabilities.playback_modes.end()
            ? asset::AnimPlaybackMode::lerp_to_target
            : animation.capabilities.playback_modes.front();
        if (input.replace_clip && found == project.clips.end()) {
            operation_failure = diagnostics::Failure{
                "clip_missing", qcodex::localization::message("message.additions.the_target_clip_was_removed")};
            return false;
        }
        if (!input.replace_clip) {
            sequence::Clip clip;
            clip.id = target;
            clip.object = input.object;
            clip.track = input.track;
            if (!clip.track) {
                Track track;
                track.id = next_id + 1;
                track.label = input.label;
                clip.track = track.id;
                project.tracks.push_back(std::move(track));
            }
            clip.scope = input.scope;
            clip.start = std::max(0.f, input.start);
            clip.mode = mode;
            project.clips.push_back(std::move(clip));
            found = project.clips.end() - 1;
        }
        if (found->animation != input.source->asset.asset_id || found->content_revision != input.source->input_sha256) {
            found->event_audio.clear();
        }
        found->label = input.label;
        found->animation = input.source->asset.asset_id;
        found->content_revision = input.source->input_sha256;
        if (!input.replace_clip || !pose_source) {
            found->duration = default_duration;
        }
        found->source_in = 0;
        std::erase_if(found->weight_keys, [&](auto key) {
            return key.time > found->duration;
        });
        if (std::ranges::find(animation.capabilities.playback_modes, found->mode) ==
            animation.capabilities.playback_modes.end()) {
            found->mode = mode;
        }
        bool changed;
        if (!apply(std::move(project), changed, operation_failure)) {
            return false;
        }
        operation_output = {changed, target};
        return true;
    }
    bool EditSession::add(Track track, SourceEditResult &operation_output, diagnostics::Failure &operation_failure) {
        if (!current_document || next_id == UINT64_MAX) {
            operation_failure = {
                "sequence_limit", localization::message("message.additions.project_object_identifiers_exhausted")};
            return false;
        }
        auto project = current_document->project;
        const auto id = next_id;
        track.id = id;
        project.tracks.push_back(std::move(track));
        bool changed;
        if (!apply(std::move(project), changed, operation_failure)) {
            return false;
        }
        operation_output = {changed, id};
        return true;
    }
    bool EditSession::add(
        const ModelEdit &input, SourceEditResult &operation_output, diagnostics::Failure &operation_failure) {
        if (!current_document) {
            operation_failure = {"document_closed", "No sequence document is open"};
            return false;
        }
        const asset::SkeletonData *skeleton = nullptr;
        const bool verified = std::visit([&](const auto &source) {
            if (!source || source->identity != current_document->project.identity) {
                operation_failure = {"identity_mismatch", "The addition source does not belong to this project"};
                return false;
            }
            if constexpr (std::is_same_v<std::decay_t<decltype(source)>, std::shared_ptr<const asset::SourceModel>>) {
                const auto *native = std::get_if<ModelSource>(&input.selection);
                if (!native || native->asset_id != source->asset.asset_id ||
                    native->lod != source->model.selected_lod) {
                    operation_failure = {"invalid_sequence", "The model selection does not match its prepared source"};
                    return false;
                }
                skeleton = source->model.skeleton ? &*source->model.skeleton : nullptr;
                return source->lease->verify(operation_failure);
            } else {
                if (input.selection != source->selection) {
                    operation_failure = {
                        "invalid_sequence", "The composition selection does not match its prepared source"};
                    return false;
                }
                skeleton = source->skeleton ? &*source->skeleton : nullptr;
                return source->verify(operation_failure);
            }
        }, input.source);
        if (!verified) {
            return false;
        }
        if (!input.replace_object && next_id == UINT64_MAX) {
            operation_failure = {
                "sequence_limit", localization::message("message.additions.project_object_identifiers_exhausted")};
            return false;
        }
        auto project = current_document->project;
        const auto target = input.replace_object ? *input.replace_object : next_id;
        const auto found = std::ranges::find(project.objects, target, &Object::id);
        if (input.replace_object) {
            if (found == project.objects.end()) {
                operation_failure = {
                    "object_missing", localization::message("message.additions.the_object_to_replace_was_removed")};
                return false;
            }
            if (found->mount && found->mount->driven_root && (!skeleton || !skeleton->bind_pose_verified ||
                    std::ranges::count_if(skeleton->bones, [&](const auto &bone) {
                        return !bone.parent && bone.identifier == *found->mount->driven_root;
                    }) != 1)) {
                found->mount->driven_root.reset();
            }
            found->source = input.selection;
            found->label = input.label;
        } else {
            Object object;
            object.id = target;
            object.label = input.label;
            object.source = input.selection;
            project.objects.push_back(std::move(object));
        }
        bool changed;
        if (!apply(std::move(project), changed, operation_failure)) {
            return false;
        }
        operation_output = {changed, target};
        return true;
    }
} // namespace qcodex::sequence
