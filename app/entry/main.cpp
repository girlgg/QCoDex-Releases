#include "runtime/launch.hpp"
#include <qcodex/diagnostics/crash.hpp>
#include <Windows.h>
#include <shellapi.h>
#include <memory>

namespace {
    struct ArgumentsDeleter {
        void operator()(wchar_t **value) const noexcept {
            LocalFree(value);
        }
    };
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    qcodex::diagnostics::install_crash_handlers();
    int argc = 0;
    const std::unique_ptr<wchar_t *, ArgumentsDeleter> arguments(CommandLineToArgvW(GetCommandLineW(), &argc));
    if (!arguments) {
        qcodex::diagnostics::fatal("could not read process arguments");
    }
    return qcodex::app::launch(argc, arguments.get());
}
