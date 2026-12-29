#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/asset/model.hpp>
#include <qcodex/asset/diagnostic.hpp>
#include <filesystem>
#include <variant>

namespace qcodex::asset {
    /** @brief 提供方声明的关键帧间取值方式；held 在下一关键帧前保持前值。 */
    enum class AnimInterpolation {
        linear,
        held
    };
    /**
     * @brief 拥有原始帧号及对应值的动画轨道。
     */
    template<class T> struct AnimTrack {
        std::vector<std::uint32_t> frames;
        std::vector<T> values;
        AnimInterpolation interpolation = AnimInterpolation::linear;
    };
    using AnimI2 = std::array<std::int16_t, 2>;
    using AnimI3 = std::array<std::int16_t, 3>;
    using AnimI4 = std::array<std::int16_t, 4>;
    using AnimU3 = std::array<std::uint16_t, 3>;
    using AnimRotation =
        std::variant<std::monostate, Vec2, AnimI4, AnimTrack<AnimI2>, AnimTrack<AnimI4>, Vec4, AnimTrack<Vec4>>;
    using AnimTranslation = std::variant<std::monostate, Vec3, AnimTrack<AnimI3>, AnimTrack<AnimU3>, AnimTrack<Vec4>>;
    /**
     * @brief 提供方识别的原生动画曲线分类，保留静态 / 动态及变换区别。
     */
    enum class AnimCurveClass {
        zero_rot,
        rot2d_anim,
        rot3d_anim,
        rot2d_static,
        rot3d_static,
        trans_byte,
        trans_u16,
        trans_static,
        zero_trans,
        /// @brief 未量化的四分量向量轨道，前三个分量参与骨骼平移。
        trans_float
    };
    /**
     * @brief 实际支持的动画层应用方式。
     */
    enum class AnimPlaybackMode {
        additive,
        lerp_to_target,
        relative_rotation
    };
    /**
     * @brief 提供方已识别的事件类别，unknown 保留未知语义。
     */
    enum class AnimEventClass {
        plain,
        accompanied,
        compound,
        window_start,
        window_end,
        bit7,
        unknown
    };
    /**
     * @brief 原生骨骼序号及可用标识，不以显示名替代绑定标识。
     */
    struct AnimBoneRef {
        std::uint32_t ordinal = 0;
        std::optional<std::string> identifier;
    };
    /** @brief 量化平移的尺度域；提供方按原生解码公式声明，不由播放模式猜测。 */
    enum class AnimTranslationQuantization {
        /// @brief 目标姿态使用归一化整数，增量姿态使用原整数分量。
        normalized_target,
        /// @brief 所有播放模式均使用 trans_mins + trans_scale * 原整数分量。
        raw_components
    };
    /** @brief 骨骼平移曲线的坐标域；独立根运动不使用模型骨骼的转换 basis。 */
    enum class AnimTranslationSpace {
        local_position,
        base_relative_offset
    };
    /**
     * @brief 单骨骼的原始旋转 / 平移曲线及量化还原参数。
     */
    struct AnimBoneCurves {
        AnimBoneRef bone;
        AnimRotation rotation;
        AnimTranslation translation;
        Vec3 trans_mins{}, trans_scale{};
        AnimTranslationQuantization translation_quantization = AnimTranslationQuantization::normalized_target;
    };
    /**
     * @brief 独立于骨骼通道的原生根运动；三槽分别保存，不假定两个旋转槽的合成顺序。
     * @note 平移量化使用原整数分量；未声明的通道保持 monostate，不绑定任意根骨骼。
     */
    struct AnimRootMotion {
        AnimTranslation translation;
        Vec3 trans_mins{}, trans_scale{};
        AnimRotation rotation2d, rotation3d;
        ProviderPayload payload;
    };
    /** @brief numframes 原字段表示采样数量或包含端点的末帧坐标。 */
    enum class AnimFrameDomain {
        frame_count,
        inclusive_last_frame
    };
    /**
     * @brief 事件参数的原生种类与数值，不补猜运行时含义。
     */
    struct AnimEventParam {
        enum class Kind {
            name_ref,
            floating,
            boolean,
            raw
        };
        Kind kind;
        std::variant<std::uint64_t, float> value;
    };
    /**
     * @brief 提供方从原生动画事件解释出的单次音效。
     */
    struct AnimAudioCue {
        /// @brief 由提供方解释的单次音效别名及其原生查找键。
        std::string alias;
        std::uint64_t alias_key = 0;
        /// @brief 声库目录定位提示。只在声库中的完整别名键命中后使用其样本。
        std::string bank_type, bank_name_key;
        /// @brief 已核对的同组候选来源，路径相对于动画所在目录。
        std::filesystem::path companion_bank_source;
    };
    /** @brief 原生事件身份、帧 / 秒坐标及可用参数束。 */
    struct AnimEvent {
        std::uint32_t identifier_index = 0;
        std::optional<std::string> identifier;
        float frame = 0, frame_absolute = 0, seconds = 0;
        AnimEventClass classification = AnimEventClass::unknown;
        std::optional<std::vector<AnimEventParam>> bundle;
        ProviderPayload payload;
        std::optional<AnimAudioCue> audio;
    };
    /**
     * @brief 保留原生 zero 分类及其存储值的轨道值。
     */
    struct AnimConstantZero {};
    /**
     * @brief 保留原生 one 分类及其存储值的轨道值。
     */
    struct AnimConstantOne {};
    /**
     * @brief 原生静态 float 轨道值。
     */
    struct AnimStaticFloat {
        float value = 0;
    };
    /**
     * @brief 原生静态 8 位轨道值。
     */
    struct AnimStaticU8 {
        std::uint8_t value = 0;
    };
    /** @brief 仿射量化轨道的运算次序；保留原 scale/bias，不预先合并常数。 */
    enum class AnimAffineSampling {
        decoded_endpoints,
        interpolated_input
    };
    /** @brief 16 位轨道与其线性 scale/bias 还原参数。 */
    struct AnimU16Scaled {
        AnimTrack<std::uint16_t> track;
        float scale = 0, bias = 0;
        /// @brief 原整数输入的量化归一化系数；原整数及scale/bias各自保留。
        float input_scale = 1;
        AnimAffineSampling sampling = AnimAffineSampling::decoded_endpoints;
    };
    /**
     * @brief 8 位轨道与其线性 scale/bias 还原参数。
     */
    struct AnimU8Scaled {
        AnimTrack<std::uint8_t> track;
        float scale = 0, bias = 0;
        /// @brief 原整数输入的量化归一化系数；原整数及scale/bias各自保留。
        float input_scale = 1;
        AnimAffineSampling sampling = AnimAffineSampling::decoded_endpoints;
    };
    using AnimTrackEntry = std::variant<AnimConstantZero,
        AnimConstantOne,
        AnimStaticFloat,
        AnimTrack<float>,
        AnimU16Scaled,
        AnimTrack<std::uint16_t>,
        AnimU8Scaled,
        AnimStaticU8>;
    /**
     * @brief 保持声明次序的原生轨道块条目。
     */
    struct AnimTrackBlock {
        std::vector<AnimTrackEntry> entries;
    };
    /** @brief 独立身份域中的 blendshape 源权重，保留声明次序及量化整数。
     * @note identifiers 是模型权重控制槽的稳定标识，尚不是几何 target 名称或骨骼标识；
     * values.entries 与其逐项对应。量化轨道先分别还原两个端点，再插值；不能先插整数再还原。
     */
    struct AnimBlendShapeWeights {
        std::vector<std::string> identifiers;
        AnimTrackBlock values;
        ProviderPayload payload;
    };
    /**
     * @brief 未支持的动画特性及真实原因。
     */
    struct AnimUnsupported {
        std::string feature;
        localization::Text reason;
    };
    /**
     * @brief 动画依赖流身份、字节长度和实际加载诊断。
     */
    struct AnimStream {
        std::string identifier;
        std::uint32_t size = 0;
        bool loaded = false;
        std::optional<DataDiagnostic> diagnostic;
        /// @brief 当前解码路径是否实际消费此原始槽；空闲槽不伪装成已加载资源。
        bool required = true;
    };
    /**
     * @brief 此动画实际可用的流、播放模式、轨道块和事件类别。
     */
    struct AnimCapabilities {
        std::uint32_t stream_count = 0;
        std::vector<AnimPlaybackMode> playback_modes;
        bool track_block = false;
        std::vector<AnimEventClass> event_classes;
        std::vector<AnimUnsupported> unsupported;
    };
    /**
     * @brief 拥有原生帧时序、骨骼标识与曲线的动画文档；framerate 单位为帧每秒。
     */
    struct AnimDocument {
        std::string logical_key;
        std::uint32_t numframes = 0;
        float framerate = 0, seconds_reciprocal = 0;
        std::vector<AnimStream> streams;
        std::vector<std::string> bone_identifiers;
        std::vector<std::optional<std::string>> identifiers;
        std::vector<AnimBoneCurves> curves;
        std::vector<AnimCurveClass> curve_classes;
        std::vector<AnimEvent> events;
        std::optional<AnimTrackBlock> track_block;
        AnimCapabilities capabilities;
        std::vector<DataDiagnostic> diagnostics;
        ProviderPayload payload;
        AnimFrameDomain frame_domain = AnimFrameDomain::frame_count;
        AnimTranslationSpace translation_space = AnimTranslationSpace::local_position;
        std::optional<AnimRootMotion> root_motion;
        std::optional<AnimBlendShapeWeights> blend_shape_weights;
        /// @brief 完整整数帧采样数；保留提供方 numframes 原字段不变。
        std::uint64_t sample_count() const {
            return std::uint64_t(numframes) + (frame_domain == AnimFrameDomain::inclusive_last_frame ? 1 : 0);
        }
        /// @brief 最后一个有效整数帧坐标；空文档返回零，调用方另查 sample_count()。
        std::uint32_t last_frame() const {
            return frame_domain == AnimFrameDomain::inclusive_last_frame || numframes == 0 ? numframes : numframes - 1;
        }
        float duration_secs() const {
            return seconds_reciprocal > 0 ? 1.f / seconds_reciprocal : 0.f;
        }
    };
    /**
     * @brief 动画领域值、可用名称及原始 logical_key。
     */
    struct AnimationData {
        std::optional<std::string> name;
        std::string logical_key;
        AnimDocument animation;
        bool validate(diagnostics::Failure &operation_failure) const {
            const auto &a = animation;
            if (a.translation_space != AnimTranslationSpace::local_position &&
                a.translation_space != AnimTranslationSpace::base_relative_offset) {
                operation_failure = {"animation_translation_space_unknown",
                    "Animation translation space has no declared conversion semantics"};
                return false;
            }
            if (!std::isfinite(a.framerate) || !std::isfinite(a.seconds_reciprocal) || a.framerate < 0 ||
                a.seconds_reciprocal < 0 || (a.numframes && (a.framerate == 0 || a.seconds_reciprocal == 0))) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.animation.invalid_animation_time_parameter")};
                return false;
            }
            const auto identifier = [](const std::string &s) {
                return !s.empty() && std::ranges::none_of(s, [](unsigned char c) {
                    return c < 32 || c == 127;
                });
            };
            for (const auto &s : a.streams) {
                if (!identifier(s.identifier)) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message("message.animation.invalid_animation_resource_identifier")};
                    return false;
                }
            }
            for (const auto &e : a.events) {
                if (e.identifier && !identifier(*e.identifier)) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message("message.animation.invalid_animation_event_identifier")};
                    return false;
                }
            }
            const auto track = [&operation_failure](const auto &value) -> bool {
                if constexpr (requires {
                                  value.frames;
                                  value.values;
                              }) {
                    if ((value.interpolation != AnimInterpolation::linear &&
                            value.interpolation != AnimInterpolation::held) ||
                        value.frames.size() != value.values.size() ||
                        std::adjacent_find(value.frames.begin(), value.frames.end(), [](auto x, auto y) {
                        return x >= y;
                    }) != value.frames.end()) {
                        operation_failure = diagnostics::Failure{"invalid_content",
                            qcodex::localization::message(
                                "message.animation.animation_keyframe_table_is_not_increasing_or_has_a_mismatched_length")};
                        return false;
                    }
                }
                return true;
            };
            if (a.curve_classes.size() != a.curves.size()) {
                operation_failure = diagnostics::Failure{
                    "animation_classification_missing", "Animation curves require complete provider classifications"};
                return false;
            }
            if (a.frame_domain != AnimFrameDomain::frame_count &&
                a.frame_domain != AnimFrameDomain::inclusive_last_frame) {
                operation_failure = {"animation_time_invalid", "Animation frame domain is outside its declared range"};
                return false;
            }
            const auto finite = [](const auto &values) {
                return std::ranges::all_of(values, [](auto v) {
                    return std::isfinite(v);
                });
            };
            const auto finite_values = [&](const auto &value) {
                if constexpr (requires { value.values; }) {
                    return !value.values.empty() && std::ranges::all_of(value.values, finite);
                } else if constexpr (requires { value.begin(); }) {
                    return finite(value);
                } else {
                    return true;
                }
            };
            for (std::size_t index = 0; index < a.curves.size(); ++index) {
                const auto &c = a.curves[index];
                using C = AnimCurveClass;
                const auto kind = a.curve_classes[index];
                const auto unit_rotation = [](const Vec4 &value) {
                    const auto [x, y, z, w] = value;
                    return std::abs(x * x + y * y + z * z + w * w - 1.f) < 0.001f;
                };
                const auto rotation_index = c.rotation.index();
                const auto translation_index = c.translation.index();
                const bool valid = [&] {
                    switch (kind) {
                    case C::zero_rot:
                    case C::zero_trans:
                        return rotation_index == 0 && translation_index == 0;
                    case C::rot2d_anim:
                        return rotation_index == 3 && translation_index == 0;
                    case C::rot3d_anim:
                        return translation_index == 0 &&
                            (rotation_index == 4 ||
                                (rotation_index == 6 &&
                                    std::ranges::all_of(std::get<AnimTrack<Vec4>>(c.rotation).values, unit_rotation)));
                    case C::rot2d_static:
                        return rotation_index == 1 && translation_index == 0;
                    case C::rot3d_static:
                        return translation_index == 0 &&
                            (rotation_index == 2 || (rotation_index == 5 && unit_rotation(std::get<Vec4>(c.rotation))));
                    case C::trans_byte:
                        return rotation_index == 0 && translation_index == 2;
                    case C::trans_u16:
                        return rotation_index == 0 && translation_index == 3;
                    case C::trans_float:
                        return rotation_index == 0 && translation_index == 4;
                    case C::trans_static:
                        return rotation_index == 0 && translation_index == 1;
                    }
                    return false;
                }();
                if (!valid ||
                    (c.translation_quantization != AnimTranslationQuantization::normalized_target &&
                        c.translation_quantization != AnimTranslationQuantization::raw_components) ||
                    !finite(c.trans_mins) || !finite(c.trans_scale) || !std::visit(finite_values, c.rotation) ||
                    !std::visit(finite_values, c.translation)) {
                    operation_failure = diagnostics::Failure{"animation_curve_invalid",
                        "Animation classification and finite channel payload must agree: curve=" +
                            std::to_string(index) + " class=" + std::to_string(static_cast<unsigned>(kind)) +
                            " rotation=" + std::to_string(rotation_index) + " translation=" +
                            std::to_string(translation_index) + " shape=" + (valid ? "valid" : "invalid") +
                            " rotation_values=" + (std::visit(finite_values, c.rotation) ? "finite" : "invalid") +
                            " translation_values=" + (std::visit(finite_values, c.translation) ? "finite" : "invalid") +
                            " translation_range=" +
                            (finite(c.trans_mins) && finite(c.trans_scale) ? "finite" : "invalid")};
                    return false;
                }
                if (!std::visit(track, c.rotation)) {
                    return false;
                }

                if (!std::visit(track, c.translation)) {
                    return false;
                }
            }
            if (a.root_motion) {
                const auto &motion = *a.root_motion;
                if ((motion.rotation2d.index() != 0 && motion.rotation2d.index() != 1 &&
                        motion.rotation2d.index() != 3) ||
                    (motion.rotation3d.index() != 0 && motion.rotation3d.index() != 2 &&
                        motion.rotation3d.index() != 4) ||
                    !finite(motion.trans_mins) || !finite(motion.trans_scale) ||
                    !std::visit(finite_values, motion.translation) || !std::visit(finite_values, motion.rotation2d) ||
                    !std::visit(finite_values, motion.rotation3d)) {
                    operation_failure = {
                        "animation_root_motion_invalid", "Root motion channel shape or values are invalid"};
                    return false;
                }
                if (!std::visit(track, motion.translation) || !std::visit(track, motion.rotation2d) ||
                    !std::visit(track, motion.rotation3d)) {
                    return false;
                }
            }
            if (a.blend_shape_weights) {
                const auto &weights = *a.blend_shape_weights;
                if (weights.identifiers.size() != weights.values.entries.size() ||
                    std::ranges::any_of(weights.identifiers, [](const auto &identifier) {
                    return identifier.empty();
                })) {
                    operation_failure = {"animation_blend_shape_weights_invalid",
                        "Blendshape source weight identities and value tracks must correspond completely"};
                    return false;
                }
                for (const auto &entry : weights.values.entries) {
                    bool invalid_frames = false;
                    const auto weight_frames = [&](const auto &source) {
                        if (!track(source)) {
                            invalid_frames = true;
                            return false;
                        }
                        return true;
                    };
                    const bool valid = std::visit([&](const auto &value) {
                        using T = std::decay_t<decltype(value)>;
                        const auto values_valid = [&](const auto &source) {
                            return !source.values.empty() && std::ranges::all_of(source.values, [](auto v) {
                                return std::isfinite(float(v));
                            });
                        };
                        if constexpr (std::is_same_v<T, AnimStaticFloat>) {
                            return std::isfinite(value.value);
                        } else if constexpr (requires { value.track; }) {
                            return std::isfinite(value.scale) && std::isfinite(value.bias) &&
                                values_valid(value.track) && weight_frames(value.track) &&
                                std::ranges::all_of(value.track.values, [&](auto raw) {
                                const float product = float(raw) * value.scale;
                                return std::isfinite(product + value.bias);
                            });
                        } else if constexpr (requires { value.frames; }) {
                            return values_valid(value) && weight_frames(value);
                        } else {
                            return true;
                        }
                    }, entry);
                    if (!valid) {
                        if (!invalid_frames) {
                            operation_failure = {"animation_blend_shape_weights_invalid",
                                "Blendshape source weight track has invalid frames or nonfinite values"};
                        }
                        return false;
                    }
                }
            }
            return true;
        }
    };
    /**
     * @brief 动画原始读取所需的流进度与引用发现选项。
     */
    struct AnimationReadOptions {
        StreamProgressSink stream_progress;
        bool discover_references = false;
    };
} // namespace qcodex::asset
