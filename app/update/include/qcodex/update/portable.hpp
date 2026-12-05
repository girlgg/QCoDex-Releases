#pragma once

#include <qcodex/io/file_lock.hpp>
#include <Windows.h>
#include <array>
#include <filesystem>
#include <functional>
#include <span>
#include <string>
#include <vector>

namespace qcodex::update {
    /// @brief 便携发布版本，按主、次、修订号数值比较。
    using Version = std::array<unsigned, 3>;
    bool parse_version(std::string_view text, Version &);

    /// @brief 独占持有 Windows 进程、事件或管道句柄。
    struct CloseHandle {
        void operator()(void *handle) const noexcept;
    };
    using Handle = std::unique_ptr<void, CloseHandle>;

    /// @brief 便携根路径及当前进程所在的程序版本；开发构建没有便携根。
    struct Layout {
        std::filesystem::path root;
        std::string version;

        std::filesystem::path binary(std::string_view version, std::wstring_view filename) const;
        std::filesystem::path state() const;
        std::filesystem::path staged(std::string_view version) const;
    };

    std::filesystem::path executable_path(HANDLE process = nullptr);
    Layout installed_layout();
    bool active_version(const Layout &, std::string &, diagnostics::Failure &);
    bool has_pending(const Layout &);

    /// @brief 启动指定绝对路径及参数；仅继承显式句柄和请求转发的标准流。
    bool start_process(const std::filesystem::path &executable,
        std::span<const std::wstring> arguments,
        std::span<const HANDLE> inherited,
        bool forward_console,
        DWORD flags,
        Handle &process,
        diagnostics::Failure &);
    bool process_is(HANDLE, const std::filesystem::path &);
    Handle inheritable_process_handle();
    std::wstring handle_argument(HANDLE);
    Handle parse_inherited_handle(std::wstring_view);

    /// @brief 启动新安装会话；空版本表示由程序入口恢复既有事务。
    bool start_updater(const Layout &,
        std::string_view version,
        const std::filesystem::path &data_root,
        bool chinese,
        Handle &process,
        diagnostics::Failure &);

    /// @brief 来自产品或启动入口的一次性授权；无效授权不会打开更新界面。
    bool updater_authorization(const Layout &, HANDLE parent, HANDLE pipe, std::wstring_view version);

    /// @brief 试启动参数和退出边界；提交前只初始化产品，不进入用户交互循环。
    struct Trial {
        Handle owner, ready, committed;
        io::FileLock lease;
    };
    bool enter_product(const Layout &, int &argc, wchar_t **argv, Trial &, io::FileLock &, diagnostics::Failure &);
    bool finish_trial(const Layout &, Trial &, io::FileLock &, diagnostics::Failure &);

    /// @brief 核验冻结 ZIP 后暂存完整版本；进度是已核验/总文件数，0 总量表示当前不可计量。
    using Progress = std::function<void(std::uint64_t, std::uint64_t)>;
    /// @brief 在重新检查发布时识别已核验并暂存的同一官方 ZIP。
    bool package_prepared(const Layout &, std::string_view version, std::string_view digest);
    bool prepare_package(const Layout &,
        std::string_view version,
        const std::filesystem::path &archive,
        std::uint64_t size,
        std::string_view sha256,
        const Progress &,
        diagnostics::Failure &,
        std::stop_token);
    bool verify_payload(const std::filesystem::path &,
        std::string_view version,
        const Progress &,
        diagnostics::Failure &,
        std::stop_token = {});

    /// @brief 活动版本和事务记录均通过同目录文件替换发布。
    bool write_record(const std::filesystem::path &, std::string_view, diagnostics::Failure &);
    bool remove_managed_tree(const std::filesystem::path &, const std::filesystem::path &owner, diagnostics::Failure &);
    diagnostics::Failure windows_failure(const char *code, DWORD error);
}
