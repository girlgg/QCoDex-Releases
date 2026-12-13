#pragma once

#include <array>
#include <qcodex/asset_readers/iw_fastfile/record_layout.hpp>

namespace qcodex::asset_readers::ff24::native::physics_library {
    inline constexpr std::string_view selector_fields[] = {
        "body_quality", "material", "motion_properties", "reflection_type"};
    inline constexpr std::string_view audit_selector_fields[] = {
        "material", "body_quality", "motion_properties", "reflection_type"};

    /// @brief 一种库列表在 TAG0 源 TYPE 中的成员名称。
    struct ListLayout {
        std::string root, values, names, crc32s, entry_type;
    };

    /// @brief 一份 FF24 物理库的根、TAG0 引用和同存选择字节的判定顺序。
    struct Layout {
        iw_fastfile::RecordLayout root;
        std::array<std::size_t, 4> selector_order{};
        std::size_t payload_alignment = 0;
        std::array<ListLayout, 3> lists;
    };
}
