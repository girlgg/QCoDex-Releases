#pragma once
#include <glaze/json/generic_fwd.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <string>
#include <string_view>
#include <map>
#include <vector>

namespace qcodex::toml {
    /**
     * @brief 从声明构造的 Glaze 声明值结构校验器，拥有 schema 解释而非业务读取流程。
     * @note schema 是配置数据，类型句柄不能用界面文字替代。
     */
    class Schema final {
    public:
        class Type {
            friend class Schema;
            const Schema *owner;
            std::string name;
            Type(const Schema *owner, std::string name) : owner(owner), name(std::move(name)) {}
        };
        /// @brief 直接读取结构声明 TOML；声明缺陷属于产品编程错误，类型句柄借用本实例。
        Schema(std::string_view declaration, std::string_view origin);
        Type type(std::string_view name) const;

        bool validate(
            const glz::generic_sorted_u64 &, const Type &, std::string_view origin, diagnostics::Failure &) const;

    private:
        /// @brief 已核验结构节点；字段引用和 required 已在构造时检查。
        struct Node {
            bool array = false, additional_fields = false;
            std::string items;
            std::map<std::string, std::string, std::less<>> fields;
            std::vector<std::string> required;
        };
        std::map<std::string, Node, std::less<>> nodes;
        bool validate_value(const glz::generic_sorted_u64 &,
            std::string_view type,
            const std::string &path,
            diagnostics::Failure &operation_failure) const;
    };
} // namespace qcodex::toml
