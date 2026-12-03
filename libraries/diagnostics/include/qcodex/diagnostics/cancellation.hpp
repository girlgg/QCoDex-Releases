#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/localization/message.hpp>

namespace qcodex::diagnostics {
    /**
     * @brief 构造带取消种类与延迟消息的普通诊断，不创建或取消任务。
     * @note 仅创建标准 C++ 消息数据，不读取语言或依赖翻译实现。
     */
    inline Failure cancellation_failure() {
        return {"cancelled", localization::message("message.tasks.operation_cancelled"), FailureKind::cancelled};
    }
}
