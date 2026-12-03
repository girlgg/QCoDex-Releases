#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

namespace qcodex::exporting {
    /// @brief 图像导出的原始布局与实际 mip 数，不消费视口显示状态。
    struct ExportedImageLayout {
        std::string key;
        std::uint32_t width = 0, height = 0, depth = 1, array_layers = 1, dxgi_format = 0, internal_format = 0;
        bool srgb = false;
        std::uint32_t mip_count = 0, selected_mip = 0;
        std::size_t exported_mips = 0;
    };
    /// @brief PNG / DDS 原始图像导出的强类型呈现明细，来源摘要保持原始身份。
    struct ImageExportDetails {
        std::string schema = "qcodex.image-export/1", status = "ok";
        std::string asset_id, format, input_sha256, reader_revision, source, source_sha256;
        ExportedImageLayout image;
    };
    /// @brief 已完成渲染图像的发布明细；跳过时没有本次编码 / 发布耗时。
    /// @note 当前 builtin.rendered.png 提供此合同；所有耗时以纳秒计，bytes 是实际编码文件长度。
    struct RenderedImageDetails {
        std::uint32_t width = 0, height = 0;
        std::int64_t frame = 0;
        double time_seconds = 0;
        std::string color_space = "display_srgb", conversion = "display_ready";
        std::uint64_t bytes = 0;
        std::optional<std::uint64_t> png_encode_ns, publish_ns;
        bool skipped = false;
    };
}
