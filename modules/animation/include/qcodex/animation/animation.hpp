#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/asset/animation.hpp>
#include <span>

namespace qcodex::animation {
    /**
     * @brief 动画曲线到骨架的可选索引映射，保留标识命中数量与未绑定诊断。
     */
    struct Binding {
        std::vector<std::optional<std::uint32_t>> curve_bones;
        std::size_t identifier_hits = 0;
        std::vector<asset::DataDiagnostic> misses;
        /// @brief 所绑定平移曲线的原始坐标域。
        asset::AnimTranslationSpace translation_space = asset::AnimTranslationSpace::local_position;
    };
    /** @brief 在全骨架范围按稳定标识绑定；重复标识不选取任一骨骼，保留歧义诊断。 */
    Binding bind(const asset::AnimDocument &, const asset::SkeletonData &);
    /**
     * @brief 在明确索引范围内绑定，允许组合骨架在不同范围复用标识。
     * @note 范围越界时不产生有效绑定；重复的同一索引只算一个骨骼，不按显示名或序号补猜。
     */
    Binding bind_scope(const asset::AnimDocument &,
        const asset::SkeletonData &,
        std::span<const std::uint32_t> bones,
        const std::vector<std::string> *bone_mask = nullptr);
    /**
     * @brief 同一次采样的 additive 与 target 平移分量。
     */
    struct SampledTranslation {
        asset::Vec3 additive{}, target{};
    };
    /**
     * @brief 保留曲线分类及可用旋转 / 平移的采样结果。
     */
    struct SampledCurve {
        asset::AnimCurveClass classification;
        std::optional<asset::Vec4> rotation;
        std::optional<SampledTranslation> translation;
    };
    using Sample = std::vector<SampledCurve>;
    template<class T, class Mix>
    auto sample_track(const asset::AnimTrack<T> &track, float frame, Mix mix)
        -> std::optional<decltype(mix(track.values.front(), track.values.front(), 0.f))> {
        if (track.values.empty()) {
            return {};
        }
        const auto &first = track.values.front();
        if (frame <= float(track.frames.empty() ? 0 : track.frames.front()) || track.values.size() == 1) {
            return mix(first, first, 0);
        }
        const auto &last = track.values.back();
        if (frame >= float(track.frames.empty() ? 0 : track.frames.back())) {
            return mix(last, last, 0);
        }
        const auto upper =
            std::lower_bound(track.frames.begin(), track.frames.end(), frame, [](std::uint32_t key, float position) {
            return float(key) < position;
        });
        const auto index = static_cast<std::size_t>(upper - track.frames.begin());
        const auto at =
            upper != track.frames.end() && float(*upper) == frame ? index : (std::max)(index, std::size_t(1)) - 1;
        if (track.interpolation == asset::AnimInterpolation::held) {
            return mix(track.values.at(at), track.values.at(at), 0);
        }
        const auto span = float(track.frames.at(at + 1) - track.frames.at(at));
        return mix(
            track.values.at(at), track.values.at(at + 1), span <= 0 ? 0 : (frame - float(track.frames.at(at))) / span);
    }
    /**
     * @brief 在浮点帧坐标 frame 采样已通过 AnimationData::validate 的原始轨道。
     * @param[in] frame 帧坐标，须有限；端点外采样保持首末值，秒到帧由调用方转换。
     * @param[out] operation_output 复用容量的采样缓冲，仅成功时可消费。
     * @note 分类由提供方完整声明，不推测缺失通道；量化值保留原生 additive / target 换算。
     */
    bool sample_at(
        const asset::AnimDocument &, float frame, Sample &operation_output, diagnostics::Failure &operation_failure);
    asset::Vec4 multiply(asset::Vec4, asset::Vec4);
    asset::Vec3 rotate(asset::Vec4, asset::Vec3);
    asset::BoneTransform compose(asset::BoneTransform, asset::BoneTransform);
    asset::BoneTransform inverse(asset::BoneTransform);
    asset::Vec4 normalize_rotation(asset::Vec4);
    /**
     * @brief 从同一空间内的三个连续关节求两节骨链，保留段长与当前姿态的弯曲方向。
     * @param[in,out] chain 根、中段、末端三关节，成功时原位更新。退化骨链返回 false 并保留输入。
     * @param[in] target 末端目标，位置与 chain 同单位，旋转为单位 xyzw 四元数。
     * @param[in] weight [0,1] 的目标强度。部分权重插值末端目标后求解。
     */
    bool solve_two_bone_ik(
        std::array<asset::BoneTransform, 3> &chain, const asset::BoneTransform &target, float weight);
    /**
     * @brief 可直接用于层级变换及蒙皮的局部与世界姿态，旋转为单位 xyzw 四元数。
     * @note 原生累加中间值不对外发布；所有层应用完成后才统一归一化。
     */
    struct Pose {
        std::vector<asset::BoneTransform> locals, worlds;
    };
    /**
     * @brief 从绑定姿态应用单动画；权重须为有限 [0,1]，零权重保持通道不变。
     * @note sample 与绑定必须等长，所有已绑定下标（含零权重）均校验；缺失绑定保留绑定姿态。
     * @param[out] operation_output 仅全部成功时替换，失败保留原值。
     */
    bool evaluate(const asset::SkeletonData &,
        const Binding &,
        std::span<const SampledCurve>,
        asset::AnimPlaybackMode,
        Pose &operation_output,
        diagnostics::Failure &operation_failure,
        float weight = 1);
    /// @note 权重按 binding.curve_bones 排列，包含未绑定曲线；非法权重在求值前失败，零权重不写姿态通道。
    bool evaluate_per_curve(const asset::SkeletonData &,
        const Binding &,
        std::span<const SampledCurve>,
        std::span<const float> weights,
        asset::AnimPlaybackMode,
        Pose &operation_output,
        diagnostics::Failure &operation_failure);
    /**
     * @brief 借用绑定和采样数据的姿态混合层；被借用存储须覆盖求值调用。
     */
    struct PoseLayer {
        const Binding &binding;
        std::span<const SampledCurve> sample;
        float weight;
        asset::AnimPlaybackMode mode;
        std::uint64_t clip_id = 0;
        float source_frame = 0;
    };
    /** @brief 同一骨骼在一次片段合成前后的原始局部记录及已绑定采样。 */
    struct PoseLayerTrace {
        std::uint64_t clip_id = 0;
        float source_frame = 0;
        float weight = 0;
        asset::BoneTransform before, after;
        std::vector<SampledCurve> samples;
        std::uint64_t track_id = 0;
        std::optional<asset::BoneTransform> branch_output;
        float translation_weight = 0;
    };
    /** @brief 单骨分支输出；旋转保留累积幅度，平移保留独立累计量及写入状态。 */
    struct PoseRecord {
        asset::Vec4 rotation{};
        asset::Vec3 translation{};
        float translation_weight = 0;
        bool rotated = false, translated = false;
    };
    /** @brief 已解析的用户轨道及按配置顺序排列的子分支和活动片段索引。 */
    struct PoseBranch {
        std::uint64_t id = 0;
        asset::AnimPlaybackMode mode = asset::AnimPlaybackMode::lerp_to_target;
        float weight = 1;
        bool muted = false;
        std::optional<std::vector<std::uint32_t>> mask;
        std::vector<std::size_t> children, leaves;
    };
    /** @brief 影响当前骨骼的 IK 求值记录，目标和求解前姿态均为场景坐标。 */
    struct IkPoseTrace {
        asset::BoneTransform before_world, target_world;
        float weight = 0;
        std::vector<float> target_weights;
    };
    /** @brief 一次成功求值中所选骨骼的片段记录和最终单位旋转局部姿态。 */
    struct BonePoseTrace {
        std::vector<PoseLayerTrace> layers;
        /// @brief 最终相对父骨的变换。
        asset::BoneTransform final_local;
        /// @brief 最终相对求值空间根的变换；组装发布前包含对象放置和挂接。
        asset::BoneTransform final_world;
        std::vector<IkPoseTrace> ik;
    };
    /**
     * @brief 借用固定骨架并复用中间姿态容量的同步求值器，供逐帧处理使用。
     * @note 骨架须覆盖对象寿命且不变；每实例由单个调用线程使用，不进入跨文档共享缓存。
     * 成功时交换完整输出与工作缓冲，失败不修改调用方输出；原生累加规则与简单入口一致。
     */
    class Evaluator final {
    public:
        explicit Evaluator(const asset::SkeletonData &skeleton) : skeleton(skeleton) {}
        bool evaluate(const Binding &,
            std::span<const SampledCurve>,
            asset::AnimPlaybackMode,
            Pose &operation_output,
            diagnostics::Failure &operation_failure,
            float weight = 1);
        bool evaluate_per_curve(const Binding &,
            std::span<const SampledCurve>,
            std::span<const float>,
            asset::AnimPlaybackMode,
            Pose &operation_output,
            diagnostics::Failure &operation_failure);
        bool evaluate_layers(std::span<const PoseLayer>,
            std::vector<asset::BoneTransform> &operation_output,
            diagnostics::Failure &operation_failure,
            std::optional<std::uint32_t> trace_bone = {},
            BonePoseTrace *trace = nullptr,
            std::span<const PoseBranch> branches = {},
            std::span<const std::size_t> branch_roots = {},
            std::span<const std::optional<PoseLayer>> branch_layers = {});

    private:
        const asset::SkeletonData &skeleton;
        Pose pending;
        std::vector<PoseRecord> tree_output;
        std::vector<std::vector<PoseRecord>> branch_stack;
    };
    /// @note 用户预览层求值与提供方原生 VM 能力分别管理。
    bool evaluate_layers(const asset::SkeletonData &,
        std::span<const PoseLayer>,
        std::vector<asset::BoneTransform> &operation_output,
        diagnostics::Failure &operation_failure);
} // namespace qcodex::animation
