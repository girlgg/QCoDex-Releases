#pragma once
#include <qcodex/localization/message.hpp>
#include <qcodex/preview/factory.hpp>
#include <qcodex/source/context.hpp>
#include <optional>

namespace qcodex::preview {
    /**
     * @brief 提供方声明的完整格式 / 类型与预览输入合同绑定。
     */
    struct Binding {
        source::FormatIdentity identity;
        std::string id, name;
        std::vector<std::string> type_ids;
        std::vector<PreviewContract> contracts;
        std::string default_previewer;
        std::vector<std::string> previewers;
    };
    /**
     * @brief 预览器能力描述及其参数 schema。
     */
    struct PreviewerInfo {
        PreviewerDescriptor descriptor;
        SettingsSchema settings;
    };
    /**
     * @brief 分别保存绑定、可用预览器和未支持真实原因的检查结果。
     */
    struct Support {
        std::optional<Binding> binding;
        std::vector<PreviewerInfo> previewers;
        localization::Text reason;
    };
}
