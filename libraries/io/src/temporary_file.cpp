#include <qcodex/localization/message.hpp>
#include <qcodex/io/temporary_file.hpp>
#include "file_result.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <Windows.h>
#include <bcrypt.h>
#include <array>
#include "native_file.hpp"

namespace qcodex::io {

    struct TemporaryFile::Impl {
        HANDLE handle = INVALID_HANDLE_VALUE;
        std::uint64_t cursor = 0;
        ~Impl() {
            if (handle != INVALID_HANDLE_VALUE) {
                CloseHandle(handle);
            }
        }
    };
    TemporaryFile::TemporaryFile() = default;
    TemporaryFile::TemporaryFile(std::unique_ptr<Impl> state) : impl(std::move(state)) {}
    TemporaryFile::TemporaryFile(TemporaryFile &&) noexcept = default;
    TemporaryFile &TemporaryFile::operator=(TemporaryFile &&) noexcept = default;
    bool TemporaryFile::create(
        const std::filesystem::path &directory, TemporaryFile &output, diagnostics::Failure &failure) {
        auto impl = std::make_unique<Impl>();
        constexpr wchar_t hex[] = L"0123456789abcdef";
        std::array<UCHAR, 16> random{};
        for (int attempt = 0; attempt < 8; ++attempt) {
            const auto status = BCryptGenRandom(
                nullptr, random.data(), static_cast<ULONG>(random.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG);
            if (status < 0) {
                failure = detail::ntstatus_failure("message.temporary-file.cannot_generate_a_scratch_filename", status);
                return false;
            }
            std::wstring name = L".qcodex-scratch-";
            for (auto byte : random) {
                name += hex[byte >> 4];
                name += hex[byte & 15];
            }
            name += L".tmp";
            const auto path = directory / name;
            impl->handle = CreateFileW(path.c_str(),
                GENERIC_READ | GENERIC_WRITE | DELETE,
                0,
                nullptr,
                CREATE_NEW,
                FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE | FILE_FLAG_OVERLAPPED,
                nullptr);
            if (impl->handle != INVALID_HANDLE_VALUE) {
                output = TemporaryFile(std::move(impl));
                return true;
            }
            if (GetLastError() != ERROR_FILE_EXISTS) {
                failure = detail::system_failure("message.temporary-file.create_scratch_file");
                return false;
            }
        }
        failure = diagnostics::Failure{"scratch_create_failed",
            qcodex::localization::message("message.temporary-file.cannot_create_a_unique_scratch_file")};
        return false;
    }
    TemporaryFile::~TemporaryFile() = default;
    bool TemporaryFile::write_bytes(
        std::span<const std::byte> bytes, diagnostics::Failure &failure, std::stop_token stop) {
        if (!detail::write_at(impl->handle, impl->cursor, bytes, failure, stop)) {
            return false;
        }
        impl->cursor += bytes.size();
        return true;
    }
    bool TemporaryFile::read_into(std::span<std::byte> bytes, diagnostics::Failure &failure, std::stop_token stop) {
        if (!detail::read_at(impl->handle, impl->cursor, bytes, failure, stop)) {
            return false;
        }
        impl->cursor += bytes.size();
        return true;
    }
    bool TemporaryFile::seek_to(std::uint64_t offset, diagnostics::Failure &failure) {
        if (offset > INT64_MAX) {
            failure = diagnostics::Failure{"scratch_out_of_range",
                localization::message("message.temporary-file.scratch_offset_exceeds_windows_file_range")};
            return false;
        }
        impl->cursor = offset;
        return true;
    }
}
