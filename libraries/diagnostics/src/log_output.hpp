#pragma once
#include <Windows.h>
#include <atomic>
#include <string_view>

namespace qcodex::diagnostics::detail {
    /** @brief 普通记录串行写入；故障独占线程后绕过普通锁，复用同一进程文件。 */
    extern std::atomic<DWORD> crash_thread;
    void write_record(std::string_view record) noexcept;
    void write_fault(std::string_view text) noexcept;
    const wchar_t *fault_dump_path() noexcept;
    void flush_log() noexcept;
}
