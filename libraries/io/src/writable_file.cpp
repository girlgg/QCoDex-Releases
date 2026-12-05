#include <qcodex/io/writable_file.hpp>
#include <qcodex/io/path.hpp>
#include "native_file.hpp"
namespace qcodex::io {
    struct WritableFile::Impl {
        HANDLE handle = INVALID_HANDLE_VALUE;
        ~Impl() {
            if (handle != INVALID_HANDLE_VALUE) {
                CloseHandle(handle);
            }
        }
    };
    WritableFile::WritableFile() = default;
    WritableFile::~WritableFile() = default;
    WritableFile::WritableFile(WritableFile &&) noexcept = default;
    WritableFile &WritableFile::operator=(WritableFile &&) noexcept = default;
    bool WritableFile::open(const std::filesystem::path &path,
        FileCreation creation,
        WritableFile &output,
        diagnostics::Failure &failure,
        WriteSharing sharing) {
        if (path.empty() || path.native().find(L'\0') != std::wstring::npos) {
            failure = {"invalid_file_path", "A nonempty file path without NUL is required"};
            return false;
        }
        const DWORD disposition = creation == FileCreation::create_new ? CREATE_NEW
            : creation == FileCreation::open_existing                  ? OPEN_EXISTING
                                                                       : CREATE_ALWAYS;
        auto state = std::make_unique<Impl>();
        std::filesystem::path native;
        if (!win32_file_path(path, native, failure)) {
            return false;
        }
        state->handle = CreateFileW(native.c_str(),
            GENERIC_WRITE,
            sharing == WriteSharing::allow_readers ? FILE_SHARE_READ : 0,
            nullptr,
            disposition,
            FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OVERLAPPED,
            nullptr);
        if (state->handle == INVALID_HANDLE_VALUE) {
            failure = detail::win32_failure("CreateFileW (write)");
            return false;
        }
        output.impl = std::move(state);
        return true;
    }
    bool WritableFile::write_at(std::uint64_t offset,
        std::span<const std::byte> bytes,
        diagnostics::Failure &failure,
        std::stop_token cancel) const {
        return detail::write_at(impl->handle, offset, bytes, failure, cancel);
    }
    bool WritableFile::flush(diagnostics::Failure &failure) {
        QCODEX_MEASURE_SCOPE(io_flush);
        if (!FlushFileBuffers(impl->handle)) {
            failure = detail::win32_failure("FlushFileBuffers");
            return false;
        }
        return true;
    }
    bool WritableFile::close(diagnostics::Failure &failure) {
        if (impl) {
            const auto handle = impl->handle;
            impl->handle = INVALID_HANDLE_VALUE;
            impl.reset();
            if (!CloseHandle(handle)) {
                failure = detail::win32_failure("CloseHandle");
                return false;
            }
        }
        return true;
    }
}
