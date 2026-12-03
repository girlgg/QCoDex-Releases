#include <qcodex/application/playback.hpp>
#include <qcodex/animation/animation.hpp>
#include <qcodex/io/atomic_file.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/localization/message.hpp>
#include <cfloat>
namespace qcodex::application {
    namespace playback_documents {
        /// @brief 完整姿态文件的已执行请求和动画时序，不从摘要 JSON 反向读取。
        struct RequestRecord {
            std::string game, asset, mode;
            bool loop = false;
            double speed = 1;
        };
        struct AnimationRecord {
            std::optional<std::string> name;
            std::string logical_key;
            std::uint32_t numframes = 0;
            double framerate = 0, duration_secs = 0;
        };
        struct PlaybackDocument {
            std::uint32_t schema_version = 1;
            RequestRecord request;
            AnimationRecord animation;
            playback_reports::Sources sources;
            std::vector<playback_reports::Frame> frames;
        };
    }
    namespace {
        namespace report = playback_reports;
        using playback_documents::AnimationRecord;
        using playback_documents::PlaybackDocument;
        using playback_documents::RequestRecord;
        template<std::size_t Size> std::array<double, Size> numbers(const std::array<float, Size> &values) {
            std::array<double, Size> result;
            std::ranges::copy(values, result.begin());
            return result;
        }
        namespace a = asset;
        const char *mode_name(a::AnimPlaybackMode mode) {
            switch (mode) {
            case a::AnimPlaybackMode::additive:
                return "additive";
            case a::AnimPlaybackMode::lerp_to_target:
                return "lerp";
            default:
                return "relative";
            }
        }
        const char *event_class(a::AnimEventClass value) {
            switch (value) {
            case a::AnimEventClass::plain:
                return "plain";
            case a::AnimEventClass::accompanied:
                return "accompanied";
            case a::AnimEventClass::compound:
                return "compound";
            case a::AnimEventClass::window_start:
                return "window_start";
            case a::AnimEventClass::window_end:
                return "window_end";
            case a::AnimEventClass::bit7:
                return "bit7";
            default:
                return "unknown";
            }
        }
        bool event(const a::AnimDocument &document,
            const a::AnimEvent &value,
            report::Event &operation_output,
            diagnostics::Failure &operation_failure) {
            report::Event result;
            result.identifier = value.identifier_index;
            if (value.identifier_index < document.identifiers.size() && document.identifiers[value.identifier_index]) {
                result.identifier = *document.identifiers[value.identifier_index];
            } else if (value.identifier) {
                result.identifier = *value.identifier;
            }
            result.frame = value.frame_absolute;
            result.seconds = value.seconds;
            result.classification = event_class(value.classification);
            if (value.bundle) {
                result.bundle.emplace();
                for (const auto &parameter : *value.bundle) {
                    const auto scalar = std::visit([](auto number) -> report::ParameterValue {
                        if constexpr (std::is_floating_point_v<decltype(number)>) {
                            return double(number);
                        } else {
                            return number;
                        }
                    }, parameter.value);
                    switch (parameter.kind) {
                    case a::AnimEventParam::Kind::name_ref:
                        result.bundle->push_back(report::NameParameter{scalar});
                        break;
                    case a::AnimEventParam::Kind::floating:
                        result.bundle->push_back(report::FloatParameter{scalar});
                        break;
                    case a::AnimEventParam::Kind::boolean:
                        result.bundle->push_back(report::BoolParameter{scalar});
                        break;
                    case a::AnimEventParam::Kind::raw:
                        result.bundle->push_back(report::RawParameter{scalar});
                        break;
                    default:
                        operation_failure = diagnostics::Failure{
                            "invalid_content", "Animation event parameter kind is outside its declared range"};
                        return false;
                    }
                }
            }
            operation_output = std::move(result);
            return true;
        }
        report::Bounds bounds(std::span<const a::BoneTransform> worlds) {
            a::Vec3 minimum{FLT_MAX, FLT_MAX, FLT_MAX}, maximum{-FLT_MAX, -FLT_MAX, -FLT_MAX}, center{};
            for (const auto &world : worlds) {
                for (std::size_t n = 0; n < 3; ++n) {
                    minimum[n] = (std::min)(minimum[n], world.translation[n]);
                    maximum[n] = (std::max)(maximum[n], world.translation[n]);
                }
            }
            for (std::size_t n = 0; n < 3; ++n) {
                center[n] = (minimum[n] + maximum[n]) / 2.f;
            }
            float radius = 0;
            for (const auto &world : worlds) {
                float sum = 0;
                for (std::size_t n = 0; n < 3; ++n) {
                    const auto distance = world.translation[n] - center[n];
                    sum += distance * distance;
                }
                radius = (std::max)(radius, std::sqrt(sum));
            }
            return {numbers(minimum), numbers(maximum), numbers(center), radius};
        }
        bool bone_poses(const a::SkeletonData &skeleton,
            std::span<const a::BoneTransform> poses,
            std::vector<report::BonePose> &operation_output,
            diagnostics::Failure &operation_failure) {
            if (poses.size() != skeleton.bones.size()) {
                operation_failure = diagnostics::Failure{"invalid_content", "Pose size differs from the skeleton"};
                return false;
            }
            std::vector<report::BonePose> result;
            for (std::size_t n = 0; n < poses.size(); ++n) {
                const auto &bone = skeleton.bones[n];
                const auto &pose = poses[n];
                result.push_back(
                    {bone.identifier, bone.name, bone.parent, numbers(pose.translation), numbers(pose.rotation)});
            }
            operation_output = std::move(result);
            return true;
        }
        report::Source receipt(const a::SourceReceipt &source, const a::AssetRef &ref) {
            return {ref.asset_id,
                ref.source_id,
                ref.source_generation,
                source.input_sha256,
                source.reader_revision,
                source.identity.provider_id,
                source.identity.family_id,
                source.identity.format_version};
        }
    } // namespace
    bool sample_playback(const a::SourceAnimation &source,
        const std::optional<a::SourceSkeleton> &bound,
        const PlaybackRequest &request,
        const std::filesystem::path &path,
        PlaybackReport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        const std::function<bool(diagnostics::Failure &)> &before_publish) {
        const auto &document = source.data.animation;
        const auto nf = float(document.numframes);
        if (!std::isfinite(request.speed) || request.speed <= 0) {
            operation_failure = diagnostics::Failure{"invalid_arguments",
                qcodex::localization::message("message.playback.playback_speed_must_be_positive_and_finite")};
            return false;
        }
        if (std::ranges::find(document.capabilities.playback_modes, request.mode) ==
            document.capabilities.playback_modes.end()) {
            operation_failure = diagnostics::Failure{"playback_mode_unsupported",
                qcodex::localization::message(
                    "message.playback.the_animation_does_not_support_the_selected_playback_mode")};
            return false;
        }
        std::vector<float> points = request.frames;
        if (request.jump) {
            points.push_back(*request.jump);
        }
        for (const auto seconds : request.times) {
            if (!std::isfinite(seconds) || document.framerate <= 0) {
                operation_failure = diagnostics::Failure{"invalid_arguments",
                    qcodex::localization::message(
                        "message.playback.invalid_animation_time_or_frame_rate_cannot_convert_to_frames")};
                return false;
            }
            points.push_back(seconds * request.speed * document.framerate);
        }
        if (points.empty()) {
            operation_failure = diagnostics::Failure{"invalid_arguments",
                qcodex::localization::message(
                    "message.playback.at_least_one_sample_frame_time_or_seek_point_is_required")};
            return false;
        }
        animation::Binding binding;
        std::optional<report::Skeleton> skeleton_summary;
        if (bound) {
            if (source.identity != bound->identity) {
                operation_failure = diagnostics::Failure{"identity_mismatch",
                    qcodex::localization::message(
                        "message.playback.model_and_animation_have_different_game_identities")};
                return false;
            }
            const auto &skeleton = bound->skeleton;
            if (!skeleton.bind_pose_verified) {
                operation_failure = diagnostics::Failure{"skeleton_unverified",
                    qcodex::localization::message(
                        "message.playback.skeleton_failed_bind_pose_verification_and_cannot_be_used_for_playback")};
                return false;
            }
            if (!skeleton.validate(operation_failure)) {
                return false;
            }

            binding = animation::bind(document, skeleton);
            report::Skeleton summary;
            summary.asset = bound->asset.asset_id;
            summary.bones = skeleton.bones.size();
            summary.root_count = skeleton.root_count;
            summary.identifier_hits = binding.identifier_hits;
            summary.unbound_curves = binding.misses.size();
            for (const auto &miss : binding.misses) {
                summary.misses.push_back({miss.code, qcodex::localization::render(miss.message, "en")});
            }
            if (bound->reference_pose_only) {
                summary.reference_pose_only = report::Diagnostic{bound->reference_pose_only->reason,
                    qcodex::localization::render(bound->reference_pose_only->message, "en")};
            }
            skeleton_summary = std::move(summary);
        }
        std::vector<report::Frame> frames, full_frames;
        for (const auto point : points) {
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            float frame = point;
            if (request.looping && document.numframes > 0) {
                frame = std::fmod(point, nf);
                if (frame < 0) {
                    frame += nf;
                }
            }
            if (!std::isfinite(frame) || frame < -1e-4f || frame > nf + 1e-4f) {
                operation_failure = diagnostics::Failure{"frame_out_of_range",
                    qcodex::localization::message(
                        "message.playback.sample_frame_is_outside_0_numframes_use_loop_for_looping_playback")};
                return false;
            }
            frame = (std::clamp)(frame, 0.f, nf);
            std::vector<report::Event> events;
            for (const auto &value : document.events) {
                if (value.frame_absolute >= std::floor(frame) - 1e-4f && value.frame_absolute <= frame + 1e-4f) {
                    report::Event read_1;
                    if (!event(document, value, read_1, operation_failure)) {
                        return false;
                    }
                    events.push_back(std::move(read_1));
                }
            }
            report::Frame record;
            record.frame = frame;
            record.seconds = document.framerate > 0 ? frame / document.framerate : 0;
            record.events = std::move(events);
            if (bound) {
                animation::Sample sampled;
                if (!animation::sample_at(document, frame, sampled, operation_failure)) {
                    return false;
                }
                qcodex::animation::Pose pose;
                if (!animation::evaluate(bound->skeleton, binding, sampled, request.mode, pose, operation_failure)) {
                    return false;
                }
                std::vector<std::array<double, 3>> roots;
                if (bound->skeleton.root_count > pose.worlds.size()) {
                    operation_failure =
                        diagnostics::Failure{"invalid_content", "Skeleton roots exceed the evaluated pose"};
                    return false;
                }
                for (std::size_t n = 0; n < bound->skeleton.root_count; ++n) {
                    roots.push_back(numbers(pose.worlds[n].translation));
                }
                record.root_positions = std::move(roots);
                record.bounds = bounds(pose.worlds);
                if (!path.empty()) {
                    auto full = record;
                    std::vector<report::BonePose> read_2;
                    if (!bone_poses(bound->skeleton, pose.locals, read_2, operation_failure)) {
                        return false;
                    }
                    full.locals = std::move(read_2);
                    std::vector<report::BonePose> read_3;
                    if (!bone_poses(bound->skeleton, pose.worlds, read_3, operation_failure)) {
                        return false;
                    }
                    full.worlds = std::move(read_3);
                    full_frames.push_back(std::move(full));
                }
            } else if (!path.empty()) {
                full_frames.push_back(record);
            }
            frames.push_back(std::move(record));
        }
        report::Sources source_info{receipt(source, source.asset), {}};
        if (bound) {
            source_info.skeleton = receipt(*bound, bound->asset);
        }
        AnimationRecord animation_info{
            source.data.name, document.logical_key, document.numframes, document.framerate, document.duration_secs()};
        RequestRecord request_info{
            source.identity.family_id, source.asset.asset_id, mode_name(request.mode), request.looping, request.speed};
        const auto verify = [&](diagnostics::Failure &operation_failure) -> bool {
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            if (!source.lease->verify(operation_failure)) {
                return false;
            }

            if (bound) {
                if (!bound->lease->verify(operation_failure)) {
                    return false;
                }
            }
            if (before_publish) {
                if (!before_publish(operation_failure)) {
                    return false;
                }
            }
            return true;
        };
        std::optional<std::string> output_path;
        if (!path.empty()) {
            std::string path_text;
            if (!io::encode_path(path, path_text, operation_failure)) {
                return false;
            }
            output_path = std::move(path_text);
        }
        PlaybackReport summary;
        summary.asset = source.asset.asset_id;
        summary.name = source.data.name;
        summary.logical_key = document.logical_key;
        summary.numframes = document.numframes;
        summary.framerate = document.framerate;
        summary.duration_secs = document.duration_secs();
        summary.mode = mode_name(request.mode);
        summary.loop = request.looping;
        summary.speed = request.speed;
        summary.bound = bound.has_value();
        summary.skeleton = std::move(skeleton_summary);
        summary.frames = std::move(frames);
        summary.output = std::move(output_path);
        summary.sources = source_info;
        if (!path.empty()) {
            PlaybackDocument full{
                1, std::move(request_info), std::move(animation_info), std::move(source_info), std::move(full_frames)};
            std::string bytes;
            if (const auto error = glz::write<serialization::JsonWriteOptions{}>(full, bytes)) {
                operation_failure = {"invalid_output", glz::format_error(error, bytes)};
                return false;
            }
            if (const auto error = glz::validate_json(bytes)) {
                operation_failure = {"invalid_output", glz::format_error(error, bytes)};
                return false;
            }
            if (!io::publish_new_atomically(
                    path, [&](const io::StreamWriter &write, diagnostics::Failure &stream_failure) -> bool {
                return write(std::as_bytes(std::span(bytes.data(), bytes.size())), stream_failure);
            }, operation_failure, cancel, [&](diagnostics::Failure &publication_issue) {
                if (!(verify)(publication_issue)) {
                    return false;
                }
                return true;
            })) {
                return false;
            }
        }
        if (!verify(operation_failure)) {
            return false;
        }

        operation_output = std::move(summary);
        return true;
    }
    bool sample_asset_playback(const catalog::Service &catalog,
        const source::SourceContext &installation,
        std::string_view id,
        const PlaybackRequest &request,
        const std::filesystem::path &output,
        PlaybackReport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        catalog::CatalogEntry read_1;
        if (!catalog.asset(installation, id, read_1, operation_failure, cancel)) {
            return false;
        }
        const auto animation_ref = std::move(read_1).ref;
        asset::SourceAnimation animation;
        if (!catalog.animation(installation, animation_ref, animation, operation_failure, {}, cancel)) {
            return false;
        }
        std::optional<qcodex::asset::SourceSkeleton> skeleton;
        if (!request.skeleton.empty()) {
            catalog::CatalogEntry read_2;
            if (!catalog.asset(installation, request.skeleton, read_2, operation_failure, cancel)) {
                return false;
            }
            asset::SourceSkeleton read_3;
            if (!catalog.skeleton(installation, std::move(read_2).ref, read_3, operation_failure, cancel)) {
                return false;
            }
            skeleton = std::move(read_3);
        }
        const auto verify = [&](diagnostics::Failure &operation_failure) -> bool {
            catalog::CatalogEntry read_1;
            if (!catalog.asset(installation, animation.asset.asset_id, read_1, operation_failure, cancel)) {
                return false;
            }
            bool condition_read_4 = static_cast<bool>(std::move(read_1).ref != animation.asset);
            if (!condition_read_4) {
                bool condition_read_3 = static_cast<bool>(skeleton);
                if (condition_read_3) {
                    catalog::CatalogEntry read_2;
                    if (!catalog.asset(installation, skeleton->asset.asset_id, read_2, operation_failure, cancel)) {
                        return false;
                    }
                    condition_read_3 = static_cast<bool>(std::move(read_2).ref != skeleton->asset);
                }
                condition_read_4 = static_cast<bool>(condition_read_3);
            }
            if (condition_read_4) {
                operation_failure = qcodex::diagnostics::Failure{"source_changed",
                    qcodex::localization::message("message.main.playback_occurrence_changed_before_publication")};
                return false;
            }
            return true;
        };
        return sample_playback(
            animation, skeleton, request, output, operation_output, operation_failure, cancel, verify);
    }
} // namespace qcodex::application
