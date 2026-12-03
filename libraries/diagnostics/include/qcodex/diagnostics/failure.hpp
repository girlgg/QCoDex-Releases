#pragma once
#include <string>
#include <qcodex/localization/message.hpp>
#include <system_error>
#include <atomic>
#include <memory>

namespace qcodex::diagnostics {
    /**
     * @brief 区分普通错误与调用方请求的取消，呈现层据此选择终态。
     */
    enum class FailureKind {
        error,
        cancelled
    };

    /**
     * @brief 与同步调用和领域报告共用的失败详情，不拥有任务或线程状态。
     * @note 仅在所属接口报告失败时解释；成功调用不统一承诺清空此值。
     */
    struct Failure {
        Failure() = default;
        /** @brief 创建一次真实失败；副本共享记录凭据，新的失败 / 重试拥有独立凭据。 */
        Failure(std::string failure_code,
            localization::Text failure_message,
            FailureKind failure_kind = FailureKind::error,
            std::error_code native_error = {},
            bool already_recorded = false)
            : code(std::move(failure_code)), message(std::move(failure_message)), kind(failure_kind),
              system_error(native_error),
              log_receipt(failure_kind == FailureKind::error ? std::make_shared<std::atomic<bool>>(already_recorded)
                                                             : nullptr) {}
        /**
         * @brief 供程序分支与日志使用的稳定错误码。
         */
        std::string code;
        /**
         * @brief 拥有的原文或延迟消息；由应用最终呈现边界选择语言。
         */
        localization::Text message;
        FailureKind kind = FailureKind::error;
        /**
         * @brief 可选的底层系统错误及其 category；无原生错误时为空。
         */
        std::error_code system_error;
        /**
         * @brief 日志后端领取本次失败的唯一记录权；不用于业务判断调用是否成功。
         * @note 副本共享原子凭据，防止通知与呈现在不同线程重复记录。公开诊断字段仍由拥有者管理。
         */
        bool claim_log_record() const noexcept {
            return !log_receipt || !log_receipt->exchange(true);
        }

    private:
        std::shared_ptr<std::atomic<bool>> log_receipt;
    };
}
