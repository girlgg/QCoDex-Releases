#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stop_token>
#include <vector>

namespace qcodex::image {
    /**
     * @brief 解码后的 Radiance HDR RGB 浮点像素，width/height 为像素尺寸。
     */
    struct RadianceImage {
        std::uint32_t width = 0, height = 0;
        std::vector<std::array<float, 3>> pixels;
    };
    /** @brief 解码资源上限；非零尺寸及像素总数限制在分配前核验，调用者可进一步收紧。 */
    struct RadianceLimits {
        std::uint32_t max_width = 16384, max_height = 16384;
        std::size_t max_pixels = 32 * 1024 * 1024;
    };
    /** @brief 支持 RADIANCE RGBE、-Y/+X 朝向及 flat / legacy / component RLE；输出线性浮点 RGB，头部曝光不烘焙进像素。 */
    bool decode_radiance(std::span<const std::byte>,
        RadianceImage &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel = {},
        RadianceLimits limits = {});
} // namespace qcodex::image
