#pragma once
#include <qcodex/asset_readers/iw_fastfile/record_layout.hpp>
#include <array>

namespace qcodex::asset_readers::ff24::native {
    inline constexpr std::string_view image_children[] = {"palette", "stream_table", "resident_data"};

    /// @brief 只读图像快照重新解释原始字节时使用的字段坐标与位宽。
    struct ImageCoordinates {
        std::size_t root_size = 0, stream_stride = 0;
        std::size_t asset_key = 0, flags = 0, resident_bytes = 0, width = 0, height = 0, depth = 0, array_layers = 0;
        std::size_t internal_format = 0, mip_count = 0, stream_count = 0, stream_key = 0, packed_extent = 0;
        std::array<std::size_t, 3> source_slots{};
        std::uint32_t streamed_mask = 0, independent_mips_mask = 0, dimension_mask = 0;
        std::uint32_t volume_dimension = 0, array_dimension = 0;
        std::array<std::uint8_t, 5> stream_bits{};

        bool operator==(const ImageCoordinates &) const = default;
    };

    /// @brief 读取早期已序列化图像证据时使用的字段坐标。
    const ImageCoordinates &legacy_image_coordinates();

    /// @brief 原生图像遍历、原始字段视图及解码的来源布局。
    struct ImageLayout {
        iw_fastfile::RecordLayout root, stream;
        std::uint32_t palette_mask = 0, resident_stream = 0;
        std::size_t resident_alignment = 0, stream_table_alignment = 0;
        ImageCoordinates coordinates;
    };
}
