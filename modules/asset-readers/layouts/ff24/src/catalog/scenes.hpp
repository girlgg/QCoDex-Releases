#pragma once
#include <qcodex/material/program_inputs.hpp>
#include <qcodex/cache/contracts.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include "models.hpp"
namespace qcodex::asset_readers::ff24::catalog_detail {
    bool scene_names(const std::shared_ptr<cache::ICache> &,
        const source::SourceContext &,
        std::span<const asset::DisplayNameTarget>,
        asset::SourceDisplayNames &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        const catalog::IReferences &);
    bool scene_available(const asset::AssetRef &);
    /** @brief 为已有 geometry_preview 的 World 调用构造提供方私有文件局部参考请求。 */
    bool world_reference_material_request(asset::ProviderPayload &, diagnostics::Failure &);
    bool scene(const std::shared_ptr<cache::ICache> &cpu_cache,
        const source::SourceContext &,
        const asset::AssetRef &,
        const asset::SceneReadOptions &,
        asset::SourceScene &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        const catalog::IReferences *,
        const material::IProgramInputsResolver &inputs,
        const native::CdnStore &,
        const std::optional<asset::ProviderPayload> &reference_material_request = {});
} // namespace qcodex::asset_readers::ff24::catalog_detail
