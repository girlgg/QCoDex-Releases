#pragma once

#include <qcodex/asset_readers/iw_fastfile/structured_data.hpp>

namespace qcodex::asset_readers::ff24::native::serialization::rawfile {
    // 03B012B0 后随原生头推进。03B94AC0 对有界字节采用同一长度分支。
    inline constexpr std::size_t compressed_size = 12, plain_size = 16, presence = 24;
    inline constexpr iw_fastfile::SourceWord fields[] = {{"registered_asset_key", 0, 8, "u64 LE", true},
        {"storage_type_hash", 8, 4, "u32 LE", true},
        {"compressed_payload_length", compressed_size, 4, "u32 LE"},
        {"plain_payload_length", plain_size, 4, "u32 LE"},
        {"word_14", 20, 4, "u32 LE", true, false, true},
        {"payload_slot", presence, 8, "inline presence", true}};

    /// @brief 非零压缩长度选择 zlib 字节，否则读取含额外终止字节的原长；沿用源计算的 u32 回绕。
    constexpr std::uint32_t stored_size(std::uint32_t compressed, std::uint32_t plain) {
        return compressed ? compressed : plain + 1;
    }
}
