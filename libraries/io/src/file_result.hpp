#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/io/error.hpp>
#include <qcodex/localization/message.hpp>
#include <Windows.h>

namespace qcodex::io::detail {
    diagnostics::Failure ntstatus_failure(std::string_view operation, LONG status);
    inline diagnostics::Failure win32_failure(localization::Text operation, DWORD native_error = GetLastError()) {
        const auto error = std::error_code(static_cast<int>(native_error), std::system_category());
        return {"io_error", std::move(operation) + ": " + error_message(error), diagnostics::FailureKind::error, error};
    }
    inline diagnostics::Failure system_failure(std::string_view message_id, DWORD native_error = GetLastError()) {
        return win32_failure(localization::message(message_id), native_error);
    }
    inline diagnostics::Failure source_changed() {
        return {
            "source_changed", localization::message("message.read-only-file.source_changed_while_it_was_being_read")};
    }
}
