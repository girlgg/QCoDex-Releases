#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/source/context.hpp>
#include <qcodex/names/evidence.hpp>
#include <qcodex/names/dictionary.hpp>
#include <cstdint>
#include <span>
#include <stop_token>

namespace qcodex::asset_readers::ff24 {
    /// @brief 以 FF24 独立普通名称合同计算词库键，不继承 FF25 的名称规则修订。
    names::Key dictionary_asset_key(std::string_view);
    /**
     * @brief 按提供方规则核验原始名称键和候选文本，未知语义不猜测。
     */
    bool lookup_name(const source::FormatIdentity &,
        std::string_view domain,
        std::uint64_t key,
        names::ResolvedName &operation_output,
        diagnostics::Failure &operation_failure,
        std::span<const std::string> candidates = {},
        std::stop_token = {});
}
