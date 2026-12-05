#include <qcodex/update/portable.hpp>
#include <shellapi.h>
#include <iostream>

namespace {
    using namespace qcodex;

    int report(const diagnostics::Failure &failure) {
#ifdef QCODEX_CONSOLE_LAUNCHER
        std::cerr << failure.code << '\n';
#else
        const auto size =
            MultiByteToWideChar(CP_UTF8, 0, failure.code.data(), static_cast<int>(failure.code.size()), nullptr, 0);
        std::wstring code(static_cast<std::size_t>(size), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, failure.code.data(), static_cast<int>(failure.code.size()), code.data(), size);
        MessageBoxW(nullptr, code.c_str(), L"QCoDex", MB_OK | MB_ICONWARNING);
#endif
        return 1;
    }

#ifdef QCODEX_CONSOLE_LAUNCHER
    BOOL WINAPI keep_console(DWORD signal) {
        return signal == CTRL_C_EVENT || signal == CTRL_BREAK_EVENT;
    }
#endif
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    using namespace qcodex;
    update::Layout layout{update::executable_path().parent_path(), {}};
    diagnostics::Failure failure;
    if (!update::active_version(layout, layout.version, failure)) {
        return report(failure);
    }
    if (update::has_pending(layout)) {
        update::Handle recovery;
        const auto chinese = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_CHINESE;
        if (!update::start_updater(layout, {}, {}, chinese, recovery, failure)) {
            return report(failure);
        }
        WaitForSingleObject(recovery.get(), INFINITE);
        DWORD code = 1;
        if (!GetExitCodeProcess(recovery.get(), &code) || code ||
            !update::active_version(layout, layout.version, failure)) {
            return 1;
        }
    }
    int argc = 0;
    const std::unique_ptr<wchar_t *, decltype(&LocalFree)> argv(
        CommandLineToArgvW(GetCommandLineW(), &argc), &LocalFree);
    if (!argv) {
        return report(update::windows_failure("portable_arguments", GetLastError()));
    }
    const std::vector<std::wstring> arguments(argv.get() + 1, argv.get() + argc);
#ifdef QCODEX_CONSOLE_LAUNCHER
    constexpr bool console = true;
    SetConsoleCtrlHandler(keep_console, TRUE);
#else
    constexpr bool console = false;
#endif
    const auto executable = layout.binary(layout.version, console ? L"QCoDex-Cmd.exe" : L"QCoDex.exe");
    update::Handle process;
    if (!update::start_process(executable, arguments, {}, console, 0, process, failure)) {
        return report(failure);
    }
    if constexpr (console) {
        WaitForSingleObject(process.get(), INFINITE);
        DWORD code = 1;
        GetExitCodeProcess(process.get(), &code);
        return static_cast<int>(code);
    }
    return 0;
}
