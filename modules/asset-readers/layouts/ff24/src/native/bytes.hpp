#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>
#include <algorithm>
#include <string>
#include <span>
#include <string_view>
#include <vector>
namespace qcodex::asset_readers::ff24::native {
    using Bytes = std::vector<std::uint8_t>;
    using ByteSpan = std::span<const std::uint8_t>;
    inline bool u32(
        ByteSpan b, std::size_t at, std::uint32_t &operation_output, diagnostics::Failure &operation_failure) {
        if (at > b.size() || b.size() - at < 4) {
            operation_failure = diagnostics::Failure{"invalid_fastfile", "Truncated IW FF24 u32"};
            return false;
        }
        std::uint32_t v = 0;
        for (unsigned n = 0; n < 4; ++n) {
            v |= std::uint32_t(b[at + n]) << (8 * n);
        }
        operation_output = std::move(v);
        return true;
    }
    inline bool u64(
        ByteSpan b, std::size_t at, std::uint64_t &operation_output, diagnostics::Failure &operation_failure) {
        if (at > b.size() || b.size() - at < 8) {
            operation_failure = diagnostics::Failure{"invalid_fastfile", "Truncated IW FF24 u64"};
            return false;
        }
        std::uint64_t v = 0;
        for (unsigned n = 0; n < 8; ++n) {
            v |= std::uint64_t(b[at + n]) << (8 * n);
        }
        operation_output = std::move(v);
        return true;
    }
    inline bool magic(ByteSpan b, std::string_view s) {
        return b.size() >= s.size() && std::equal(s.begin(), s.end(), b.begin());
    }
} // namespace qcodex::asset_readers::ff24::native
