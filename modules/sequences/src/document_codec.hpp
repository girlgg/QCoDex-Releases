#pragma once
#include <qcodex/sequences/library.hpp>

namespace qcodex::sequence::detail {
    inline constexpr std::uint64_t maximum_bytes = 32 * 1024 * 1024;
    inline constexpr std::string_view schema = "qcodex.animation/6";
    /** @brief 持久化边界的 ID、名称和 Glaze 协议编码，私有载荷及整数保持原值。 */
    bool id_valid(std::string_view, diagnostics::Failure &);
    bool name(std::string_view, std::string &, diagnostics::Failure &);
    bool bytes(const Document &, std::string &, diagnostics::Failure &);
    bool decode_document(std::string_view, Document &, diagnostics::Failure &);
}
