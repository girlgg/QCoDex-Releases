#pragma once
#include <glaze/json/generic_fwd.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <string_view>

namespace qcodex::toml {
    /// @brief 直接装配声明语言的 Glaze 原生树；键、转义及值由固定版本 Glaze 解析。
    /// @note 补齐 Glaze 9.1 动态树未实现的表数组，拒绝重复定义及扩展内联表。
    bool parse_declaration(
        std::string_view text, std::string_view origin, glz::generic_sorted_u64 &output, diagnostics::Failure &failure);
} // namespace qcodex::toml
