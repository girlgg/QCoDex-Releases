#include <qcodex/diagnostics/log.hpp>
#include "log_output.hpp"
#include <algorithm>
#include <cstdio>
#include <memory>
#include <mutex>
#include <vector>

namespace qcodex::diagnostics {
    namespace {
        struct Paths {
            wchar_t directory[32768]{}, log[32768]{}, dump[32768]{};
        };
        std::atomic<const Paths *> selected_paths{nullptr};
        // 配置时发布不可变路径，保留至进程结束；故障线程不分配也不等待配置锁。
        std::vector<std::unique_ptr<Paths>> path_storage;
        std::mutex output_mutex;
        std::atomic<HANDLE> log_file{INVALID_HANDLE_VALUE};
        std::atomic<bool> header_written{false};

        void write_bytes(HANDLE file, std::string_view bytes) noexcept {
            while (!bytes.empty() && file && file != INVALID_HANDLE_VALUE) {
                DWORD written = 0;
                const auto size = static_cast<DWORD>((std::min)(bytes.size(), std::size_t{MAXDWORD}));
                if (!WriteFile(file, bytes.data(), size, &written, nullptr) || !written) {
                    return;
                }
                bytes.remove_prefix(written);
            }
        }
        HANDLE open_file() noexcept {
            auto file = log_file.load();
            const auto *paths = selected_paths.load();
            if (file != INVALID_HANDLE_VALUE || !paths) {
                return file;
            }
            // 固定缓冲区和 Win32 调用也可供故障入口首次打开日志使用。
            wchar_t directory[32768]{};
            wcscpy_s(directory, paths->directory);
            for (auto *cursor = directory; *cursor; ++cursor) {
                if ((*cursor == L'\\' || *cursor == L'/') && cursor != directory && cursor[-1] != L':') {
                    const auto separator = *cursor;
                    *cursor = 0;
                    CreateDirectoryW(directory, nullptr);
                    *cursor = separator;
                }
            }
            CreateDirectoryW(directory, nullptr);
            const auto opened = CreateFileW(
                paths->log, FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (opened == INVALID_HANDLE_VALUE) {
                return opened;
            }
            if (log_file.compare_exchange_strong(file, opened)) {
                file = opened;
            } else {
                CloseHandle(opened);
            }
            return file;
        }
        void write_header(HANDLE file) noexcept {
            if (file == INVALID_HANDLE_VALUE || header_written.exchange(true)) {
                return;
            }
            char header[1024]{};
            sprintf_s(header,
                "QCoDex version=%s build=%s configuration=%s diagnostics_compiled=%s %s compiler_msvc=%u architecture=x64 process=%lu\n",
                QCODEX_VERSION,
                QCODEX_BUILD_ID,
                QCODEX_BUILD_CONFIGURATION,
                __DATE__,
                __TIME__,
                _MSC_FULL_VER,
                GetCurrentProcessId());
            write_bytes(file, header);
        }
        std::string quote_text(std::string_view value) {
            std::string out = "\"";
            for (const auto c : value) {
                switch (c) {
                case '\n':
                    out += "\\n";
                    break;
                case '\r':
                    out += "\\r";
                    break;
                case '\t':
                    out += "\\t";
                    break;
                case '"':
                    out += "\\\"";
                    break;
                case '\\':
                    out += "\\\\";
                    break;
                default:
                    if (static_cast<unsigned char>(c) < 32) {
                        out += std::format("\\x{:02x}", static_cast<unsigned char>(c));
                    } else {
                        out += c;
                    }
                }
            }
            return out + '"';
        }
        // 直接读取纯消息合同，不调用 Localization::render 或 Qt，避免缺失翻译递归。
        std::string original_text(const localization::Text &text) {
            if (const auto *raw = std::get_if<std::string>(&text.value())) {
                return quote_text(*raw);
            }
            if (const auto *sequence = std::get_if<std::shared_ptr<const localization::TextSequence>>(&text.value())) {
                std::string result = "(";
                for (const auto &part : (*sequence)->parts) {
                    if (result.size() > 1) {
                        result += " + ";
                    }
                    result += original_text(part);
                }
                return result + ')';
            }
            const auto &message = *std::get<1>(text.value());
            auto result = "message_id=" + quote_text(message.id) + " args=[";
            bool first = true;
            for (const auto &argument : message.arguments) {
                if (!std::exchange(first, false)) {
                    result += ", ";
                }
                result += std::visit([](const auto &value) -> std::string {
                    if constexpr (std::is_same_v<std::decay_t<decltype(value)>, localization::Text>) {
                        return original_text(value);
                    } else {
                        return std::format("{}", value);
                    }
                }, argument.value);
            }
            return result + std::format("] plural_count={}", message.plural_count);
        }
        std::string prefix(Severity severity, std::string_view category, LogLocation location) {
            SYSTEMTIME time{};
            GetSystemTime(&time);
            return std::format(
                "{:04}-{:02}-{:02}T{:02}:{:02}:{:02}.{:03}Z {} category={} thread={} file={} line={} function={} ",
                time.wYear,
                time.wMonth,
                time.wDay,
                time.wHour,
                time.wMinute,
                time.wSecond,
                time.wMilliseconds,
                severity == Severity::warning ? "WARNING" : "ERROR",
                quote_text(category),
                GetCurrentThreadId(),
                quote_text(location.file),
                location.line,
                quote_text(location.function));
        }
    }

    void set_log_directory(const std::filesystem::path &directory) noexcept {
        try {
            const std::lock_guard lock(output_mutex);
            if (detail::crash_thread.load() || log_file.load() != INVALID_HANDLE_VALUE || directory.empty()) {
                return;
            }
            const auto absolute = std::filesystem::absolute(directory).lexically_normal();
            if (const auto *current = selected_paths.load(); current && absolute == current->directory) {
                return;
            }
            SYSTEMTIME time{};
            GetSystemTime(&time);
            wchar_t name[128]{};
            swprintf_s(name,
                L"QCoDex-%04u%02u%02u-%02u%02u%02u-%03u-%lu",
                time.wYear,
                time.wMonth,
                time.wDay,
                time.wHour,
                time.wMinute,
                time.wSecond,
                time.wMilliseconds,
                GetCurrentProcessId());
            const auto base = absolute / name;
            const auto log = base.wstring() + L".log", dump = base.wstring() + L".dmp";
            if (absolute.native().size() >= 32768 || log.size() >= 32768 || dump.size() >= 32768) {
                return;
            }
            auto paths = std::make_unique<Paths>();
            wcscpy_s(paths->directory, absolute.c_str());
            wcscpy_s(paths->log, log.c_str());
            wcscpy_s(paths->dump, dump.c_str());
            const auto *published = paths.get();
            path_storage.push_back(std::move(paths));
            selected_paths.store(published);
        } catch (...) {
            // 日志不可用不替换原始业务错误，也不递归报告自身失败。
        }
    }
    namespace detail {
        std::atomic<DWORD> crash_thread{0};
        void write_record(std::string_view record) noexcept {
            const std::lock_guard lock(output_mutex);
            if (crash_thread.load()) {
                return;
            }
            const auto file = open_file();
            write_header(file);
            write_bytes(file, record);
            if (file != INVALID_HANDLE_VALUE) {
                FlushFileBuffers(file);
            }
        }
        void write_fault(std::string_view text) noexcept {
            const auto owner = crash_thread.load();
            if (owner && owner != GetCurrentThreadId()) {
                return;
            }
            const auto file = open_file();
            write_header(file);
            write_bytes(file, text);
            write_bytes(GetStdHandle(STD_ERROR_HANDLE), text);
        }
        const wchar_t *fault_dump_path() noexcept {
            const auto *paths = selected_paths.load();
            return paths ? paths->dump : L"";
        }
        void flush_log() noexcept {
            const auto file = log_file.load();
            if (file != INVALID_HANDLE_VALUE) {
                FlushFileBuffers(file);
            }
        }
        void log_format(Severity severity,
            std::string_view category,
            LogLocation location,
            const Failure *failure,
            std::string_view pattern,
            std::format_args args) noexcept {
            if (failure && failure->kind == FailureKind::cancelled) {
                return;
            }
            try {
                auto record = prefix(severity, category, location);
                if (failure) {
                    record += "code=" + quote_text(failure->code) + " message=" + original_text(failure->message);
                    if (failure->system_error) {
                        record += std::format(" system_category={} system_code={}",
                            quote_text(failure->system_error.category().name()),
                            failure->system_error.value());
                    }
                    record += ' ';
                }
                record += "context=" + quote_text(std::vformat(pattern, args)) + '\n';
                if (failure && !failure->claim_log_record()) {
                    return;
                }
                write_record(record);
            } catch (...) {
                // 标准格式化或内存分配失败不能掩盖正在报告的错误。
            }
        }
    }
    void log_text(Severity severity, std::string_view category, LogLocation location, std::string_view text) noexcept {
        log_at(severity, location, category, "{}", text);
    }
    std::string path_text(const std::filesystem::path &path) noexcept {
        try {
            const auto text = path.generic_u8string();
            return {reinterpret_cast<const char *>(text.data()), text.size()};
        } catch (...) {
            return {};
        }
    }
}
