#pragma once
#include <qcodex/materials/programs.hpp>
#include <qcodex/serialization/values.hpp>
#include <qcodex/diagnostics/crash.hpp>
#include <qcodex/localization/message.hpp>
#include <glaze/json/generic.hpp>
#include <cmath>
#include <limits>
#include <type_traits>
namespace qcodex::materials::declarations {
    /// @brief 声明中缺省表数组为空；已给出节点使用 Glaze 原生数组类型检查。
    template<class Node>
        requires std::same_as<std::remove_cvref_t<Node>, Declaration>
    inline const Declaration::array_t &items(const Node &node, std::string_view key) {
        static const Declaration::array_t empty;
        return node.contains(key) ? node.at(key).get_array() : empty;
    }
    /// @brief 声明语言中的必需字段；只有成功时输出借用本节点的子值。
    template<class Node>
        requires std::same_as<std::remove_cvref_t<Node>, Declaration>
    inline bool field(
        const Node &node, std::string_view key, const Declaration *&output, diagnostics::Failure &failure) {
        if (node.is_object() && node.contains(key)) {
            output = &node.at(key);
            return true;
        }
        failure = {"material_config_invalid", "Missing material declaration field: " + std::string(key)};
        return false;
    }
    template<class Node>
        requires std::same_as<std::remove_cvref_t<Node>, Declaration>
    inline bool field(const Node &node, std::size_t index, const Declaration *&output, diagnostics::Failure &failure) {
        if (node.is_array() && index < node.size()) {
            output = &node.get_array().at(index);
            return true;
        }
        failure = {"material_config_invalid", "Missing material declaration component"};
        return false;
    }
    /// @brief 核验声明中的原始标量或数值组件，失败不发布转换后的部分值。
    template<class T, class Node>
        requires std::same_as<std::remove_cvref_t<Node>, Declaration>
    bool scalar(const Node &value, T &output, diagnostics::Failure &failure) {
        if constexpr (std::same_as<T, Declaration>) {
            output = value;
            return true;
        } else if constexpr (std::same_as<T, std::string>) {
            if (value.is_string()) {
                output = value.get_string();
                return true;
            }
        } else if constexpr (std::same_as<T, bool>) {
            if (value.is_boolean()) {
                output = value.template get<bool>();
                return true;
            }
        } else if constexpr (std::integral<T>) {
            if (serialization::read_integer_value(value, output)) {
                return true;
            }
        } else if constexpr (std::floating_point<T>) {
            if (value.is_number()) {
                const auto number = value.template as<T>();
                if (std::isfinite(number)) {
                    output = number;
                    return true;
                }
            }
        } else if constexpr (requires { typename T::value_type; }) {
            if (value.is_array()) {
                T candidate{};
                if constexpr (requires { candidate.resize(value.size()); }) {
                    candidate.resize(value.size());
                }
                if (candidate.size() == value.size()) {
                    for (std::size_t index = 0; index < candidate.size(); ++index) {
                        if (!scalar(value.get_array().at(index), candidate[index], failure)) {
                            return false;
                        }
                    }
                    output = std::move(candidate);
                    return true;
                }
            }
        }
        failure = {"material_config_invalid", "Invalid material declaration scalar or component range"};
        return false;
    }
    template<class T, class Node>
        requires std::same_as<std::remove_cvref_t<Node>, Declaration>
    bool optional(const Node &node, std::string_view key, T fallback, T &output, diagnostics::Failure &failure) {
        if (node.is_object() && !node.contains(key)) {
            if constexpr (std::integral<T> || std::floating_point<T>) {
                output = fallback;
            } else {
                output = std::move(fallback);
            }
            return true;
        }
        const Declaration *value;
        return field(node, key, value, failure) && scalar(*value, output, failure);
    }
    template<class T, class Node>
        requires std::same_as<std::remove_cvref_t<Node>, Declaration>
    bool named(const Node &node, std::string_view key, T &output, diagnostics::Failure &failure) {
        const Declaration *value;
        return field(node, key, value, failure) && scalar(*value, output, failure);
    }
    /// @brief 已验证内置声明的组件转换；内置声明缺陷属于产品编程错误。
    template<class T, class Node>
        requires std::same_as<std::remove_cvref_t<Node>, Declaration>
    T builtin(const Node &value) {
        T output{};
        diagnostics::Failure failure;
        if (!scalar(value, output, failure)) {
            diagnostics::fatal(localization::render(failure.message));
        }
        return output;
    }
    template<class T, class Node>
        requires std::same_as<std::remove_cvref_t<Node>, Declaration>
    T builtin_optional(const Node &node, std::string_view key, T fallback) {
        T output{};
        diagnostics::Failure failure;
        if (!optional(node, key, std::move(fallback), output, failure)) {
            diagnostics::fatal(localization::render(failure.message));
        }
        return output;
    }
}
