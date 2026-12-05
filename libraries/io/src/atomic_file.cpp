#include <qcodex/localization/message.hpp>
#include <qcodex/io/atomic_file.hpp>
#include <qcodex/io/writable_file.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include "file_result.hpp"
#include <Windows.h>
#include <bcrypt.h>
#include <array>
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
        struct Temporary {
            WritableFile file;
            std::filesystem::path path, native_path;
            ~Temporary() {
                diagnostics::Failure ignored;
                file.close(ignored);
                if (!path.empty()) {
                    DeleteFileW(native_path.c_str());
                }
            }
        };
        bool write_staged(const std::filesystem::path &path,
            const StreamProducer &producer,
            bool replace,
            diagnostics::Failure &failure,
            std::stop_token cancel,
            const PublishCheck &before_publish) {
            if (!validate_path(path, failure)) {
                return false;
            }
            if (cancel.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            std::error_code path_error;
            const auto destination = std::filesystem::absolute(path, path_error);
            if (path_error) {
                failure = diagnostics::Failure{
                    "io_error", error_message(path_error), diagnostics::FailureKind::error, path_error};
                return false;
            }
            std::filesystem::path native_destination;
            if (!win32_file_path(destination, native_destination, failure)) {
                return false;
            }
            Temporary temporary;
            std::array<UCHAR, 16> random{};
            constexpr wchar_t hex[] = L"0123456789abcdef";
            for (int attempt = 0; attempt < 8; ++attempt) {
                const auto status = BCryptGenRandom(
                    nullptr, random.data(), static_cast<ULONG>(random.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG);
                if (status < 0) {
                    failure =
                        detail::ntstatus_failure("message.atomic-file.cannot_generate_a_staging_filename", status);
                    return false;
                }
                std::wstring name = L".qcodex-write-";
                for (const auto byte : random) {
                    name += hex[byte >> 4];
                    name += hex[byte & 15];
                }
                name += L".tmp";
                auto candidate = destination.parent_path() / name;
                std::filesystem::path native_candidate;
                if (!win32_file_path(candidate, native_candidate, failure)) {
                    return false;
                }
                if (WritableFile::open(native_candidate, FileCreation::create_new, temporary.file, failure)) {
                    temporary.path = std::move(candidate);
                    temporary.native_path = std::move(native_candidate);
                    break;
                }
                if (failure.system_error != std::error_code(ERROR_FILE_EXISTS, std::system_category())) {
                    return false;
                }
            }
            if (temporary.path.empty()) {
                failure = diagnostics::Failure{"staging_create_failed",
                    localization::message("message.atomic-file.cannot_create_a_unique_staged_file")};
                return false;
            }
            std::uint64_t offset = 0;
            if (!producer([&](std::span<const std::byte> bytes, diagnostics::Failure &write_failure) {
                if (!temporary.file.write_at(offset, bytes, write_failure, cancel)) {
                    return false;
                }
                offset += bytes.size();
                return true;
            }, failure)) {
                return false;
            }
            if (cancel.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            if (!temporary.file.flush(failure) || !temporary.file.close(failure)) {
                return false;
            }
            for (int attempt = 0;; ++attempt) {
                if (cancel.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (before_publish && !before_publish(failure)) {
                    return false;
                }
                if (cancel.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (MoveFileExW(temporary.native_path.c_str(),
                        native_destination.c_str(),
                        (replace ? MOVEFILE_REPLACE_EXISTING : 0) | MOVEFILE_WRITE_THROUGH)) {
                    break;
                }
                const auto error = GetLastError();
                if (attempt == 9 || (error != ERROR_ACCESS_DENIED && error != ERROR_SHARING_VIOLATION)) {
                    failure = detail::system_failure("message.atomic-file.publish_staged_file", error);
                    std::string staged_name, destination_name;
                    diagnostics::Failure ignored;
                    if (encode_path(temporary.path, staged_name, ignored) &&
                        encode_path(destination, destination_name, ignored)) {
                        failure.message +=
                            localization::Text(" [staged=" + staged_name + ", destination=" + destination_name + "]");
                    }
                    return false;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
            // Publication is committed. A stop request after this point is not rollback.
            temporary.path.clear();
            return true;
        }
    } // namespace
    bool publish_atomically(const std::filesystem::path &path,
        std::span<const std::byte> bytes,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const PublishCheck &verify) {
        return write_staged(path, [&](const StreamWriter &write, diagnostics::Failure &issue) {
            return write(bytes, issue);
        }, true, failure, stop, verify);
    }
    bool publish_new_atomically(const std::filesystem::path &path,
        const StreamProducer &produce,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const PublishCheck &verify) {
        return write_staged(path, produce, false, failure, stop, verify);
    }
    bool publish_staged_file(const std::filesystem::path &staged,
        const std::filesystem::path &destination,
        diagnostics::Failure &failure,
        std::stop_token cancel) {
        if (!validate_path(staged, failure) || !validate_path(destination, failure)) {
            return false;
        }
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        std::filesystem::path native_staged, native_destination;
        if (!win32_file_path(staged, native_staged, failure) ||
            !win32_file_path(destination, native_destination, failure)) {
            return false;
        }
        if (!MoveFileExW(native_staged.c_str(),
                native_destination.c_str(),
                MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            failure = detail::system_failure("message.atomic-file.publish_staged_file", GetLastError());
            return false;
        }
        return true;
    }
} // namespace qcodex::io
