#include <qcodex/io/file_lock.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include "file_result.hpp"
#include <chrono>
#include <thread>

namespace qcodex::io {
    namespace {
        bool validate_path(const std::filesystem::path &path, diagnostics::Failure &failure) {
            if (path.empty() || path.native().find(L'\0') != std::wstring::npos) {
                failure = diagnostics::Failure{"invalid_file_path",
                    localization::message("message.atomic-file.a_valid_local_file_path_is_required")};
                return false;
            }
            return true;
        }
    }
    struct FileLock::Impl {
        HANDLE handle = INVALID_HANDLE_VALUE;
        ~Impl() {
            if (handle != INVALID_HANDLE_VALUE) {
                CloseHandle(handle);
            }
        }
    };
    FileLock::FileLock() = default;
    FileLock::FileLock(std::unique_ptr<Impl> state) : impl(std::move(state)) {}
    FileLock::FileLock(FileLock &&) noexcept = default;
    FileLock &FileLock::operator=(FileLock &&) noexcept = default;
    FileLock::~FileLock() = default;
    bool FileLock::acquire(const std::filesystem::path &path,
        FileLock &output,
        diagnostics::Failure &failure,
        std::stop_token cancel,
        LockPolicy policy,
        LockMode mode) {
        if (!validate_path(path, failure)) {
            return false;
        }
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        auto state = std::make_unique<Impl>();
        std::filesystem::path native;
        if (!win32_file_path(path, native, failure)) {
            return false;
        }
        state->handle = CreateFileW(native.c_str(),
            GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr,
            OPEN_ALWAYS,
            FILE_ATTRIBUTE_NORMAL,
            nullptr);
        if (state->handle == INVALID_HANDLE_VALUE) {
            failure = detail::system_failure("message.atomic-file.open_writer_lock");
            return false;
        }
        OVERLAPPED overlap{};
        const DWORD flags = LOCKFILE_FAIL_IMMEDIATELY | (mode == LockMode::exclusive ? LOCKFILE_EXCLUSIVE_LOCK : 0);
        while (!LockFileEx(state->handle, flags, 0, 1, 0, &overlap)) {
            const auto error = GetLastError();
            if (error != ERROR_LOCK_VIOLATION) {
                failure = detail::system_failure("message.atomic-file.acquire_writer_lock", error);
                return false;
            }
            if (policy == LockPolicy::try_once) {
                failure = detail::system_failure("message.atomic-file.writer_lock_is_busy", error);
                return false;
            }
            if (cancel.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        output = FileLock(std::move(state));
        return true;
    }
}
