#include <qcodex/localization/message.hpp>
#include <qcodex/measurement/scope.hpp>
#include <qcodex/preview/scene_preparation.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <utility>
#include <chrono>

namespace qcodex::preview {
    using namespace materials;
    ScenePreparation::~ScenePreparation() = default;
    void ScenePreparation::bind(jobs::Executor &executor) {
        if (owner_executor != &executor) {
            cancel();
            scope = std::make_unique<jobs::TaskScope>(executor, jobs::Lane::backend);
            validation_scope = std::make_unique<jobs::TaskScope>(executor, jobs::Lane::cpu);
            owner_executor = &executor;
        }
    }
    bool ScenePreparation::idle() const {
        return (!scope || scope->idle()) && (!validation_scope || validation_scope->idle());
    }
    void ScenePreparation::cancel() {
        ++preparation_ticket;
        this->task.cancel();
        this->task = {};
        validation.cancel();
        validation = {};
    }
    void ScenePreparation::begin_validation(
        std::function<bool(diagnostics::Failure &)> verify, std::function<void()> wake) {
        if (!owner_executor) {
            std::terminate();
        }
        validation.cancel();
        validation = validation_scope->launch(
            "render.verify-source", [verify = std::move(verify)](jobs::TaskContext operation) -> tasks::Result<void> {
            QCODEX_MEASURE_SCOPE(Preview::VerifyScenePublication);
            if (operation.stop_token().stop_requested()) {
                return diagnostics::cancellation_failure();
            }
            diagnostics::Failure failure;
            if (!verify(failure)) {
                return failure;
            }
            if (operation.stop_token().stop_requested()) {
                return diagnostics::cancellation_failure();
            }
            return {};
        });
        validation.when_ready([wake = std::move(wake)] {
            if (wake) {
                wake();
            }
        });
    }
    bool ScenePreparation::collect_validation(bool &ready, diagnostics::Failure &failure) {
        ready = false;
        if (!validation.valid() || !validation.ready()) {
            return true;
        }
        const auto completed = std::exchange(validation, {});
        const auto result = completed.get();
        if (!result) {
            failure = result.error();
            return false;
        }
        ready = true;
        return true;
    }
    std::uint64_t ScenePreparation::begin(PreparedScene::OpenRequest request, std::function<void()> wake) {
        cancel();
        if (!owner_executor) {
            std::terminate();
        }
        auto &executor = *owner_executor;
        const auto ticket = preparation_ticket;
        task = scope->launch("render.prepare",
            [ticket, request = std::move(request), &executor](
                jobs::TaskContext operation) mutable -> jobs::Work<Result> {
            using Clock = std::chrono::steady_clock;
            const auto started = Clock::now();
            const auto stop = operation.stop_token();
            operation.report({"render.prepare", {}, "passes"});
            if ((stop).stop_requested()) {
                co_return diagnostics::cancellation_failure();
            }

            auto prepared = co_await PreparedScene::prepare_async(std::move(request), executor, stop);
            if (!prepared) {
                co_return prepared.error();
            }
            if ((stop).stop_requested()) {
                co_return diagnostics::cancellation_failure();
            }

            co_return Result{ticket,
                std::move(prepared).value(),
                operation.snapshot().queued_ms,
                std::chrono::duration<double, std::milli>(Clock::now() - started).count()};
        });
        task.when_ready([wake = std::move(wake)] {
            if (wake) {
                wake();
            }
        });
        return ticket;
    }

    bool ScenePreparation::collect(
        std::optional<ScenePreparation::Result> &operation_output, diagnostics::Failure &operation_failure) {
        if (!this->task.valid() || !this->task.ready()) {
            operation_output = std::optional<Result>{};
            return true;
        }
        const auto completed = std::exchange(this->task, {});
        auto value_input = completed.get();
        if (!value_input) {
            operation_failure = value_input.error();
            return false;
        }
        auto value = std::move(value_input).value();
        operation_output = std::optional<Result>{std::move(value)};
        return true;
    }
} // namespace qcodex::preview
