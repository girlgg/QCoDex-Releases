#include "sequence_controller.hpp"

namespace qcodex::desktop {
    namespace {
        std::string body_asset(const composition::ModelSource &source) {
            return std::visit([](const auto &value) -> std::string {
                using T = std::decay_t<decltype(value)>;
                if constexpr (std::is_same_v<T, composition::NativeModelSource>) {
                    return value.asset_id;
                } else if constexpr (std::is_same_v<T, composition::CharacterSelection>) {
                    return value.body_asset_id;
                } else if constexpr (std::is_same_v<T, composition::WeaponSelection>) {
                    return value.model_asset_ids.empty() ? std::string{} : value.model_asset_ids.front();
                } else {
                    return value.base.model_asset_ids.empty() ? std::string{} : value.base.model_asset_ids.front();
                }
            }, source);
        }
    }
    bool SequenceController::current_game_compatible() const {
        return current &&
            (!edit.document() ||
                (current->id == edit.document()->project.resource_id &&
                    current->installation.identity == edit.document()->project.identity));
    }
    bool SequenceController::browser_compatible() const {
        return edit.document() && asset_browser_active && browser_registration && browser_asset &&
            browser_registration->id == edit.document()->project.resource_id &&
            browser_registration->installation.identity == edit.document()->project.identity &&
            browser_asset->identity == edit.document()->project.identity;
    }
    bool SequenceController::can_use_model() const {
        return browser_model && browser_compatible();
    }
    bool SequenceController::can_use_animation() const {
        return browser_animation && browser_compatible();
    }
    bool SequenceController::can_use_event_audio() const {
        return browser_audio && browser_compatible();
    }
    void SequenceController::set_browser_selection(std::optional<source::Registration> registration,
        std::optional<asset::AssetRef> asset,
        bool model,
        bool animation,
        bool audio) {
        const bool before_model = can_use_model(), before_animation = can_use_animation();
        const bool before_audio = can_use_event_audio();
        browser_registration = std::move(registration);
        browser_asset = std::move(asset);
        browser_model = model;
        browser_animation = animation;
        browser_audio = audio;
        if (before_model != can_use_model() || before_animation != can_use_animation() ||
            before_audio != can_use_event_audio()) {
            emit changed();
        }
    }
    void SequenceController::setAssetBrowserActive(bool value) {
        if (asset_browser_active == value) {
            return;
        }
        asset_browser_active = value;
        emit changed();
    }
    std::string SequenceController::model_asset_id() const {
        if (edit.document()) {
            for (const auto &object : edit.document()->project.objects) {
                if (object.id == selected_object_id) {
                    return body_asset(object.source);
                }
            }
        }
        return {};
    }
    QString SequenceController::model_reference() const {
        if (edit.document()) {
            for (const auto &object : edit.document()->project.objects) {
                if (object.id == selected_object_id) {
                    return QString::fromStdString(object.label + " · " + body_asset(object.source));
                }
            }
        }
        return {};
    }
    QString SequenceController::animation_reference() const {
        if (edit.document()) {
            for (const auto &clip : edit.document()->project.clips) {
                if (clip.id == selected_clip_id) {
                    return QString::fromStdString(clip.label + " · " + clip.animation);
                }
            }
        }
        return {};
    }
    bool SequenceController::can_locate_model() const {
        return !model_asset_id().empty();
    }
    bool SequenceController::can_locate_animation() const {
        if (edit.document()) {
            for (const auto &clip : edit.document()->project.clips) {
                if (clip.id == selected_clip_id) {
                    return !clip.animation.empty();
                }
            }
        }
        return false;
    }
    void SequenceController::chooseReference(int kind) {
        if (kind >= 0 && kind <= 2) {
            emit sourceBrowseRequested(kind);
        }
    }
    void SequenceController::setEventAudio(const QString &clip_id, int event, bool clear) {
        if (!editable() || event < 0 || (!clear && !can_use_event_audio()) ||
            playback_controller.eventAudio(clip_id, event).isEmpty()) {
            return;
        }
        auto project = edit.document()->project;
        const auto clip = std::ranges::find(project.clips, clip_id.toULongLong(), &sequence::Clip::id);
        if (clip == project.clips.end()) {
            return;
        }
        const auto index = std::uint32_t(event);
        if (clear) {
            clip->event_audio.erase(index);
        } else {
            clip->event_audio.insert_or_assign(index, browser_asset->asset_id);
        }
        apply(std::move(project));
    }
    void SequenceController::locateReference(int kind) {
        if (!edit.document()) {
            return;
        }
        if (kind == 0) {
            const auto asset = model_asset_id();
            if (!asset.empty()) {
                emit sourceLocateRequested(QString::fromStdString(edit.document()->project.resource_id),
                    QString::fromStdString(asset),
                    edit.document()->project.identity);
            }
        } else if (kind == 1) {
            for (const auto &clip : edit.document()->project.clips) {
                if (clip.id == selected_clip_id) {
                    emit sourceLocateRequested(QString::fromStdString(edit.document()->project.resource_id),
                        QString::fromStdString(clip.animation),
                        edit.document()->project.identity);
                    break;
                }
            }
        }
    }
    void SequenceController::useSelectedModel(bool replace, int lod) {
        enqueue_native(false, replace, lod);
    }
    void SequenceController::useSelectedAnimation(bool replace) {
        enqueue_native(true, replace);
    }
}
