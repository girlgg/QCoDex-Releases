#include <qcodex/toml/document.hpp>
#include <glaze/toml.hpp>
#include <glaze/json/generic.hpp>
#include <map>
namespace qcodex::toml {
    bool parse_declaration(std::string_view text,
        std::string_view origin,
        glz::generic_sorted_u64 &output,
        diagnostics::Failure &failure) {
        using Value = glz::generic_sorted_u64;
        enum class Definition {
            implicit_table,
            explicit_table,
            dotted_table,
            table_array,
            assigned
        };
        std::map<std::string, Definition, std::less<>> definitions;
        Value candidate = Value::object_t{};
        auto *section = &candidate;
        std::string section_id;
        auto it = text.data();
        const auto end = it + text.size();
        glz::context context;
        constexpr glz::opts options{.format = glz::TOML, .null_terminated = false};
        const auto defect = [&] {
            context.error = glz::error_code::syntax_error;
        };
        // 路径包含实际表数组元素序号，身份不依赖可移动 vector 元素地址。
        const auto descend =
            [&](Value *node, std::string &identity, std::span<const std::string> path, bool dotted) -> Value * {
            if (path.size() > 256) {
                defect();
                return nullptr;
            }
            for (const auto &key : path) {
                if (!node->is_object()) {
                    defect();
                    return nullptr;
                }
                identity += "/" + std::to_string(key.size()) + ":" + key;
                auto [definition, inserted] =
                    definitions.try_emplace(identity, dotted ? Definition::dotted_table : Definition::implicit_table);
                if (inserted) {
                    (*node)[key] = Value::object_t{};
                }
                node = &node->at(key);
                if (definition->second == Definition::assigned) {
                    defect();
                    return nullptr;
                }
                if (definition->second == Definition::table_array) {
                    auto &rows = node->get_array();
                    if (rows.empty()) {
                        defect();
                        return nullptr;
                    }
                    identity += "[" + std::to_string(rows.size() - 1) + "]";
                    node = &rows.back();
                }
            }
            return node;
        };
        const auto line_end = [&] {
            glz::skip_ws_and_comments(it, end);
            if (it != end && *it != '\n' && *it != '\r') {
                defect();
                return false;
            }
            return true;
        };
        while (it != end && !bool(context.error)) {
            glz::skip_ws_newlines_and_comments(it, end);
            if (it == end) {
                break;
            }
            std::vector<std::string> path;
            if (*it == '[') {
                ++it;
                const bool append = it != end && *it == '[';
                if (append) {
                    ++it;
                }
                if (!glz::parse_toml_key(path, context, it, end)) {
                    break;
                }
                if (it == end || *it != ']') {
                    defect();
                    break;
                }
                ++it;
                if (append) {
                    if (it == end || *it != ']') {
                        defect();
                        break;
                    }
                    ++it;
                }
                if (!line_end()) {
                    break;
                }
                std::string identity;
                auto *parent = descend(&candidate, identity, std::span(path).first(path.size() - 1), false);
                if (!parent || !parent->is_object()) {
                    defect();
                    break;
                }
                const auto &key = path.back();
                identity += "/" + std::to_string(key.size()) + ":" + key;
                const auto found = definitions.find(identity);
                if (append) {
                    if (found != definitions.end() && found->second != Definition::table_array) {
                        defect();
                        break;
                    }
                    if (found == definitions.end()) {
                        (*parent)[key] = Value::array_t{};
                        definitions[identity] = Definition::table_array;
                    }
                    auto &rows = parent->at(key).get_array();
                    rows.emplace_back(Value::object_t{});
                    section = &rows.back();
                    section_id = identity + "[" + std::to_string(rows.size() - 1) + "]";
                } else {
                    if (found != definitions.end() && found->second != Definition::implicit_table) {
                        defect();
                        break;
                    }
                    if (found == definitions.end()) {
                        (*parent)[key] = Value::object_t{};
                    }
                    definitions[identity] = Definition::explicit_table;
                    section = &parent->at(key);
                    section_id = std::move(identity);
                }
            } else {
                if (!glz::parse_toml_key(path, context, it, end)) {
                    break;
                }
                if (it == end || *it != '=') {
                    defect();
                    break;
                }
                ++it;
                glz::skip_ws_and_comments(it, end);
                std::string identity = section_id;
                auto *parent = descend(section, identity, std::span(path).first(path.size() - 1), true);
                if (!parent || !parent->is_object()) {
                    defect();
                    break;
                }
                const auto &key = path.back();
                identity += "/" + std::to_string(key.size()) + ":" + key;
                if (definitions.contains(identity) || parent->contains(key)) {
                    defect();
                    break;
                }
                Value value;
                glz::from<glz::TOML, Value>::op<glz::toml::is_internal_on<options>()>(value, context, it, end);
                if (bool(context.error) || !line_end()) {
                    break;
                }
                (*parent)[key] = std::move(value);
                definitions[identity] = Definition::assigned;
            }
        }
        if (bool(context.error)) {
            const glz::error_ctx error{static_cast<std::size_t>(it - text.data()), context.error};
            failure = {"invalid_toml", std::string(origin) + ": " + glz::format_error(error, text)};
            return false;
        }
        output = std::move(candidate);
        return true;
    }
}
