#include <qcodex/localization/message.hpp>
#include <qcodex/io/read_only_file.hpp>
#include <qcodex/io/path.hpp>
#include "file_result.hpp"
#include <qcodex/diagnostics/cancellation.hpp>

#include <Windows.h>

#include "native_file.hpp"
#include <format>

namespace qcodex::io {
    namespace {
        bool observe_file(HANDLE handle, FileObservation &output, diagnostics::Failure &failure) {
            FILE_STANDARD_INFO standard{};
            FILE_BASIC_INFO basic{};
            if (!GetFileInformationByHandleEx(handle, FileStandardInfo, &standard, sizeof(standard))) {
                failure = detail::system_failure("message.read-only-file.observe_source_size");
                return false;
            }
            if (!GetFileInformationByHandleEx(handle, FileBasicInfo, &basic, sizeof(basic))) {
                failure = detail::system_failure("message.read-only-file.observe_source_revision");
                return false;
            }
            if (standard.Directory || standard.EndOfFile.QuadPart < 0) {
                failure = diagnostics::Failure{
                    "invalid_source_file",
                    qcodex::localization::message("message.read-only-file.source_must_be_a_regular_file")
                };
                return false;
            }
            FileObservation result;
            result.size = static_cast<std::uint64_t>(standard.EndOfFile.QuadPart);
            result.modified = basic.LastWriteTime.QuadPart;
            output = result;
            return true;
        }

        bool final_path(HANDLE handle, std::filesystem::path &output, diagnostics::Failure &failure) {
            const auto count = GetFinalPathNameByHandleW(handle, nullptr, 0, FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
            if (!count) {
                failure = detail::system_failure("message.read-only-file.resolve_source_path");
                return false;
            }
            std::wstring result(count, L'\0');
            const auto written =
                    GetFinalPathNameByHandleW(handle, result.data(), count, FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
            if (!written) {
                failure = detail::system_failure("message.read-only-file.resolve_source_path");
                return false;
            }
            if (written >= count) {
                failure = detail::source_changed();
                return false;
            }
            result.resize(written);
            output = std::move(result);
            return true;
        }
    } // namespace

    struct ReadOnlyFile::Impl {
        HANDLE handle = INVALID_HANDLE_VALUE;
        std::filesystem::path path;
        FileObservation opened;

        ~Impl() {
            if (handle != INVALID_HANDLE_VALUE) {
                CloseHandle(handle);
            }
        }
    };

    std::optional<std::string> FileObservation::revision_key() const {
        return std::format("file-metadata-v1:{}:{}", size, modified);
    }

    ReadOnlyFile::ReadOnlyFile() = default;

    ReadOnlyFile::ReadOnlyFile(std::unique_ptr<Impl> impl) : impl(std::move(impl)) {
    }

    bool ReadOnlyFile::open(const std::filesystem::path &path, ReadOnlyFile &output, diagnostics::Failure &failure) {
        if (path.native().find(L'\0') != std::wstring::npos) {
            failure = diagnostics::Failure{
                "invalid_file_path", localization::message("message.path.a_file_path_cannot_contain_nul")
            };
            return false;
        }
        auto state = std::make_unique<Impl>();
        std::filesystem::path native;
        if (!win32_file_path(path, native, failure)) {
            return false;
        }
        state->handle = CreateFileW(native.c_str(),
            GENERIC_READ,
            FILE_SHARE_READ,
            nullptr,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OVERLAPPED,
            nullptr);
        if (state->handle == INVALID_HANDLE_VALUE) {
            failure = detail::system_failure("message.read-only-file.open_read_only_source");
            return false;
        }
        if (!observe_file(state->handle, state->opened, failure)) {
            return false;
        }
        if (!final_path(state->handle, state->path, failure)) {
            return false;
        }
        output = ReadOnlyFile(std::move(state));
        return true;
    }

    ReadOnlyFile::~ReadOnlyFile() = default;

    ReadOnlyFile::ReadOnlyFile(ReadOnlyFile &&) noexcept = default;

    ReadOnlyFile &ReadOnlyFile::operator=(ReadOnlyFile &&) noexcept = default;

    const std::filesystem::path &ReadOnlyFile::path() const noexcept {
        return this->impl->path;
    }

    const FileObservation &ReadOnlyFile::opened_observation() const noexcept {
        return this->impl->opened;
    }

    bool ReadOnlyFile::observe(FileObservation &output, diagnostics::Failure &failure) const {
        return observe_file(this->impl->handle, output, failure);
    }

    bool ReadOnlyFile::verify(diagnostics::Failure &failure) const {
        FileObservation observed;
        if (!observe(observed, failure)) {
            return false;
        }
        if (observed != this->impl->opened) {
            failure = detail::source_changed();
            return false;
        }
        return true;
    }

    bool ReadOnlyFile::read_into(std::uint64_t offset,
                                 std::span<std::byte> output,
                                 diagnostics::Failure &failure,
                                 std::stop_token cancel) const {
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        if (offset > this->impl->opened.size || output.size() > this->impl->opened.size - offset) {
            failure = diagnostics::Failure{
                "source_read_out_of_range",
                qcodex::localization::message("message.read-only-file.source_read_exceeds_file_bounds")
            };
            return false;
        }
        if (output.empty()) {
            return true;
        }
        return detail::read_at(this->impl->handle, offset, output, failure, cancel);
    }

    bool ReadOnlyFile::read_bytes(std::uint64_t offset,
                                  std::size_t length,
                                  std::vector<std::byte> &output,
                                  diagnostics::Failure &failure,
                                  std::stop_token cancel) const {
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        if (offset > this->impl->opened.size || length > this->impl->opened.size - offset) {
            failure = diagnostics::Failure{
                "source_read_out_of_range",
                qcodex::localization::message("message.read-only-file.source_read_exceeds_file_bounds")
            };
            return false;
        }
        if (length > output.max_size()) {
            failure = {"file_too_large", "Requested byte count exceeds vector capacity"};
            return false;
        }
        std::vector<std::byte> result(length);
        if (!read_into(offset, result, failure, cancel)) {
            return false;
        }
        output = std::move(result);
        return true;
    }
} // namespace qcodex::io
