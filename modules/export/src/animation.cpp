#include "export_inputs.hpp"
#include <qcodex/localization/message.hpp>
#include "animation.hpp"
#include "codec.hpp"
#include <qcodex/catalog/service.hpp>
#include <qcodex/diagnostics/cancellation.hpp>

namespace qcodex::exporting::detail::animation_input {
    /// @brief 动画或绑定骨架的实际来源及其私有载荷，不修改骨骼绑定身份。
    struct Record {
        wire::Reference asset;
        std::string input_sha256, reader_revision;
        std::optional<std::string> observation;
        std::vector<wire::Component> components;
        std::optional<wire::Dictionary> name_dictionary;
        wire::ProviderPayload provider_payload;
    };
}
namespace qcodex::exporting::detail {
    namespace {
        bool input(const asset::SourceReceipt &source,
            const asset::AssetRef &ref,
            const asset::ProviderPayload &payload,
            animation_input::Record &output,
            diagnostics::Failure &failure) {
            animation_input::Record record;
            if (!reference_record(ref, record.asset, failure) ||
                !component_records(source.components, record.components, failure)) {
                return false;
            }
            record.input_sha256 = source.input_sha256;
            record.reader_revision = source.reader_revision;
            record.observation = source.observation_key;
            record.name_dictionary = dictionary_record(source.name_dictionary);
            record.provider_payload = provider_payload_record(payload);
            output = std::move(record);
            return true;
        }
        bool capacity(
            std::size_t frames, std::size_t entries, std::size_t stride, diagnostics::Failure &operation_failure) {
            constexpr std::size_t limit = 512 * 1024 * 1024;
            if (entries > SIZE_MAX / stride || (entries && frames > SIZE_MAX / (entries * stride)) ||
                frames * entries * stride > limit) {
                operation_failure = diagnostics::Failure{"resource_limit",
                    qcodex::localization::message(
                        "message.animation.animation_export_sampling_buffer_exceeds_the_original_512_mib_limit")};
                return false;
            }
            return true;
        }
    } // namespace
    bool AnimationExport::verify(const catalog::Service &catalog,
        const source::SourceContext &installation,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        const auto check = [&](const auto &data, diagnostics::Failure &operation_failure) {
            if (!data.lease) {
                operation_failure = invalid(
                    qcodex::localization::message("message.animation.animation_export_source_has_no_stable_lease"));
                return false;
            }
            if (!data.lease->verify(operation_failure)) {
                return false;
            }

            catalog::CatalogEntry read_1;
            if (!catalog.asset(installation, data.asset.asset_id, read_1, operation_failure, stop)) {
                return false;
            }
            if (std::move(read_1).ref != data.asset) {
                operation_failure = diagnostics::Failure{"source_changed",
                    qcodex::localization::message(
                        "message.animation.animation_or_binding_model_source_changed_during_export")};
                return false;
            }
            return true;
        };
        if (!check(*source, operation_failure)) {
            return false;
        }

        if (bound) {
            if (!check(*bound, operation_failure)) {
                return false;
            }
        }

        return true;
    }
    bool AnimationExport::inputs(std::string &output, diagnostics::Failure &failure) const {
        animation_input::Record animation;
        if (!input(*source, source->asset, source->data.animation.payload, animation, failure)) {
            return false;
        }
        std::vector<animation_input::Record> records;
        records.push_back(std::move(animation));
        if (bound) {
            animation_input::Record model;
            if (!input(*bound, bound->asset, bound->skeleton.payload, model, failure)) {
                return false;
            }
            records.push_back(std::move(model));
        }
        return encode_json_record(records, output, failure);
    }
    bool prepare_animation(const PrepareRequest &input,
        const AnimationConfiguration &config,
        AnimationExport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        const auto &source_data = input.source;
        const auto &catalog = source_data.catalog;
        const auto &ref = source_data.ref;
        AnimationExport out;
        input.inputs.record(bool(input.inputs.animation));
        if (input.inputs.animation) {
            out.source = input.inputs.animation;
        } else {
            if (!catalog.animation_shared(source_data.installation, ref, out.source, operation_failure, {}, stop)) {
                return false;
            }
            input.inputs.animation = out.source;
        }
        const auto &doc = out.source->data.animation;
        if (!doc.numframes ||
            std::ranges::find(doc.capabilities.playback_modes, asset::AnimPlaybackMode::lerp_to_target) ==
                doc.capabilities.playback_modes.end()) {
            operation_failure = diagnostics::Failure{"semantic_unknown",
                qcodex::localization::message(
                    "message.animation.animation_lacks_verified_sample_frames_or_lerp_to_target_semantics")};
            return false;
        }
        if (std::ranges::any_of(doc.streams, [](const auto &stream) {
            return !stream.loaded;
        })) {
            operation_failure = diagnostics::Failure{"missing_stream",
                qcodex::localization::message("message.animation.required_animation_streams_have_not_been_loaded")};
            return false;
        }
        if (config.bind_model) {
            if (!protect(
                    source_data.installation, config.bind_model->source_path, input.target.output, operation_failure)) {
                return false;
            }

            auto &skeletons = input.inputs.skeletons;
            const auto found = std::ranges::find_if(skeletons, [&](const auto &value) {
                return value->asset == *config.bind_model;
            });
            input.inputs.record(found != skeletons.end());
            if (found != skeletons.end()) {
                out.bound = *found;
            } else {
                auto source = std::make_shared<asset::SourceSkeleton>();
                if (!catalog.skeleton(source_data.installation, *config.bind_model, *source, operation_failure, stop)) {
                    return false;
                }
                out.bound = std::move(source);
                skeletons.push_back(out.bound);
            }
            const auto &skeleton = out.bound->skeleton;
            if (!skeleton.bind_pose_verified) {
                operation_failure = invalid(
                    qcodex::localization::message("message.animation.binding_skeleton_reference_pose_not_verified"));
                return false;
            }
            if (out.bound->reference_pose_only) {
                operation_failure =
                    diagnostics::Failure{"reference_pose_only", out.bound->reference_pose_only->message};
                return false;
            }
            if (out.source->name_dictionary && out.bound->name_dictionary &&
                out.source->name_dictionary->identity != out.bound->name_dictionary->identity) {
                operation_failure = diagnostics::Failure{"name_dictionary_changed",
                    qcodex::localization::message(
                        "message.animation.animation_and_skeleton_use_different_name_snapshots_retry_export")};
                return false;
            }
            out.binding = animation::bind(doc, skeleton);
            if (!out.binding.misses.empty()) {
                operation_failure = diagnostics::Failure{"animation_binding_incomplete",
                    qcodex::localization::message(
                        "message.animation.animation_channels_cannot_bind_completely_to_the_selected_skeleton")};
                return false;
            }
            if (!capacity(doc.numframes, skeleton.bones.size(), sizeof(asset::BoneTransform), operation_failure)) {
                return false;
            }

            out.frames.reserve(doc.numframes);
            animation::Sample sampled;
            for (std::uint32_t frame = 0; frame < doc.numframes; ++frame) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                qcodex::animation::Pose pose;
                if (!animation::sample_at(doc, float(frame), sampled, operation_failure)) {
                    return false;
                }
                if (!animation::evaluate(skeleton,
                        out.binding,
                        sampled,
                        asset::AnimPlaybackMode::lerp_to_target,
                        pose,
                        operation_failure)) {
                    return false;
                }
                out.frames.push_back(std::move(pose.locals));
            }
        } else {
            if (!capacity(doc.numframes, doc.curves.size(), sizeof(animation::SampledCurve), operation_failure)) {
                return false;
            }

            for (std::size_t n = 0; n < doc.curves.size(); ++n) {
                if ((!doc.curves[n].bone.identifier || doc.curves[n].bone.identifier->empty()) &&
                    (n >= doc.curve_classes.size() || doc.curve_classes[n] != asset::AnimCurveClass::zero_rot)) {
                    operation_failure = diagnostics::Failure{"semantic_unknown",
                        qcodex::localization::message(
                            "message.animation.required_animation_curves_lack_bone_identities_and_cannot_be_exported_completely")};
                    return false;
                }
            }
        }
        if (!out.verify(catalog, source_data.installation, operation_failure, stop)) {
            return false;
        }

        operation_output = std::move(out);
        return true;
    }
    bool record_animation(const AnimationExport &prepared,
        Transaction &transaction,
        const std::filesystem::path &file,
        diagnostics::Failure &operation_failure) {
        const auto &doc = prepared.source->data.animation;
        return transaction.record(file,
            "primary",
            operation_failure,
            glz::obj{"numframes",
                doc.numframes,
                "framerate",
                doc.framerate,
                "sampling",
                localization::render(
                    localization::message("message.animation.every_frame_0_numframes_1_lerp_to_target"), "en"),
                "bound",
                bool(prepared.bound),
                "identifier_hits",
                prepared.binding.identifier_hits});
    }
} // namespace qcodex::exporting::detail
