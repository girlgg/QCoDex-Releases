#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stop_token>
#include <vector>
namespace qcodex::image {
    /**
     * @brief 把紧密 RGBA8 或 Gray8 编码为 PNG 字节，不应用曝光、通道或颜色变换，不写文件；grayscale 为真时输入为每像素一字节，其余为四字节。
     * @note 输入借用至调用返回，OpenCV 编码前后检查取消，整体编码中不即时中断；成功后输出完整 PNG 字节。
     */
    bool encode_png(std::uint32_t width,
        std::uint32_t height,
        std::span<const std::uint8_t> pixels,
        std::vector<std::byte> &operation_output,
        diagnostics::Failure &operation_failure,
        bool grayscale = false,
        std::stop_token = {});
}
