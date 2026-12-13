#pragma once

#include <qcodex/asset_readers/iw_fastfile/record_layout.hpp>
#include <array>

namespace qcodex::asset_readers::ff24::native {
    inline constexpr std::string_view material_children[] = {
        "technique", "image_bindings", "images", "constant_indices", "values"};
    enum class MaterialChild {
        technique,
        image_bindings,
        images,
        constant_indices,
        values
    };

    /// @brief 同一次物理读取中用于材质程序准备的已核验头大小和描述符位置。
    struct MaterialCoordinates {
        std::size_t root_size = 0, descriptor_index = 0;
        /// @brief 图像绑定、图像、常量索引、常量值计数的位置。
        std::array<std::size_t, 4> counts{};

        bool operator==(const MaterialCoordinates &) const = default;
    };

    /// @brief FF24 材质根、槽数组及局部记录的来源布局。
    struct MaterialLayout {
        iw_fastfile::RecordLayout root, image_binding, image, constant_index, value;
        std::uint32_t decal_selector = 0;
        std::array<std::size_t, 4> alignments{};
        MaterialCoordinates coordinates;
    };
}
