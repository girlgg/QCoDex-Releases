#pragma once
#include <qcodex/asset_readers/iw_fastfile/record_layout.hpp>

namespace qcodex::asset_readers::ff24::native {
    /// @brief FF24 原始文本、字符串表引用及键值行的来源布局。
    struct TextLayouts {
        iw_fastfile::RecordLayout localize, netconststrings, keyvaluepairs, string_row, key_value_row;
        std::size_t string_alignment = 0, key_value_alignment = 0;

        /// @brief 返回已接入原始页的文本根布局；其他类型返回空指针。
        const iw_fastfile::RecordLayout *root(std::uint32_t kind) const {
            switch (kind) {
            case 59:
                return &localize;
            case 75:
                return &netconststrings;
            case 122:
                return &keyvaluepairs;
            default:
                return nullptr;
            }
        }
    };
}
