#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>
#include <functional>
#include <memory>

namespace qcodex::memory {
    /** @brief 启动内存配置；GiB 为 2^30 字节，GPU 为零时按实际 heap 自动选择。 */
    struct Configuration {
        double gpu_budget_gib = 0;
    };
    /// @brief 当前主机可继续提交的容量及可用物理内存，单位为字节。
    struct SystemHeadroom {
        std::uint64_t commit = 0, physical = 0;
    };
    /// @brief 取得一次 OS 采样，失败时不修改输出，调用方可沿用正常分配路径。
    bool system_headroom(SystemHeadroom &output) noexcept;
    /** @brief 各消费者独立的软工作目标，不构成 CPU 总量准入，也不预分配内存。
     * @note uint64_t 字段以字节计，size_t 字段为条目 / 连接 / 来源数量；gpu 为独立设备目标。
     */
    struct Policy {
        /// @brief 共享不可变缓存的 LRU 目标，与活动资源无关。
        std::uint64_t cache = 0;
        /// @brief SQLite 连接页缓存、观察连接及发布连接的独立目标。
        std::uint64_t connection = 32 * 1024 * 1024, observer = 2 * 1024 * 1024;
        std::uint64_t publication_connection = 256 * 1024 * 1024;
        /// @brief 未知来源的在途估计及调度软窗口；超大单项允许独占窗口。
        std::uint64_t preparation = 64 * 1024 * 1024, in_flight = 0;
        /// @brief 资产传递、数据库逻辑发布和 GPU 上传窗口各自的有界批次。
        std::uint64_t batch = 1024 * 1024, publication = 64 * 1024 * 1024, staging = 256 * 1024 * 1024;
        std::size_t cache_entries = 0, idle_connections = 0;
        std::uint64_t gpu = 0;
    };
    /** @brief 逻辑记账快照；reserved 是成本记录，estimated 是拥有对象估计值，used 是显式实测值。
     * @note 三者不可相加；used 可以超过 reserved（例如 SQLite 脏页）。不代表进程 RSS 或驱动块占用。
     */
    struct Statistics {
        std::uint64_t reserved = 0, estimated = 0, used = 0, peak = 0;
        /// @brief 拥有型共享资源与独占工作记录的成本；二者之和为 reserved，不是 RSS 分解。
        std::uint64_t resource_bytes = 0, workspace_bytes = 0;
        std::uint64_t pressure = 0, reclaimed = 0;
        std::uint64_t process_working_set = 0, process_private = 0, process_peak_working_set = 0;
    };
    struct State;
    /** @brief 共享预算内尚未分配的增量承诺，单位字节。与已分配的 Lease 分开统计。
     * @note 阶段转实后由持有者缩减，最终发布或最后持有者退出时结清。
     */
    class Commitment final {
    public:
        Commitment(const Commitment &) = delete;
        Commitment &operator=(const Commitment &) = delete;
        ~Commitment();
        /// @brief 在同一预算锁内核对系统余量和其他请求，失败保留原金额。零金额始终可结清。
        bool adjust(std::uint64_t bytes, std::uint64_t margin = 0);

    private:
        friend class Budget;
        explicit Commitment(std::shared_ptr<State> owner);
        std::shared_ptr<State> state;
        std::uint64_t pending = 0;
    };

    /** @brief 独占的一份资源成本记录；析构结清，移动转交不重复计费。 */
    class Lease final {
    public:
        Lease();
        ~Lease();
        Lease(Lease &&) noexcept;
        Lease &operator=(Lease &&) noexcept;
        Lease(const Lease &) = delete;
        explicit operator bool() const;
        std::uint64_t bytes() const;
        /// @brief 成本已随拥有型存储存活；用于区分临时准备与活动或缓存资源，不改变金额。
        void retain();
        /// @brief 更新该资源的实测或估计成本；不改变登记成本，不回收活动资源。
        void observe(std::uint64_t bytes, bool estimated = false);
        /// @brief 缓冲已释放或缩小时减少登记成本；不能增加金额，零金额仍可持有令牌。
        void shrink(std::uint64_t bytes);

    private:
        struct Account;
        std::unique_ptr<Account> account;
        explicit Lease(std::unique_ptr<Account>);
        friend class Budget;
    };
    /** @brief 回收注册的寿命令牌；析构结清正在执行的回调，调用方不可在自身回调内注销。 */
    class Reclaimer final {
    public:
        struct Callback;
        Reclaimer() = default;
        ~Reclaimer();
        Reclaimer(Reclaimer &&) noexcept;
        Reclaimer &operator=(Reclaimer &&) noexcept;
        Reclaimer(const Reclaimer &) = delete;

    private:
        std::shared_ptr<Callback> callback;
        explicit Reclaimer(std::shared_ptr<Callback>);
        friend class Budget;
    };
    /** @brief 共享 CPU 成本账本及显式空闲回收协调；不执行总量硬准入。
     * @note 成本登记不等待其他任务；显式回收回调在账本锁外执行，调用方不得持业务锁请求回收。
     */
    class Budget final {
    public:
        explicit Budget(Configuration);
        const Policy &policy() const;
        Statistics statistics() const;
        /// @brief 创建空的增量承诺，不影响普通资源成本登记。
        std::shared_ptr<Commitment> commitment() const;
        /** @brief 非阻塞登记资源成本；不因累计 CPU 占用拒绝正常读取。
         * @param[in] bytes 请求字节，可为零；不分配对应容量。
         * @param[out] lease 成功时替换，须随真实资源 / 工作缓冲存活；失败保留原租约。
         * @param[out] failure 仅实际登记失败时有效。
         */
        bool reserve(std::uint64_t bytes, Lease &lease, diagnostics::Failure &failure);
        /** @brief 更新同一资源的成本记录，只登记差额；调用方须独占该租约。 */
        bool grow(Lease &, std::uint64_t bytes, diagnostics::Failure &);
        /// @brief 按注册顺序请求回收；回调只回收当前允许的空闲资源，不能等待活动事务或 GPU。
        Reclaimer reclaimer(std::function<void()>, int order = 0);
        void reclaim();
        /** @brief 在首次发布前为共享不可变根附加租约；同一所有者再次登记复用原租约。
         * @note 返回的别名及其副本保持资源和租约；调用方须在向其他持有者发布前替换原指针。
         */
        template<class T> bool manage(std::shared_ptr<T> &value, std::uint64_t bytes, diagnostics::Failure &failure) {
            auto managed = own(value, bytes, failure);
            if (!managed) {
                return false;
            }
            value = std::shared_ptr<T>(std::move(managed), value.get());
            return true;
        }

        /** @brief 将准备租约转交给结果所有者；实际成本超过估计时非阻塞补齐差额，失败时原租约仍由调用方持有。
         * @note 调用方先声明租约，再声明工作缓冲 / 结果，使失败清理先销毁缓冲再结清成本。
         */
        template<class T>
        bool manage(std::shared_ptr<T> &value, std::uint64_t bytes, Lease &preparation, diagnostics::Failure &failure) {
            auto managed = own(value, bytes, failure, &preparation);
            if (!managed) {
                return false;
            }
            value = std::shared_ptr<T>(std::move(managed), value.get());
            return true;
        }

    private:
        std::shared_ptr<State> state;
        std::shared_ptr<const void> own(
            std::shared_ptr<const void>, std::uint64_t, diagnostics::Failure &, Lease * = nullptr);
    };
}
