#include "animation_controller.hpp"
#include "event_rows.hpp"
#include <algorithm>
#include <cmath>
#include <format>

namespace qcodex::desktop {
    namespace {
        QString event_class(asset::AnimEventClass kind) {
            switch (kind) {
            case asset::AnimEventClass::plain:
                return "plain";
            case asset::AnimEventClass::accompanied:
                return "accompanied";
            case asset::AnimEventClass::compound:
                return "compound";
            case asset::AnimEventClass::window_start:
                return "window_start";
            case asset::AnimEventClass::window_end:
                return "window_end";
            case asset::AnimEventClass::bit7:
                return "bit7";
            default:
                return "unknown";
            }
        }
    }
    float AnimationController::first_frame() const {
        return use_preview_range ? preview_first : 0;
    }
    float AnimationController::last_play_frame() const {
        return use_preview_range ? preview_last : float(length());
    }
    bool AnimationController::can_play() const {
        return source && model && binding && !is_busy && binding_error.isEmpty() && pose_error.isEmpty() &&
            source->data.animation.framerate > 0 && source->data.animation.sample_count() > 1 &&
            last_play_frame() > first_frame();
    }
    UiText AnimationController::playback_status() const {
        if (is_busy) {
            return ui_message("ui.AnimationPanel.loading");
        }
        if (!source) {
            return error_text.isEmpty() ? ui_message("ui.AnimationPanel.no_animation") : error_text;
        }
        if (!model) {
            return ui_message("ui.AnimationPanel.need_configuration");
        }
        if (!binding_error.isEmpty()) {
            return binding_error;
        }
        if (!pose_error.isEmpty()) {
            return pose_error;
        }
        if (source->data.animation.sample_count() <= 1 || source->data.animation.framerate <= 0) {
            return ui_message("ui.AnimationPanel.no_samples");
        }
        if (last_play_frame() <= first_frame()) {
            return ui_message("ui.AnimationPanel.single_frame_range");
        }
        if (!binding) {
            return ui_message("ui.AnimationPanel.need_binding");
        }
        return ui_message(binding->misses.empty() ? "ui.AnimationPanel.playable" : "ui.AnimationPanel.partial_binding");
    }
    QVariantMap AnimationController::timing() const {
        if (!source) {
            return {};
        }
        const auto &doc = source->data.animation;
        return {{"assetId", QString::fromStdString(source->asset.asset_id)},
            {"sampleCount", qulonglong(doc.sample_count())},
            {"lastFrame", doc.last_frame()},
            {"fps", doc.framerate},
            {"duration", doc.duration_secs()},
            {"secondsAvailable", doc.framerate > 0},
            {"frameDomain",
                doc.frame_domain == asset::AnimFrameDomain::frame_count ? "frame_count" : "inclusive_last_frame"}};
    }
    int AnimationController::scope_index() const {
        if (!model || !configured_scope) {
            return 0;
        }
        const auto found = std::ranges::find(model->scopes, *configured_scope, &composition::AnimationScope::id);
        return found == model->scopes.end() ? 0 : int(found - model->scopes.begin()) + 1;
    }
    QVariantList AnimationController::scopes() const {
        QVariantList rows{QVariant(ui_message("ui.AnimationPanel.all_models"))};
        if (model) {
            for (const auto &scope : model->scopes) {
                rows.push_back(QString::fromStdString(scope.label));
            }
        }
        return rows;
    }
    QVariantList AnimationController::mode_rows() const {
        static constexpr const char *labels[] = {"ui.AnimationTracks.accumulate",
            "ui.AnimationTracks.blend_to_pose",
            "ui.AnimationTracks.quaternion_multiply"};
        QVariantList rows;
        for (int n = 0; n < 3; ++n) {
            const auto mode = static_cast<asset::AnimPlaybackMode>(n);
            const bool available = source &&
                std::ranges::find(source->data.animation.capabilities.playback_modes, mode) !=
                    source->data.animation.capabilities.playback_modes.end();
            rows.push_back(QVariantMap{{"name", QVariant(ui_message(labels[n]))},
                {"available", available},
                {"reason", available ? QVariant{} : QVariant(ui_message("ui.AnimationPanel.mode_unavailable"))}});
        }
        return rows;
    }
    void AnimationController::setScope(int index) {
        if (!model || index < 0 || index > int(model->scopes.size())) {
            return;
        }
        const auto scope = index ? std::optional(model->scopes[std::size_t(index - 1)].id) : std::nullopt;
        if (scope == configured_scope) {
            return;
        }
        configured_scope = scope;
        rebind();
    }
    void AnimationController::setPreviewRange(double first, double last) {
        if (!source || !std::isfinite(first) || !std::isfinite(last)) {
            return;
        }
        preview_first = float(std::clamp(std::floor(first), 0., length()));
        preview_last = float(std::clamp(std::floor(last), double(preview_first), length()));
        use_preview_range = true;
        seek(std::clamp(double(current_frame), double(preview_first), double(preview_last)));
        emit changed();
    }
    void AnimationController::setRangeEnabled(bool enabled) {
        use_preview_range = enabled;
        if (source) {
            seek(std::clamp(double(current_frame), double(first_frame()), double(last_play_frame())));
        }
        emit changed();
    }
    void AnimationController::resetRange() {
        use_preview_range = false;
        preview_first = 0;
        preview_last = float(length());
        pause();
        emit changed();
    }
    QVariantMap animation_event_row(const asset::AnimDocument &doc, std::size_t n) {
        const auto &event = doc.events[n];
        QVariant name;
        if (event.identifier_index < doc.identifiers.size() && doc.identifiers[event.identifier_index]) {
            name = QString::fromStdString(*doc.identifiers[event.identifier_index]);
        } else if (event.identifier) {
            name = QString::fromStdString(*event.identifier);
        } else {
            name = QVariant(ui_message("message.animation-controller.event", {QString::number(n)}));
        }
        QVariantList parameters;
        if (event.bundle) {
            for (const auto &parameter : *event.bundle) {
                static constexpr const char *kinds[] = {"name_ref", "floating", "boolean", "raw"};
                auto value = std::visit([](auto raw) -> QString {
                    if constexpr (std::is_floating_point_v<decltype(raw)>) {
                        return QString::number(raw, 'g', 9);
                    } else {
                        return QString::fromStdString(std::format("0x{:016x}", raw));
                    }
                }, parameter.value);
                if (parameter.kind == asset::AnimEventParam::Kind::name_ref) {
                    const auto *index = std::get_if<std::uint64_t>(&parameter.value);
                    if (index && *index < doc.identifiers.size() && doc.identifiers[*index]) {
                        value = QString::fromStdString(*doc.identifiers[*index]) + QStringLiteral(" · ") + value;
                    }
                }
                const auto kind = static_cast<unsigned>(parameter.kind);
                parameters.push_back(QVariantMap{{"kind", kind < 4 ? kinds[kind] : "unknown"}, {"value", value}});
            }
        }
        return QVariantMap{{"index", int(n)},
            {"frame", event.frame_absolute},
            {"sourceFrame", event.frame},
            {"seconds", event.seconds},
            {"name", name},
            {"identifier", QString::fromStdString(event.identifier.value_or(""))},
            {"identifierIndex", event.identifier_index},
            {"class", event_class(event.classification)},
            {"parameters", parameters},
            {"parameterCount", parameters.size()},
            {"hasBundle", event.bundle.has_value()}};
    }
    void AnimationController::rebuild_events() {
        event_rows.clear();
        if (source) {
            const auto &doc = source->data.animation;
            for (std::size_t n = 0; n < doc.events.size(); ++n) {
                event_rows.push_back(animation_event_row(doc, n));
            }
        }
    }
}
