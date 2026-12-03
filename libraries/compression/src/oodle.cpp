#include <qcodex/localization/message.hpp>
#include <qcodex/compression/oodle.hpp>
#include <qcodex/io/read_only_file.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <Windows.h>
#include <filesystem>
#include <mutex>
#include <system_error>
#include <string>

namespace qcodex::compression {
    namespace {
        bool runtime_path(std::filesystem::path &operation_output, diagnostics::Failure &operation_failure) {
            std::wstring executable(32768, L'\0');
            const auto length = GetModuleFileNameW(nullptr, executable.data(), static_cast<DWORD>(executable.size()));
            if (!length || length >= executable.size()) {
                const auto error = GetLastError();
                operation_failure = diagnostics::Failure{"oodle_load_failed",
                    localization::message("message.oodle.cannot_resolve_program_directory", {std::to_string(error)}),
                    diagnostics::FailureKind::error,
                    std::error_code(static_cast<int>(error), std::system_category())};
                return false;
            }
            executable.resize(length);
            operation_output = std::move(std::filesystem::path(executable).parent_path() / L"oo2core_8_win64.dll");
            return true;
        }
    } // namespace
    struct Oodle::Impl {
        using Decompress = std::intptr_t(WINAPI *)(const void *,
            std::intptr_t,
            void *,
            std::intptr_t,
            std::int32_t,
            std::int32_t,
            std::int32_t,
            void *,
            std::intptr_t,
            void *,
            std::intptr_t,
            void *,
            std::intptr_t,
            std::int32_t);
        std::unique_ptr<io::ReadOnlyFile> source;
        HMODULE module = nullptr;
        Decompress decode = nullptr;

        ~Impl() {
            if (module) {
                FreeLibrary(module);
            }
        }
    };

    Oodle::Oodle() = default;

    Oodle::Oodle(std::shared_ptr<Impl> impl) : impl(std::move(impl)) {}

    Oodle::Oodle(Oodle &&) noexcept = default;

    Oodle &Oodle::operator=(Oodle &&) noexcept = default;

    Oodle::~Oodle() = default;

    Oodle Oodle::retain() const {
        return Oodle(impl);
    }

    bool Oodle::open(Oodle &operation_output, diagnostics::Failure &operation_failure, std::stop_token cancel) {
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }
        std::filesystem::path path;
        if (!runtime_path(path, operation_failure)) {
            return false;
        }
        // Each active decoder owns the same runtime and file lease. Holding the
        // lock through initialization prevents duplicate opens; decompression
        // uses caller-owned buffers and does not serialize independent calls.
        static std::mutex runtime_mutex;
        static std::weak_ptr<Impl> runtime;
        const std::lock_guard lock(runtime_mutex);
        if (auto retained = runtime.lock()) {
            if (!retained->source->verify(operation_failure)) {
                return false;
            }
            if (cancel.stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
            operation_output = Oodle(std::move(retained));
            return true;
        }
        auto impl = std::make_shared<Impl>();
        io::ReadOnlyFile opened_value;
        if (diagnostics::Failure opened_failure; !io::ReadOnlyFile::open(path, opened_value, opened_failure)) {
            operation_failure = std::move(opened_failure);
            const auto error = operation_failure.system_error.value();
            if (operation_failure.system_error.category() == std::system_category() &&
                (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND)) {
                operation_failure.code = "oodle_missing";
            } else {
                operation_failure.code = "oodle_open_failed";
            }
            return false;
        }
        impl->source = std::make_unique<io::ReadOnlyFile>(std::move(opened_value));
        if (cancel.stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }
        impl->module = LoadLibraryExW(
            impl->source->path().c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        if (!impl->module) {
            const auto error = GetLastError();
            operation_failure = diagnostics::Failure{"oodle_load_failed",
                localization::message("message.oodle.cannot_load_bundled_decoder", {std::to_string(error)}),
                diagnostics::FailureKind::error,
                std::error_code(static_cast<int>(error), std::system_category())};
            return false;
        }
        impl->decode = reinterpret_cast<Impl::Decompress>(GetProcAddress(impl->module, "OodleLZ_Decompress"));
        if (!impl->decode) {
            const auto error = GetLastError();
            operation_failure = diagnostics::Failure{"oodle_export_missing",
                localization::message("message.oodle.vendor_decoder_does_not_export_oodlelz_decompress"),
                diagnostics::FailureKind::error,
                std::error_code(static_cast<int>(error), std::system_category())};
            return false;
        }
        if (!impl->source->verify(operation_failure)) {
            return false;
        }
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }
        runtime = impl;
        operation_output = Oodle(std::move(impl));
        return true;
    }

    bool Oodle::verify(diagnostics::Failure &operation_failure) const {
        if (!this->impl) {
            operation_failure = {"oodle_unavailable", "Oodle runtime is not open"};
            return false;
        }
        return this->impl->source->verify(operation_failure);
    }

    bool Oodle::decompress(std::span<const std::uint8_t> input,
        std::size_t expected,
        std::vector<std::uint8_t> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) const {
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }
        if (input.empty() || !expected || input.size() > static_cast<std::size_t>(INTPTR_MAX) ||
            expected > static_cast<std::size_t>(INTPTR_MAX)) {
            operation_failure = diagnostics::Failure{
                "oodle_decode_failed", localization::message("message.oodle.invalid_vendor_decoder_input_output_size")};
            return false;
        }
        std::vector<std::uint8_t> out(expected);
        if (!decompress(input, out, operation_failure, cancel)) {
            return false;
        }
        operation_output = std::move(out);
        return true;
    }

    bool Oodle::decompress(std::span<const std::uint8_t> input,
        std::span<std::uint8_t> out,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) const {
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }
        const auto expected = out.size();
        if (input.empty() || !expected || input.size() > static_cast<std::size_t>(INTPTR_MAX) ||
            expected > static_cast<std::size_t>(INTPTR_MAX)) {
            operation_failure = diagnostics::Failure{
                "oodle_decode_failed", localization::message("message.oodle.invalid_vendor_decoder_input_output_size")};
            return false;
        }
        if (!verify(operation_failure)) {
            return false;
        }
        const auto returned = this->impl->decode(input.data(),
            static_cast<std::intptr_t>(input.size()),
            out.data(),
            static_cast<std::intptr_t>(expected),
            1,
            0,
            0,
            nullptr,
            0,
            nullptr,
            0,
            nullptr,
            0,
            3);
        if (returned != static_cast<std::intptr_t>(expected)) {
            operation_failure = diagnostics::Failure{"oodle_decode_failed",
                localization::message("message.oodle.vendor_decoder_output_size_differs",
                    {std::to_string(returned), std::to_string(expected)})};
            return false;
        }
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }
        return verify(operation_failure);
    }
} // namespace qcodex::compression
