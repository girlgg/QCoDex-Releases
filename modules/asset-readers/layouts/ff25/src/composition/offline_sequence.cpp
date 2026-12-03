#include <qcodex/localization/message.hpp>
// Support independent-layer sampling; runtime state and weight programs remain unsupported.
#include <qcodex/asset_readers/ff25/composition.hpp>
#include <qcodex/catalog/service.hpp>
#include <qcodex/animation/animation.hpp>
#include "../formats/ff25.hpp"
#include "../native/fastfile/package.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <format>

namespace qcodex::asset_readers::ff25 {
    namespace {
        using namespace composition;
        constexpr float tolerance = 1e-4f;
        constexpr std::array<std::string_view, 8> builtin_weights = {"left_hand",
            "right_hand",
            "left_foot",
            "right_foot",
            "back_left_foot",
            "back_right_foot",
            "front_center_foot",
            "back_center_foot"};
        bool mode(const asset::AnimDocument &document,
            std::string &operation_output,
            diagnostics::Failure &operation_failure) {
            const auto &modes = document.capabilities.playback_modes;
            if (modes.empty()) {
                operation_failure = diagnostics::Failure{"playback_mode_unsupported",
                    qcodex::localization::message(
                        "message.offline-sequence.animation_declares_no_evaluable_playback_modes",
                        {document.logical_key})};
                return false;
            }
            const auto selected = std::ranges::find(modes, asset::AnimPlaybackMode::lerp_to_target) != modes.end()
                ? asset::AnimPlaybackMode::lerp_to_target
                : modes.front();
            switch (selected) {
            case asset::AnimPlaybackMode::additive: {
                operation_output = "additive";
                return true;
            }
            case asset::AnimPlaybackMode::lerp_to_target: {
                operation_output = "lerp_to_target";
                return true;
            }
            case asset::AnimPlaybackMode::relative_rotation: {
                operation_output = "relative_rotation";
                return true;
            }
            }
            operation_failure = diagnostics::Failure{"playback_mode_unsupported",
                qcodex::localization::message("message.offline-sequence.animation_declares_an_invalid_playback_mode")};
            return false;
        }
        std::vector<std::string> events(const asset::AnimDocument &document, float frame) {
            std::vector<std::string> result;
            const auto start = std::floor(frame);
            for (const auto &event : document.events) {
                if (event.frame_absolute >= start - tolerance && event.frame_absolute <= frame + tolerance) {
                    if (event.identifier_index < document.identifiers.size() &&
                        document.identifiers[event.identifier_index]) {
                        result.push_back(*document.identifiers[event.identifier_index]);
                    } else {
                        result.push_back(event.identifier.value_or(std::to_string(event.identifier_index)));
                    }
                }
            }
            return result;
        }
        class OfflineSequence final : public IOfflineSequence {
        public:
            explicit OfflineSequence(const catalog::Service &catalog) : catalog(catalog) {}
            source::FormatIdentity identity() const override {
                return native::fastfile::source_description().identity;
            }
            bool evaluate(const source::SourceContext &installation,
                const VmRequest &request,
                VmSequence &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop) const override {
                if (!formats::validate_source_context(installation, operation_failure)) {
                    return false;
                }

                if (installation.identity != identity()) {
                    operation_failure = diagnostics::Failure{"unsupported_vm_build",
                        qcodex::localization::message(
                            "message.offline-sequence.this_build_has_no_implemented_offline_vm_rules")};
                    return false;
                }
                if (request.resource_id.empty() || request.animations.empty()) {
                    operation_failure = diagnostics::Failure{"invalid_arguments",
                        qcodex::localization::message(
                            "message.offline-sequence.state_machine_request_requires_game_and_an_animation_list")};
                    return false;
                }
                for (float point : request.frames) {
                    if (!std::isfinite(point)) {
                        operation_failure = diagnostics::Failure{"invalid_arguments",
                            qcodex::localization::message("message.offline-sequence.sample_frame_must_be_finite")};
                        return false;
                    }
                }
                VmSequence result;
                result.request = request;
                for (const auto &parameter : request.parameters) {
                    if (std::ranges::find(builtin_weights, parameter.key) == builtin_weights.end()) {
                        operation_failure = diagnostics::Failure{"invalid_arguments",
                            qcodex::localization::message(
                                "message.offline-sequence.unknown_state_machine_parameter_key_only_the_eight_built_in_weight_program_names",
                                {parameter.key})};
                        return false;
                    }
                    result.unsupported.push_back(qcodex::localization::message(
                        "message.offline-sequence.builtin_weight_program_evaluation_requires_entity_runtime_state_posestate_tag_tables_cvar_offline",
                        {parameter.key}));
                }
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                catalog::ReadSession view;
                if (!this->catalog.read_session(installation, view, operation_failure, stop)) {
                    return false;
                }
                std::shared_ptr<const asset::SourceModel> skeleton_source;
                const asset::SkeletonData *skeleton = nullptr;
                if (request.skeleton) {
                    catalog::CatalogEntry read_1;
                    if (!view.asset(*request.skeleton, read_1, operation_failure)) {
                        return false;
                    }
                    const auto ref = std::move(read_1).ref;
                    if (ref.type_id != "native:25:ddc67364") {
                        operation_failure = diagnostics::Failure{"asset_not_model",
                            qcodex::localization::message(
                                "message.offline-sequence.skeleton_is_not_a_model_asset", {*request.skeleton})};
                        return false;
                    }
                    std::shared_ptr<const asset::SourceModel> read_2;
                    if (!this->catalog.model_shared(installation, ref, read_2, operation_failure, {}, stop)) {
                        return false;
                    }
                    skeleton_source = std::move(read_2);
                    const auto &model = skeleton_source->model;
                    if (model.meshes.empty()) {
                        operation_failure = diagnostics::Failure{"preview_unavailable",
                            qcodex::localization::message(
                                "message.offline-sequence.skeleton_no_geometry_declared_the_model_declares_no_displayable_surfaces",
                                {*request.skeleton})};
                        return false;
                    }
                    if (!model.skeleton) {
                        operation_failure = diagnostics::Failure{"skeleton_missing",
                            qcodex::localization::message(
                                "message.offline-sequence.skeleton_has_no_skeleton_data", {*request.skeleton})};
                        return false;
                    }
                    if (!model.skeleton->bind_pose_verified) {
                        operation_failure = diagnostics::Failure{"skeleton_unverified",
                            qcodex::localization::message(
                                "message.offline-sequence.skeleton_skeleton_failed_bind_pose_verification_sequence_results_are_unreliable",
                                {*request.skeleton})};
                        return false;
                    }
                    skeleton = &*model.skeleton;
                    result.sources.push_back(*skeleton_source);
                }
                bool multi_or_wide = request.animations.size() > 1;
                result.layers.reserve(request.animations.size());
                for (std::size_t index = 0; index < request.animations.size(); ++index) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    const auto &id = request.animations[index];
                    catalog::CatalogEntry read_3;
                    if (!view.asset(id, read_3, operation_failure)) {
                        return false;
                    }
                    const auto ref = std::move(read_3).ref;
                    if (ref.type_id != "native:25:622d3ebe") {
                        operation_failure = diagnostics::Failure{"asset_not_animation",
                            qcodex::localization::message(
                                "message.offline-sequence.asset_is_not_an_animation_and_cannot_participate_in_a_state_machine_sequence",
                                {id})};
                        return false;
                    }
                    std::shared_ptr<const asset::SourceAnimation> source;
                    if (!this->catalog.animation_shared(installation, ref, source, operation_failure, {}, stop)) {
                        return false;
                    }
                    const auto &document = source->data.animation;
                    VmLayer layer;
                    layer.index = static_cast<std::uint32_t>(index);
                    layer.animation = id;
                    std::string read_4_input_value;
                    if (!mode(document, read_4_input_value, operation_failure)) {
                        return false;
                    }
                    auto read_4 = std::move(read_4_input_value);
                    layer.mode = std::move(read_4);
                    multi_or_wide |= document.numframes > 255;
                    std::uint32_t bound = 0;
                    if (skeleton) {
                        const auto binding = animation::bind(document, *skeleton);
                        bound = static_cast<std::uint32_t>(binding.identifier_hits);
                        for (const auto &miss : binding.misses) {
                            result.diagnostics.push_back({miss.code,
                                qcodex::localization::message(
                                    "message.offline-sequence.layer", {index, id, miss.message})});
                        }
                    }
                    layer.frames.reserve(request.frames.size());
                    const auto end = float(document.numframes);
                    for (float point : request.frames) {
                        if ((stop).stop_requested()) {
                            operation_failure = diagnostics::cancellation_failure();
                            return false;
                        }

                        if (point < -tolerance || point > end + tolerance) {
                            operation_failure = diagnostics::Failure{"frame_out_of_range",
                                qcodex::localization::message(
                                    "message.offline-sequence.layer_sample_frame_is_outside_0",
                                    {index, id, point, end})};
                            return false;
                        }
                        const auto frame = std::clamp(point, 0.f, end);
                        animation::Sample sample;
                        if (!animation::sample_at(document, frame, sample, operation_failure)) {
                            return false;
                        }
                        const auto active =
                            static_cast<std::uint32_t>(std::ranges::count_if(sample, [](const auto &curve) {
                            return curve.rotation.has_value() || curve.translation.has_value();
                        }));
                        layer.frames.push_back({frame, bound, active, events(document, frame)});
                    }
                    for (const auto &entry : document.capabilities.unsupported) {
                        result.unsupported.push_back(qcodex::localization::message(
                            "message.offline-sequence.layer_2", {index, id, entry.feature, entry.reason}));
                    }
                    if (std::ranges::any_of(document.events, [](const auto &event) {
                        return event.classification == asset::AnimEventClass::accompanied ||
                            event.classification == asset::AnimEventClass::compound;
                    })) {
                        result.unsupported.push_back(qcodex::localization::message(
                            "message.offline-sequence.layer_0x44_event_consumption_is_unverified_event_rows_are_reported_by_window_only",
                            {index, id}));
                    }
                    result.layers.push_back(std::move(layer));
                    result.sources.push_back(*source);
                }
                result.unsupported.push_back(qcodex::localization::message(
                    "message.offline-sequence.xanimsetstate_five_slot_view_reference_semantics_close_only_at_runtime_offline_sequences_do"));
                if (multi_or_wide) {
                    result.unsupported.push_back(qcodex::localization::message(
                        "message.offline-sequence.multilayer_broad_scope_weight_sum_and_0x1c_accumulation_multi_animation_normalization_is_unverified"));
                }
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                if (!result.verify(operation_failure)) {
                    return false;
                }

                operation_output = std::move(result);
                return true;
            }

        private:
            const catalog::Service &catalog;
        };
    } // namespace
    std::unique_ptr<composition::IOfflineSequence> make_offline_sequence(const catalog::Service &catalog) {
        return std::make_unique<OfflineSequence>(catalog);
    }
} // namespace qcodex::asset_readers::ff25
