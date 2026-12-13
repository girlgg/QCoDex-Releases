#pragma once
#include <qcodex/application/catalog_loading.hpp>
#include <qcodex/application/notification.hpp>
#include <qcodex/jobs/executor.hpp>
#include <functional>
#include <map>
#include <utility>

namespace qcodex::application {
    /**
     * @brief 目录加载任务及 epoch / revision 的观察快照，保留实际已发布进度。
     */
    struct ScanSnapshot {
        jobs::TaskView task;
        NotificationTask notification;
        std::uint64_t epoch = 0, revision = 0;
        std::optional<source::SourceContext> installation;
        bool active = false, cancel_requested = false, background = false, directory_ready = false;
        catalog::CatalogProgress progress;
        std::map<std::string, std::uint64_t> publications;
        jobs::Outcome outcome;
        std::shared_ptr<const catalog::CatalogRefresh> result;
    };
    /// @brief 目录业务阶段的本地化说明，计数仍由实际业务进度提供。
    localization::Text catalog_progress_text(const catalog::CatalogProgress &);
    /**
     * @brief 名称订阅所需领域、类型和是否要求完整域覆盖。
     */
    struct NameDemand {
        std::string domain;
        std::vector<std::string> types;
        bool complete_domain = false;
    };
    /**
     * @brief 某生产者批次的名称读取结算与实际刷新报告。
     */
    struct NameSnapshot {
        jobs::TaskView task;
        std::uint64_t producer = 0, batch = 0, revision = 0;
        bool active = false;
        jobs::Outcome outcome;
        catalog::CatalogProgress progress;
        catalog::DisplayNameRefresh result;
        std::vector<std::string> active_sources;
    };
    /**
     * @brief 加载观察的可移动 RAII 订阅，析构释放登记。
     * @note 断开跳过尚未开始的通知，不等待在途回调；回调须拥有捕获数据或使用弱引用，投递后复核 epoch。
     */
    class LoadSubscription final {
    public:
        LoadSubscription() = default;
        LoadSubscription(std::uint64_t id, std::function<void()> release)
            : subscription_id(id), release(std::move(release)) {}
        ~LoadSubscription() {
            reset();
        }
        LoadSubscription(const LoadSubscription &) = delete;
        LoadSubscription &operator=(const LoadSubscription &) = delete;
        LoadSubscription(LoadSubscription &&other) noexcept
            : subscription_id(std::exchange(other.subscription_id, 0)), release(std::move(other.release)) {}
        LoadSubscription &operator=(LoadSubscription &&other) noexcept {
            if (this != &other) {
                reset();
                subscription_id = std::exchange(other.subscription_id, 0);
                this->release = std::move(other.release);
            }
            return *this;
        }
        void reset() {
            if (auto release = std::exchange(this->release, {})) {
                release();
            }
            subscription_id = 0;
        }
        std::uint64_t id() const {
            return subscription_id;
        }

    private:
        std::uint64_t subscription_id = 0;
        std::function<void()> release;
    };
    /**
     * @brief 当前来源目录与按需名称加载的会话所有者，关闭时结清借用工作。
     * @note 一个安装拥有目录扫描及领域需求；观察者先接收当前快照，再接收发布 worker 上的修订。观察者须自行投递到呈现线程，不能阻塞 worker。
     */
    class LoadSession final {
    public:
        LoadSession(const catalog::Service &, jobs::Executor &, const CatalogLoading &);
        ~LoadSession();
        /** @brief 切换当前安装；已有目录可立即接受按需名称请求，来源新鲜度仍由目录报告维护。
         * @param[in] plan 当前安装已结算的目录名称计划，只有冻结修订匹配时才复用。
         */
        void activate(std::optional<source::SourceContext>,
            bool directory_ready = false,
            std::shared_ptr<const catalog::DisplayNamePlan> plan = {});
        /// @brief 已提交词库变化时仅唤醒现有名称需求；目录加载及来源代次保持原样。
        void dictionary_changed();
        LoadSubscription subscribe_scan(std::function<void(const ScanSnapshot &)>);
        LoadSubscription subscribe_names(NameDemand, std::function<void(const NameSnapshot &)>);
        bool refresh(std::vector<std::filesystem::path>, std::optional<bool> with_names, bool background);
        void cancel();
        /// @brief 最终关闭时停止接收扫描与名称需求，并请求取消未完成工作。
        void request_shutdown();
        /// @brief 检查会话托管的后台任务是否已经结算。
        bool idle() const;
        void request_names(
            std::uint64_t subscription, std::vector<asset::DisplayNameTarget> priority, bool retry = false);
        void pause_names(std::uint64_t subscription);

    private:
        struct Impl;
        std::shared_ptr<Impl> impl;
    };
}

namespace qcodex::jobs {
    /** @brief 按需显示名称异步根任务的结算诊断。 */
    template<> struct CompletionTraits<catalog::DisplayNameRefresh> {
        static std::optional<diagnostics::Failure> failure(const catalog::DisplayNameRefresh &report) {
            if (report.cancelled) {
                return diagnostics::cancellation_failure();
            }
            if (report.failed || report.source_failures || !report.error.empty()) {
                return diagnostics::Failure{"display_names_failed",
                    report.error.empty() ? localization::Text(report.diagnostic) : report.error,
                    diagnostics::FailureKind::error,
                    {},
                    true};
            }
            return {};
        }
    };
}
