#pragma once
#include "localization/message.hpp"
#include <qcodex/diagnostics/log.hpp>
#include <qcodex/jobs/executor.hpp>
#include <QString>

namespace qcodex::desktop {
    inline jobs::Outcome task_failure(diagnostics::Failure failure) {
        return {failure.kind == diagnostics::FailureKind::cancelled ? jobs::State::cancelled : jobs::State::failed,
            std::move(failure)};
    }
    inline UiText task_error(
        const std::optional<diagnostics::Failure> &failure, UiText fallback = {}, bool include_code = true) {
        if (!failure) {
            return fallback;
        }
        QCODEX_LOG_ERROR("Desktop", *failure);
        const auto message = ui_text(failure->message);
        if (!include_code || failure->code.empty() || failure->code == "operation_failed" ||
            failure->kind == diagnostics::FailureKind::cancelled) {
            return message;
        }
        return QString::fromStdString(failure->code) + ": " + message;
    }
    inline UiText task_error(const jobs::Outcome &outcome, UiText fallback = {}, bool include_code = true) {
        return task_error(outcome.failure, std::move(fallback), include_code);
    }
}
