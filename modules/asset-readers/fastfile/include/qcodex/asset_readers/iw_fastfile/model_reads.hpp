#pragma once

#include <cstddef>
#include <cstdint>

namespace qcodex::asset_readers::iw_fastfile {
    /// @brief 本次 XModel 读取实际访问的字段，数组只保存提供方采用的元素数量及宽度。
    struct ModelFieldRead {
        enum class Kind : std::uint8_t {
            scalar,
            array,
            asset
        };
        Kind kind;
        std::size_t width;
        std::size_t count = 0, stride = 0;
        std::uint32_t asset_kind = 0;
        bool signed_scalar = false;
    };
}
