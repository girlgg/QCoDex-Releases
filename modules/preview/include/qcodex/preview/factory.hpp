#pragma once
#include <qcodex/localization/message.hpp>
#include <glaze/json/generic_fwd.hpp>
#include <qcodex/serialization/values.hpp>
#include <cstdint>
#include <string>
#include <vector>

namespace qcodex::preview {
    /**
     * @brief 预览输入或视图的稳定合同标识与版本，在装配时核对兼容性。
     */
    struct PreviewContract {
        std::string id;
        std::uint32_t version = 1;
        bool operator==(const PreviewContract &) const = default;
    };
    /**
     * @brief 预览器能力描述，分别声明输入合同、视图合同及展示入口。
     */
    struct PreviewerDescriptor {
        std::string id;
        std::uint32_t version = 1;
        localization::Text name, description;
        PreviewContract input_contract, view_contract;
        std::string view_id;
    };
    /**
     * @brief 预览工厂拥有的版本化参数值，不保存视口运行时显示状态。
     */
    struct Configuration {
        std::uint32_t schema_version = 1;
        /// @brief 按工厂运行时 schema 命名的参数；完整保留整数和未通过校验的输入类别。
        glz::generic_sorted_u64 values = glz::generic_sorted_u64::object_t{};
        bool operator==(const Configuration &other) const {
            return schema_version == other.schema_version && serialization::equal_values(values, other.values);
        }
    };
    /**
     * @brief 当前预览参数表单支持的值类型。
     */
    enum class ParameterType {
        boolean,
        integer,
        string,
        array
    };
    /**
     * @brief 一个具名参数的类型、分组、范围、默认值及可选性。
     */
    struct ParameterField {
        std::string key;
        localization::Text label, group;
        ParameterType type = ParameterType::integer;
        std::int64_t minimum = 0, maximum = 0;
        glz::generic_sorted_u64 default_value;
        bool optional = false;
        /// @brief 由当前资产声明的选择；随预览请求保存，桌面工厂配置使用默认值。
        bool source_local = false;
    };
    /**
     * @brief 预览工厂参数表单的版本与字段声明。
     */
    struct SettingsSchema {
        std::uint32_t version = 1;
        std::vector<ParameterField> fields;
    };
    using WindowSettingsSchema = SettingsSchema;
}
