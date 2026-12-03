#pragma once
#include <qcodex/localization/message.hpp>
#include <optional>
#include <string>
#include <vector>

namespace qcodex::asset {
    /**
     * @brief 已接线、仅原始数据或未支持的领域能力类别。
     * @note 能力声明由提供方拥有；登记本身不证明某条目已具备全部输入或能够绘制 / 导出。
     */
    enum class DomainClass {
        wired,
        raw_only,
        unsupported
    };
    /**
     * @brief 分别声明预览、数据导出及引用读取的支持层级。
     */
    struct DomainCapability {
        DomainClass preview = DomainClass::unsupported;
        DomainClass export_data = DomainClass::unsupported;
        DomainClass references = DomainClass::unsupported;
    };
    /**
     * @brief 提供方拥有的领域 / 类型绑定、能力合同和不支持原因。
     */
    struct DomainDeclaration {
        std::string id;
        std::vector<std::string> type_ids;
        DomainCapability capability;
        std::string contract;
        std::optional<localization::Text> reason;
    };
}
