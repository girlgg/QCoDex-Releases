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
