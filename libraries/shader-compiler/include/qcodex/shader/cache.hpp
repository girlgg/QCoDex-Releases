#pragma once
#include <qcodex/shader/compiler.hpp>
#include <qcodex/jobs/executor.hpp>
#include <qcodex/cache/contracts.hpp>
#include <filesystem>
#include <span>

namespace qcodex::shader {
    /**
     * @brief CPU 编译产物缓存及准入统计；*_ns 为纳秒，不代表 GPU 或驱动缓存事件。
     */
    struct CompilationStatistics {
        /// @note 仅统计编译所有者尝试与 CPU 产物缓存，不代表 GPU / 驱动事件；合并等待和重试并非互斥的独立请求数。
        std::optional<std::size_t> maximum;
        std::size_t active = 0, peak_active = 0, tracked_entries = 0;
        /// @brief 完成结果的缓存引用估计成本（字节）；不含外部持有者、在途编译或分配器开销。
        std::uint64_t retained_bytes = 0;
        std::uint64_t admitted = 0, cache_hits = 0, cache_misses = 0, coalesced_waits = 0, retired_keys = 0;
        std::uint64_t completed = 0, failed = 0, cancelled = 0, admission_wait_ns = 0, shared_wait_ns = 0,
                      compile_ns = 0;
        std::uint64_t disk_hits = 0, disk_misses = 0, disk_invalid = 0, disk_writes = 0, disk_write_failures = 0,
                      disk_read_ns = 0, disk_write_ns = 0;
    };
    /**
     * @brief 应用拥有的 CPU 编译缓存；在途记录只存活至结算，完成结果由 Cache 按保留预算管理。
     * @note bind 在装配线程完成后才接受并发请求；关闭不与新请求或同步调用并发。
     * 析构在绑定 Executor 的 worker 之外执行，取消并等待 Scope 后释放状态。
     */
    class CompilerCache final {
    public:
        explicit CompilerCache(std::shared_ptr<memory::Budget>, std::filesystem::path disk_root = {});
        ~CompilerCache();
        CompilerCache(const CompilerCache &) = delete;
        CompilerCache &operator=(const CompilerCache &) = delete;
        /// @note 默认并发为 8，0 取消额外准入限制；同步编译在调用线程执行。
        void set_max_compilations(std::size_t);
        CompilationStatistics statistics() const;
        /// @brief 应用指定的可重建磁盘目录；构造后不变，不隐式创建或下载来源。
        const std::filesystem::path &storage_root() const;
        /** @brief 装配共享 CPU 池一次；异步入口合并完整键的在途工作，单个订阅者取消不影响其他需求，最后一个取消才终止共享编译。 */
        void bind(jobs::Executor &);
        jobs::Task<std::vector<SharedArtifact>> start_compile_many(
            std::vector<Request>, jobs::Priority priority = jobs::Priority::foreground);
        /**
         * @brief 调用线程执行或等待共享编译，取消撤销本调用的需求。
         * @note 只有最后一个需求取消才停止共享编译；仍有其他需求时，同步所有者完成共享工作后返回取消。
         * 析构结清绑定 Scope；调用者须保证同步调用不与缓存析构并发。
         */
        bool compile(const Request &,
            SharedArtifact &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {},
            const Progress &progress = {});
        /// @brief 在调用线程顺序编译，成功后一次发布全部结果；后台调度由调用者负责。
        bool compile_many(std::span<const Request>,
            std::vector<SharedArtifact> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {});

    private:
        struct Impl;
        std::shared_ptr<Impl> impl;
    };

}
