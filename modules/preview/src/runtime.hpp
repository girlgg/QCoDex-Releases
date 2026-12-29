#pragma once
#include <qcodex/tasks/result.hpp>
#include <qcodex/preview/service.hpp>
#include <qcodex/jobs/executor.hpp>
#include <qcodex/catalog/service.hpp>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <functional>

namespace qcodex::preview::detail {
    /** @brief 装配时登记的实际工厂；处理器由具体工厂创建，不使用中央来源种类分发。 */
    struct RegisteredFactory : PreviewerInfo {
        std::function<bool(const Configuration &, Configuration &, diagnostics::Failure &)> normalize;
        std::function<bool(const catalog::Service &,
            const source::SourceContext &,
            const Request &,
            Snapshot &,
            diagnostics::Failure &,
            std::stop_token,
            const ReadProgressSink &)>
            read;
    };
    struct SessionState;
    struct Core {
        const catalog::Service &catalog_service;
        jobs::Executor &executor;
        std::vector<Binding> bindings;
        std::vector<RegisteredFactory> factories;
        const names::IDictionary &dictionary;
        std::atomic_bool closing = false;
        std::mutex mutex;
        std::vector<std::weak_ptr<SessionState>> sessions;
        jobs::TaskScope source_reads;
        jobs::TaskScope source_tasks;
        jobs::TaskScope image_reads;
        jobs::TaskScope image_tasks;
        Core(const catalog::Service &, jobs::Executor &, std::vector<Binding>, const names::IDictionary &);
        bool initialize(diagnostics::Failure &operation_failure);
        bool factory(std::string_view,
            const RegisteredFactory *&operation_output,
            diagnostics::Failure &operation_failure) const;
        bool validate(const source::SourceContext &,
            const asset::AssetRef &,
            catalog::CatalogEntry &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token) const;
        bool validate_origin(const source::SourceContext &,
            const Origin &,
            diagnostics::Failure &operation_failure,
            std::stop_token) const;
        bool inspect(const source::SourceContext &,
            const asset::AssetRef &,
            Support &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token) const;
        bool normalize(const source::SourceContext &,
            Request,
            Request &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        bool prepare(const source::SourceContext &,
            const Request &,
            std::uint64_t,
            std::uint64_t,
            std::shared_ptr<const Snapshot> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const ReadProgressSink &) const;
        bool adopt(const source::SourceContext &,
            const Request &,
            Source,
            std::uint64_t, std::uint64_t,
            std::shared_ptr<const Snapshot> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token) const;
    };
    /**
     * @brief 最新请求的领域状态；不拥有工作循环或线程池。
     * @note mutex 只保护状态、代次和事件；取消/Promise 结算必须捕获本代身份后在锁外执行。
     * Core 的 TaskScope 保留实际工作至结清；workers 仅供外部查询/等待，不在 Handle 析构中等待。
     */
    struct SessionState : std::enable_shared_from_this<SessionState> {
        struct Job {
            std::uint64_t generation;
            std::stop_source stop;
            jobs::Promise<std::shared_ptr<const Snapshot>> result;
        };
        std::shared_ptr<Core> core;
        source::SourceContext installation;
        Request request;
        Service::AssemblyReader assembly;
        std::uint64_t id, generation = 0;
        mutable std::mutex mutex;
        std::condition_variable changed;
        Status status = Status::loading;
        std::optional<diagnostics::Failure> error;
        std::shared_ptr<const Snapshot> snapshot;
        jobs::Promise<std::shared_ptr<const Snapshot>> result;
        std::deque<Event> events;
        delegates::Event<void()> events_changed;
        std::stop_source stop;
        /// @brief 当前代次的实际 Jobs 执行；旧代次仅能结算其已捕获的 Promise。
        jobs::TaskView execution_task;
        std::vector<jobs::TaskView> workers;
        SessionState(std::shared_ptr<Core>, source::SourceContext, Request);
        void event(Event);
        bool start(Configuration, diagnostics::Failure &operation_failure);
        void finish(std::uint64_t, std::shared_ptr<const Snapshot>, std::optional<diagnostics::Failure>);
        void stop_as(Status);
        bool settled() const;
        void wait_idle() const;
    };
} // namespace qcodex::preview::detail
