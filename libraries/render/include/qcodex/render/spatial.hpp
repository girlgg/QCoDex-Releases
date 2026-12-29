#pragma once
#include <qcodex/render/scene_data.hpp>
#include <memory>
#include <qcodex/diagnostics/failure.hpp>
#include <span>
#include <stop_token>
#include <unordered_map>

namespace qcodex::render {
    using Point3 = std::array<float, 3>;
    /**
     * @brief 来源空间的轴对齐 min/max 包围盒。
     */
    struct SpatialBounds {
        Point3 min{}, max{};
        bool operator==(const SpatialBounds &) const = default;
    };
    /**
     * @brief 为显示计算的中心、半径、变换及边界，不修改原始几何。
     */
    struct DisplayNormalization {
        Point3 center{};
        float radius = 1;
        Matrix transform = identity_matrix;
        SpatialBounds bounds;
    };
    std::optional<DisplayNormalization> display_normalization(SpatialBounds);
    /**
     * @brief 连续实例索引范围，begin 包含、end 不包含。
     */
    struct InstanceRange {
        std::uint32_t begin = 0, end = 0;
    };
    /**
     * @brief 按距离阈值与实际可用层级选择 LOD 的值对象。
     */
    struct DistanceLod {
        float reference_tan_half_fov = 1;
        std::vector<float> thresholds;
        std::vector<bool> available;
        std::size_t select(float distance) const;
        std::size_t available_level(std::size_t level) const;
    };
    /**
     * @brief 来源空间裁剪矩阵、观察点与 LOD / 视锥选择参数。
     */
    struct VisibilityView {
        Matrix source_clip{};
        Point3 source_eye{};
        float tan_half_fov = 1;
        std::optional<std::uint32_t> manual_lod;
        bool cull_frustum = true;
        /// @brief 相机以外的投影和参考绘制共用的请求档。实际缺档由 DistanceLod 统一回落。
        std::uint32_t reference_lod() const {
            return manual_lod.value_or(0);
        }
        bool operator==(const VisibilityView &) const = default;
    };
    /// @brief 来源空间的放置边界，与 InstanceSet 使用相同的负缩放及旋转处理。
    SpatialBounds placement_bounds(SpatialBounds local, const Matrix &transform);
    /// @brief 未查询驻留状态的目标档。阈值为非空的来源距离序列，视场角以弧度表示。
    std::size_t target_lod(const VisibilityView &,
        SpatialBounds,
        std::span<const float> thresholds,
        float reference_tan_half_fov,
        bool farthest = false);
    /// @brief 相机范围或沿光线方向向前延伸的投射体是否可能与视锥相交。
    bool intersects_view(const VisibilityView &, SpatialBounds, Point3 ray = {});
    bool visibility_view(const Matrix &view_projection,
        const Matrix &display_model,
        Point3 eye,
        VisibilityView &operation_output,
        diagnostics::Failure &operation_failure,
        std::optional<std::uint32_t> manual_lod = {});
    /**
     * @brief 按 LOD 保存的实例范围及可复用 scratch。
     */
    struct InstanceVisibility {
        std::vector<std::vector<InstanceRange>> levels, scratch;
    };
    /**
     * @brief 共享不可变实例集及其空间 / LOD 选择信息。
     * @note 不可变 resident 次序和 BVH 在线程外准备；所有范围直接索引 values()，包含每个材质 float4 通道。
     */
    class InstanceSet final {
    public:
        static bool prepare(std::vector<SceneInstance>,
            SpatialBounds,
            bool cull,
            std::shared_ptr<const InstanceSet> &operation_output,
            diagnostics::Failure &operation_failure,
            std::optional<DistanceLod> lod = {},
            std::stop_token cancel = {});
        const auto &values() const {
            return instance_values;
        }
        /// @brief 已应用放置矩阵的来源空间包围盒，顺序与 values 相同。
        std::span<const SpatialBounds> placement_bounds() const {
            return bounds;
        }
        std::uint32_t positive_count() const {
            return positive;
        }
        void visible_ranges(const VisibilityView &, InstanceVisibility &) const;
        /// @brief 脱离相机视锥绘制时，手选级或首个可用级只取一份实例。
        std::size_t reference_level(const VisibilityView &view) const {
            return lod ? lod->available_level(view.reference_lod()) : 0;
        }
        /// @brief 各绘制档最近可见实例的来源空间距离和实例号，空档无值。
        using NearestByLod = std::vector<std::optional<std::pair<float, std::uint32_t>>>;
        NearestByLod closest_visible(const VisibilityView &) const;

    private:
        struct Node {
            SpatialBounds bounds;
            InstanceRange range;
            std::optional<std::array<std::size_t, 2>> children;
        };
        std::vector<SceneInstance> instance_values;
        std::vector<SpatialBounds> bounds;
        std::vector<Node> nodes;
        std::vector<std::size_t> roots;
        std::uint32_t positive = 0;
        bool cull = true;
        std::optional<DistanceLod> lod;
    };
    /**
     * @brief 视图中的可见与高亮状态，不重建原始几何。
     */
    struct MeshViewState {
        bool visible = true, highlighted = false;
        bool operator==(const MeshViewState &) const = default;
    };
    /**
     * @brief 一个绘制绑定的共享实例集、层级和状态键。
     */
    struct InstanceBinding {
        std::shared_ptr<const InstanceSet> set;
        std::uint32_t level = 0, state_key = 0;
    };
    /**
     * @brief 当前视图每个绘制的活动状态及可见实例范围。
     */
    struct DrawVisibility {
        using Ranges = std::vector<std::vector<InstanceRange>>;
        Ranges ranges;
        /// @brief 额外视图按原绑定号保存范围，固定视图裁剪计划时尚未产生。
        std::vector<Ranges> projections;
        std::vector<bool> active;
        std::vector<bool> reference_active;
        /// @brief 主视图按 LOD 统计的可见网格实例数，同一实例的不同网格分别计数。
        std::vector<std::uint64_t> visible_by_lod;
        bool contains(std::uint32_t key, std::uint32_t instance) const;
    };
    /**
     * @brief 单视图持有的可见性选择缓存，不修改共享 InstanceSet。
     */
    class VisibilityCache final {
    public:
        bool update(std::span<const InstanceBinding>,
            const VisibilityView &,
            const DrawVisibility *&operation_output,
            diagnostics::Failure &operation_failure,
            std::span<const MeshViewState> states = {});
        /// @brief 相机更新成功后，对同一批绑定按独立投影重新查询，手动级别与相机保持一致。
        void project(std::span<const InstanceBinding>, std::span<const Matrix> clips, const Matrix &model);
        /// @brief 最近一次成功重算的代次，供依赖可见范围的绘制排序复用。
        std::uint64_t revision() const {
            return generation;
        }
        void clear() {
            sets.clear();
            view.reset();
            visibility_mask.clear();
            draws = {};
        }

    private:
        std::unordered_map<const InstanceSet *, InstanceVisibility> sets;
        DrawVisibility draws;
        std::optional<VisibilityView> view;
        std::vector<bool> visibility_mask;
        std::uint64_t generation = 0;
    };
} // namespace qcodex::render
