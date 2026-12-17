#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>
#include <cstring>
#include <span>

namespace qcodex::asset_readers::iw_fastfile {
    /**
     * @brief 校验世界表面主范围与独立放置区间。返回的上界针对来源表面号，不能用作解码后的网格数。
     * @note 两种行宽均在 +0x30、+0x34 存半开区间。区间可空且可与世界主范围重叠。
     */
    inline bool world_surface_limit(std::span<const std::uint8_t> header,
        std::span<const std::uint8_t> ranges,
        std::size_t stride,
        std::uint32_t total,
        std::uint32_t &limit,
        diagnostics::Failure &failure) {
        if (header.size() < 8 || stride < 56 || ranges.size() % stride != 0) {
            failure = {"invalid_content", "Invalid world surface range layout"};
            return false;
        }
        std::uint32_t primary;
        std::memcpy(&primary, header.data() + 4, sizeof(primary));
        if (primary > total) {
            failure = {"invalid_content", "World surface prefix exceeds the source table"};
            return false;
        }
        for (std::size_t offset = 0; offset < ranges.size(); offset += stride) {
            std::uint32_t bounds[2];
            std::memcpy(bounds, ranges.data() + offset + 0x30, sizeof(bounds));
            if (bounds[0] > bounds[1] || bounds[1] > total) {
                failure = {"invalid_content", "World placement references an invalid surface range"};
                return false;
            }
        }
        limit = primary;
        return true;
    }
}
