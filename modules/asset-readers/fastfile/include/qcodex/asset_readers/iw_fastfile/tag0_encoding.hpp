#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>

namespace qcodex::asset_readers::iw_fastfile {
    /// @brief TAG0 打包整数的语法读取状态。
    enum class Tag0IntegerStatus {
        decoded,
        truncated,
        unknown_prefix
    };

    /// @brief 读取 FF24 与 FF25 已核对的 TAG0 大端变长整数；失败不推进游标。
    inline Tag0IntegerStatus tag0_integer(std::span<const std::uint8_t> bytes, std::size_t &at, std::uint64_t &output) {
        if (at >= bytes.size()) {
            return Tag0IntegerStatus::truncated;
        }
        const auto first = bytes[at];
        std::size_t width;
        std::uint64_t mask;
        if (first < 0x80) {
            width = 1;
            mask = 0x7f;
        } else if (first < 0xc0) {
            width = 2;
            mask = 0x3fff;
        } else if (first < 0xe0) {
            width = 3;
            mask = 0x1fffff;
        } else if (first < 0xe8) {
            width = 4;
            mask = 0x7ffffff;
        } else if (first < 0xf0) {
            width = 5;
            mask = 0x7ffffffffull;
        } else if (first < 0xf8) {
            width = 8;
            mask = 0x7ffffffffffffffull;
        } else if (first == 0xf8) {
            width = 6;
            mask = 0xffffffffffull;
        } else if (first == 0xf9) {
            width = 9;
            mask = std::numeric_limits<std::uint64_t>::max();
        } else {
            return Tag0IntegerStatus::unknown_prefix;
        }
        if (width > bytes.size() - at) {
            return Tag0IntegerStatus::truncated;
        }
        std::uint64_t value = 0;
        for (auto index = width == 9 ? 1u : 0u; index < width; ++index) {
            value = (value << 8) | bytes[at + index];
        }
        at += width;
        output = value & mask;
        return Tag0IntegerStatus::decoded;
    }
}
