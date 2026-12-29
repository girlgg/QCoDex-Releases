#include "disk.hpp"
#include "hlsl.hpp"
#include <qcodex/cache/cache.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/measurement/scope.hpp>
#include <qcodex/shader/cache.hpp>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <qcodex/jobs/parallel_for.hpp>
#include <unordered_map>

namespace qcodex::shader {
    namespace {
        using Clock = std::chrono::steady_clock;
        std::uint64_t elapsed(Clock::time_point start) {
            return std::uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count());
        }
        std::uint64_t layout_cost(const std::shared_ptr<const TypeLayout> &layout) {
            if (!layout) {
                return 0;
            }
            std::uint64_t bytes = sizeof(TypeLayout) + layout->members.capacity() * sizeof(MemberLayout);
            bytes += layout_cost(layout->element);
            for (const auto &member : layout->members) {
                bytes += member.name.capacity() + layout_cost(member.type);
            }
            return bytes;
        }
        // 根所拥有的共享子布局按每次引用完整计费，与 Cache 合同一致。
        std::uint64_t artifact_cost(const Artifact &artifact) {
            const auto &reflection = artifact.reflection;
            std::uint64_t bytes = sizeof(Artifact) + artifact.spirv.capacity() * sizeof(std::uint32_t) +
                artifact.key.capacity() + artifact.compiler.capacity() + artifact.source_sha256.capacity() +
                reflection.entry_point.capacity() + reflection.resources.capacity() * sizeof(Resource) +
                (reflection.inputs.capacity() + reflection.outputs.capacity()) * sizeof(Variable);
            for (const auto &resource : reflection.resources) {
                bytes += resource.name.capacity() + resource.storage_format.capacity() + layout_cost(resource.layout);
            }
            for (const auto &input : reflection.inputs) {
                bytes += input.name.capacity();
            }
            for (const auto &output : reflection.outputs) {
                bytes += output.name.capacity();
            }
            return bytes;
        }
    }
    struct CompilerCache::Impl {
        DiskIndex disk_index;
        std::filesystem::path disk_root;
        cache::Cache completed;
        explicit Impl(std::shared_ptr<memory::Budget> budget) : completed(std::move(budget)) {}
        std::mutex mutex;
        /** @brief 同步与异步所有者共用的真实在途记录；完成后从索引移除。 */
        struct Attempt {
            std::mutex mutex;
            std::condition_variable_any changed;
            bool finished = false, accepting = true;
            std::size_t subscribers = 0;
            std::stop_source cancel;
            SharedArtifact value;
            std::optional<diagnostics::Failure> error;
            jobs::Promise<void> completion;
            std::uint64_t epoch = 0;
        };
        /** @brief 每个需求独立取消；只有最后一个需求取消才停止共享所有者。 */
        struct Subscription {
            std::shared_ptr<Attempt> attempt;
            std::atomic_bool attached = true;
            explicit Subscription(std::shared_ptr<Attempt> attempt) : attempt(std::move(attempt)) {}
            void release(bool cancelled) {
                if (!attached.exchange(false)) {
                    return;
                }
                bool stop = false;
                {
                    const std::lock_guard lock(attempt->mutex);
                    --attempt->subscribers;
                    if (cancelled && !attempt->subscribers && !attempt->finished) {
                        attempt->accepting = false;
                        stop = true;
                    }
                }
                if (stop) {
                    attempt->cancel.request_stop();
                }
            }
            ~Subscription() {
                release(false);
            }
        };
        std::unordered_map<std::string, std::shared_ptr<Attempt>> pending;
        std::mutex admission_mutex;
        std::condition_variable_any admission_changed;
        CompilationStatistics compilation;
        /** @brief 仅覆盖真实后端编译的准入租约，恢复或拒绝调度也通过析构归还。 */
        struct Admission {
            Impl &owner;
            explicit Admission(Impl &owner) : owner(owner) {}
            ~Admission() {
                {
                    const std::lock_guard lock(owner.admission_mutex);
                    --owner.compilation.active;
                }
                owner.pump();
                owner.admission_changed.notify_all();
            }
        };
        struct Waiting {
            jobs::Promise<std::shared_ptr<Admission>> promise;
            Clock::time_point since = Clock::now();
        };
        std::array<std::deque<Waiting>, 2> waiting;
        unsigned foreground_batches = 0;
        // 析构函数显式结清 Scope，确保借用状态和准入队列仍然有效。
        std::unique_ptr<jobs::TaskScope> asynchronous;
        jobs::Executor *executor = nullptr;

        ~Impl() {
            if (asynchronous) {
                asynchronous->shutdown();
            }
        }
        void observe(std::uint64_t CompilationStatistics::*field, std::uint64_t value = 1) {
            const std::lock_guard lock(admission_mutex);
            compilation.*field += value;
        }
        bool available() const {
            return !compilation.maximum || compilation.active < *compilation.maximum;
        }
        std::shared_ptr<Admission> reserve() {
            ++compilation.active;
            ++compilation.admitted;
            compilation.peak_active = std::max(compilation.peak_active, compilation.active);
            return std::make_shared<Admission>(*this);
        }
        void pump() {
            std::vector<std::pair<Waiting, std::shared_ptr<Admission>>> admitted;
            {
                const std::lock_guard lock(admission_mutex);
                while (available()) {
                    for (auto &queue : waiting) {
                        std::erase_if(queue, [&](const Waiting &item) {
                            const auto task = item.promise.task();
                            if (!task.ready()) {
                                return false;
                            }
                            // 队列中已结算的票据只可能是取消；使用结算时长，不延伸到本次清理。
                            compilation.admission_wait_ns +=
                                static_cast<std::uint64_t>(task.snapshot().elapsed_ms * 1e6);
                            return true;
                        });
                    }
                    if (waiting[0].empty() && waiting[1].empty()) {
                        break;
                    }
                    const auto index = !waiting[1].empty() && (waiting[0].empty() || foreground_batches >= 3) ? 1 : 0;
                    foreground_batches = index ? 0 : foreground_batches + 1;
                    auto ticket = std::move(waiting[index].front());
                    waiting[index].pop_front();
                    compilation.admission_wait_ns += elapsed(ticket.since);
                    admitted.emplace_back(std::move(ticket), reserve());
                }
            }
            // Promise 会内联通知观察者，不能在准入锁内结算。
            for (auto &[ticket, lease] : admitted) {
                ticket.promise.resolve(std::move(lease));
            }
        }
        jobs::Task<std::shared_ptr<Admission>> start_admission(jobs::Priority priority) {
            Waiting ticket;
            auto task = ticket.promise.task();
            ticket.promise.waiting(jobs::WaitReason::quota);
            ticket.promise.context().priority(priority);
            ticket.promise.on_cancel([promise = ticket.promise] {
                promise.resolve(diagnostics::cancellation_failure());
            });
            {
                const std::lock_guard lock(admission_mutex);
                waiting[priority == jobs::Priority::foreground ? 0 : 1].push_back(std::move(ticket));
            }
            pump();
            return task;
        }
        std::shared_ptr<Admission> acquire(std::stop_token cancel) {
            const auto since = Clock::now();
            std::unique_lock lock(admission_mutex);
            const bool admitted = admission_changed.wait(lock, cancel, [&] {
                return available();
            });
            compilation.admission_wait_ns += elapsed(since);
            if (!admitted || cancel.stop_requested()) {
                return {};
            }
            return reserve();
        }
        std::shared_ptr<Attempt> find(const PreparedRequest &request, SharedArtifact &value, bool &owner) {
            const std::lock_guard lock(mutex);
            value = completed.get<Artifact>(request.key);
            owner = false;
            if (value) {
                observe(&CompilationStatistics::cache_hits);
                QCODEX_MEASURE_COUNT(Shader::CacheHit, 1);
                return {};
            }
            const auto found = pending.find(request.key);
            if (found != pending.end()) {
                const std::lock_guard attempt_lock(found->second->mutex);
                if (found->second->accepting && !found->second->cancel.stop_requested()) {
                    ++found->second->subscribers;
                    observe(&CompilationStatistics::coalesced_waits);
                    return found->second;
                }
            }
            auto attempt = std::make_shared<Attempt>();
            attempt->epoch = completed.generation();
            attempt->subscribers = 1;
            pending.insert_or_assign(request.key, attempt);
            owner = true;
            observe(&CompilationStatistics::cache_misses);
            QCODEX_MEASURE_COUNT(Shader::CacheMiss, 1);
            return attempt;
        }
        void finish(const PreparedRequest &request,
            const std::shared_ptr<Attempt> &attempt,
            SharedArtifact value,
            std::optional<diagnostics::Failure> error) {
            if (value) {
                diagnostics::Failure failure;
                if (!completed.manage(value, artifact_cost(*value), failure)) {
                    value.reset();
                    error = std::move(failure);
                } else {
                    completed.retain(request.key, value, artifact_cost(*value), attempt->epoch);
                }
            }
            {
                const std::lock_guard lock(mutex);
                const auto found = pending.find(request.key);
                if (found != pending.end() && found->second == attempt) {
                    pending.erase(found);
                }
            }
            observe(value                                                         ? &CompilationStatistics::completed
                    : error && error->kind == diagnostics::FailureKind::cancelled ? &CompilationStatistics::cancelled
                                                                                  : &CompilationStatistics::failed);
            {
                const std::lock_guard lock(attempt->mutex);
                attempt->value = std::move(value);
                attempt->error = error;
                attempt->finished = true;
            }
            attempt->changed.notify_all();
            if (error) {
                attempt->completion.resolve(*error);
            } else {
                attempt->completion.resolve({});
            }
        }
        bool read(const PreparedRequest &request,
            SharedArtifact &value,
            diagnostics::Failure &failure,
            std::stop_token cancel) {
            if (disk_root.empty()) {
                return true;
            }
            QCODEX_MEASURE_SCOPE(Shader::DiskRead);
            const auto since = Clock::now();
            diagnostics::Failure disk_failure;
            const bool readable = read_artifact(disk_index,
                disk_root,
                completed.budget(),
                request.key,
                request.source->sha256,
                request.request,
                value,
                disk_failure,
                cancel);
            observe(&CompilationStatistics::disk_read_ns, elapsed(since));
            if (!readable && disk_failure.kind == diagnostics::FailureKind::cancelled) {
                failure = disk_failure;
                return false;
            }
            observe(value ? &CompilationStatistics::disk_hits : &CompilationStatistics::disk_misses);
            if (!readable) {
                // read_artifact 区分正常缺失与不可用/损坏文件。
                observe(&CompilationStatistics::disk_invalid);
            }
            return true;
        }
        bool build(const PreparedRequest &request,
            SharedArtifact &value,
            diagnostics::Failure &failure,
            std::stop_token cancel,
            const Progress &progress) {
            const auto since = Clock::now();
            Artifact artifact;
            const bool built = compile_prepared(request, artifact, failure, cancel, progress);
            observe(&CompilationStatistics::compile_ns, elapsed(since));
            if (!built) {
                return false;
            }
            value = std::make_shared<const Artifact>(std::move(artifact));
            return true;
        }
        bool write(const SharedArtifact &value, diagnostics::Failure &failure, std::stop_token cancel) {
            if (disk_root.empty()) {
                return true;
            }
            QCODEX_MEASURE_SCOPE(Shader::DiskWrite);
            const auto since = Clock::now();
            diagnostics::Failure disk_failure;
            const bool saved = write_artifact(disk_index, disk_root, *value, disk_failure, cancel);
            observe(&CompilationStatistics::disk_write_ns, elapsed(since));
            observe(saved ? &CompilationStatistics::disk_writes : &CompilationStatistics::disk_write_failures);
            if (!saved && disk_failure.kind == diagnostics::FailureKind::cancelled) {
                failure = disk_failure;
                return false;
            }
            return true;
        }
        bool compile_sync(const PreparedRequest &prepared,
            SharedArtifact &output,
            diagnostics::Failure &failure,
            std::stop_token cancel,
            const Progress &progress) {
            SharedArtifact value;
            bool owner;
            const auto attempt = find(prepared, value, owner);
            if (value) {
                if (cancel.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                output = std::move(value);
                return true;
            }
            const auto subscription = std::make_shared<Subscription>(attempt);
            std::stop_callback cancel_subscription(cancel, [subscription] {
                subscription->release(true);
            });
            if (owner) {
                const auto shared_cancel = attempt->cancel.get_token();
                bool success = read(prepared, value, failure, shared_cancel);
                if (success && !value) {
                    auto lease = acquire(shared_cancel);
                    if (!lease) {
                        failure = diagnostics::cancellation_failure();
                        success = false;
                    } else {
                        success = build(prepared, value, failure, shared_cancel, progress);
                    }
                    lease.reset();
                    if (success) {
                        success = write(value, failure, shared_cancel);
                    }
                }
                finish(prepared,
                    attempt,
                    success ? std::move(value) : SharedArtifact{},
                    success ? std::nullopt : std::optional(failure));
            } else {
                QCODEX_MEASURE_WAIT(Shader::SharedCompileWait);
                const auto since = Clock::now();
                std::unique_lock lock(attempt->mutex);
                const bool ready = attempt->changed.wait(lock, cancel, [&] {
                    return attempt->finished;
                });
                lock.unlock();
                observe(&CompilationStatistics::shared_wait_ns, elapsed(since));
                if (!ready) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
            }
            if (cancel.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            if (attempt->error) {
                failure = *attempt->error;
                return false;
            }
            output = attempt->value;
            return true;
        }
        jobs::Work<SharedArtifact> run_async(PreparedRequest request,
            std::shared_ptr<Attempt> attempt,
            jobs::TaskContext operation,
            jobs::Priority priority) {
            SharedArtifact value;
            diagnostics::Failure failure;
            std::stop_callback scope_cancel(operation.stop_token(), [attempt] {
                attempt->cancel.request_stop();
            });
            const auto cancel = attempt->cancel.get_token();
            if (!read(request, value, failure, cancel)) {
                co_return failure;
            }
            if (!value) {
                // 此处没有测量 RAII 或线程关联跨越暂停点，等待名额不占 CPU worker。
                auto admission_task = start_admission(priority);
                std::stop_callback cancel_admission(cancel, [admission_task] {
                    admission_task.cancel();
                });
                auto admission = co_await admission_task;
                if (!admission) {
                    co_return admission.error();
                }
                auto lease = std::move(admission).value();
                if (!build(request, value, failure, cancel, {})) {
                    co_return failure;
                }
                lease.reset();
                if (!write(value, failure, cancel)) {
                    co_return failure;
                }
            }
            co_return value;
        }
    };
    CompilerCache::CompilerCache(std::shared_ptr<memory::Budget> budget, std::filesystem::path root)
        : impl(std::make_shared<Impl>(std::move(budget))) {
        impl->disk_root = std::move(root);
        impl->compilation.maximum = 8;
    }
    CompilerCache::~CompilerCache() {
        if (impl->asynchronous) {
            impl->asynchronous->shutdown();
        }
    }
    const std::filesystem::path &CompilerCache::storage_root() const {
        return impl->disk_root;
    }
    void CompilerCache::bind(jobs::Executor &executor) {
        if (impl->executor && impl->executor != &executor) {
            throw std::logic_error("A shader cache is bound to one CPU executor");
        }
        if (!impl->asynchronous) {
            impl->executor = &executor;
            impl->asynchronous = std::make_unique<jobs::TaskScope>(executor, jobs::Lane::cpu);
        }
    }
    jobs::Task<std::vector<SharedArtifact>> CompilerCache::start_compile_many(
        std::vector<Request> requests, jobs::Priority priority) {
        std::vector<jobs::Task<SharedArtifact>> subscriptions;
        std::unordered_map<std::string_view, std::shared_ptr<const Source>> sources;
        for (auto &request : requests) {
            jobs::Promise<SharedArtifact> subscriber;
            subscriptions.push_back(subscriber.task());
            subscriber.on_cancel([subscriber] {
                subscriber.resolve(diagnostics::cancellation_failure());
            });
            if (!impl->asynchronous) {
                subscriber.resolve(diagnostics::Failure{"shader_executor_unbound", "Shader CPU executor is not bound"});
                continue;
            }
            impl->asynchronous->manage(subscriber.task().view());
            PreparedRequest prepared;
            diagnostics::Failure failure;
            const auto source = request.source ? std::string_view(*request.source) : std::string_view{};
            const auto found = sources.find(source);
            const auto previous = found == sources.end() ? std::shared_ptr<const Source>{} : found->second;
            if (!prepare_request(std::move(request), prepared, failure, {}, previous)) {
                subscriber.resolve(failure);
                continue;
            }
            sources.emplace(*prepared.source->text, prepared.source);
            SharedArtifact value;
            bool owner;
            const auto attempt = impl->find(prepared, value, owner);
            if (value) {
                subscriber.resolve(std::move(value));
                continue;
            }
            const auto subscription = std::make_shared<Impl::Subscription>(attempt);
            subscriber.on_cancel([subscriber, subscription] {
                subscription->release(true);
                subscriber.resolve(diagnostics::cancellation_failure());
            });
            if (subscriber.task().ready()) {
                subscription->release(true);
            }
            subscriber.waiting(jobs::WaitReason::dependency);
            const auto since = Clock::now();
            attempt->completion.task().when_ready([attempt, subscriber, subscription] {
                subscription->release(false);
                if (attempt->error) {
                    subscriber.resolve(*attempt->error);
                } else {
                    subscriber.resolve(attempt->value);
                }
            });
            if (owner) {
                auto task = impl->asynchronous->launch(
                    "shader.compile", [state = impl, prepared, attempt, priority](jobs::TaskContext operation) {
                    return state->run_async(prepared, attempt, operation, priority);
                }, priority);
                task.when_ready([state = impl, prepared = std::move(prepared), attempt, task] {
                    auto result = task.get();
                    if (!result) {
                        state->finish(prepared, attempt, {}, result.error());
                    } else {
                        state->finish(prepared, attempt, std::move(result).value(), {});
                    }
                });
            } else {
                // 只计合并订阅的等待；不把所有者总耗时冒充合并等待。
                attempt->completion.task().when_ready([state = impl, since] {
                    state->observe(&CompilationStatistics::shared_wait_ns, elapsed(since));
                });
            }
        }
        return jobs::all(std::move(subscriptions));
    }
    void CompilerCache::set_max_compilations(std::size_t maximum) {
        {
            const std::lock_guard lock(impl->admission_mutex);
            impl->compilation.maximum = maximum ? std::optional(maximum) : std::nullopt;
        }
        impl->pump();
        impl->admission_changed.notify_all();
    }
    CompilationStatistics CompilerCache::statistics() const {
        CompilationStatistics statistics;
        {
            const std::lock_guard lock(impl->admission_mutex);
            statistics = impl->compilation;
        }
        const auto retention = impl->completed.statistics();
        {
            const std::lock_guard lock(impl->mutex);
            statistics.tracked_entries = impl->pending.size() + retention.entries;
        }
        statistics.retired_keys = retention.evictions;
        statistics.retained_bytes = retention.retained_bytes;
        return statistics;
    }
    bool CompilerCache::compile(const Request &request,
        SharedArtifact &output,
        diagnostics::Failure &failure,
        std::stop_token cancel,
        const Progress &progress) {
        PreparedRequest prepared;
        if (!prepare_request(request, prepared, failure, cancel)) {
            return false;
        }
        return impl->compile_sync(prepared, output, failure, cancel, progress);
    }
    bool CompilerCache::compile_many(std::span<const Request> requests,
        std::vector<SharedArtifact> &output,
        diagnostics::Failure &failure,
        std::stop_token cancel) {
        QCODEX_MEASURE_SCOPE(Shader::CompileBatch);
        std::vector<PreparedRequest> batch;
        batch.reserve(requests.size());
        std::unordered_map<std::string_view, std::shared_ptr<const Source>> sources;
        for (const auto &request : requests) {
            const auto text = request.source ? std::string_view(*request.source) : std::string_view{};
            const auto found = sources.find(text);
            PreparedRequest prepared;
            if (!prepare_request(request,
                    prepared,
                    failure,
                    cancel,
                    found == sources.end() ? std::shared_ptr<const Source>{} : found->second)) {
                return false;
            }
            sources.emplace(*prepared.source->text, prepared.source);
            batch.push_back(std::move(prepared));
        }
        std::vector<SharedArtifact> values(batch.size());
        QCODEX_MEASURE_COUNT(Shader::BatchEntries, batch.size());
        const auto compile = [&](std::size_t index, diagnostics::Failure &issue) {
            return impl->compile_sync(batch[index], values[index], issue, cancel, {});
        };
        if (!jobs::parallel_for(batch.size(), statistics().maximum.value_or(batch.size()), compile, failure, cancel)) {
            return false;
        }
        output = std::move(values);
        return true;
    }
}
