#pragma once
#include <qcodex/localization/message.hpp>
#include <glaze/json/generic_fwd.hpp>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace qcodex::exporting {
    /// @brief 工厂运行时 schema 定义的配置值，保留完整有符号 / 无符号整数及显式 null。
    using SettingsValue = glz::generic_sorted_u64;
    /**
     * @brief 导出器参数 schema 支持的字段值种类。
     */
    enum class FieldType {
        boolean,
        integer,
        real,
        choice,
        asset_reference,
        object
    };
    /**
     * @brief 选择项的稳定值与显示标签。
     */
    struct Choice {
        std::string value;
        localization::Text label;
    };
    /**
     * @brief 按另一个字段的明确值控制表单可见性。
     */
    struct Visibility {
        std::string field;
        SettingsValue equals;
    };
    /**
     * @brief 导出器拥有的具名参数、范围、默认值和可见性约束。
     */
    struct Field {
        std::string key;
        localization::Text label, group, description;
        FieldType type = FieldType::boolean;
        SettingsValue default_value;
        double minimum = 0, maximum = 0;
        std::vector<Choice> choices;
        bool optional = false;
        std::optional<Visibility> visible_when;
        std::string asset_contract;
    };
    /**
     * @brief 导出器参数页的稳定 page_id、版本及字段声明。
     */
    struct SettingsSchema {
        std::uint32_t version = 1;
        std::string page_id;
        std::vector<Field> fields;
    };
}
