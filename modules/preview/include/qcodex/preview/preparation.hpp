#pragma once
#include <qcodex/preview/service.hpp>
#include <qcodex/jobs/executor.hpp>
#include <qcodex/measurement/scope.hpp>

namespace qcodex::preview {
    /** @brief 来源准备输入；不可变来源在后台工作及发布核验期间保持借用有效。 */
    struct PreparationInput {
        Source source;
    };

    /**
     * @brief 预览来源加载与派生准备的完整后台操作，装配时绑定 CPU 执行范围。
     * @note 回调在 CPU worker 上执行，不允许 Qt 或渲染线程亲和调用。结果由业务接收方消费一次。prepare 使用 bool/输出/Failure 的普通同步合同。
     */
    class SourcePreparation final {
    public:
        explicit SourcePreparation(jobs::Executor &executor) : scope(executor, jobs::Lane::cpu) {}

        template<class T, class F> auto start(Session session, F prepare) {
            auto cached = session.snapshot();
            auto source_task = cached ? jobs::Task<std::shared_ptr<const Snapshot>>{} : session.task();
            auto task = scope.launch("preview.prepare",
                [session, cached, source_task, prepare = std::move(prepare)](
                    jobs::TaskContext context) -> jobs::Work<T> {
                auto snapshot = cached;
                if (!snapshot) {
                    auto source = co_await source_task;
                    if (!source) {
                        co_return source.error();
                    }
                    snapshot = std::move(source).value();
                }
                if (!snapshot) {
                    co_return diagnostics::Failure{"invalid_preview", "Ready preview has no snapshot"};
                }
                const auto generation = snapshot->read_generation;
                const measurement::Association association([&] {
                    return measurement::Correlation{
                        std::to_string(context.id()), std::to_string(session.id()), generation, 0};
                });
                if (context.stop_token().stop_requested()) {
                    co_return diagnostics::cancellation_failure();
                }
                const PreparationInput input{snapshot->source};
                T prepared{};
                diagnostics::Failure failure;
                if (!prepare(input, prepared, failure, context.stop_token())) {
                    co_return failure;
                }
                if (!verify_source(input.source, failure)) {
                    co_return failure;
                }
                if (session.generation() != generation || session.status() == Status::closed ||
                    session.status() == Status::cancelled || context.stop_token().stop_requested()) {
                    co_return diagnostics::cancellation_failure();
                }
                co_return std::move(prepared);
            });
            if (source_task.valid()) {
                source_task.context().parent(task.id());
            }
            return task;
        }

        void shutdown() {
            scope.shutdown();
        }

    private:
        jobs::TaskScope scope;
    };
}
