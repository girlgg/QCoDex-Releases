#pragma once
#include <qcodex/localization/message.hpp>
#include <string>
#include <vector>
namespace qcodex::source {
    /**
     * @brief 提供方、格式家族及版本的稳定组合，由资源字节识别得到。
     */
    struct FormatIdentity {
        std::string provider_id, family_id, format_version;
        bool operator==(const FormatIdentity &) const = default;
    };
    /**
     * @brief 格式能力及 adapter 修订声明，用于装配和来源核验。
     */
    struct FormatDescriptor {
        FormatIdentity identity;
        std::vector<std::string> capabilities;
        std::string adapter_revision;
        /// @brief 安装显示代表的选择优先级；较小值优先，不改变成员自身身份。
        int installation_priority = 0;
        /// @brief 在同一 asset_root 完整覆盖的格式；仅提供方明确声明的组合可被省略。
        std::vector<FormatIdentity> covered_formats;
    };
    /**
     * @brief 提供方当前处于待准备还是可用状态，不代表某次资产读取成功。
     */
    enum class ProviderStatus {
        pending,
        ready
    };
    /**
     * @brief 提供方的显示信息、就绪说明及支持格式集合。
     */
    struct ProviderDescriptor {
        std::string id;
        localization::Text display_name;
        ProviderStatus status = ProviderStatus::pending;
        localization::Text status_detail;
        std::vector<FormatDescriptor> formats;
    };
}
