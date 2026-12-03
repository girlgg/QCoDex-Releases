#pragma once
#include "records.hpp"
#include "../native/cdn.hpp"

namespace qcodex::asset_readers::ff24::catalog_detail {
    /// @brief 只声明原生 XAnim 条目的内容能力，不以缺流或未知布局伪装类型不支持。
    bool animation_available(const asset::AssetRef &);
    /** @brief 独立重读冻结 XAnim 来源，保留真实资源来源与发布前 lease 核验。 */
    bool animation(const std::shared_ptr<cache::ICache> &,
        const source::SourceContext &,
        const asset::AssetRef &,
        const asset::AnimationReadOptions &,
        const native::CdnStore &,
        asset::SourceAnimation &,
        diagnostics::Failure &,
        std::stop_token,
        const catalog::IReferences *);
}
