#pragma once
#include "source_input.hpp"
#include "../native/cdn.hpp"

namespace qcodex::asset_readers::ff24::catalog_detail {
    /** @brief 正常 parse-audit 的来源批读取：轻量结构遍历与按需内容核验分开，保留真实原序号。 */
    bool parse_audit(const std::shared_ptr<cache::ICache> &,
        const source::SourceContext &,
        const std::filesystem::path &,
        const asset::ParseAuditOptions &,
        const native::CdnStore &,
        asset::SourceParseAudit &,
        diagnostics::Failure &,
        std::stop_token,
        const catalog::IReferences *);
}
