#pragma once
#include <qcodex/cache/contracts.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include "records.hpp"
#include "../native/cdn.hpp"
namespace qcodex::asset_readers::ff24::catalog_detail {
    bool material_available(const asset::AssetRef &);
    /** @brief 材质、techset 和 decal material 的原生声明发现能力，不表示材质预览能力。 */
    bool material_references_available(const asset::AssetRef &);
    /** @brief 独立重读直接声明；完整 typed 候选与私有 shader / 流资源身份分别保留。 */
    bool material_references(const std::shared_ptr<cache::ICache> &,
        const source::SourceContext &,
        const asset::AssetRef &,
        asset::SourceReceipt &,
        diagnostics::Failure &,
        std::stop_token,
        const catalog::IReferences *);
    bool material(const std::shared_ptr<cache::ICache> &cpu_cache,
        const source::SourceContext &,
        const asset::AssetRef &,
        const asset::MaterialReadOptions &,
        const native::CdnStore &,
        asset::SourceMaterial &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        const catalog::IReferences *);
    bool material_image(const source::SourceContext &,
        const asset::SourceReceipt &,
        const asset::MaterialImage &,
        std::uint32_t,
        const asset::ImageReadOptions &,
        const native::CdnStore &,
        asset::SourceMaterialImage &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
} // namespace qcodex::asset_readers::ff24::catalog_detail
