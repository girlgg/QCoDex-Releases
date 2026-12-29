#pragma once

#include <qcodex/asset/data.hpp>
#include <deque>
#include <string_view>

namespace qcodex::asset {
    struct ScriptField;

    /// @brief 指向本图 nodes 中的对象，引用不拥有目标。
    struct ScriptReference {
        std::size_t index;
    };

    /// @brief 保留有序字段和数组，不为每个脚本标量附带通用预览的布局和导航信息。
    struct ScriptValue {
        using Object = std::vector<ScriptField>;
        using Array = std::vector<ScriptValue>;
        std::variant<std::monostate,
            bool,
            std::int64_t,
            std::uint64_t,
            double,
            std::string,
            DataSymbol,
            Object,
            Array,
            ScriptReference>
            value;
    };

    /// @brief 字段名借用静态格式常量，原生属性键作为独立值保存。
    struct ScriptField {
        std::string_view name;
        ScriptValue data;
    };

    /// @brief 节点按首次访问编号，根为 0。构造期间追加节点保持已借用的子对象地址有效。
    struct ScriptGraph {
        std::deque<ScriptValue> nodes;
        std::size_t edges = 0, shared = 0, cycles = 0, depth = 0, elements = 0, bytes = 0;
    };
}
