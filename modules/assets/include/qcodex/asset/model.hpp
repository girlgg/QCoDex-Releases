#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/asset/asset_ref.hpp>
#include <qcodex/asset/stream_progress.hpp>
#include <qcodex/asset/geometry_read_progress.hpp>
#include <qcodex/asset/image.hpp>
#include <array>
#include <set>
#include <variant>
#include <type_traits>
#include <span>
#include <memory>
#include <cmath>
#include <algorithm>

namespace qcodex::asset {
    using Vec2 = std::array<float, 2>;
    using Vec3 = std::array<float, 3>;
    using Vec4 = std::array<float, 4>;
    /// @note 提供方投影原始字段，消费者仅序列化这些声明类型；原生布局和私有载荷解码仍属于提供方。
    using SourceValue = std::variant<std::vector<std::uint8_t>,
        std::vector<std::uint16_t>,
        std::vector<std::uint32_t>,
        std::vector<std::uint64_t>,
        std::vector<float>,
        std::vector<double>,
        std::vector<Vec2>,
        std::vector<Vec3>,
        std::vector<Vec4>,
        std::string>;
    /**
     * @brief 原始导出属性名与强类型值，保留格式字段名。
     */
    struct SourceProperty {
        std::string name;
        SourceValue value;
        static bool validate_all(
            const std::vector<SourceProperty> &properties, diagnostics::Failure &operation_failure) {
            std::set<std::string> names;
            for (const auto &property : properties) {
                if (property.name.empty() || property.name.size() > UINT16_MAX ||
                    property.name.find('\0') != std::string::npos || !names.insert(property.name).second) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message(
                            "message.model-source.source_property_name_is_invalid_or_duplicated")};
                    return false;
                }
                if (!std::visit([&operation_failure](const auto &value) -> bool {
                    using T = std::decay_t<decltype(value)>;
                    if constexpr (std::is_same_v<T, std::string>) {
                        if (value.find('\0') != std::string::npos) {
                            operation_failure = diagnostics::Failure{"invalid_content",
                                qcodex::localization::message("message.model-source.source_text_contains_nul")};
                            return false;
                        }
                    } else {
                        if (value.size() > UINT32_MAX) {
                            operation_failure = diagnostics::Failure{"invalid_content",
                                qcodex::localization::message(
                                    "message.model-source.source_property_count_exceeds_its_format")};
                            return false;
                        }
                        using E = typename T::value_type;
                        if constexpr (std::is_floating_point_v<E>) {
                            for (auto v : value) {
                                if (!std::isfinite(v)) {
                                    operation_failure = diagnostics::Failure{"invalid_content",
                                        qcodex::localization::message(
                                            "message.model-source.non_finite_source_property")};
                                    return false;
                                }
                            }
                        } else if constexpr (std::is_same_v<E, Vec2> || std::is_same_v<E, Vec3> ||
                            std::is_same_v<E, Vec4>) {
                            for (const auto &row : value) {
                                for (auto v : row) {
                                    if (!std::isfinite(v)) {
                                        operation_failure = diagnostics::Failure{"invalid_content",
                                            qcodex::localization::message(
                                                "message.model-source.non_finite_source_property")};
                                        return false;
                                    }
                                }
                            }
                        }
                    }
                    return true;
                }, property.value)) {
                    return false;
                }
            }

            return true;
        }
    };
    /** @brief 提供方从文件解析的平移基准和比例，保留来源数值。
     * @note 记录通道的来源约定，不执行动画或辅助骨骼程序；原始布局由提供方解释。
     */
    struct BoneTranslationBasis {
        Vec3 offset{};
        float scale = 1;
    };
    /**
     * @brief 骨骼平移与 quaternion 旋转值，保持来源坐标约定。
     */
    struct BoneTransform {
        Vec3 translation{};
        Vec4 rotation{0, 0, 0, 1};
        bool validate(diagnostics::Failure &operation_failure) const {
            float norm = 0;
            for (auto v : rotation) {
                if (!std::isfinite(v)) {
                    operation_failure = diagnostics::Failure{
                        "invalid_content", qcodex::localization::message("message.model.invalid_bone_rotation")};
                    return false;
                }
                norm += v * v;
            }
            if (std::abs(norm - 1) > 0.002f || !std::ranges::all_of(translation, [](float v) {
                return std::isfinite(v);
            })) {
                operation_failure = diagnostics::Failure{
                    "invalid_content", qcodex::localization::message("message.model.invalid_bone_transform")};
                return false;
            }
            return true;
        }
    };
    /**
     * @brief 骨骼稳定 identifier、可选显示名、父索引及局部 / 参考世界变换。
     */
    struct Bone {
        std::string identifier;
        std::optional<std::string> name;
        std::optional<std::uint32_t> parent;
        BoneTransform local, reference_world;
        std::optional<BoneTranslationBasis> translation_basis;
        /// @brief 提供方按需保留的原始附加字段，随所属对象一起移动。
        std::vector<SourceProperty> source_properties;
    };
    /** @brief 骨上的有名局部框架；不计入骨数、父表或蒙皮joint索引。
     * @note 当前模型框架为 bone.world * local；identifier保留提供方声明的稳定身份。
     */
    struct BoneAttachmentFrame {
        std::string identifier;
        std::uint32_t bone = 0;
        BoneTransform local;
    };
    /**
     * @brief 骨架层次、原始骨数及绑定姿态证据，不以标签替代标识。
     */
    struct SkeletonData {
        std::vector<Bone> bones;
        /// @brief 原骨数组中ordinary分类的首段数量。
        std::uint32_t ordinary_bone_count = 0;
        /** @brief 解析后首段无父骨数量，独立client根也计入。
         * @note 不一定等于原header的ordinary-root字段；原生计数由提供方原始载荷保留。
         */
        std::uint32_t root_count = 0;
        bool bind_pose_verified = false;
        ProviderPayload payload;
        std::vector<BoneAttachmentFrame> attachment_frames;
        /// @brief 提供方按需保留的原始附加字段，随所属对象一起移动。
        std::vector<SourceProperty> source_properties;
        bool validate(diagnostics::Failure &operation_failure) const {
            if (!SourceProperty::validate_all(source_properties, operation_failure)) {
                return false;
            }
            if (bones.empty() || !root_count || root_count > bones.size() || ordinary_bone_count > bones.size()) {
                operation_failure = diagnostics::Failure{
                    "invalid_content", qcodex::localization::message("message.model.invalid_skeleton_counts")};
                return false;
            }
            for (std::size_t n = 0; n < bones.size(); ++n) {
                const auto &b = bones[n];
                if (b.identifier.empty() || ((n < root_count) != !b.parent) || (b.parent && *b.parent >= n)) {
                    operation_failure = diagnostics::Failure{
                        "invalid_content", qcodex::localization::message("message.model.invalid_bone_hierarchy")};
                    return false;
                }
                if (!SourceProperty::validate_all(b.source_properties, operation_failure) ||
                    !b.local.validate(operation_failure)) {
                    return false;
                }

                if (!b.reference_world.validate(operation_failure)) {
                    return false;
                }
                if (b.translation_basis &&
                    (!std::isfinite(b.translation_basis->scale) ||
                        !std::ranges::all_of(b.translation_basis->offset, [](float v) {
                    return std::isfinite(v);
                }))) {
                    operation_failure = {"invalid_translation_basis", "Bone translation channel basis is not finite"};
                    return false;
                }
            }
            for (const auto &frame : attachment_frames) {
                if (frame.identifier.empty() || frame.bone >= bones.size()) {
                    operation_failure = {
                        "invalid_attachment_frame", "Bone attachment frame identity or bone is invalid"};
                    return false;
                }
                if (!frame.local.validate(operation_failure)) {
                    return false;
                }
            }
            return true;
        }
    };
    /**
     * @brief 提供方核验得到的仅参考姿态等变形限制。
     */
    struct DeformationRestriction {
        std::string reason;
        localization::Text message;
    };
    /**
     * @brief 双四元数位置与线性位置、四元数框架累加之间的逐顶点混合。
     * @note blend 为 [0,1]，0 选择 DQ；frames 为来源空间的 xyzw 单位旋转。
     * 影响次序保持原样，次影响先累加、主影响最后累加；框架累加使用运行中的半球。
     */
    struct WeightBlend {
        std::vector<float> blend;
        std::vector<Vec4> frames;
    };
    /** @brief 邻点扇中的一个三角，切线系数全零时仅贡献法线。 */
    struct FrameRebuildTriangle {
        std::uint32_t previous, next;
        Vec2 tangent_coefficients;
    };
    /** @brief 蒙皮后的顶点帧重建输入，offsets 含每顶点起点及最终结束位置。 */
    struct FrameRebuild {
        std::vector<std::uint32_t> offsets;
        std::vector<FrameRebuildTriangle> triangles;
    };
    /** @brief 双四元数或 weight-blend 蒙皮后的帧修正，每顶点按七个次级影响槽保存有符号系数。 */
    struct BoneFrameFactors {
        std::vector<std::array<Vec2, 7>> coefficients;
        /// @brief 每顶点原分组的影响槽数，包含原始零权重槽。旧归档可为空。
        std::vector<std::uint8_t> influence_counts;
    };
    /** @brief 每顶点最多八个有序骨骼影响、附加帧通道及独立的未支持变形限制。 */
    struct SkinWeights {
        std::vector<std::array<std::uint16_t, 8>> joints;
        std::vector<std::array<float, 8>> weights;
        std::optional<DeformationRestriction> reference_pose_only;
        std::optional<WeightBlend> weight_blend;
        std::optional<FrameRebuild> frame_rebuild;
        std::optional<BoneFrameFactors> frame_factors;
        /// @brief 来源要求普通双四元数累加；混合和因子通道各自已隐含该算法。
        bool dual_quaternion = false;
        /// @brief 非因子曲面每顶点的原始影响槽数，包含零权重槽。空值表示来源未提供分组。
        std::vector<std::uint8_t> grouped_influence_counts;
        /// @brief 返回可供骨组遮罩消费的原始槽数；借用本对象。
        const std::vector<std::uint8_t> &source_influence_counts() const noexcept {
            return frame_factors ? frame_factors->influence_counts : grouped_influence_counts;
        }
        /// @brief 来源的活动位置路径是否使用双四元数调色板。
        bool uses_dual_quaternion_skinning() const noexcept {
            return dual_quaternion || weight_blend.has_value() || frame_factors.has_value();
        }
        bool validate(std::size_t vertices, std::size_t bones, diagnostics::Failure &operation_failure) const {
            if (!vertices || !bones || bones > 65536 || joints.size() != vertices || weights.size() != vertices) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.model.skin_vertex_or_bone_counts_differ")};
                return false;
            }
            for (std::size_t n = 0; n < vertices; ++n) {
                double sum = 0;
                for (std::size_t i = 0; i < 8; ++i) {
                    const auto w = weights[n][i];
                    if (joints[n][i] >= bones || !std::isfinite(w) || w < 0 || w > 1) {
                        operation_failure = diagnostics::Failure{"invalid_content",
                            qcodex::localization::message("message.model.invalid_skin_joint_or_weight")};
                        return false;
                    }
                    sum += w;
                }
                if (std::abs(sum - 1) > 1e-6) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message("message.model.skin_weights_do_not_sum_to_one")};
                    return false;
                }
            }
            if (weight_blend) {
                if (weight_blend->blend.size() != vertices || weight_blend->frames.size() != vertices) {
                    operation_failure = {"invalid_content", "Weight-blend channels do not cover all vertices"};
                    return false;
                }
                for (std::size_t n = 0; n < vertices; ++n) {
                    const auto blend = weight_blend->blend[n];
                    double norm = 0;
                    for (const auto component : weight_blend->frames[n]) {
                        norm += double(component) * component;
                    }
                    if (!std::isfinite(blend) || blend < 0 || blend > 1 || !std::isfinite(norm) ||
                        std::abs(norm - 1) > 1e-5) {
                        operation_failure = {"invalid_content", "Invalid weight-blend coefficient or source frame"};
                        return false;
                    }
                }
            }
            if (frame_rebuild &&
                (reference_pose_only || frame_factors || frame_rebuild->offsets.size() != vertices + 1 ||
                    frame_rebuild->offsets.front() ||
                    frame_rebuild->offsets.back() != frame_rebuild->triangles.size() ||
                    !std::ranges::is_sorted(frame_rebuild->offsets) ||
                    !std::ranges::all_of(frame_rebuild->triangles, [vertices](const auto &triangle) {
                return triangle.previous < vertices && triangle.next < vertices &&
                    std::isfinite(triangle.tangent_coefficients[0]) && std::isfinite(triangle.tangent_coefficients[1]);
            }))) {
                operation_failure = {"invalid_content", "Invalid skin frame reconstruction adjacency"};
                return false;
            }
            const auto &counts = source_influence_counts();
            if (!counts.empty() && (counts.size() != vertices || !std::ranges::all_of(counts, [](std::uint8_t count) {
                return count >= 1 && count <= 8;
            }))) {
                operation_failure = {"invalid_content", "Invalid source skin influence counts"};
                return false;
            }
            if (frame_factors &&
                (reference_pose_only || frame_factors->coefficients.size() != vertices ||
                    !std::ranges::all_of(frame_factors->coefficients, [](const auto &vertex) {
                return std::ranges::all_of(vertex, [](const auto &pair) {
                    return std::isfinite(pair[0]) && std::isfinite(pair[1]);
                });
            }))) {
                operation_failure = {"invalid_content", "Invalid skin deformation frame factors"};
                return false;
            }
            return true;
        }
    };
    /// @brief 一个细分点的位置加权项，索引以基础顶点、子级顶点为连续地址。
    struct SubdivisionWeight {
        std::uint32_t vertex;
        float weight;
    };
    /// @brief 细分点的位置权重、初始切线与重建法线邻接区间。
    struct SubdivisionPoint {
        std::uint32_t position_offset, tangent_offset, normal_offset;
    };
    /** @brief 蒙皮后首级细分。子级保留作者中性通道，姿态路径使用原位置模板及法线扇。 */
    struct SurfaceSubdivision {
        float position_radius = 0;
        std::uint32_t face_point_count = 0;
        std::vector<Vec3> positions, normals;
        std::vector<Vec4> tangents;
        std::vector<Vec2> uvs;
        std::vector<std::array<std::uint32_t, 3>> triangles;
        /// @brief 子级顶点区间起点，末项为三条邻接流的结束位置。
        std::vector<SubdivisionPoint> points;
        std::vector<SubdivisionWeight> position_weights;
        std::vector<std::uint32_t> tangent_sources;
        std::vector<std::array<std::uint32_t, 2>> normal_pairs;
        bool validate(std::size_t base_vertices, diagnostics::Failure &failure) const {
            const auto invalid = [&] {
                failure = {"invalid_content", "Invalid surface subdivision geometry or stencil"};
                return false;
            };
            const auto count = positions.size();
            const auto finite = [](const auto &values) {
                return std::ranges::all_of(values, [](const auto &value) {
                    return std::ranges::all_of(value, [](float v) {
                        return std::isfinite(v);
                    });
                });
            };
            if (!base_vertices || !count || count > 65535 || base_vertices > 65535 || !std::isfinite(position_radius) ||
                position_radius <= 0 || !face_point_count || face_point_count >= count || normals.size() != count ||
                tangents.size() != count || uvs.size() != count || triangles.empty() || points.size() != count + 1 ||
                !finite(positions) || !finite(normals) || !finite(tangents) || !finite(uvs)) {
                return invalid();
            }
            const auto first = points.front(), end = points.back();
            if (first.position_offset || first.tangent_offset || first.normal_offset ||
                end.position_offset != position_weights.size() || end.tangent_offset != tangent_sources.size() ||
                end.normal_offset != normal_pairs.size()) {
                return invalid();
            }
            for (std::size_t n = 0; n < count; ++n) {
                const auto a = points[n], b = points[n + 1];
                if (a.position_offset >= b.position_offset || b.position_offset > end.position_offset ||
                    a.tangent_offset >= b.tangent_offset || b.tangent_offset > end.tangent_offset ||
                    a.normal_offset >= b.normal_offset || b.normal_offset > end.normal_offset) {
                    return invalid();
                }
                const auto bound = base_vertices + (n < face_point_count ? 0 : face_point_count);
                for (auto i = a.position_offset; i < b.position_offset; ++i) {
                    const auto term = position_weights[i];
                    if (term.vertex >= bound || !std::isfinite(term.weight)) {
                        return invalid();
                    }
                }
            }
            if (!std::ranges::all_of(tangent_sources,
                    [base_vertices](auto index) {
                return index < base_vertices;
            }) ||
                !std::ranges::all_of(normal_pairs,
                    [count](const auto &pair) {
                return pair[0] < count && pair[1] < count;
            }) ||
                !std::ranges::all_of(triangles, [count](const auto &triangle) {
                const auto [a, b, c] = triangle;
                return a < count && b < count && c < count && a != b && a != c && b != c;
            })) {
                return invalid();
            }
            return true;
        }
    };
    /**
     * @brief 单原始 surface 的几何及明确可用通道，不为缺失通道补猜语义。
     */
    struct MeshData {
        std::uint32_t surface_index = 0, material_slot = 0;
        std::vector<Vec3> positions;
        std::optional<std::vector<Vec3>> normals;
        std::optional<std::vector<Vec4>> tangents;
        /// @brief 按来源层号排列的逐顶点 UV，空层表示缺失。
        std::vector<std::vector<Vec2>> uv_layers;
        /// @brief 来源打包颜色，保留原始通道位序。
        std::vector<std::vector<std::uint32_t>> color_layers;
        /// @note 在已发布来源坐标系中为逆时针绕序。
        std::vector<std::array<std::uint32_t, 3>> triangles;
        std::optional<SkinWeights> skin;
        ProviderPayload payload;
        std::optional<SurfaceSubdivision> subdivision;
        /// @brief 同拓扑变形的只读原始网格。派生结果只持变化通道，禁止递归派生。
        std::shared_ptr<const MeshData> base_mesh;
        /// @brief 提供方按需保留的原始附加字段，随所属对象一起移动。
        std::vector<SourceProperty> source_properties;
        const auto &faces() const {
            return base_mesh ? base_mesh->triangles : triangles;
        }
        /// @brief 借用当前拓扑的完整 UV 层。
        const auto &texture_coordinates() const {
            return base_mesh ? base_mesh->uv_layers : uv_layers;
        }
        /// @brief 借用当前拓扑的颜色层。
        const auto &vertex_colors() const {
            return base_mesh ? base_mesh->color_layers : color_layers;
        }
        /// @brief 缺少第零层时返回空指针，不将其他层提升为主 UV。
        const std::vector<Vec2> *primary_uvs() const {
            const auto &layers = texture_coordinates();
            return layers.empty() || layers.front().empty() ? nullptr : &layers.front();
        }
        bool validate(diagnostics::Failure &operation_failure) const {
            if (!SourceProperty::validate_all(source_properties, operation_failure)) {
                return false;
            }
            const auto size = positions.size();
            if (base_mesh &&
                (base_mesh->base_mesh || !triangles.empty() || !uv_layers.empty() || !color_layers.empty() ||
                    base_mesh->positions.size() != size || base_mesh->surface_index != surface_index)) {
                operation_failure = {"invalid_content", "Derived mesh does not match its base topology"};
                return false;
            }
            if (!size || faces().empty()) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.model.mesh_has_no_vertices_or_triangles")};
                return false;
            }
            const auto finite = [](const auto &values) {
                return std::ranges::all_of(values, [](const auto &v) {
                    return std::ranges::all_of(v, [](float c) {
                        return std::isfinite(c);
                    });
                });
            };
            if (!finite(positions) || (normals && (normals->size() != size || !finite(*normals))) ||
                (tangents && (tangents->size() != size || !finite(*tangents))) ||
                std::ranges::any_of(texture_coordinates(),
                    [&](const auto &layer) {
                return !layer.empty() && (layer.size() != size || !finite(layer));
            }) ||
                std::ranges::any_of(vertex_colors(), [&](const auto &layer) {
                return layer.size() != size;
            })) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.model.mesh_vertex_channel_count_or_value_is_invalid")};
                return false;
            }
            for (auto t : faces()) {
                if (t[0] >= size || t[1] >= size || t[2] >= size || t[0] == t[1] || t[0] == t[2] || t[1] == t[2]) {
                    operation_failure = diagnostics::Failure{
                        "invalid_content", qcodex::localization::message("message.model.invalid_triangle_indices")};
                    return false;
                }
            }
            if (skin) {
                if (!skin->validate(size, 65536, operation_failure)) {
                    return false;
                }
            }
            if (subdivision && !subdivision->validate(size, operation_failure)) {
                return false;
            }
            return true;
        }
    };

    /// @brief 在同步借用期间按场景或模型顺序遍历原始网格。
    template<class Range> struct MeshIterator {
        using value_type = MeshData;
        using difference_type = std::ptrdiff_t;
        const Range *owner = nullptr;
        std::size_t index = 0;
        const MeshData &operator*() const {
            return (*owner)[index];
        }
        MeshIterator &operator++() {
            ++index;
            return *this;
        }
        MeshIterator operator++(int) {
            auto old = *this;
            ++*this;
            return old;
        }
        bool operator==(const MeshIterator &) const = default;
    };
    /** @brief 场景按本地序号持有只读网格。多个表面可通过别名指针共用同一块和成本租约。 */
    class SceneMeshes {
    public:
        SceneMeshes() = default;
        SceneMeshes(std::vector<MeshData> values) {
            reserve(values.size());
            for (auto &value : values) {
                push_back(std::move(value));
            }
        }
        void reserve(std::size_t count) {
            entries.reserve(count);
        }
        void push_back(MeshData value) {
            const auto slot = value.material_slot;
            entries.push_back({std::make_shared<const MeshData>(std::move(value)), slot});
        }
        void share(std::shared_ptr<const MeshData> mesh, std::uint32_t slot) {
            entries.push_back({std::move(mesh), slot});
        }
        /// @brief 装配期替换单个表面，不修改其他场景已经引用的网格。
        void replace(std::size_t index, MeshData value) {
            const auto slot = value.material_slot;
            entries.at(index) = {std::make_shared<const MeshData>(std::move(value)), slot};
        }
        std::shared_ptr<const MeshData> owner(std::size_t index) const {
            return entries.at(index).mesh;
        }
        const MeshData &operator[](std::size_t index) const {
            return *entries[index].mesh;
        }
        bool empty() const {
            return entries.empty();
        }
        /// @brief 本次外观绑定使用的材质槽，原始 MeshData 保留来源槽号。
        std::uint32_t slot(std::size_t index) const {
            return entries[index].slot;
        }
        MeshIterator<SceneMeshes> begin() const {
            return {this, 0};
        }
        MeshIterator<SceneMeshes> end() const {
            return {this, size()};
        }
        std::size_t size() const {
            return entries.size();
        }

    private:
        struct Entry {
            std::shared_ptr<const MeshData> mesh;
            std::uint32_t slot;
        };
        std::vector<Entry> entries;
    };

    /** @brief 同步借用模型连续网格或场景共享网格，视图和迭代器均不延长来源寿命。 */
    class MeshView {
    public:
        MeshView() = default;
        MeshView(const std::vector<MeshData> &values) : models(values) {}
        MeshView(std::span<const MeshData> values) : models(values) {}
        MeshView(const SceneMeshes &values) : scene(&values) {}
        /// @brief 本次外观绑定使用的材质槽，原始 MeshData 保留来源槽号。
        std::uint32_t slot(std::size_t index) const {
            return scene ? scene->slot(index) : models[index].material_slot;
        }
        MeshIterator<MeshView> begin() const {
            return {this, 0};
        }
        MeshIterator<MeshView> end() const {
            return {this, size()};
        }
        std::size_t size() const {
            return scene ? scene->size() : models.size();
        }
        bool empty() const {
            return size() == 0;
        }
        const MeshData &operator[](std::size_t index) const {
            return scene ? (*scene)[index] : models[index];
        }

    private:
        std::span<const MeshData> models;
        const SceneMeshes *scene = nullptr;
    };

    /**
     * @brief 原始 LOD 索引与 surface 覆盖及不可用原因。
     */
    struct ModelLod {
        std::uint32_t index = 0, surface_start = 0, surface_count = 0;
        std::optional<localization::Text> unavailable_reason;
    };
    /// @brief 提供方从原生资产核验的竖直方向，缺少声明时由预览器使用自身默认镜头。
    enum class SourceUpAxis : std::uint8_t {
        unspecified,
        positive_y,
        positive_z
    };
    constexpr bool valid_source_up_axis(SourceUpAxis axis) {
        return axis == SourceUpAxis::unspecified || axis == SourceUpAxis::positive_y ||
            axis == SourceUpAxis::positive_z;
    }
    /**
     * @brief 选定 LOD 的模型几何、材质原始键与骨架数据。
     */
    struct ModelGeometry {
        /// @brief 提供方核验的每米来源单位数；0 表示未知，不改变原始坐标。
        float source_units_per_meter = 0;
        std::optional<std::string> name;
        std::string logical_key;
        std::uint32_t selected_lod = 0;
        std::vector<ModelLod> lods;
        std::vector<std::optional<std::string>> material_keys;
        std::vector<MeshData> meshes;
        std::optional<SkeletonData> skeleton;
        ProviderPayload payload;
        std::optional<DataDiagnostic> skeleton_diagnostic;
        /// @brief 原生竖直方向，供观察镜头使用，原始顶点和骨骼保留来源坐标。
        SourceUpAxis source_up_axis = SourceUpAxis::unspecified;
        /// @brief 提供方按需保留的原始附加字段，随所属对象一起移动。
        std::vector<SourceProperty> source_properties;
        bool validate(diagnostics::Failure &operation_failure) const {
            if (!SourceProperty::validate_all(source_properties, operation_failure)) {
                return false;
            }
            if (!std::isfinite(source_units_per_meter) || source_units_per_meter < 0) {
                operation_failure = {"invalid_source_scale",
                    "Source units per metre must be finite and nonnegative; zero means unknown"};
                return false;
            }
            if (!valid_source_up_axis(source_up_axis)) {
                operation_failure = {"invalid_source_axis", "Source up axis declaration is invalid"};
                return false;
            }

            if (skeleton) {
                if (!skeleton->validate(operation_failure)) {
                    return false;
                }
            }
            /// @note 明确无几何的记录可提供有效参考骨架，不代表原生 mesh / palette 绑定坐标系已核验。
            const bool reference_only = std::ranges::all_of(lods, [](const auto &l) {
                return l.unavailable_reason == "no_geometry_declared";
            });
            const bool skeleton_only = meshes.empty() && material_keys.empty() && skeleton &&
                (skeleton->bind_pose_verified || reference_only) && std::ranges::all_of(lods, [](const auto &l) {
                return !l.surface_start && !l.surface_count &&
                    (!l.unavailable_reason || *l.unavailable_reason == "no_geometry_declared");
            });
            if (selected_lod >= lods.size() || lods[selected_lod].index != selected_lod ||
                (lods[selected_lod].unavailable_reason && !skeleton_only)) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.model.selected_model_lod_is_unavailable")};
                return false;
            }
            const auto &lod = lods[selected_lod];
            if ((meshes.empty() && !skeleton_only) || meshes.size() != lod.surface_count) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.model.selected_model_lod_is_empty_or_incomplete")};
                return false;
            }
            for (std::size_t n = 0; n < meshes.size(); ++n) {
                const auto &m = meshes[n];
                if (!m.validate(operation_failure)) {
                    return false;
                }

                if (m.surface_index != n || m.material_slot != lod.surface_start + n ||
                    m.material_slot >= material_keys.size()) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message("message.model.lod_surface_and_material_slot_differ")};
                    return false;
                }
                if (m.skin) {
                    if (!skeleton || !skeleton->bind_pose_verified) {
                        operation_failure = diagnostics::Failure{"invalid_content",
                            qcodex::localization::message("message.model.skin_requires_a_verified_bind_skeleton")};
                        return false;
                    }
                    if (!m.skin->validate(m.positions.size(), skeleton->bones.size(), operation_failure)) {
                        return false;
                    }
                }
            }
            return true;
        }
    };
    /**
     * @brief 模型 LOD、原始字段和外观输入读取选项，与视口显示状态分开。
     */
    struct ModelReadOptions {
        std::uint32_t lod = 0;
        bool materials = false, shaders = false, images = false;
        StreamProgressSink stream_progress;
        bool native_fields = false;
        ImageReadOptions image_options;
        bool all_images = false;
        bool discover_references = false;
        bool inspect_materials = false;
        /** @brief 允许预览保留已核验的模型及骨架，并用占位显示无法核验的材质槽。
         * @note 由支持该能力的提供方保留每槽诊断；不用于原生字段读取。
         */
        bool allow_unresolved_preview_materials = false;
        /** @brief 实际调用方给出的附加参考材质请求，私有格式仅由所属提供方解释。
         * @note 默认空；不从其他参考选项推断其能力，native_fields 导出不创建该预览上下文。
         */
        std::optional<ProviderPayload> reference_material_request;
        /** @brief 用户明确给出的依赖完整来源，保留请求原序；顺序不表示候选优先级。
         * @note 提供方按原生类型与键核验冻结引用，只用于本次真实依赖请求；
         * 同一类型和键的不同选择须明确拒绝，不能覆盖已经证明的文件内所有权。
         * 异步预览、缓存与导出计划须捕获同一列表，并核验实际消费来源及 lease。
         */
        std::vector<AssetRef> dependency_selections;
        /// @brief 可选的本次预览读取进度；不参与来源选择或缓存身份。
        GeometryReadProgressSink read_progress;
    };
} // namespace qcodex::asset
