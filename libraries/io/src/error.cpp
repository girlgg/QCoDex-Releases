#include <qcodex/io/error.hpp>
#include <qcodex/io/path.hpp>
#include <Windows.h>
#include "file_result.hpp"
#include <format>

namespace qcodex::io {
    namespace {
        std::string utf8(std::wstring_view text) {
            const auto size = WideCharToMultiByte(CP_UTF8,
                WC_ERR_INVALID_CHARS,
                text.data(),
                static_cast<int>(text.size()),
                nullptr,
                0,
                nullptr,
                nullptr);
            std::string result(static_cast<std::size_t>(size), '\0');
            if (size) {
                WideCharToMultiByte(CP_UTF8,
                    WC_ERR_INVALID_CHARS,
                    text.data(),
                    static_cast<int>(text.size()),
                    result.data(),
                    size,
                    nullptr,
                    nullptr);
            }
            return result;
        }
    }
    std::string error_message(const std::error_code &error) {
        std::string description;
        if (error.category() == std::system_category()) {
            wchar_t *message = nullptr;
            const auto count = FormatMessageW(
                FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                nullptr,
                static_cast<DWORD>(error.value()),
                0,
                reinterpret_cast<wchar_t *>(&message),
                0,
                nullptr);
            if (count && message) {
                description = utf8({message, count});
                LocalFree(message);
            }
        } else {
            description = error.message();
            if (!valid_utf8(description)) {
                const auto count = MultiByteToWideChar(
                    CP_ACP, 0, description.data(), static_cast<int>(description.size()), nullptr, 0);
                std::wstring wide(static_cast<std::size_t>(count), L'\0');
                if (count &&
                    MultiByteToWideChar(
                        CP_ACP, 0, description.data(), static_cast<int>(description.size()), wide.data(), count)) {
                    description = utf8(wide);
                } else {
                    description.clear();
                }
            }
        }
        while (!description.empty() && (description.back() == '\r' || description.back() == '\n')) {
            description.pop_back();
        }
        return std::string(error.category().name()) + " " + std::to_string(error.value()) +
            (description.empty() ? "" : ": " + description);
    }
}

namespace qcodex::io::detail {
    namespace {
        class NtStatusCategory final : public std::error_category {
        public:
            const char *name() const noexcept override {
                return "NTSTATUS";
            }
            std::string message(int value) const override {
                return std::format("NTSTATUS 0x{:08X}", static_cast<unsigned>(value));
            }
        };
    }
    diagnostics::Failure ntstatus_failure(std::string_view operation, LONG status) {
        static const NtStatusCategory category;
        const std::error_code error(static_cast<int>(status), category);
        return {"io_random_failed",
            localization::message(operation) + ": " + error_message(error),
            diagnostics::FailureKind::error,
            error};
    }
}
