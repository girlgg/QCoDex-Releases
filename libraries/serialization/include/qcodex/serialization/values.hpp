#pragma once
#include <glaze/json/generic_fwd.hpp>
#include <cmath>
#include <concepts>
#include <utility>

namespace qcodex::serialization {
    /// @brief 读取动态值中范围内的真正整数；拒绝浮点、布尔及溢出，成功才发布。
    template<class T, template<class> class Map>
        requires(std::integral<T> && !std::same_as<T, bool>)
    bool read_integer_value(const glz::generic_json<glz::num_mode::u64, Map> &value, T &output) {
        if (value.is_uint64() && std::in_range<T>(value.template get<std::uint64_t>())) {
            output = static_cast<T>(value.template get<std::uint64_t>());
            return true;
        }
        if (value.is_int64() && std::in_range<T>(value.template get<std::int64_t>())) {
            output = static_cast<T>(value.template get<std::int64_t>());
            return true;
        }
        return false;
    }
    namespace detail {
        template<class Integer> bool equals_integer(double number, Integer integer) {
            if (!std::isfinite(number) || std::trunc(number) != number) {
                return false;
            }
            if constexpr (std::is_unsigned_v<Integer>) {
                if (number < 0 || number >= 0x1p64) {
                    return false;
                }
            } else {
                if (number < -0x1p63 || number >= 0x1p63) {
                    return false;
                }
            }
            return static_cast<Integer>(number) == integer;
        }
    }
    /// @brief 比较动态参数值；跨符号整数及整数/浮点比较不损失 64 位身份。
    template<glz::num_mode Mode, template<class> class Map>
    bool equal_values(const glz::generic_json<Mode, Map> &left, const glz::generic_json<Mode, Map> &right) {
        using Value = glz::generic_json<Mode, Map>;
        return std::visit([&](const auto &a, const auto &b) -> bool {
            using A = std::decay_t<decltype(a)>;
            using B = std::decay_t<decltype(b)>;
            constexpr bool ai = std::integral<A> && !std::same_as<A, bool>;
            constexpr bool bi = std::integral<B> && !std::same_as<B, bool>;
            if constexpr (ai && bi) {
                return std::cmp_equal(a, b);
            } else if constexpr (ai && std::same_as<B, double>) {
                return detail::equals_integer(b, a);
            } else if constexpr (std::same_as<A, double> && bi) {
                return detail::equals_integer(a, b);
            } else if constexpr (!std::same_as<A, B>) {
                return false;
            } else if constexpr (std::same_as<A, typename Value::array_t>) {
                if (a.size() != b.size()) {
                    return false;
                }
                for (std::size_t i = 0; i < a.size(); ++i) {
                    if (!equal_values(a[i], b[i])) {
                        return false;
                    }
                }
                return true;
            } else if constexpr (std::same_as<A, typename Value::object_t>) {
                if (a.size() != b.size()) {
                    return false;
                }
                for (const auto &[key, value] : a) {
                    const auto found = b.find(key);
                    if (found == b.end() || !equal_values(value, found->second)) {
                        return false;
                    }
                }
                return true;
            } else {
                return a == b;
            }
        }, left.data, right.data);
    }
}
