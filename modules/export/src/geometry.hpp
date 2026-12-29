#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/asset/source.hpp>

namespace qcodex::exporting::detail {
    using Matrix = std::array<std::array<double, 4>, 4>;
    asset::BoneTransform reference_local(const asset::SkeletonData &, std::size_t);
    std::vector<Matrix> bind_globals(const asset::SkeletonData &, float);
    /** @brief 返回标准线性蒙皮无法复现的来源变形信息。 */
    std::optional<asset::DeformationRestriction> skin_export_restriction(const asset::SkinWeights &);
    /// @brief FBX 与 glTF 仅写出可支持的蒙皮，受限曲面已在准备阶段拒绝或明确允许参考几何。
    bool export_supported_skin(const asset::MeshData &mesh);
    bool require_exportable_model(const asset::SourceModel &, diagnostics::Failure &operation_failure);
} // namespace qcodex::exporting::detail
