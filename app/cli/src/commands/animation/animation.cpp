#include "output.hpp"
#include <qcodex/localization/message.hpp>
#include "installation_options.hpp"
#include "commands/animation/animation.hpp"
#include <qcodex/io/path.hpp>
#include <ostream>
#include <qcodex/application/playback.hpp>
#include <qcodex/cli/application.hpp>
#include "dispatch.hpp"
#include <qcodex/diagnostics/crash.hpp>

namespace qcodex::cli::animation_reports {
    namespace a = asset;
    struct Diagnostic {
        std::string code, message;
    };
    /// @brief 提供方私有载荷的描述；CLI 不解释或输出载荷内容。
    struct Payload {
        std::string provider, format;
        std::uint32_t version = 0;
        std::size_t byte_count = 0;
    };
    /// @brief 只读借用原始轨道；编码时浮点值沿用旧报告的 double 提升结果。
    template<class T> struct Track {
        const a::AnimTrack<T> *value;
    };
    struct Rotation {
        const a::AnimRotation *value;
    };
    struct Translation {
        const a::AnimTranslation *value;
    };
    struct TrackEntry {
        const a::AnimTrackEntry *value;
    };
    struct Parameter {
        const a::AnimEventParam *value;
    };
    struct Stream {
        std::string identifier;
        std::uint32_t size = 0;
        bool loaded = false;
        std::optional<Diagnostic> diagnostic;
        bool required = true;
    };
    struct Curve {
        std::string classification;
        const a::AnimBoneRef *bone;
        Rotation rotation;
        Translation translation;
        std::array<double, 3> trans_mins, trans_scale;
        std::string translation_quantization;
    };
    /// @brief 独立根运动的原始槽；不将两个旋转槽静默合成或绑定骨骼。
    struct RootMotion {
        Translation translation;
        std::array<double, 3> trans_mins, trans_scale;
        Rotation rotation2d, rotation3d;
        Payload provider_payload;
    };
    /// @brief 原始事件帧坐标和秒坐标，保留标识索引、可空标识与参数束。
    struct Event {
        std::uint32_t identifier_index = 0;
        std::optional<std::string> identifier;
        double frame = 0, frame_absolute = 0, seconds = 0;
        std::string classification;
        std::optional<std::vector<Parameter>> bundle;
        Payload provider_payload;
    };
    struct TrackBlock {
        std::vector<TrackEntry> entries;
    };
    /// @brief 独立权重身份域与原量化轨道；不把控制槽标识当作骨骼或网格target名。
    struct BlendShapeWeights {
        std::vector<std::string> identifiers;
        TrackBlock values;
        Payload provider_payload;
    };
    struct Unsupported {
        std::string feature, reason;
    };
    struct Capabilities {
        std::uint32_t stream_count = 0;
        std::vector<std::string> playback_modes;
        bool track_block = false;
        std::vector<std::string> event_classes;
        std::vector<Unsupported> unsupported;
    };
    /// @brief 动画原始数据报告；完整记录只在同步呈现期间借用已读取的来源值。
    struct Animation {
        std::uint32_t numframes = 0;
        double framerate = 0, seconds_reciprocal = 0, duration_secs = 0;
        std::vector<Stream> streams;
        const std::vector<std::string> *bone_identifiers;
        const std::vector<std::optional<std::string>> *identifiers;
        std::vector<Curve> curves;
        std::vector<Event> events;
        std::optional<TrackBlock> track_block;
        Capabilities source_capabilities;
        std::vector<Diagnostic> diagnostics;
        Payload provider_payload;
        std::string frame_domain;
        std::string translation_space;
        std::uint64_t sample_count = 0;
        std::uint32_t last_frame = 0;
        std::optional<RootMotion> root_motion;
        std::optional<BlendShapeWeights> blend_shape_weights;
    };
    struct Data {
        const std::optional<std::string> *name;
        const std::string *logical_key;
        Animation animation;
    };
    struct Dictionary {
        std::string repository, branch;
        std::uint64_t generation = 0;
        bool ready = false;
    };
    struct Source {
        std::string path, input_sha256, reader_revision;
        std::uint64_t source_generation = 0;
        std::optional<Dictionary> name_dictionary;
    };
    struct Report {
        std::string_view schema = "qcodex.animation-source/1", status = "ok";
        const std::string *asset_id;
        Source source;
        Data data;
    };
    template<std::size_t Size> std::array<double, Size> numbers(const std::array<float, Size> &value) {
        std::array<double, Size> result;
        std::ranges::copy(value, result.begin());
        return result;
    }
    Payload payload(const a::ProviderPayload &value) {
        return {value.provider_id, value.format, value.version, value.bytes.size()};
    }
    Diagnostic diagnostic(const a::DataDiagnostic &value) {
        return {value.code, localization::render(value.message, "en")};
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
}
template<> struct glz::meta<qcodex::cli::animation_reports::Curve> {
    using T = qcodex::cli::animation_reports::Curve;
    static constexpr auto value = glz::object("class",
        &T::classification,
        "bone",
        &T::bone,
        "rotation",
        &T::rotation,
        "translation",
        &T::translation,
        "trans_mins",
        &T::trans_mins,
        "trans_scale",
        &T::trans_scale,
        "translation_quantization",
        &T::translation_quantization);
};
template<> struct glz::meta<qcodex::cli::animation_reports::Event> {
    using T = qcodex::cli::animation_reports::Event;
    static constexpr auto value = glz::object("identifier_index",
        &T::identifier_index,
        "identifier",
        &T::identifier,
        "frame",
        &T::frame,
        "frame_absolute",
        &T::frame_absolute,
        "seconds",
        &T::seconds,
        "class",
        &T::classification,
        "bundle",
        &T::bundle,
        "provider_payload",
        &T::provider_payload);
};
template<class T> struct glz::to<glz::JSON, qcodex::cli::animation_reports::Track<T>> {
    template<auto Options> static void op(const auto &value, auto &context, auto &buffer, auto &index) {
        const auto &track = *value.value;
        const auto interpolation = track.interpolation == qcodex::asset::AnimInterpolation::held ? "held" : "linear";
        if constexpr (std::is_same_v<T, float>) {
            const std::vector<double> numbers(track.values.begin(), track.values.end());
            glz::serialize<glz::JSON>::op<Options>(
                glz::obj{"frames", track.frames, "values", numbers, "interpolation", interpolation},
                context,
                buffer,
                index);
        } else {
            glz::serialize<glz::JSON>::op<Options>(
                glz::obj{"frames", track.frames, "values", track.values, "interpolation", interpolation},
                context,
                buffer,
                index);
        }
    }
};
template<> struct glz::to<glz::JSON, qcodex::cli::animation_reports::Rotation> {
    template<auto Options> static void op(const auto &value, auto &context, auto &buffer, auto &index) {
        namespace a = qcodex::asset;
        using namespace qcodex::cli::animation_reports;
        const auto write = [&](const auto &record) {
            glz::serialize<glz::JSON>::op<Options>(record, context, buffer, index);
        };
        std::visit([&](const auto &rotation) {
            using T = std::decay_t<decltype(rotation)>;
            if constexpr (std::is_same_v<T, std::monostate>) {
                write(std::string_view("zero"));
            } else if constexpr (std::is_same_v<T, a::Vec2>) {
                write(glz::obj{"static2d", numbers(rotation)});
            } else if constexpr (std::is_same_v<T, a::AnimI4>) {
                write(glz::obj{"static3d", rotation});
            } else if constexpr (std::is_same_v<T, a::Vec4>) {
                write(glz::obj{"static_quaternion", numbers(rotation)});
            } else if constexpr (std::is_same_v<T, a::AnimTrack<a::Vec4>>) {
                write(glz::obj{"keyframed_quaternion", Track<a::Vec4>{&rotation}});
            } else if constexpr (std::is_same_v<T, a::AnimTrack<a::AnimI2>>) {
                write(glz::obj{"keyframed2d", Track<a::AnimI2>{&rotation}});
            } else {
                write(glz::obj{"keyframed3d", Track<a::AnimI4>{&rotation}});
            }
        }, *value.value);
    }
};
template<> struct glz::to<glz::JSON, qcodex::cli::animation_reports::Translation> {
    template<auto Options> static void op(const auto &value, auto &context, auto &buffer, auto &index) {
        namespace a = qcodex::asset;
        using namespace qcodex::cli::animation_reports;
        const auto write = [&](const auto &record) {
            glz::serialize<glz::JSON>::op<Options>(record, context, buffer, index);
        };
        std::visit([&](const auto &translation) {
            using T = std::decay_t<decltype(translation)>;
            if constexpr (std::is_same_v<T, std::monostate>) {
                write(std::string_view("zero"));
            } else if constexpr (std::is_same_v<T, a::Vec3>) {
                write(glz::obj{"static", numbers(translation)});
            } else if constexpr (std::is_same_v<T, a::AnimTrack<a::Vec4>>) {
                write(glz::obj{"keyframed_float", Track<a::Vec4>{&translation}});
            } else if constexpr (std::is_same_v<T, a::AnimTrack<a::AnimI3>>) {
                write(glz::obj{"keyframed_byte", Track<a::AnimI3>{&translation}});
            } else {
                write(glz::obj{"keyframed_u16", Track<a::AnimU3>{&translation}});
            }
        }, *value.value);
    }
};
template<> struct glz::to<glz::JSON, qcodex::cli::animation_reports::TrackEntry> {
    template<auto Options> static void op(const auto &value, auto &context, auto &buffer, auto &index) {
        namespace a = qcodex::asset;
        using namespace qcodex::cli::animation_reports;
        const auto write = [&](const auto &record) {
            glz::serialize<glz::JSON>::op<Options>(record, context, buffer, index);
        };
        std::visit([&](const auto &entry) {
            using T = std::decay_t<decltype(entry)>;
            if constexpr (std::is_same_v<T, a::AnimConstantZero>) {
                write(std::string_view("constant_zero"));
            } else if constexpr (std::is_same_v<T, a::AnimConstantOne>) {
                write(std::string_view("constant_one"));
            } else if constexpr (std::is_same_v<T, a::AnimStaticFloat>) {
                write(glz::obj{"static_float", glz::obj{"value", double(entry.value)}});
            } else if constexpr (std::is_same_v<T, a::AnimStaticU8>) {
                write(glz::obj{"static_u8", glz::obj{"value", entry.value}});
            } else if constexpr (std::is_same_v<T, a::AnimTrack<float>>) {
                write(glz::obj{"animated_float", glz::obj{"track", Track<float>{&entry}}});
            } else if constexpr (std::is_same_v<T, a::AnimTrack<std::uint16_t>>) {
                write(glz::obj{"animated_u16", glz::obj{"track", Track<std::uint16_t>{&entry}}});
            } else if constexpr (std::is_same_v<T, a::AnimU16Scaled>) {
                write(glz::obj{"animated_u16_scaled",
                    glz::obj{"track",
                        Track<std::uint16_t>{&entry.track},
                        "scale",
                        double(entry.scale),
                        "bias",
                        double(entry.bias)}});
            } else {
                write(glz::obj{"animated_u8_scaled",
                    glz::obj{"track",
                        Track<std::uint8_t>{&entry.track},
                        "scale",
                        double(entry.scale),
                        "bias",
                        double(entry.bias)}});
            }
        }, *value.value);
    }
};
template<> struct glz::to<glz::JSON, qcodex::cli::animation_reports::Parameter> {
    template<auto Options> static void op(const auto &value, auto &context, auto &buffer, auto &index) {
        const auto &parameter = *value.value;
        std::visit([&](auto number) {
            const auto scalar = [&] {
                if constexpr (std::is_floating_point_v<decltype(number)>) {
                    return double(number);
                } else {
                    return number;
                }
            }();
            constexpr std::array names = {"name_ref", "float", "bool", "raw"};
            glz::serialize<glz::JSON>::op<Options>(
                glz::obj{names[static_cast<std::size_t>(parameter.kind)], scalar}, context, buffer, index);
        }, parameter.value);
    }
};
namespace qcodex::cli {
    namespace a = asset;
    CommandLine parse_animation(std::span<const std::string_view> args) {
        CommandLine result{Command::animation_data, {}};
        for (std::size_t n = 1; n < args.size();) {
            const auto key = args[n++];

            if (n >= args.size() || args[n].empty()) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message("message.animation.animation_options_require_nonempty_values")};
            }
            const auto value = args[n++];
            bool installation_option;
            if (diagnostics::Failure option_failure;
                !assign_installation(result, key, value, installation_option, option_failure)) {
                return invalid_arguments(option_failure);
            }
            if (installation_option) {
            } else if (key == "--asset" && result.asset_id.empty()) {
                result.asset_id = value;
            } else {
                return CommandLine{Command::invalid,
                    qcodex::localization::message("message.animation.unknown_or_repeated_animation_option")};
            }
        }
        if (!has_installation(result) || result.asset_id.empty()) {
            return CommandLine{Command::invalid,
                qcodex::localization::message(
                    "message.animation.animation_data_requires_source_or_resource_and_asset")};
        }
        return result;
    }

    bool write_animation(
        std::ostream &output, const a::SourceAnimation &source, diagnostics::Failure &operation_failure) {
        return output_result(output, operation_failure, [&](diagnostics::Failure &writer_failure) -> bool {
            namespace report = animation_reports;
            const auto &data = source.data;
            const auto &anim = data.animation;
            report::Animation animation;
            animation.numframes = anim.numframes;
            animation.frame_domain =
                anim.frame_domain == a::AnimFrameDomain::inclusive_last_frame ? "inclusive_last_frame" : "frame_count";
            animation.sample_count = anim.sample_count();
            animation.translation_space = anim.translation_space == a::AnimTranslationSpace::base_relative_offset
                ? "base_relative_offset"
                : "local_position";
            animation.last_frame = anim.last_frame();
            if (anim.root_motion) {
                const auto &motion = *anim.root_motion;
                animation.root_motion = report::RootMotion{{&motion.translation},
                    report::numbers(motion.trans_mins),
                    report::numbers(motion.trans_scale),
                    {&motion.rotation2d},
                    {&motion.rotation3d},
                    report::payload(motion.payload)};
            }
            animation.framerate = anim.framerate;
            animation.seconds_reciprocal = anim.seconds_reciprocal;
            animation.duration_secs = anim.duration_secs();
            animation.bone_identifiers = &anim.bone_identifiers;
            animation.identifiers = &anim.identifiers;
            animation.provider_payload = report::payload(anim.payload);
            constexpr std::array names = {"zero_rot",
                "rot2d_anim",
                "rot3d_anim",
                "rot2d_static",
                "rot3d_static",
                "trans_byte",
                "trans_u16",
                "trans_static",
                "zero_trans",
                "trans_float"};
            for (const auto &stream : anim.streams) {
                report::Stream row{stream.identifier, stream.size, stream.loaded, {}, stream.required};
                if (stream.diagnostic) {
                    row.diagnostic = report::diagnostic(*stream.diagnostic);
                }
                animation.streams.push_back(std::move(row));
            }
            if (anim.curve_classes.size() != anim.curves.size()) {
                writer_failure =
                    diagnostics::Failure{"invalid_content", "Animation curve classifications differ from the curves"};
                return false;
            }
            for (std::size_t n = 0; n < anim.curves.size(); ++n) {
                if (static_cast<std::size_t>(anim.curve_classes[n]) >= names.size()) {
                    writer_failure = diagnostics::Failure{
                        "invalid_content", "Animation curve classification is outside its declared range"};
                    return false;
                }
                const auto &curve = anim.curves[n];
                animation.curves.push_back({names[static_cast<std::size_t>(anim.curve_classes[n])],
                    &curve.bone,
                    {&curve.rotation},
                    {&curve.translation},
                    report::numbers(curve.trans_mins),
                    report::numbers(curve.trans_scale),
                    curve.translation_quantization == a::AnimTranslationQuantization::raw_components
                        ? "raw_components"
                        : "normalized_target"});
            }
            for (const auto &event : anim.events) {
                report::Event row{event.identifier_index,
                    event.identifier,
                    event.frame,
                    event.frame_absolute,
                    event.seconds,
                    report::event_class(event.classification),
                    {},
                    report::payload(event.payload)};
                if (event.bundle) {
                    row.bundle.emplace();
                    for (const auto &parameter : *event.bundle) {
                        if (static_cast<std::size_t>(parameter.kind) >= 4) {
                            writer_failure = diagnostics::Failure{
                                "invalid_content", "Animation event parameter kind is outside its declared range"};
                            return false;
                        }
                        row.bundle->push_back({&parameter});
                    }
                }
                animation.events.push_back(std::move(row));
            }
            if (anim.track_block) {
                animation.track_block.emplace();
                for (const auto &entry : anim.track_block->entries) {
                    animation.track_block->entries.push_back({&entry});
                }
            }
            if (anim.blend_shape_weights) {
                animation.blend_shape_weights.emplace();
                auto &weights = *animation.blend_shape_weights;
                weights.identifiers = anim.blend_shape_weights->identifiers;
                weights.provider_payload = report::payload(anim.blend_shape_weights->payload);
                for (const auto &entry : anim.blend_shape_weights->values.entries) {
                    weights.values.entries.push_back({&entry});
                }
            }
            auto &capabilities = animation.source_capabilities;
            capabilities.stream_count = anim.capabilities.stream_count;
            capabilities.track_block = anim.capabilities.track_block;
            for (const auto mode : anim.capabilities.playback_modes) {
                capabilities.playback_modes.push_back(mode == a::AnimPlaybackMode::additive ? "additive"
                        : mode == a::AnimPlaybackMode::lerp_to_target                       ? "lerp_to_target"
                                                                                            : "relative_rotation");
            }
            for (const auto &unsupported : anim.capabilities.unsupported) {
                capabilities.unsupported.push_back(
                    {unsupported.feature, localization::render(unsupported.reason, "en")});
            }
            for (const auto classification : anim.capabilities.event_classes) {
                capabilities.event_classes.push_back(report::event_class(classification));
            }
            for (const auto &diagnostic : anim.diagnostics) {
                animation.diagnostics.push_back(report::diagnostic(diagnostic));
            }
            report::Source provenance;
            if (!io::encode_path(source.path, provenance.path, writer_failure)) {
                return false;
            }
            provenance.input_sha256 = source.input_sha256;
            provenance.reader_revision = source.reader_revision;
            provenance.source_generation = source.asset.source_generation;
            if (source.name_dictionary) {
                const auto &dictionary = *source.name_dictionary;
                provenance.name_dictionary = report::Dictionary{dictionary.identity.source.repository,
                    dictionary.identity.source.branch,
                    dictionary.identity.generation,
                    dictionary.ready};
            }
            return write_json(output,
                report::Report{"qcodex.animation-source/1",
                    "ok",
                    &source.asset.asset_id,
                    std::move(provenance),
                    {&data.name, &data.logical_key, std::move(animation)}},
                writer_failure);
        });
    }
} // namespace qcodex::cli

namespace qcodex::cli {
    int run_animation(Services &services,
        const CommandLine &request,
        std::ostream &output,
        std::ostream &errors,
        std::stop_token stop) {
        switch (request.command) {
        case Command::playback: {
            const auto cancel = stop;
            source::SourceContext installation;
            if (diagnostics::Failure installation_input_failure; !services.resolve_installation(request.location,
                    request.resource_id,
                    installation,
                    installation_input_failure,
                    cancel,
                    request.text_encoding)) {
                return report_failure(errors, installation_input_failure);
            }
            application::PlaybackReport result_input_value;
            if (diagnostics::Failure result_input_failure; !application::sample_asset_playback(services.catalog,
                    installation,
                    request.asset_id,
                    request.playback(),
                    request.output,
                    result_input_value,
                    result_input_failure,
                    cancel)) {
                return report_failure(errors, result_input_failure);
            }
            if (diagnostics::Failure output_failure; !write_json(output, result_input_value, output_failure)) {
                return report_failure(errors, output_failure);
            }
            return 0;
        }
        case Command::animation_data: {
            source::SourceContext installation;
            if (diagnostics::Failure installation_input_failure; !services.resolve_installation(request.location,
                    request.resource_id,
                    installation,
                    installation_input_failure,
                    stop,
                    request.text_encoding)) {
                return report_failure(errors, installation_input_failure);
            }
            qcodex::asset::AnimationReadOptions options;

            catalog::CatalogEntry read_1_input_value;
            if (diagnostics::Failure read_1_input_failure; !services.catalog.asset(
                    installation, request.asset_id, read_1_input_value, read_1_input_failure, stop)) {
                return report_failure(errors, read_1_input_failure);
            }
            auto read_1 = std::move(read_1_input_value);
            const auto ref = std::move(read_1).ref;
            asset::SourceAnimation read_2_input_value;
            if (diagnostics::Failure read_2_input_failure; !services.catalog.animation(
                    installation, ref, read_2_input_value, read_2_input_failure, options, stop)) {
                return report_failure(errors, read_2_input_failure);
            }
            auto read_2 = std::move(read_2_input_value);
            if (diagnostics::Failure checked_failure;
                !qcodex::cli::write_animation(output, std::move(read_2), checked_failure)) {
                return report_failure(errors, checked_failure);
            }
            return 0;
        }
        default:
            diagnostics::fatal("Command routed to the wrong CLI group");
        }
    }

} // namespace qcodex::cli
