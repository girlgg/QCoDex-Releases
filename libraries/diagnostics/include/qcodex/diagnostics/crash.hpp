#pragma once
#include <string_view>

namespace qcodex::diagnostics {
    /**
     * @brief 安装独立进程故障记录入口，不参与正常退出流程。
     */
    void install_crash_handlers() noexcept;

    [[noreturn]] void fatal(std::string_view reason) noexcept;
} // namespace qcodex::diagnostics
