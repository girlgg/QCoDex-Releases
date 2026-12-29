#pragma once
#include "fastfile/package.hpp"
#include <qcodex/asset/model.hpp>
#include <qcodex/asset/source.hpp>
#include <qcodex/asset/geometry_coverage.hpp>

namespace qcodex::asset_readers::ff25::native {
    enum class ModelAssemblyPurpose {
        model,
        static_reference
    };
    // Private assembly candidate: data is complete only after ModelGeometry's
    // strict validation. Preview consumers use coverage and retain sparse IDs.
    struct ModelUnits {
        asset::ModelGeometry data;
        asset::GeometryCoverage coverage;
    };
    /// @brief 场景提供的模型来源和证明收集位置，仅在本次读取中借用。
    struct SceneModelCoverage {
        const asset::AssetRef &source;
        asset::GeometryCoverage &coverage;
    };
    /// @brief 将模型档的子面证明和缺口转入场景槽位，保留原始槽号与实际档位。
    void append_model_coverage(asset::GeometryCoverage &destination,
        asset::GeometryCoverage &&candidate,
        std::string_view label,
        std::uint32_t slot_base,
        std::uint32_t mesh_base);
    using ModelStreamReader =
        std::function<bool(std::uint64_t, std::size_t, fastfile::Bytes &, diagnostics::Failure &)>;
    /// @brief 读取独立 XModelSurfs 的原始基网格及逐表面覆盖，不准备所属模型的骨架和外观。
    bool read_surface_set_preview(const fastfile::PackageGraph &,
        fastfile::zone::View,
        const ModelStreamReader &,
        asset::SourceGeometryPreview &,
        diagnostics::Failure &,
        std::stop_token);
    bool read_skeleton(const fastfile::PackageGraph &,
        fastfile::zone::View,
        asset::SkeletonData &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    bool skeleton_deformation_restriction(const fastfile::PackageGraph &,
        fastfile::zone::View,
        std::optional<asset::DeformationRestriction> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    /** @brief 只读 XModel216 的全部 LOD 和材质槽声明，不解析骨骼或几何载荷。 */
    bool read_model_material_declaration(const fastfile::PackageGraph &,
        fastfile::zone::View,
        asset::ModelGeometry &,
        diagnostics::Failure &,
        std::stop_token);
    bool read_model(const fastfile::PackageGraph &,
        fastfile::zone::View,
        std::uint32_t lod,
        const ModelStreamReader &,
        asset::ModelGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        ModelAssemblyPurpose purpose = ModelAssemblyPurpose::model,
        bool allow_unresolved_materials = false);
    /// @brief 静态模型头部可确定的通道字节，按原始档号存放。未知项为零。
    using StaticLodBytes = std::array<std::uint64_t, 7>;
    /// @brief 只在当前图的测界窗口内保留非空档的物理字段，原始档号不压缩。
    struct StaticSurfaceFields {
        struct Field {
            fastfile::zone::View row;
            std::uint16_t count = 0;
        };
        std::array<Field, 7> levels{};
        std::size_t offset = 0;
        std::uint32_t kind = 0;
    };
    /// @brief 读取档表并为实际外部字段准备候选，来源选择仍在逐档测界时执行。
    bool static_surface_fields(const fastfile::PackageGraph &,
        fastfile::zone::View,
        fastfile::PackageGraph::ReferenceBatch &,
        StaticSurfaceFields &,
        diagnostics::Failure &);
    /// @brief 仅解析档位和表面声明，不打开顶点流。缺失档仍保留原始距离序号。
    bool static_model_bounds(const fastfile::PackageGraph &,
        const StaticSurfaceFields &,
        fastfile::PackageGraph::ReferenceBatch &,
        std::optional<asset::SceneModelBounds> &,
        StaticLodBytes &,
        diagnostics::Failure &);
    bool static_model_lod_distances(const fastfile::PackageGraph &,
        fastfile::zone::View,
        std::vector<float> &operation_output,
        diagnostics::Failure &operation_failure);
    float static_model_reference_fov();
    bool read_model_units(const fastfile::PackageGraph &,
        fastfile::zone::View,
        std::uint32_t,
        const ModelStreamReader &,
        ModelUnits &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        const asset::AssetRef &,
        ModelAssemblyPurpose purpose = ModelAssemblyPurpose::model);
} // namespace qcodex::asset_readers::ff25::native
