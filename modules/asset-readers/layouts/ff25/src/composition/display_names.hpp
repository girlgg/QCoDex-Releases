#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "roster_names.hpp"
namespace qcodex::asset_readers::ff25 {
    /** @brief 创建名称读取器；基础名称按需读取，完整请求可共享已准备的同来源原生图。
     * @param[in] prepared 持有共享所有权；非空时仍逐条核验原生身份及可用性。
     */
    std::unique_ptr<asset::ISourceDisplayNamesReader> open_composition_names(const source::SourceContext &,
        const native::fastfile::PackageLoader &,
        const std::shared_ptr<cache::ICache> &,
        std::shared_ptr<const native::fastfile::PackageGraph> prepared = {},
        std::shared_ptr<catalog_detail::LocalizationCache> languages = {});
} // namespace qcodex::asset_readers::ff25
