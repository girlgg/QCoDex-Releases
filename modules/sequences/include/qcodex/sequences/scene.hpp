#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/sequence/scene.hpp>
#include <qcodex/asset/source.hpp>
#include <qcodex/animation/animation.hpp>

namespace qcodex::sequence {
    bool assemble(const Project &,
        std::vector<ObjectSource>,
        Scene &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel = {});
    /** @brief 源片段在 Playback.clips 的索引及按源秒坐标排序的包络。 */
    struct BoundEventWeight {
        std::size_t source_clip;
        std::array<WeightKey, 4> keys;
    };
    /** @brief 事件采样驱动索引及其原源时间，单位为秒。 */
    struct BoundEventSample {
        std::size_t source_clip;
        float marker_seconds;
    };
    /** @brief 一支骨骼由指定片段的初始值及源秒坐标显隐键控制。 */
    struct BoundBoneVisibility {
        struct Key {
            float time;
            bool visible;
        };
        std::size_t clip;
        std::uint32_t bone;
        bool initially_visible;
        std::vector<Key> keys;
    };
    /**
     * @brief 持有原始动画和明确骨骼绑定的序列 clip。
     */
    struct BoundClip {
        Clip clip;
        std::shared_ptr<const asset::SourceAnimation> source;
        animation::Binding binding;
        std::optional<BoundEventWeight> event_weight;
        std::optional<BoundEventSample> event_sample;
    };
    /** @brief 已解析到场景骨骼的 IK 目标及可选源事件包络。 */
    struct BoundIkTarget {
        std::uint32_t bone;
        float weight;
        std::optional<std::array<WeightKey, 4>> keys;
    };
    /** @brief 三关节和各关节控制的场景子树，含依赖这些关节的对象挂载。 */
    struct BoundTwoBoneIk {
        std::size_t source_clip;
        std::array<std::uint32_t, 3> chain;
        std::vector<BoundIkTarget> targets;
        std::vector<std::uint32_t> world_pins;
        std::array<std::vector<std::uint32_t>, 3> descendants;
    };
    /**
     * @brief 序列场景、绑定 clip 和诊断；duration 单位为秒。
     */
    struct Playback {
        std::shared_ptr<const Scene> scene;
        std::vector<BoundClip> clips;
        /// @brief 可达的片段采样顺序，驱动在依赖者之前。
        std::vector<std::size_t> sampling_order;
        std::vector<animation::PoseBranch> branches;
        std::vector<std::size_t> branch_roots;
        std::vector<BoundTwoBoneIk> two_bone_ik;
        std::vector<BoundBoneVisibility> bone_visibility;
        /// @brief 需要按骨骼分离绘制的根索引，升序且唯一。
        std::vector<std::uint32_t> visibility_targets;
        /// @brief 按对象 ID 保存平移曲线，随播放文件更新，独立于共享的静态组装。
        std::map<std::uint64_t, std::vector<PlacementKey>> object_placements;
        std::vector<asset::DataDiagnostic> diagnostics;
        float duration = 5;
    };
    Playback prepare_playback(
        const Project &, std::shared_ptr<const Scene>, std::span<const std::shared_ptr<const asset::SourceAnimation>>);
    /**
     * @brief 一次播放实例的同步工作区；保留不可变 Playback 所有权并复用采样、混合层和姿态容量。
     * @note 每实例仅由一个线程串行使用，不跨文档共享；失败保留上次完整输出，不发布部分姿态。
     */
    class EvaluationWorkspace final {
    public:
        /** @brief playback 及其 scene 须非空，且已完成准备和来源绑定。 */
        explicit EvaluationWorkspace(std::shared_ptr<const Playback> playback);
        EvaluationWorkspace(const EvaluationWorkspace &) = delete;
        EvaluationWorkspace &operator=(const EvaluationWorkspace &) = delete;
        /** @brief 在工程 time 秒求值；暂停在工程端点时保留结束于该点的片段。 */
        bool evaluate(float time, bool playing, diagnostics::Failure &operation_failure);
        /** @brief 指定后续帧要检查的合并骨骼索引；空索引禁用记录。 */
        void inspect_bone(std::optional<std::uint32_t> bone) {
            inspected_bone = bone;
        }
        const std::optional<animation::BonePoseTrace> &bone_trace() const {
            return published_trace;
        }
        const Playback &playback() const {
            return *playback_source;
        }
        /** @brief 借用最近成功的完整世界姿态；有效至下次成功求值或工作区销毁。 */
        std::span<const asset::BoneTransform> worlds() const {
            return published_worlds;
        }
        /** @brief 借用最近成功帧的隐藏骨骼根索引，升序且唯一。 */
        std::span<const std::uint32_t> hidden_bone_roots() const {
            return published_hidden_bones;
        }

    private:
        std::shared_ptr<const Playback> playback_source;
        animation::Evaluator evaluator;
        std::vector<std::uint64_t> solos;
        std::vector<float> track_weights;
        std::vector<animation::Sample> samples;
        std::vector<animation::PoseLayer> layers;
        std::vector<std::optional<animation::PoseLayer>> branch_layers;
        std::vector<float> clip_weights;
        std::vector<std::optional<float>> sample_seconds;
        std::vector<asset::BoneTransform> pending_worlds, published_worlds;
        std::vector<std::uint32_t> published_hidden_bones;
        std::optional<std::uint32_t> inspected_bone;
        std::optional<animation::BonePoseTrace> published_trace;
    };
} // namespace qcodex::sequence
