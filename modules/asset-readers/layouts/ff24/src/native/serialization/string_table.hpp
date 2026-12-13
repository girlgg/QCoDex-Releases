#pragma once

#include <qcodex/asset_readers/iw_fastfile/record_layout.hpp>
#include <array>

namespace qcodex::asset_readers::ff24::native::serialization::string_table {
    enum class Encoding {
        unknown,
        cstring,
        i64,
        f32,
        boolean,
        symbol
    };

    struct Value {
        std::size_t stride = 8;
        Encoding encoding = Encoding::unknown;
    };

    inline constexpr std::array<std::string_view, 2> root_children{"columns", "auxiliary"};
    inline constexpr std::array<std::string_view, 4> column_children{"indices_0", "indices_1", "indices_2", "values"};

    /// @brief 字符串表、列及标签分支的盘面布局；读取器与有界数据表投影共享。
    struct Layout {
        iw_fastfile::RecordLayout root, column;
        std::size_t column_alignment = 0, auxiliary_stride = 0, auxiliary_alignment = 0;
        std::size_t index_stride = 0, index_alignment = 0;
        std::string display_indices;
        std::array<Value, 256> values{};
    };
}
