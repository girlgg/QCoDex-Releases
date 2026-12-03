#pragma once
#include <glaze/json.hpp>
#include <charconv>
#include <string_view>
#include <type_traits>
#include <optional>

namespace qcodex::serialization {
    /// @brief 读取完整 JSON 并验证跳过的扩展；允许未知键，所有已声明必需字段须存在。
    /// @note 可空性和例外必需字段由所属结构的 meta 声明，不由通用辅助推断。
    struct JsonReadOptions : glz::opts {
        bool validate_trailing_whitespace = true;
        bool validate_skipped = true;
        bool error_on_missing_array_elements = true;
        constexpr JsonReadOptions() {
            null_terminated = false;
            error_on_unknown_keys = false;
            error_on_missing_keys = true;
            skip_null_members = false;
        }
    };
    /// @brief 紧凑 JSON 输出，完整转义控制字符并保留显式 null 成员。
    struct JsonWriteOptions : glz::opts {
        bool escape_control_characters = true;
        constexpr JsonWriteOptions() {
            skip_null_members = false;
        }
    };

    /// @brief 直接按整数词法解码原始 JSON token，拒绝小数、指数、字符串和溢出。
    /// @param[out] value 仅在返回 true 时可使用；失败详情写入当前 Glaze context。
    template<class T> bool read_integer(glz::raw_json_view raw, T &value, glz::context &context) {
        auto text = raw.str;
        // Glaze 的负数 raw token 可包含尾部 JSON 空白；只移除合法分隔空白，不宽松解析数值。
        const auto first = text.find_first_not_of(" \t\r\n");
        if (first == std::string_view::npos) {
            context.error = glz::error_code::parse_number_failure;
            return false;
        }
        text = text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
        // JSON 的 -0 是范围内的整数零，沿用旧读取器向无符号字段解码的行为。
        if constexpr (std::is_unsigned_v<T>) {
            if (text == "-0") {
                value = 0;
                return true;
            }
        }
        T candidate{};
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), candidate);
        if (error != std::errc{} || end != text.data() + text.size()) {
            context.error = glz::error_code::parse_number_failure;
            return false;
        }
        value = candidate;
        return true;
    }
    /// @brief 让已知结构的整数成员沿用严格 JSON token 检查，写出仍使用成员原类型。
    template<auto Member> struct IntegerField;
    template<class C, class T, T C::*Member> struct IntegerField<Member> {
        static constexpr auto read = [](C &document, glz::raw_json_view raw, glz::context &context) {
            read_integer(raw, document.*Member, context);
        };
        static constexpr auto value = glz::custom<read, Member>;
    };
    /// @brief 严格读取可空整数成员；显式 null 清空值，整数成功后才发布。
    template<class C, class I, std::optional<I> C::*Member> struct IntegerField<Member> {
        static constexpr auto read = [](C &document, glz::raw_json_view raw, glz::context &context) {
            auto text = raw.str;
            const auto begin = text.find_first_not_of(" \t\r\n");
            if (begin != text.npos && text.substr(begin, text.find_last_not_of(" \t\r\n") - begin + 1) == "null") {
                (document.*Member).reset();
                return;
            }
            I integer{};
            if (read_integer(raw, integer, context)) {
                document.*Member = integer;
            }
        };
        static constexpr auto value = glz::custom<read, Member>;
    };

}
