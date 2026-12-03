#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>
#include <optional>
#include <qcodex/render/denoise.hpp>

namespace qcodex::render {
    /**
     * @brief 捕获像素的存储布局。
     */
    enum class PixelLayout {
        rgba8
    };
    /**
     * @brief 捕获像素采用的显示色彩空间。
     */
    enum class ColorSpace {
        display_srgb
    };
    /**
     * @brief 捕获像素已经完成的颜色变换阶段。
     */
    enum class ColorTransform {
        display_ready
    };
    /**
     * @brief 显式捕获的 CPU / GPU 阶段时间，所有字段单位为纳秒，GPU 值可不可用。
     */
    struct FrameMeasurements {
        std::uint64_t pose_ns = 0, record_ns = 0, submit_ns = 0, wait_ns = 0, readback_ns = 0;
        std::optional<std::uint64_t> gpu_render_ns, gpu_readback_ns, gpu_upload_ns;
    };
    /**
     * @brief 已完成捕获的显示像素及帧信息，拥有 pixels，不伪造原始资产引用。
     */
    struct RenderedFrame {
        std::uint32_t width = 0, height = 0;
        /**
         * @brief 每行像素跨度，单位字节；解码方不能只根据 width 推断跨度。
         */
        std::uint64_t row_bytes = 0;
        PixelLayout layout = PixelLayout::rgba8;
        ColorSpace color_space = ColorSpace::display_srgb;
        ColorTransform color_transform = ColorTransform::display_ready;
        std::int64_t frame_number = 0;
        /**
         * @brief 本帧在内容时间轴上的秒坐标。
         */
        double time_seconds = 0;
        std::vector<std::byte> pixels;
        FrameMeasurements measurements;
        DenoiseReport denoising;
    };
}
