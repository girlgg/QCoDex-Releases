#pragma once
#include <qcodex/serialization/cbor.hpp>
#include <glaze/json/generic.hpp>

/// @brief 声明语言的 Glaze 原生值直接写 CBOR；数组保持数组，不编码 generic 实现字段。
template<> struct glz::to<glz::CBOR, glz::generic_sorted_u64> {
    template<auto Options>
    static void op(const glz::generic_sorted_u64 &value, auto &context, auto &buffer, auto &index) {
        std::visit([&](const auto &component) {
            glz::serialize<glz::CBOR>::op<Options>(component, context, buffer, index);
        }, value.data);
    }
};
/// @brief 直接按 CBOR 主类型读取动态声明；字节串不属于此语言值，原始二进制合同应使用所属强类型记录。
template<> struct glz::from<glz::CBOR, glz::generic_sorted_u64> {
    template<auto Options> static void op(auto &value, auto &context, auto &it, auto end) {
        using Value = glz::generic_sorted_u64;
        if (it == end) {
            context.error = glz::error_code::unexpected_end;
            return;
        }
        const auto initial = static_cast<std::uint8_t>(*it);
        switch (initial >> 5) {
        case 0:
            glz::parse<glz::CBOR>::op<Options>(value.data.template emplace<std::uint64_t>(), context, it, end);
            return;
        case 1:
            glz::parse<glz::CBOR>::op<Options>(value.data.template emplace<std::int64_t>(), context, it, end);
            return;
        case 3:
            glz::parse<glz::CBOR>::op<Options>(value.data.template emplace<std::string>(), context, it, end);
            return;
        case 4:
            glz::parse<glz::CBOR>::op<Options>(value.data.template emplace<Value::array_t>(), context, it, end);
            return;
        case 5:
            glz::parse<glz::CBOR>::op<Options>(value.data.template emplace<Value::object_t>(), context, it, end);
            return;
        case 7:
            if (initial == 0xf4 || initial == 0xf5) {
                glz::parse<glz::CBOR>::op<Options>(value.data.template emplace<bool>(), context, it, end);
                return;
            }
            if (initial == 0xf6) {
                glz::parse<glz::CBOR>::op<Options>(value.data.template emplace<std::nullptr_t>(), context, it, end);
                return;
            }
            if (initial == 0xf9 || initial == 0xfa || initial == 0xfb) {
                glz::parse<glz::CBOR>::op<Options>(value.data.template emplace<double>(), context, it, end);
                return;
            }
            break;
        default:
            break;
        }
        context.error = glz::error_code::syntax_error;
    }
};
