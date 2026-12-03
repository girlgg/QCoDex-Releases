#pragma once
#include <qcodex/localization/message.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace qcodex::material {
    /** @brief 当前实际启用路径的算法支持程度；不表示编译、上传或绘制是否成功。 */
    enum class SupportLevel {
        complete,
        partial_previewable,
        partial_blocked,
        unresolved
    };
    /** @brief 四类支持状态的稳定报告标识；未检查由 SupportAssessment::checked 单独表达。 */
    constexpr std::string_view support_level_name(SupportLevel level) {
        switch (level) {
        case SupportLevel::complete:
            return "complete";
        case SupportLevel::partial_previewable:
            return "partial_previewable";
        case SupportLevel::partial_blocked:
            return "partial_blocked";
        case SupportLevel::unresolved:
            return "unresolved";
        }
        return "unresolved";
    }
    /** @brief 材质问题的呈现级别；完整支持不产生逐项成功记录。 */
    enum class IssueSeverity {
        warning,
        error
    };
    /** @brief 已启用行为的具体缺口，阶段、代码与原因分别保留，供预览及问题报告共同消费。 */
    struct SupportIssue {
        IssueSeverity severity = IssueSeverity::error;
        std::string stage, code, behavior;
        localization::Text reason;
    };
    /**
     * @brief 提供方和材质体系共同准备的支持结论，不从 GPU 上传状态反推算法完整性。
     * @note 仅对当前请求启用的行为判定；未检查、取消和来源变化由请求状态单独表达。
     */
    struct SupportAssessment {
        /// @brief false 表示尚未检查，不纳入四类计数或报告比较的已扫描集合。
        bool checked = false;
        SupportLevel level = SupportLevel::unresolved;
        std::vector<SupportIssue> issues;
        bool previewable() const {
            return checked && (level == SupportLevel::complete || level == SupportLevel::partial_previewable);
        }
    };
}
