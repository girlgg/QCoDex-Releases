#include <qcodex/update/portable.hpp>
#include <qcodex/io/atomic_file.hpp>
#include <algorithm>
#include <charconv>
#include <fstream>
#include <format>

namespace qcodex::update {
    namespace {
        constexpr char authorization[] = "QCoDex portable update 1";

        std::wstring quote(std::wstring_view argument) {
            std::wstring output = L"\"";
            std::size_t slashes = 0;
            for (const auto ch : argument) {
                if (ch == L'\\') {
                    ++slashes;
                    continue;
                }
                output.append(ch == L'\"' ? slashes * 2 + 1 : slashes, L'\\');
                slashes = 0;
                output += ch;
            }
            output.append(slashes * 2, L'\\');
            output += L'\"';
            return output;
        }

        bool acquire_run(const Layout &layout, io::FileLock &lock, diagnostics::Failure &failure) {
            return io::FileLock::acquire(
                layout.state() / L"run.lock", lock, failure, {}, io::LockPolicy::try_once, io::LockMode::shared);
        }
    }

    bool parse_version(std::string_view text, Version &version) {
        for (std::size_t index = 0; index < version.size(); ++index) {
            const auto end = text.find('.');
            const auto part = text.substr(0, end);
            if (part.empty() || (part.size() > 1 && part[0] == '0') || (end == text.npos) != (index == 2)) {
                return false;
            }
            const auto converted = std::from_chars(part.data(), part.data() + part.size(), version[index]);
            if (converted.ec != std::errc{} || converted.ptr != part.data() + part.size()) {
                return false;
            }
            if (end != text.npos) {
                text.remove_prefix(end + 1);
            }
        }
        return true;
    }

    void CloseHandle::operator()(void *handle) const noexcept {
        ::CloseHandle(handle);
    }

    std::filesystem::path Layout::binary(std::string_view release, std::wstring_view filename) const {
        return root / L"versions" / release / filename;
    }

    std::filesystem::path Layout::state() const {
        return root / L"updates";
    }

    std::filesystem::path Layout::staged(std::string_view release) const {
        return state() / (std::string(release) + ".staged");
    }

    std::filesystem::path executable_path(HANDLE process) {
        std::wstring path(32768, L'\0');
        DWORD size = static_cast<DWORD>(path.size());
        if (!QueryFullProcessImageNameW(process ? process : GetCurrentProcess(), 0, path.data(), &size)) {
            return {};
        }
        path.resize(size);
        return path;
    }

    Layout installed_layout() {
        const auto directory = executable_path().parent_path();
        const auto versions = directory.parent_path();
        std::error_code error;
        if (versions.filename() != L"versions" ||
            !std::filesystem::is_regular_file(versions.parent_path() / L"active-version", error)) {
            return {};
        }
        const auto name = directory.filename().string();
        Version ordinal;
        return parse_version(name, ordinal) ? Layout{versions.parent_path(), name} : Layout{};
    }

    bool active_version(const Layout &layout, std::string &version, diagnostics::Failure &failure) {
        std::ifstream input(layout.root / L"active-version", std::ios::binary);
        std::array<char, 64> buffer{};
        input.read(buffer.data(), buffer.size());
        const auto count = input.gcount();
        std::string_view text(buffer.data(), static_cast<std::size_t>(count));
        if (text.ends_with('\n')) {
            text.remove_suffix(1);
        }
        Version ordinal;
        if (!input.eof() || !parse_version(text, ordinal)) {
            failure = {"portable_version", "无法读取便携包的当前版本记录"};
            return false;
        }
        version = text;
        return true;
    }

    bool has_pending(const Layout &layout) {
        std::error_code error;
        return std::filesystem::exists(layout.state() / L"pending.json", error) || bool(error);
    }

    diagnostics::Failure windows_failure(const char *code, DWORD error) {
        return {code, std::format("{} (Win32 {})", code, error)};
    }

    bool start_process(const std::filesystem::path &executable,
        std::span<const std::wstring> arguments,
        std::span<const HANDLE> inherited,
        bool forward_console,
        DWORD flags,
        Handle &process,
        diagnostics::Failure &failure) {
        std::wstring command = quote(executable.native());
        for (const auto &argument : arguments) {
            command += L" " + quote(argument);
        }
        std::vector<HANDLE> handles(inherited.begin(), inherited.end());
        std::array<Handle, 3> streams;
        STARTUPINFOEXW startup{};
        startup.StartupInfo.cb = sizeof(STARTUPINFOW);
        if (forward_console) {
            const std::array<DWORD, 3> identifiers{STD_INPUT_HANDLE, STD_OUTPUT_HANDLE, STD_ERROR_HANDLE};
            for (std::size_t index = 0; index < streams.size(); ++index) {
                const auto stream = GetStdHandle(identifiers[index]);
                HANDLE duplicate = nullptr;
                if (stream && stream != INVALID_HANDLE_VALUE) {
                    if (!DuplicateHandle(GetCurrentProcess(),
                            stream,
                            GetCurrentProcess(),
                            &duplicate,
                            0,
                            TRUE,
                            DUPLICATE_SAME_ACCESS)) {
                        failure = windows_failure("portable_console", GetLastError());
                        return false;
                    }
                    handles.push_back(duplicate);
                    streams[index].reset(duplicate);
                }
            }
            startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
            startup.StartupInfo.hStdInput = streams[0].get();
            startup.StartupInfo.hStdOutput = streams[1].get();
            startup.StartupInfo.hStdError = streams[2].get();
        }
        std::vector<std::byte> attributes;
        if (!handles.empty()) {
            SIZE_T length = 0;
            InitializeProcThreadAttributeList(nullptr, 1, 0, &length);
            attributes.resize(length);
            startup.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attributes.data());
            if (!InitializeProcThreadAttributeList(startup.lpAttributeList, 1, 0, &length)) {
                failure = windows_failure("portable_startup", GetLastError());
                return false;
            }
            if (!UpdateProcThreadAttribute(startup.lpAttributeList,
                    0,
                    PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                    handles.data(),
                    handles.size() * sizeof(HANDLE),
                    nullptr,
                    nullptr)) {
                failure = windows_failure("portable_handles", GetLastError());
                DeleteProcThreadAttributeList(startup.lpAttributeList);
                return false;
            }
            startup.StartupInfo.cb = sizeof(startup);
            flags |= EXTENDED_STARTUPINFO_PRESENT;
        }
        PROCESS_INFORMATION information{};
        const auto started = CreateProcessW(executable.c_str(),
            command.data(),
            nullptr,
            nullptr,
            !handles.empty(),
            flags,
            nullptr,
            nullptr,
            &startup.StartupInfo,
            &information);
        const auto error = GetLastError();
        if (startup.lpAttributeList) {
            DeleteProcThreadAttributeList(startup.lpAttributeList);
        }
        if (!started) {
            failure = windows_failure("portable_launch", error);
            return false;
        }
        ::CloseHandle(information.hThread);
        process.reset(information.hProcess);
        return true;
    }

    bool process_is(HANDLE handle, const std::filesystem::path &expected) {
        std::error_code error;
        return handle && GetProcessId(handle) && std::filesystem::equivalent(executable_path(handle), expected, error);
    }

    Handle inheritable_process_handle() {
        return Handle(OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, TRUE, GetCurrentProcessId()));
    }

    std::wstring handle_argument(HANDLE handle) {
        return std::to_wstring(reinterpret_cast<std::uintptr_t>(handle));
    }

    Handle parse_inherited_handle(std::wstring_view text) {
        std::uintptr_t value = 0;
        for (const auto ch : text) {
            if (ch < L'0' || ch > L'9' || value > (UINTPTR_MAX - (ch - L'0')) / 10) {
                return {};
            }
            value = value * 10 + (ch - L'0');
        }
        const auto handle = reinterpret_cast<HANDLE>(value);
        DWORD flags = 0;
        if (!value || !GetHandleInformation(handle, &flags) || !(flags & HANDLE_FLAG_INHERIT) ||
            !SetHandleInformation(handle, HANDLE_FLAG_INHERIT, 0)) {
            return {};
        }
        return Handle(handle);
    }

    bool start_updater(const Layout &layout,
        std::string_view version,
        const std::filesystem::path &data_root,
        bool chinese,
        Handle &process,
        diagnostics::Failure &failure) {
        const auto parent = inheritable_process_handle();
        HANDLE read_pipe = nullptr, write_pipe = nullptr;
        SECURITY_ATTRIBUTES security{sizeof(security), nullptr, TRUE};
        const Handle ready(CreateEventW(&security, TRUE, FALSE, nullptr));
        if (!parent || !ready || !CreatePipe(&read_pipe, &write_pipe, &security, 0)) {
            failure = windows_failure("update_session", GetLastError());
            return false;
        }
        const Handle reader(read_pipe), writer(write_pipe);
        DWORD count = 0;
        if (!WriteFile(writer.get(), authorization, sizeof(authorization), &count, nullptr) ||
            count != sizeof(authorization)) {
            failure = windows_failure("update_session", GetLastError());
            return false;
        }
        const std::array<std::wstring, 7> arguments{L"--qcodex-update-session",
            handle_argument(parent.get()),
            handle_argument(reader.get()),
            {version.begin(), version.end()},
            data_root.native(),
            chinese ? L"zh" : L"en",
            handle_argument(ready.get())};
        const std::array<HANDLE, 3> handles{parent.get(), reader.get(), ready.get()};
        if (!start_process(
                layout.binary(layout.version, L"QCoDex-Updater.exe"), arguments, handles, false, 0, process, failure)) {
            return false;
        }
        const std::array<HANDLE, 2> startup{ready.get(), process.get()};
        if (WaitForMultipleObjects(2, startup.data(), FALSE, 8000) != WAIT_OBJECT_0) {
            TerminateProcess(process.get(), ERROR_CANCELLED);
            failure = {"update_session", "更新器没有确认启动，请重新打开更新对话框后重试"};
            return false;
        }
        return true;
    }

    bool updater_authorization(const Layout &layout, HANDLE parent, HANDLE pipe, std::wstring_view version) {
        if (layout.root.empty() || !pipe || GetFileType(pipe) != FILE_TYPE_PIPE) {
            return false;
        }
        const bool authorized = version.empty()
            ? process_is(parent, layout.root / L"QCoDex.exe") || process_is(parent, layout.root / L"QCoDex-Cmd.exe")
            : process_is(parent, layout.binary(layout.version, L"QCoDex.exe")) ||
                process_is(parent, layout.binary(layout.version, L"QCoDex-Cmd.exe"));
        if (!authorized) {
            return false;
        }
        DWORD available = 0, count = 0;
        char input[sizeof(authorization)]{};
        return PeekNamedPipe(pipe, nullptr, 0, nullptr, &available, nullptr) && available == sizeof(input) &&
            ReadFile(pipe, input, sizeof(input), &count, nullptr) && count == sizeof(input) &&
            std::ranges::equal(input, authorization);
    }

    bool enter_product(const Layout &layout,
        int &argc,
        wchar_t **argv,
        Trial &trial,
        io::FileLock &lease,
        diagnostics::Failure &failure) {
        if (layout.root.empty()) {
            return true;
        }
        std::error_code error;
        std::filesystem::create_directories(layout.state(), error);
        if (error) {
            failure = {"update_state", error.message()};
            return false;
        }
        std::string current;
        if (!active_version(layout, current, failure)) {
            return false;
        }
        if (argc >= 5 && std::wstring_view(argv[1]) == L"--qcodex-trial-session") {
            trial.owner = parse_inherited_handle(argv[2]);
            trial.ready = parse_inherited_handle(argv[3]);
            trial.committed = parse_inherited_handle(argv[4]);
            if (!trial.ready || !trial.committed || current == layout.version || !has_pending(layout) ||
                !process_is(trial.owner.get(), layout.binary(current, L"QCoDex-Updater.exe"))) {
                failure = {"update_trial", "无效的 QCoDex 更新试启动会话"};
                return false;
            }
            std::move(argv + 5, argv + argc + 1, argv + 1);
            argc -= 4;
            return io::FileLock::acquire(layout.state() / L"trial.lock",
                trial.lease,
                failure,
                {},
                io::LockPolicy::try_once,
                io::LockMode::shared);
        }
        if (!acquire_run(layout, lease, failure) || !active_version(layout, current, failure)) {
            return false;
        }
        if (has_pending(layout) || current != layout.version) {
            failure = {"update_pending", "请通过便携包根目录的 QCoDex 启动入口继续"};
            return false;
        }
        return true;
    }

    bool finish_trial(const Layout &layout, Trial &trial, io::FileLock &lease, diagnostics::Failure &failure) {
        const std::array<HANDLE, 2> handles{trial.committed.get(), trial.owner.get()};
        if (!SetEvent(trial.ready.get()) || WaitForMultipleObjects(2, handles.data(), FALSE, 180000) != WAIT_OBJECT_0) {
            failure = {"update_trial", "新版未收到更新提交确认"};
            return false;
        }
        trial = {};
        return acquire_run(layout, lease, failure);
    }

    bool write_record(const std::filesystem::path &path, std::string_view text, diagnostics::Failure &failure) {
        return io::publish_atomically(path, std::as_bytes(std::span(text)), failure);
    }
}
