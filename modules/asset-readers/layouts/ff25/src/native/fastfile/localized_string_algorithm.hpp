#pragma once
#include "localized_strings.hpp"
#include <cstddef>
#include <vector>

namespace qcodex::asset_readers::ff25::native::strings::algorithm {
    /// @brief 现有产品允许的CString暂存上限，单位为byte。
    inline constexpr std::size_t capacity = 8192;

    /** @brief 按明确码域解码原始CString正文；不含物理终止NUL，来源保持只读。
     * @param[out] output 仅成功时发布拥有型明文字节；UTF-8与取消由外层检查。
     * @note helper使用长度头，inline/cache使用NUL边界；缺失runtime word明确失败。
     */
    bool decode(Codec selected,
        std::span<const std::uint8_t> raw,
        std::vector<std::uint8_t> &output,
        diagnostics::Failure &failure);
}
