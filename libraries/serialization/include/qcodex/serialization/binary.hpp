#pragma once
#include <qcodex/serialization/cbor.hpp>
#include <cstdint>
#include <vector>
namespace qcodex::serialization {
    /// @brief 拥有原始二进制字节，CBOR 只接受 major type 2，不把数值数组视为同一协议类型。
    struct Binary {
        std::vector<std::uint8_t> bytes;
    };
}
template<> struct glz::from<glz::CBOR, qcodex::serialization::Binary> {
    template<auto Options> static void op(auto &value, auto &context, auto &it, auto end) {
        if (it == end) {
            context.error = glz::error_code::unexpected_end;
            return;
        }
        if ((static_cast<std::uint8_t>(*it) >> 5) != 2) {
            context.error = glz::error_code::syntax_error;
            return;
        }
        glz::parse<glz::CBOR>::op<Options>(value.bytes, context, it, end);
    }
};
template<> struct glz::to<glz::CBOR, qcodex::serialization::Binary> {
    template<auto Options> static void op(const auto &value, auto &context, auto &buffer, auto &index) {
        glz::serialize<glz::CBOR>::op<Options>(value.bytes, context, buffer, index);
    }
};
