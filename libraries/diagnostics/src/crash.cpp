#include <qcodex/diagnostics/crash.hpp>
#include <qcodex/diagnostics/log.hpp>
#include "log_output.hpp"
#include <Windows.h>
#include <DbgHelp.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <csignal>
#include <iterator>

namespace qcodex::diagnostics {
    namespace {
        using detail::crash_thread;
        using detail::write_fault;

        void write(std::string_view text) noexcept {
            write_fault(text);
        }

        void number(const char *label, unsigned long long value) noexcept {
            char line[128]{};
            sprintf_s(line, "%s=0x%llx\r\n", label, value);
            write(line);
        }

        bool unwind(CONTEXT &context) noexcept {
            __try {
                DWORD64 base = 0;
                const auto function = RtlLookupFunctionEntry(context.Rip, &base, nullptr);
                if (function) {
                    void *handler_data = nullptr;
                    DWORD64 frame = 0;
                    RtlVirtualUnwind(
                        UNW_FLAG_NHANDLER, base, context.Rip, function, &context, &handler_data, &frame, nullptr);
                } else {
                    DWORD64 next = 0;
                    SIZE_T read = 0;
                    if (!ReadProcessMemory(
                            GetCurrentProcess(), reinterpret_cast<void *>(context.Rsp), &next, sizeof(next), &read) ||
                        read != sizeof(next)) {
                        return false;
                    }
                    context.Rip = next;
                    context.Rsp += sizeof(next);
                }
                return true;
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                return false;
            }
        }

        void write_context(const CONTEXT &context) noexcept {
            number("rip", context.Rip);
            number("rsp", context.Rsp);
            number("rbp", context.Rbp);
            number("rax", context.Rax);
            number("rbx", context.Rbx);
            number("rcx", context.Rcx);
            number("rdx", context.Rdx);
            number("rsi", context.Rsi);
            number("rdi", context.Rdi);
            number("r8", context.R8);
            number("r9", context.R9);
            number("r10", context.R10);
            number("r11", context.R11);
            number("r12", context.R12);
            number("r13", context.R13);
            number("r14", context.R14);
            number("r15", context.R15);
            number("eflags", context.EFlags);
            write("Stack PCs (first is context RIP; later PCs are return addresses):\r\n");
            auto cursor = context;
            for (unsigned i = 0; i != 64 && cursor.Rip; ++i) {
                number("pc", cursor.Rip);
                const auto previous = cursor;
                if (!unwind(cursor) || cursor.Rsp <= previous.Rsp) {
                    write("Stack walk stopped: unavailable or invalid unwind/stack data.\r\n");
                    return;
                }
            }
            write("Stack walk ended (end of stack or 64-frame limit).\r\n");
        }

        [[noreturn]] void crash(
            EXCEPTION_POINTERS *exception, const CONTEXT *context, std::string_view reason) noexcept {
            const auto thread_id = GetCurrentThreadId();
            DWORD owner = 0;
            if (!crash_thread.compare_exchange_strong(owner, thread_id)) {
                if (owner == thread_id) {
                    TerminateProcess(GetCurrentProcess(), 3);
                    std::_Exit(3);
                }
                // Another fault must not interrupt the owner while it records the dump.
                WaitForSingleObject(GetCurrentProcess(), INFINITE);
                std::_Exit(3);
            }
            // Never acquire the ordinary log lock on a damaged thread.
            SYSTEMTIME time{};
            GetSystemTime(&time);
            char heading[160]{};
            sprintf_s(heading,
                "\n%04u-%02u-%02uT%02u:%02u:%02u.%03uZ FATAL category=Crash thread=%lu reason=",
                time.wYear,
                time.wMonth,
                time.wDay,
                time.wHour,
                time.wMinute,
                time.wSecond,
                time.wMilliseconds,
                thread_id);
            write(heading);
            write(reason);
            write("\r\n");
            write("version=" QCODEX_VERSION "; configuration=" QCODEX_BUILD_CONFIGURATION
                  "; diagnostics built=" __DATE__ " " __TIME__ "; architecture=x64\r\n");
            number("compiler_msvc", _MSC_FULL_VER);
            number("process_id", GetCurrentProcessId());
            number("fault_thread_id", GetCurrentThreadId());
            number("executable_base", reinterpret_cast<ULONG_PTR>(GetModuleHandleW(nullptr)));
            if (exception && exception->ExceptionRecord) {
                const auto &record = *exception->ExceptionRecord;
                number("exception_code", record.ExceptionCode);
                number("exception_flags", record.ExceptionFlags);
                number("fault_address", reinterpret_cast<ULONG_PTR>(record.ExceptionAddress));
                for (DWORD i = 0; i < record.NumberParameters && i < EXCEPTION_MAXIMUM_PARAMETERS; ++i) {
                    number("exception_parameter", record.ExceptionInformation[i]);
                }
            } else {
                write("Original exception code/address unavailable: explicit failure handler context follows.\r\n");
            }
            if (context) {
                write_context(*context);
            } else {
                write("Thread context unavailable.\r\n");
            }
            const auto *dump_path = detail::fault_dump_path();
            if (dump_path[0]) {
                const auto file = CreateFileW(
                    dump_path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
                if (file != INVALID_HANDLE_VALUE) {
                    MINIDUMP_EXCEPTION_INFORMATION info{GetCurrentThreadId(), exception, FALSE};
                    // Explicit failures have no original Windows exception. Keep their
                    // captured CONTEXT in a custom stream instead of inventing one.
                    MINIDUMP_USER_STREAM stream{
                        LastReservedStream + 1, sizeof(CONTEXT), const_cast<CONTEXT *>(context)};
                    MINIDUMP_USER_STREAM_INFORMATION streams{context ? 1u : 0u, &stream};
                    const auto saved = MiniDumpWriteDump(GetCurrentProcess(),
                        GetCurrentProcessId(),
                        file,
                        static_cast<MINIDUMP_TYPE>(MiniDumpNormal | MiniDumpWithThreadInfo),
                        exception ? &info : nullptr,
                        &streams,
                        nullptr);
                    const auto error = saved ? ERROR_SUCCESS : GetLastError();
                    write(saved
                            ? "Crash dump recorded beside this log (.dmp). Use matching EXE/DLL/PDB files for offline analysis.\r\n"
                            : "Crash dump could not be written.\r\n");
                    if (!saved) {
                        number("dump_write_error", error);
                    }
                    CloseHandle(file);
                } else {
                    const auto error = GetLastError();
                    write("Crash dump could not be created.\r\n");
                    number("dump_create_error", error);
                }
            } else {
                write("Crash dump unavailable: no writable log directory was selected.\r\n");
            }
            detail::flush_log();
            TerminateProcess(GetCurrentProcess(), 3);
            std::_Exit(3);
        }

        LONG WINAPI unhandled(EXCEPTION_POINTERS *exception) noexcept {
            crash(exception, exception ? exception->ContextRecord : nullptr, "unhandled Windows exception");
        }

        void invalid_parameter(const wchar_t *, const wchar_t *, const wchar_t *, unsigned, uintptr_t) {
            fatal("invalid CRT parameter");
        }
    }

    void install_crash_handlers() noexcept {
        SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
        SetUnhandledExceptionFilter(unhandled);
        std::set_terminate([] {
            fatal(std::current_exception()
                    ? "std::terminate with active C++ exception (original throw context unavailable)"
                    : "std::terminate without active C++ exception");
        });
        std::signal(SIGABRT, [](int) {
            fatal("abort or assertion failure");
        });
        _set_invalid_parameter_handler(invalid_parameter);
        _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
        wchar_t executable[32768]{};
        const auto length = GetModuleFileNameW(nullptr, executable, 32768);
        if (length && length < 32768) {
            auto *separator = wcsrchr(executable, L'\\');
            if (separator) {
                *separator = L'\0';
                set_log_directory(std::filesystem::path(executable) / L"data" / L"logs");
            }
        }
    }

    [[noreturn]] void fatal(std::string_view reason) noexcept {
        CONTEXT context{};
        RtlCaptureContext(&context);
        crash(nullptr, &context, reason);
    }
}
