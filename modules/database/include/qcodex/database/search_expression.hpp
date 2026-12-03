#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <string>
#include <string_view>
#include <vector>
#include <optional>
#include <cstdint>
namespace qcodex::database {
    /** @brief 简单布尔搜索的后序谓词；叶子按字面包含匹配，组合优先级由解析器固定。 */
    struct SearchNode {
        enum class Kind {
            term,
            conjunction,
            disjunction,
            negation
        };
        Kind kind = Kind::term;
        std::string text;
        std::size_t left = 0, right = 0;
        /// @brief 引号叶子保持字面值；其余叶子可由目录规范化为原始键或稳定身份。
        bool quoted = false, impossible = false;
        std::optional<std::string> native_hash;
        std::optional<std::uint64_t> name_key;
        std::optional<std::vector<std::uint8_t>> identity;
        std::vector<std::string> type_ids;
    };
    /** @brief 解析 | / !、括号、双引号及空格隐式与；失败位置为从 1 起的 UTF-8 字节位置。 */
    bool parse_search(std::string_view, std::vector<SearchNode> &, diagnostics::Failure &);
}
