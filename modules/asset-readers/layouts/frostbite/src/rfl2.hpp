#pragma once

#include "content.hpp"
#include <array>

namespace qcodex::asset_readers::frostbite {
    /// @brief RFL2 在同一组共享声明中的字段。class_ref 是该组的原始类型表索引。
    struct Rfl2Field {
        std::uint32_t name_hash, offset;
        std::uint16_t flags, class_ref;

        unsigned kind() const {
            return (flags >> 5) & 31;
        }

        unsigned category() const {
            return (flags >> 1) & 15;
        }
    };

    /// @brief 盘面类型 GUID 和签名使用原字节顺序。size 与 alignment 的单位为字节。
    struct Rfl2Type {
        std::array<std::uint8_t, 20> identity;
        std::uint32_t name_hash, first_field;
        std::uint16_t field_count, flags, size, alignment;
    };

    /// @brief 当前安装单一 MP 或 SP 来源提供的不可变 RFL2 数据。
    struct Rfl2Schema {
        std::vector<Rfl2Type> types;
        std::vector<Rfl2Field> fields;
        std::unordered_multimap<std::string, std::size_t> by_identity;
        std::string sha256;
    };

    /// @brief 从原安装的 MP/SP 文件读取已验证的 RFL2，文件由本次读取的来源租约持有。
    bool read_rfl2_schemas(ContentRead &, std::array<Rfl2Schema, 2> &, diagnostics::Failure &);
}
