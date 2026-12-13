#pragma once

#include <qcodex/asset_readers/iw_fastfile/record_layout.hpp>
#include <array>

namespace qcodex::asset_readers::ff25 {
    inline constexpr std::string_view image_children[] = {"optional_buffer", "streams", "resident"};

    /// @brief 原生一行内打包的尺寸、累计字节和 mip 字段。位偏移取自布局。
    struct ImageStreamPacking {
        std::uint8_t dimension_bits = 0, dimension_bias = 0;
        std::uint8_t extent_shift = 0, extent_width = 0, extent_scale = 0;
        std::uint8_t mip_shift = 0, mip_width = 0;

        bool valid() const {
            return dimension_bits && dimension_bits <= 16 && dimension_bias <= 1 && extent_width &&
                extent_width <= 29 && extent_shift >= 2 * dimension_bits && extent_scale &&
                extent_shift + extent_width <= mip_shift && mip_width && mip_width <= 8 && mip_shift + mip_width <= 64;
        }
    };

    /// @brief 快照中重新解释图像及两种流描述所需的字段位置。
    struct ImageCoordinates {
        std::size_t root_size = 0, stream_stride = 0;
        std::size_t asset_key = 0, flags = 0, resident_bytes = 0, width = 0, height = 0, depth = 0, array_layers = 0;
        std::size_t internal_format = 0, variant_word = 0, mip_count = 0, stream_count = 0;
        std::size_t stream_key = 0, stream_auxiliary = 0, packed_word = 0;
        std::array<std::size_t, 3> source_slots{};
        std::uint8_t stream_count_mask = 0;
        std::uint32_t streamed_mask = 0, independent_mips_mask = 0, dimension_mask = 0;
        std::uint32_t volume_dimension = 0, cube_dimension = 0, array_dimension = 0;
        ImageStreamPacking direct, compact;
        /// @brief 紧密行布局每级 mip 的字节对齐，零表示沿用原行布局。
        std::size_t tight_mip_alignment = 0;
    };

    /// @brief FF25 图像原生读取和原始资产页共用的布局。
    struct ImageLayout {
        iw_fastfile::RecordLayout root, stream;
        std::uint8_t optional_buffer_mask = 0;
        std::uint32_t resident_stream = 0;
        ImageCoordinates coordinates;
        /// @brief 按所属构建和图像头标志匹配紧密行布局。
        std::uint32_t tight_changelist = 0, tight_mask = 0, tight_value = 0;
        std::size_t tight_mip_alignment = 0;
        /// @brief 给原始页的动态计数表达式，视图借用本布局的文本。
        std::array<std::string, 3> count_descriptions;
    };
}
