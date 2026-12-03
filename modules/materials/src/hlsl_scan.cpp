#include <qcodex/localization/message.hpp>
#include "internal.hpp"
#include <algorithm>
#include <cctype>
#include <format>

namespace qcodex::materials::detail {
    namespace {
        struct Token {
            std::string text;
            std::uint32_t line;
        };
        bool identifier(char c) {
            return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
        }
    }
    void check_hlsl_source(std::string_view source,
        std::string_view origin,
        const std::vector<std::string> &reserved,
        std::string_view name_space) {
        std::vector<Token> declaration;
        std::uint32_t line = 1;
        int braces = 0, attributes = 0;
        const auto error = [&](std::uint32_t at, std::string_view message) {
            diagnostics::fatal(std::format("{}:{}: {}", origin, at, message));
        };
        const auto check = [&] {
            if (declaration.empty()) {
                return;
            }
            std::string name;
            const auto at = declaration.front().line;
            const auto find = [&](std::string_view value) {
                return std::ranges::find(declaration, value, &Token::text);
            };
            if (declaration.front().text == "struct") {
                if (declaration.size() > 1) {
                    name = declaration[1].text;
                }
            } else if (declaration.front().text == "typedef") {
                name = declaration.back().text;
            } else {
                const auto paren = find("("), equal = find("=");
                if (paren != declaration.end() && paren < equal) {
                    if (paren != declaration.begin()) {
                        name = (paren - 1)->text;
                    }
                } else {
                    if (find("const") == declaration.end()) {
                        error(at, "material global values must be const; resources are engine owned");
                    }
                    auto end = (std::min)(equal, find("["));
                    if (end == declaration.end()) {
                        end = declaration.end();
                    }
                    if (end != declaration.begin()) {
                        name = (end - 1)->text;
                    }
                }
            }
            if (name.empty()) {
                error(at, "unsupported material declaration");
            }
            std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) {
                return static_cast<char>(std::tolower(c));
            });
            if (!name_space.empty() && !name.starts_with(name_space)) {
                error(at, "library declaration outside its namespace");
            }
            for (const auto &prefix : reserved) {
                if (name.starts_with(prefix)) {
                    error(at, std::format("reserved declaration prefix {0}", prefix));
                }
            }
        };
        for (std::size_t i = 0; i < source.size();) {
            if (source[i] == '\n') {
                ++line;
                ++i;
                continue;
            }
            if (source.substr(i, 2) == "//") {
                while (i < source.size() && source[i] != '\n') {
                    ++i;
                }
                continue;
            }
            if (source.substr(i, 2) == "/*") {
                i += 2;
                while (i < source.size() && source.substr(i, 2) != "*/") {
                    if (source[i] == '\n') {
                        ++line;
                    }
                    ++i;
                }
                i = (std::min)(i + 2, source.size());
                continue;
            }
            if (source[i] == '#') {
                error(line, "material preprocessor directives are engine owned");
            }
            const auto begin = i;
            const char c = source[i++];
            if (std::isspace(static_cast<unsigned char>(c))) {
                continue;
            }
            if (identifier(c)) {
                while (i < source.size() && identifier(source[i])) {
                    ++i;
                }
            }
            const std::string word(source.substr(begin, i - begin));
            if (word == "register" || word == "groupshared" || word == "cbuffer" || word == "tbuffer" ||
                (attributes &&
                    (word == "binding" || word == "push_constant" || word == "shader_record_nv" ||
                        word == "shader_record_ext"))) {
                error(line, "resource and storage declarations are engine owned");
            }
            if (c == '{') {
                if (!braces) {
                    check();
                    declaration.clear();
                }
                ++braces;
                continue;
            }
            if (c == '}') {
                --braces;
                if (!braces) {
                    declaration.clear();
                }
                continue;
            }
            if (braces) {
                continue;
            }
            if (c == '[' && i < source.size() && source[i] == '[') {
                ++attributes;
                ++i;
                continue;
            }
            if (c == ']' && i < source.size() && source[i] == ']') {
                --attributes;
                ++i;
                continue;
            }
            if (attributes) {
                continue;
            }
            if (c == ';') {
                check();
                declaration.clear();
                continue;
            }
            declaration.push_back({word, line});
        }
    }
}
