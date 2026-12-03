#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace qcodex::asset_readers::iw_fastfile {
    /// @brief 原生读取单元实际消费的字段；大小和目标类型来自提供方的读取调用。
    struct ObservedField {
        enum class Kind {
            unsigned_integer,
            signed_integer,
            floating_point,
            reference,
            cstring,
            array,
            asset
        };
        Kind kind;
        std::size_t width;
        std::size_t count = 0, stride = 0;
        std::uint32_t asset_kind = 0;
        std::uint32_t reader = 0;
        std::optional<std::size_t> count_offset;
        std::size_t count_width = 0;
        std::size_t alignment = 0;
        std::string_view name;
        std::string_view count_expression;
        std::string_view branch;
    };
}
