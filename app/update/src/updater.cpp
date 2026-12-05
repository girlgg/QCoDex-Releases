#include <qcodex/update/portable.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/serialization/json.hpp>
#include <commctrl.h>
#include <shellapi.h>
#include <fstream>
#include <mutex>
#include <thread>

namespace {
    using namespace qcodex;
    namespace fs = std::filesystem;

    struct Pending {
        std::string from, to, data, previous;
        bool snapshot = false;
        struct glaze {
            using T = Pending;
            static constexpr auto value = glz::object(
                "from", &T::from, "to", &T::to, "data", &T::data, "previous", &T::previous, "snapshot", &T::snapshot);
        };
    };
    constexpr std::array database_files{L"qcodex.sqlite3", L"qcodex.sqlite3-wal", L"qcodex.sqlite3-journal"};

    struct Status {
        std::wstring text;
        std::uint64_t completed = 0, total = 0;
        bool can_cancel = true, done = false, success = false, can_launch = false;
    };

    struct Window {
        update::Layout layout;
        fs::path resume_data;
        bool chinese = false, recovery = false;
        std::mutex mutex;
        Status status;
        std::stop_source cancellation;
        HWND handle = nullptr, detail = nullptr, bar = nullptr, button = nullptr, log = nullptr;

        const wchar_t *text(const wchar_t *en, const wchar_t *zh) const {
            return chinese ? zh : en;
        }

        void set(Status next) {
            {
                const std::lock_guard lock(mutex);
                status = std::move(next);
            }
            PostMessageW(handle, WM_APP, 0, 0);
        }
    };

    bool record(const update::Layout &layout, const Pending &pending, diagnostics::Failure &failure) {
        std::string json;
        if (glz::write_json(pending, json)) {
            failure = {"update_record", "无法编码更新记录"};
            return false;
        }
        return update::write_record(layout.state() / L"pending.json", json, failure);
    }

    bool read_record(const update::Layout &layout, Pending &pending, fs::path &data, diagnostics::Failure &failure) {
        std::ifstream input(layout.state() / L"pending.json", std::ios::binary);
        std::string buffer(256 * 1024, '\0');
        input.read(buffer.data(), buffer.size());
        update::Version from, to, previous;
        if (!input.eof() || glz::read_json(pending, std::string_view(buffer.data(), input.gcount())) ||
            !update::parse_version(pending.from, from) || !update::parse_version(pending.to, to) || to <= from ||
            (!pending.previous.empty() && (!update::parse_version(pending.previous, previous) || previous >= from)) ||
            !io::decode_path(pending.data, data, failure) || !data.is_absolute()) {
            failure = {"update_record", "无效的中断更新记录"};
            return false;
        }
        return true;
    }

    bool checked_copy(const fs::path &from, const fs::path &to, diagnostics::Failure &failure) {
        const auto attributes = GetFileAttributesW(from.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES ||
            attributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) {
            failure = {"update_snapshot", "升级快照要求普通本地文件"};
            return false;
        }
        if (!CopyFileW(from.c_str(), to.c_str(), FALSE)) {
            failure = update::windows_failure("update_copy", GetLastError());
            return false;
        }
        const auto raw = CreateFileW(to.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        const update::Handle file(raw == INVALID_HANDLE_VALUE ? nullptr : raw);
        if (!file || !FlushFileBuffers(file.get())) {
            failure = update::windows_failure("update_flush", GetLastError());
            return false;
        }
        return true;
    }

    bool copy_config(const fs::path &source, const fs::path &destination, diagnostics::Failure &failure) {
        const auto attributes = GetFileAttributesW(source.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES && GetLastError() == ERROR_FILE_NOT_FOUND) {
            return true;
        }
        if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY) ||
            attributes & FILE_ATTRIBUTE_REPARSE_POINT) {
            failure = {"update_snapshot", "配置快照要求普通本地目录"};
            return false;
        }
        std::error_code error;
        fs::create_directory(destination, error);
        for (auto entry = fs::recursive_directory_iterator(source, error);
            !error && entry != fs::recursive_directory_iterator();
            entry.increment(error)) {
            const auto &path = entry->path();
            const auto target = destination / path.lexically_relative(source);
            const auto type = GetFileAttributesW(path.c_str());
            if (type != INVALID_FILE_ATTRIBUTES && !(type & FILE_ATTRIBUTE_REPARSE_POINT) &&
                type & FILE_ATTRIBUTE_DIRECTORY) {
                fs::create_directory(target, error);
            } else if (!checked_copy(path, target, failure)) {
                return false;
            }
        }
        if (error) {
            failure = {"update_snapshot", error.message()};
            return false;
        }
        return true;
    }

    bool snapshot(const update::Layout &layout, const fs::path &data, diagnostics::Failure &failure) {
        const auto backup = layout.state() / L"backup";
        if (!update::remove_managed_tree(backup, layout.state(), failure)) {
            return false;
        }
        std::error_code error;
        fs::create_directory(backup, error);
        if (error) {
            failure = {"update_snapshot", error.message()};
            return false;
        }
        if (!copy_config(layout.root / L"config", backup / L"config", failure)) {
            return false;
        }
        for (const auto filename : database_files) {
            const bool present = fs::exists(data / filename, error);
            if (error) {
                failure = {"update_snapshot", error.message()};
                return false;
            }
            if (present && !checked_copy(data / filename, backup / filename, failure)) {
                return false;
            }
        }
        return true;
    }

    bool restore(const update::Layout &layout, const fs::path &data, diagnostics::Failure &failure) {
        const auto backup = layout.state() / L"backup";
        const auto scratch = layout.state() / L"restore-config";
        const auto replaced = layout.state() / L"trial-config";
        std::error_code error;
        if (!fs::is_directory(backup, error)) {
            failure = {"update_restore", "找不到更新前的数据快照"};
            return false;
        }
        if (!update::remove_managed_tree(scratch, layout.state(), failure) ||
            !copy_config(backup / L"config", scratch, failure) ||
            !update::remove_managed_tree(replaced, layout.state(), failure)) {
            return false;
        }
        if (fs::exists(layout.root / L"config", error)) {
            fs::rename(layout.root / L"config", replaced, error);
        }
        if (!error && fs::exists(scratch, error)) {
            fs::rename(scratch, layout.root / L"config", error);
        }
        if (error) {
            failure = {"update_restore", error.message()};
            return false;
        }
        for (const auto filename : database_files) {
            if (fs::exists(backup / filename, error)) {
                if (!checked_copy(backup / filename, data / filename, failure)) {
                    return false;
                }
            } else if (!error) {
                fs::remove(data / filename, error);
            }
            if (error) {
                failure = {"update_restore", error.message()};
                return false;
            }
        }
        fs::remove(data / L"qcodex.sqlite3-shm", error);
        if (error) {
            failure = {"update_restore", error.message()};
        }
        return !error;
    }

    bool finish_record(const update::Layout &layout, diagnostics::Failure &failure) {
        std::error_code error;
        fs::remove(layout.state() / L"pending.json", error);
        if (error) {
            failure = {"update_record", error.message()};
            return false;
        }
        for (const auto name : {L"backup", L"trial-config", L"restore-config"}) {
            diagnostics::Failure ignored;
            update::remove_managed_tree(layout.state() / name, layout.state(), ignored);
        }
        return true;
    }

    bool finish_commit(const update::Layout &layout, const Pending &pending, diagnostics::Failure &failure) {
        if (!update::write_record(layout.state() / L"previous-version", pending.from + '\n', failure)) {
            return false;
        }
        if (!pending.previous.empty()) {
            const auto older = layout.root / L"versions" / pending.previous;
            diagnostics::Failure cleanup;
            if (update::verify_payload(older, pending.previous, {}, cleanup)) {
                update::remove_managed_tree(older, layout.root / L"versions", cleanup);
            }
        }
        std::error_code error;
        fs::remove(layout.state() / (pending.to + ".ready"), error);
        return finish_record(layout, failure);
    }

    bool recover(Window &ui, const Pending &pending, const fs::path &data, diagnostics::Failure &failure) {
        std::string active;
        if (!update::active_version(ui.layout, active, failure)) {
            return false;
        }
        if (active == pending.to) {
            return finish_commit(ui.layout, pending, failure);
        }
        if (active != pending.from) {
            failure = {"update_recovery", "当前版本与待恢复事务不一致"};
            return false;
        }
        ui.set({ui.text(L"Restoring the previous version…", L"正在恢复旧版…"), 0, 0, false});
        if (pending.snapshot && !restore(ui.layout, data, failure)) {
            return false;
        }
        if (pending.snapshot) {
            const auto installed = ui.layout.root / L"versions" / pending.to;
            const auto staged = ui.layout.staged(pending.to);
            std::error_code error;
            if (fs::exists(installed, error) && !fs::exists(staged, error) && !error) {
                fs::rename(installed, staged, error);
            }
            if (error) {
                failure = {"update_restore", error.message()};
                return false;
            }
        }
        return finish_record(ui.layout, failure);
    }

    bool trial(Window &ui,
        const Pending &pending,
        const fs::path &data,
        update::Handle &process,
        update::Handle &committed,
        diagnostics::Failure &failure) {
        SECURITY_ATTRIBUTES security{sizeof(security), nullptr, TRUE};
        const update::Handle ready(CreateEventW(&security, TRUE, FALSE, nullptr));
        committed.reset(CreateEventW(&security, TRUE, FALSE, nullptr));
        const auto owner = update::inheritable_process_handle();
        if (!ready || !committed || !owner) {
            failure = update::windows_failure("update_trial", GetLastError());
            return false;
        }
        const std::array arguments{std::wstring(L"--qcodex-trial-session"),
            update::handle_argument(owner.get()),
            update::handle_argument(ready.get()),
            update::handle_argument(committed.get()),
            std::wstring(L"--data-root"),
            data.native()};
        const std::array<HANDLE, 3> inherited{owner.get(), ready.get(), committed.get()};
        if (!update::start_process(
                ui.layout.binary(pending.to, L"QCoDex.exe"), arguments, inherited, false, 0, process, failure)) {
            return false;
        }
        const std::array<HANDLE, 2> events{process.get(), ready.get()};
        if (WaitForMultipleObjects(2, events.data(), FALSE, 120000) != WAIT_OBJECT_0 + 1) {
            failure = {"update_trial", "新版未能完成工作区初始化。请查看 data/logs 下的产品日志。"};
            return false;
        }
        return true;
    }

    bool apply(Window &ui, std::string version, fs::path data, HANDLE parent, diagnostics::Failure &failure) {
        auto &layout = ui.layout;
        const auto stop = ui.cancellation.get_token();
        io::FileLock install_lock, run_lock, data_lock, trial_lock;
        if (!io::FileLock::acquire(
                layout.state() / L"install.lock", install_lock, failure, stop, io::LockPolicy::try_once)) {
            return false;
        }
        Pending pending;
        if (ui.recovery) {
            if (!update::has_pending(layout)) {
                return true;
            }
            if (!read_record(layout, pending, data, failure)) {
                return false;
            }
        } else {
            update::Version current, next;
            if (!update::active_version(layout, pending.from, failure) || pending.from != layout.version ||
                update::has_pending(layout) || !update::parse_version(pending.from, current) ||
                !update::parse_version(version, next) || next <= current || !data.is_absolute()) {
                if (failure.code.empty()) {
                    failure = {"update_version", "更新计划已失效，请从 QCoDex 重新检查更新"};
                }
                return false;
            }
            pending.to = version;
            std::ifstream predecessor(layout.state() / L"previous-version", std::ios::binary);
            std::array<char, 64> previous{};
            predecessor.getline(previous.data(), previous.size());
            update::Version prior;
            if (predecessor && update::parse_version(previous.data(), prior) && prior < current) {
                pending.previous = previous.data();
            }
            if (!io::encode_path(data, pending.data, failure)) {
                return false;
            }
            const auto destination = layout.root / L"versions" / pending.to;
            std::error_code error;
            if (fs::exists(destination, error) || error) {
                failure = {"update_destination", "目标版本目录已存在或不可访问"};
                return false;
            }
            ui.set({ui.text(L"Verifying the staged package…", L"正在核验暂存包…")});
            if (!update::verify_payload(layout.staged(version),
                    version,
                    [&](auto done, auto total) {
                ui.set({ui.text(L"Verifying the staged package…", L"正在核验暂存包…"), done, total});
            },
                    failure,
                    stop) ||
                !record(layout, pending, failure)) {
                return false;
            }
        }

        ui.set({ui.text(L"Waiting for QCoDex and its console sessions to close…", L"等待 QCoDex 和命令行会话退出…")});
        if (!ui.recovery) {
            while (WaitForSingleObject(parent, 100) == WAIT_TIMEOUT && !stop.stop_requested()) {
            }
        }
        if (stop.stop_requested() || !io::FileLock::acquire(layout.state() / L"run.lock", run_lock, failure, stop) ||
            !io::FileLock::acquire(layout.state() / L"trial.lock", trial_lock, failure, stop) ||
            !io::FileLock::acquire(data / L"portable-update.lock", data_lock, failure, stop)) {
            if (!ui.recovery) {
                diagnostics::Failure cleanup;
                if (!finish_record(layout, cleanup)) {
                    failure = cleanup;
                }
            }
            if (failure.code.empty()) {
                failure = {"cancelled", "已取消更新"};
            }
            return false;
        }
        if (ui.recovery) {
            return recover(ui, pending, data, failure);
        }

        ui.set({ui.text(L"Backing up configuration and database…", L"正在备份配置和数据库…"), 0, 0, false});
        update::Handle candidate, committed;
        bool success = snapshot(layout, data, failure);
        if (success) {
            pending.snapshot = true;
            success = record(layout, pending, failure);
        }
        if (success) {
            ui.set({ui.text(L"Installing the complete new version…", L"正在安装完整新版…"), 0, 0, false});
            std::error_code error;
            fs::rename(layout.staged(version), layout.root / L"versions" / version, error);
            if (error) {
                failure = {"update_install", error.message()};
                success = false;
            }
        }
        if (success) {
            ui.set({ui.text(L"Starting the new version…", L"正在启动新版…"), 0, 0, false});
            trial_lock = {};
            success = trial(ui, pending, data, candidate, committed, failure) &&
                update::write_record(layout.root / L"active-version", version + '\n', failure);
        }
        if (success) {
            diagnostics::Failure cleanup;
            finish_commit(layout, pending, cleanup);
            run_lock = {};
            data_lock = {};
            SetEvent(committed.get());
            return true;
        }
        if (candidate && WaitForSingleObject(candidate.get(), 0) == WAIT_TIMEOUT) {
            TerminateProcess(candidate.get(), ERROR_CANCELLED);
            WaitForSingleObject(candidate.get(), INFINITE);
        }
        diagnostics::Failure rollback;
        if (!recover(ui, pending, data, rollback)) {
            failure = rollback;
        }
        return false;
    }

    LRESULT CALLBACK window_proc(HWND handle, UINT message, WPARAM wparam, LPARAM lparam) {
        if (message == WM_NCCREATE) {
            const auto *create = reinterpret_cast<CREATESTRUCTW *>(lparam);
            SetWindowLongPtrW(handle, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        }
        auto *ui = reinterpret_cast<Window *>(GetWindowLongPtrW(handle, GWLP_USERDATA));
        if (!ui) {
            return DefWindowProcW(handle, message, wparam, lparam);
        }
        if (message == WM_APP) {
            const std::lock_guard lock(ui->mutex);
            const auto &status = ui->status;
            SetWindowTextW(ui->detail, status.text.c_str());
            if (status.total) {
                SendMessageW(ui->bar, PBM_SETMARQUEE, FALSE, 0);
                SetWindowLongPtrW(ui->bar, GWL_STYLE, GetWindowLongPtrW(ui->bar, GWL_STYLE) & ~PBS_MARQUEE);
                SendMessageW(ui->bar, PBM_SETPOS, 100 * status.completed / status.total, 0);
            } else {
                SetWindowLongPtrW(ui->bar, GWL_STYLE, GetWindowLongPtrW(ui->bar, GWL_STYLE) | PBS_MARQUEE);
                SendMessageW(ui->bar, PBM_SETMARQUEE, !status.done, 30);
            }
            if (status.done && status.success) {
                DestroyWindow(handle);
                return 0;
            }
            SetWindowTextW(ui->button,
                status.can_launch ? ui->text(L"Open previous version", L"打开旧版")
                    : status.done ? ui->text(L"Close", L"关闭")
                                  : ui->text(L"Cancel", L"取消"));
            EnableWindow(ui->button, status.can_cancel || status.done);
            ShowWindow(ui->log, status.done ? SW_SHOW : SW_HIDE);
            return 0;
        }
        if (message == WM_COMMAND && LOWORD(wparam) == 2) {
            ShellExecuteW(
                handle, L"open", (ui->layout.state() / L"update.log").c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            return 0;
        }
        if (message == WM_CLOSE || (message == WM_COMMAND && LOWORD(wparam) == 1)) {
            const std::lock_guard lock(ui->mutex);
            if (ui->status.done) {
                if (message == WM_COMMAND && ui->status.can_launch) {
                    const std::array<std::wstring, 2> arguments{L"--data-root", ui->resume_data.native()};
                    update::Handle process;
                    diagnostics::Failure failure;
                    if (!update::start_process(
                            ui->layout.root / L"QCoDex.exe", arguments, {}, false, 0, process, failure)) {
                        SetWindowTextW(
                            ui->detail, ui->text(L"Could not start the previous version.", L"无法启动旧版。"));
                        return 0;
                    }
                }
                DestroyWindow(handle);
            } else if (ui->status.can_cancel) {
                ui->cancellation.request_stop();
                EnableWindow(ui->button, FALSE);
            }
            return 0;
        }
        if (message == WM_DESTROY) {
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(handle, message, wparam, lparam);
    }

    bool open_window(Window &ui, HINSTANCE instance, std::wstring_view version) {
        INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_PROGRESS_CLASS};
        InitCommonControlsEx(&controls);
        WNDCLASSW window{};
        window.lpfnWndProc = window_proc;
        window.hInstance = instance;
        window.hCursor = LoadCursor(nullptr, IDC_ARROW);
        window.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
        window.lpszClassName = L"QCoDex.Updater";
        RegisterClassW(&window);
        ui.handle = CreateWindowExW(WS_EX_DLGMODALFRAME,
            window.lpszClassName,
            ui.text(L"QCoDex Update", L"QCoDex 更新"),
            WS_CAPTION | WS_SYSMENU,
            CW_USEDEFAULT,
            CW_USEDEFAULT,
            500,
            216,
            nullptr,
            nullptr,
            instance,
            &ui);
        if (!ui.handle) {
            return false;
        }
        const auto child = [&](const wchar_t *type,
                               const wchar_t *text,
                               DWORD style,
                               int x,
                               int y,
                               int width,
                               int height,
                               INT_PTR id = 0) {
            auto control = CreateWindowExW(0,
                type,
                text,
                WS_CHILD | WS_VISIBLE | style,
                x,
                y,
                width,
                height,
                ui.handle,
                reinterpret_cast<HMENU>(id),
                instance,
                nullptr);
            SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), TRUE);
            return control;
        };
        auto heading = std::wstring(ui.layout.version.begin(), ui.layout.version.end());
        heading +=
            version.empty() ? ui.text(L" · Recovering update", L" · 正在恢复更新") : L" → " + std::wstring(version);
        child(L"STATIC", heading.c_str(), 0, 18, 16, 452, 22);
        ui.detail = child(L"STATIC", ui.text(L"Preparing update…", L"正在准备更新…"), 0, 18, 45, 452, 55);
        ui.bar = child(PROGRESS_CLASSW, L"", PBS_MARQUEE, 18, 107, 452, 17);
        ui.log = child(L"BUTTON", ui.text(L"View log", L"查看日志"), WS_TABSTOP, 18, 141, 107, 28, 2);
        ShowWindow(ui.log, SW_HIDE);
        ui.button = child(L"BUTTON", ui.text(L"Cancel", L"取消"), WS_TABSTOP, 310, 141, 160, 28, 1);
        ShowWindow(ui.handle, SW_SHOWNORMAL);
        return true;
    }
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    int argc = 0;
    const std::unique_ptr<wchar_t *, decltype(&LocalFree)> argv(
        CommandLineToArgvW(GetCommandLineW(), &argc), &LocalFree);
    if (!argv || argc != 8 || std::wstring_view(argv.get()[1]) != L"--qcodex-update-session") {
        return 0;
    }
    const auto layout = update::installed_layout();
    auto parent = update::parse_inherited_handle(argv.get()[2]);
    auto pipe = update::parse_inherited_handle(argv.get()[3]);
    auto ready = update::parse_inherited_handle(argv.get()[7]);
    const std::wstring_view version(argv.get()[4]);
    if (!ready || !update::updater_authorization(layout, parent.get(), pipe.get(), version)) {
        return 0;
    }
    Window ui;
    ui.layout = layout;
    ui.resume_data = argv.get()[5];
    ui.recovery = version.empty();
    ui.chinese = std::wstring_view(argv.get()[6]) == L"zh";
    if (!open_window(ui, instance, version) || !SetEvent(ready.get())) {
        return 1;
    }
    int code = 1;
    std::jthread work([&] {
        diagnostics::Failure failure;
        diagnostics::Failure conversion;
        std::string next;
        const bool success =
            io::encode_utf16(version, next, conversion) && apply(ui, next, ui.resume_data, parent.get(), failure);
        if (!conversion.code.empty()) {
            failure = conversion;
        }
        code = success ? 0 : 1;
        if (success) {
            ui.set({{}, 0, 0, false, true, true});
        } else {
            diagnostics::Failure log_failure;
            const auto *detail = std::get_if<std::string>(&failure.message.value());
            const auto diagnostic = failure.code + "\n" + (detail ? *detail : "") + '\n';
            update::write_record(layout.state() / L"update.log", diagnostic, log_failure);
            std::wstring message;
            if (!io::decode_utf8(detail && !detail->empty() ? *detail : failure.code, message, log_failure)) {
                message = ui.text(L"Update stopped. See the log for details.", L"更新已停止。请查看日志了解原因。");
            }
            ui.set({std::move(message), 0, 0, false, true, false, !update::has_pending(layout) && !ui.recovery});
        }
    });
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(ui.handle, &message)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    work.join();
    return code;
}
