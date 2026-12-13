#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/asset/source.hpp>

namespace qcodex::exporting::detail {
    using Matrix = std::array<std::array<double, 4>, 4>;
    /** @brief 格式写出骨骼权重时所要求的变形能力。 */
    enum class ModelSkinning {
        supported,
        /// @brief 允许标准线性蒙皮表达已经核验的骨架和原始权重。
        linear
    };
    asset::BoneTransform reference_local(const asset::SkeletonData &, std::size_t);
    std::vector<Matrix> bind_globals(const asset::SkeletonData &, float);
    /** @brief 返回标准线性蒙皮无法复现的来源变形信息。 */
    std::optional<asset::DeformationRestriction> skin_export_restriction(const asset::SkinWeights &);
    bool require_exportable_model(
        const asset::SourceModel &, diagnostics::Failure &operation_failure, ModelSkinning = ModelSkinning::supported);
} // namespace qcodex::exporting::detail
