#pragma once
#include <filesystem>
#include <memory>
#include <stop_token>
#include <qcodex/diagnostics/failure.hpp>

namespace qcodex::io {
    /**
     * @brief 跨进程锁冲突时等待（可取消）或仅尝试一次。
     */
    enum class LockPolicy {
        wait,
        try_once
    };
    /**
     * @brief 选择互斥写锁或共享读锁。
     */
    enum class LockMode {
        exclusive,
        shared
    };
    /**
     * @brief 持有跨进程文件锁，移动转移所有权，析构释放句柄。
     * @note sidecar 锁文件保持存在；释放时删除会让其他进程锁到另一个文件而失去协调。
     */
    class FileLock final {
    public:
        FileLock();
        /**
         * @brief 按策略和模式获取锁，成功后发布所有者；等待期间响应取消。
         */
        static bool acquire(const std::filesystem::path &,
            FileLock &,
            diagnostics::Failure &,
            std::stop_token = {},
            LockPolicy = LockPolicy::wait,
            LockMode = LockMode::exclusive);
        FileLock(FileLock &&) noexcept;
        FileLock &operator=(FileLock &&) noexcept;
        ~FileLock();
        FileLock(const FileLock &) = delete;
        FileLock &operator=(const FileLock &) = delete;

    private:
        struct Impl;
        explicit FileLock(std::unique_ptr<Impl>);
        std::unique_ptr<Impl> impl;
    };
}
