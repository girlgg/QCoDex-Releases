#pragma once
#include <qcodex/asset/scene_objects.hpp>
#include <qcodex/pipeline/pipeline.hpp>
#include <qcodex/preview/geometry_description.hpp>
#include <qcodex/composition/model.hpp>
#include <qcodex/sequences/scene.hpp>
#include <qcodex/materials/source_materials.hpp>
#include <qcodex/materials/image_uploads.hpp>
#include <qcodex/pipeline/scene_geometry.hpp>
#include <qcodex/render/geometry.hpp>
#include <qcodex/animation/animation.hpp>
#include <functional>
namespace qcodex::memory {
    class Commitment;
}
namespace qcodex::preview {
    /**
     * @brief 来源 mesh / LOD / 材质到准备网格槽的明确映射。
     */
    struct GeometrySlot {
        std::uint32_t slot = 0, mesh = 0;
        std::string asset;
        std::optional<std::uint32_t> material, lod;
        std::uint32_t source_mesh = 0;
        /// @brief 组装网格所属原始部件在当前对象中的索引。
        std::size_t source_part = 0;
    };
    /**
     * @brief 实际几何数量和准备毫秒耗时，不以渲染启动代替内容完整性。
     */
    struct GeometryStatistics {
        std::size_t vertices = 0, triangles = 0, restricted = 0, instances = 0;
        std::array<double, 3> preparation_ms{};
    };
    /**
     * @brief 同时保留原始来源、几何、材质和图像上传所有权的预览准备结果。
     */
    struct PreparedGeometry {
        std::optional<material::InstanceDesc> authored_material;
        std::shared_ptr<const asset::SourceReceipt> source;
        std::shared_ptr<const render::GeometrySummary> geometry;
        std::shared_ptr<const materials::PreparedMaterials> materials;
        std::shared_ptr<const materials::PreparedImageUploads> images;
        std::shared_ptr<const pipeline::SceneGeometry> scene;
        std::vector<GeometrySlot> material_slots;
        std::shared_ptr<const asset::SourceModel> model_source;
        std::shared_ptr<const asset::SourceScene> scene_source;
        std::shared_ptr<const composition::ModelDocument> composition_source;
        std::vector<PreparedGeometry> composition_parts;
        std::vector<std::pair<std::size_t, std::uint32_t>> composition_materials;
        std::shared_ptr<const asset::SourceGeometryPreview> preview_source;
        /// @brief 附加对象保留冻结输入及文件租约，提交前逐一复核。
        std::vector<std::shared_ptr<const struct Snapshot>> scene_sources;
        /// @brief 离屏补载贴图的来源租约，发布前与场景来源一起复核。
        std::vector<std::shared_ptr<const asset::ISourceLease>> residency_leases;
        bool verify_scene_sources(diagnostics::Failure &) const;
        GeometryStatistics statistics;
        /** @brief 地图初次构图使用的显示空间局部范围，裁剪仍使用完整世界边界。 */
        struct MapFocus {
            std::array<float, 3> center{};
            float radius = 0;
            /// @brief 默认从中心指向观察者的单位方向，显示坐标系。显式取景不使用。
            std::array<float, 3> eye_direction{};
        };
        std::optional<MapFocus> map_focus;
        /// @brief 本批次选档时的空间输入与基础外观，供后续相机请求重新判断覆盖范围。
        std::shared_ptr<const struct MapCoverage> map_coverage;
        /// @brief 本候选与发起请求时已发布地图批次的真实交集，随候选一起发布。
        asset::SourceGeometryPreview::MapOverlap map_overlap;
        /// @brief 按批次记录本次内存准入和取景交接，字节。
        std::uint64_t map_estimate = 0, map_transfer = 0;
        /// @brief 从取景切入时的私有量基线，仅供同一文档下一次估算加载增量。
        std::uint64_t map_entry_private = 0;
        /// @brief 待读取和执行器准备消耗的承诺，候选发布后结清。
        std::shared_ptr<memory::Commitment> map_commitment;
        /// @brief 仅在取景回退时送到原请求的交接信息。弱引用本身不会保活旧批次。
        std::weak_ptr<const asset::SourceGeometryPreview::MapState> map_retry;
        /// @brief 本次已发布批次从前代移入的高清图像数及实际请求读取数。
        std::uint32_t reused_map_images = 0, requested_map_images = 0;
        /// @brief 已升级图像按当前槽持有独立租约，降档或替换后不再保留旧租约。
        std::map<std::uint32_t, std::shared_ptr<const asset::ISourceLease>> map_image_leases;
        /// @brief 必需材质输入因索引尚未就绪而无法解析的网格数。
        std::size_t unindexed_meshes = 0;
    };
    /** @brief 将已冻结的来源装配到同一视图，保留主对象调色板和首个可见来源的显示基准。 */
    bool assemble_scene(const asset::Scene &,
        const std::map<std::string, PreparedGeometry> &,
        PreparedGeometry &primary,
        diagnostics::Failure &,
        std::stop_token);
    struct Snapshot;
    /// @brief 在已打开地图的固定显示坐标系中准备新一批可见几何。
    bool prepare_map_geometry(const Snapshot &,
        const pipeline::Pipeline &,
        const render::Matrix &,
        PreparedGeometry &,
        diagnostics::Failure &,
        std::stop_token);
    /// @brief 逐来源核验单件、静态场景或组合的管线入口。详细能力仍由实际准备决定。
    bool accepts_geometry(const Snapshot &, const pipeline::Pipeline &);
    bool summarize_geometry(const pipeline::SceneGeometry &,
        std::shared_ptr<const render::GeometrySummary> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token = {});

    bool prepare_geometry(std::shared_ptr<const asset::SourceModel>,
        const pipeline::Pipeline &,
        PreparedGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        std::shared_ptr<const asset::AppearanceData> world_appearance = {});
    bool prepare_geometry(std::shared_ptr<const asset::SourceScene>,
        const pipeline::Pipeline &,
        PreparedGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    /** @brief 为原生几何投影准备视口输入。neutral_inspection 仅选择内置检查材质。 */
    bool prepare_geometry(std::shared_ptr<const asset::SourceGeometryPreview>,
        const pipeline::Pipeline &,
        PreparedGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        bool neutral_inspection = false);
    bool prepare_sequence_geometry(const sequence::Scene &,
        std::span<const std::vector<PreparedGeometry>>,
        PreparedGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        std::span<const std::uint32_t> visibility_targets = {});
    bool assemble_composition_geometry(std::shared_ptr<const composition::ModelDocument>,
        std::span<const PreparedGeometry>,
        PreparedGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    bool prepare_composition_geometry(std::shared_ptr<const composition::ModelDocument>,
        const pipeline::Pipeline &,
        PreparedGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    /**
     * @brief 从有效世界姿态准备列主序蒙皮矩阵和骨架显示，供桌面与离线预览共用。
     * @note 借用输入仅持续到返回；取消或失败不替换输出，不创建后台任务。
     */
    bool prepare_skeleton_pose(const asset::SkeletonData &,
        std::span<const asset::BoneTransform>,
        pipeline::GeometryPose &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token = {});
    /**
     * @brief 对匹配来源的模型动画计算完整范围包围盒，沿用每四分之一帧的采样与工作量上限。
     * @note 校验来源 lease，取消或失败不替换输出；同步调用，由真实后台入口持有取消。
     */
    bool prepare_animation_bounds(const asset::SourceModel &,
        const asset::SourceAnimation &,
        const animation::Binding &,
        asset::AnimPlaybackMode,
        render::SpatialBounds &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token = {});
    /**
     * @brief 在秒坐标求值匹配来源并准备预览姿态，发布前复核 lease。
     * @param[out] skin_issue 可选非致命 CPU 蒙皮诊断，供交互预览首次检查使用。
     * @note 来源须经 SourceService 或归档校验后以不可变值持有；不在每帧重复校验轨道表。
     * 取消或致命失败不替换姿态；请求代次及交付仍由调用方管理。
     */
    bool evaluate_model_pose(const asset::SourceModel &,
        const asset::SourceAnimation &,
        const animation::Binding &,
        asset::AnimPlaybackMode,
        double time_seconds,
        std::shared_ptr<const pipeline::GeometryPose> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token = {},
        diagnostics::Failure *skin_issue = nullptr);

    /** @brief 使用用户配置的组合骨架求值，发布前复核全部部件 lease，保持原生采样模式限制。 */
    bool evaluate_model_pose(const composition::ModelDocument &,
        const asset::SourceAnimation &,
        const animation::Binding &,
        asset::AnimPlaybackMode,
        double time_seconds,
        std::shared_ptr<const pipeline::GeometryPose> &,
        diagnostics::Failure &,
        std::stop_token = {},
        diagnostics::Failure *skin_issue = nullptr);
    /** @brief 对组合后的参考顶点与 joint 映射计算动画包围盒，沿用现有采样工作上限。 */
    bool prepare_animation_bounds(const composition::ModelDocument &,
        const asset::SourceAnimation &,
        const animation::Binding &,
        asset::AnimPlaybackMode,
        render::SpatialBounds &,
        diagnostics::Failure &,
        std::stop_token = {});

    bool evaluate_sequence_pose(sequence::EvaluationWorkspace &,
        float time,
        bool playing,
        std::shared_ptr<const pipeline::GeometryPose> &operation_output,
        diagnostics::Failure &operation_failure);
    /** @brief 来源核验后立即读取的工程秒坐标及播放状态。 */
    struct SequencePosePosition {
        float time;
        bool playing;
    };
    /** @brief 在核验来源后读取播放钟，再从已拥有的不可变数据准备姿态。 */
    bool evaluate_sequence_pose(sequence::EvaluationWorkspace &,
        const std::function<SequencePosePosition()> &read_clock,
        std::shared_ptr<const pipeline::GeometryPose> &operation_output,
        diagnostics::Failure &operation_failure);
    GeometryDescription describe_geometry(const PreparedGeometry &);
} // namespace qcodex::preview
