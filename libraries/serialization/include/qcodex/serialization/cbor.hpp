#pragma once
#include <glaze/cbor.hpp>
#include <array>
#include <span>
#include <vector>
#include <type_traits>

namespace qcodex::serialization::cbor_detail {
    /**
     * @brief QCoDex 现存协议的数值序列按 CBOR array 写出，不自动改为 RFC 8746 tagged byte string。
     * @note 原始 byte-like 容器仍由 Glaze 的 byte string 编码处理；本入口只调整非字节数值序列。
     */
    template<auto Options> void write_numeric_array(const auto &value, auto &context, auto &buffer, auto &index) {
        if (!glz::cbor_detail::encode_arg(context, glz::cbor::major::array, value.size(), buffer, index)) {
            return;
        }
        for (const auto &item : value) {
            glz::serialize<glz::CBOR>::op<Options>(item, context, buffer, index);
            if (bool(context.error)) {
                return;
            }
            if constexpr (glz::is_output_streaming<decltype(buffer)>) {
                glz::flush_buffer(buffer, index);
            }
        }
    }
}
template<class T, class Allocator>
    requires(std::is_arithmetic_v<T> && !glz::byte_like<T> && !std::same_as<T, bool>)
struct glz::to<glz::CBOR, std::vector<T, Allocator>> {
    template<auto Options> static void op(const auto &value, auto &context, auto &buffer, auto &index) {
        qcodex::serialization::cbor_detail::write_numeric_array<Options>(value, context, buffer, index);
    }
};
template<class T, std::size_t Size>
    requires(std::is_arithmetic_v<T> && !glz::byte_like<T> && !std::same_as<T, bool>)
struct glz::to<glz::CBOR, std::array<T, Size>> {
    template<auto Options> static void op(const auto &value, auto &context, auto &buffer, auto &index) {
        qcodex::serialization::cbor_detail::write_numeric_array<Options>(value, context, buffer, index);
    }
};
template<class T, std::size_t Size>
    requires(std::is_arithmetic_v<T> && !glz::byte_like<T> && !std::same_as<std::remove_cv_t<T>, bool>)
struct glz::to<glz::CBOR, std::span<T, Size>> {
    template<auto Options> static void op(const auto &value, auto &context, auto &buffer, auto &index) {
        qcodex::serialization::cbor_detail::write_numeric_array<Options>(value, context, buffer, index);
    }
};
