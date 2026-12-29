#include <qcodex/export/service.hpp>
#include <qcodex/jobs/executor.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
namespace qcodex::exporting {
    namespace {
        std::optional<diagnostics::Failure> export_outcome(const tasks::Result<RunResult> &result) {
            const auto &report = result.value().report;
            if (!report.cancelled && !report.failed && !report.unsupported) {
                return {};
            }
            std::string path_value;
            diagnostics::Failure path_failure;
            const bool path = io::encode_path(report.report_path, path_value, path_failure);
            auto detail =
                localization::message("message.controller.succeeded_failed_skipped_unsupported_cancelled_report",
                    {report.succeeded,
                        report.failed,
                        report.skipped,
                        report.unsupported,
                        report.cancelled_items,
                        path ? path_value : std::string{}});
            return diagnostics::Failure{report.cancelled ? "export_cancelled" : "export_incomplete",
                std::move(detail),
                report.cancelled ? diagnostics::FailureKind::cancelled : diagnostics::FailureKind::error,
                {},
                true};
        }
        exporting::ProgressSink export_progress(jobs::TaskContext context, ProgressSink sink = {}) {
            return [context, sink = std::move(sink)](const exporting::Progress &p) {
                context.report({p.stage, p.current, p.unit, p.completed, p.total, p.stage == "plan" ? 1u : 2u, 2});
                context.step({p.stage, p.stage, {p.stage, p.current, p.unit, p.completed, p.total}});
                if (sink) {
                    sink(p);
                }
            };
        }
        /// @brief GUI 是外部异步边界；独占格式实例覆盖参数解析、页面与决定核验的寿命。
        jobs::Task<Options> configure_export(std::shared_ptr<Exporter> exporter,
            asset::AssetRef sample,
            Options options,
            const InvokeContext &invocation) {
            jobs::Promise<Options> promise;
            auto task = promise.task();
            promise.waiting(jobs::WaitReason::dependency);
            promise.on_cancel([promise] {
                promise.resolve(diagnostics::cancellation_failure(), true);
            });
            diagnostics::Failure failure;
            if (options.empty() && !exporter->parse(SettingsValue::object_t{}, options, failure)) {
                promise.resolve(failure);
                return task;
            }
            if (exporter->descriptor().settings.fields.empty()) {
                if (!exporter->validate(options, sample, failure)) {
                    promise.resolve(failure);
                } else {
                    promise.resolve(std::move(options));
                }
                return task;
            }
            invocation.gui(
                [exporter, sample, options = std::move(options), host = invocation.interaction, promise]() mutable {
                if (promise.task().ready()) {
                    return;
                }
                if (!host) {
                    promise.resolve(diagnostics::Failure{
                        "export_interaction_unavailable", "This exporter has no desktop interaction adapter"});
                    return;
                }
                host->configure(exporter->descriptor(),
                    sample,
                    std::move(options),
                    promise.task().view(),
                    [exporter, sample, promise](tasks::Result<Options> decision) mutable {
                    if (!decision) {
                        promise.resolve(decision.error());
                        return;
                    }
                    diagnostics::Failure failure;
                    if (!exporter->validate(decision.value(), sample, failure)) {
                        promise.resolve(failure);
                        return;
                    }
                    promise.resolve(std::move(decision));
                });
            }, [promise](diagnostics::Failure failure) {
                promise.resolve(std::move(failure));
            });
            return task;
        }
        jobs::Task<RunResult> launch_export(jobs::Executor &executor,
            const exporting::Service &service,
            exporting::Request request,
            jobs::Promise<RunResult> promise,
            ProgressSink sink = {}) {
            const auto lane = jobs::Lane::resource;
            return executor.launch_into(std::move(promise),
                lane,
                "export",
                [&executor, &service, request = std::move(request), sink = std::move(sink)](
                    jobs::TaskContext context) -> jobs::Work<RunResult> {
                const auto progress = export_progress(context, sink);
                exporting::Plan plan;
                diagnostics::Failure failure;
                if (!service.plan(request, plan, failure, context.stop_token(), progress)) {
                    co_return failure;
                }
                const auto info = plan.info();
                exporting::Execution execution;
                if (!service.begin_execution(plan, execution, failure, context.stop_token())) {
                    co_return failure;
                }
                co_yield std::monostate{};
                auto report = co_await execution.run_async(&executor, context, context.stop_token(), progress);
                if (!report) {
                    co_return tasks::Result<RunResult>::partial(
                        RunResult{info, report.has_value() ? std::move(report).value() : execution.report()},
                        report.error());
                }
                co_return RunResult{info, std::move(report).value()};
            });
        }
    } // namespace
    jobs::Task<RunResult> Service::start_export(exporting::Request request) const {
        auto task = launch_export(executor, *this, std::move(request), jobs::Promise<RunResult>(export_outcome));
        tasks.manage(task.view());
        return task;
    }
    jobs::Task<RunResult> Service::invoke_export(
        exporting::Request request, exporting::Inspection inspection, exporting::InvokeContext invocation) const {
        const auto &service = *this;
        auto &executor = this->executor;
        if (request.scope.kind == exporting::ScopeKind::assets && !inspection.selected_references.empty()) {
            request.scope.kind = exporting::ScopeKind::references;
            request.scope.references = std::move(inspection.selected_references);
            request.scope.assets.clear();
        }
        jobs::Promise<RunResult> promise(export_outcome);
        auto operation = promise.task();
        tasks.manage(operation.view());
        promise.waiting(jobs::WaitReason::dependency);
        export_progress(promise.context(), invocation.progress)(
            {"options", {}, 0, inspection.groups.size() * request.targets.size(), "groups"});
        struct Choice {
            std::size_t target;
            std::string binding, exporter;
        };
        std::vector<Choice> choices;
        std::vector<jobs::Task<exporting::Options>> pending;
        for (std::size_t index = 0; index < request.targets.size(); ++index) {
            auto &selections = request.targets[index].selections;
            for (const auto &group : inspection.groups) {
                const auto found = std::ranges::find(selections, group.binding.id, &exporting::Selection::binding_id);
                const auto id = found == selections.end() ? group.binding.default_exporter : found->exporter_id;
                std::unique_ptr<qcodex::exporting::Exporter> instance_value;
                if (diagnostics::Failure instance_failure; !service.create(id, instance_value, instance_failure)) {
                    promise.resolve(instance_failure);
                    return operation;
                }
                exporting::Options selected_options;
                diagnostics::Failure options_failure;
                if (found == selections.end()) {
                    if (!service.default_settings(id, selected_options, options_failure)) {
                        promise.resolve(options_failure);
                        return operation;
                    }
                } else {
                    selected_options = found->configuration;
                }
                choices.push_back({index, group.binding.id, id});
                pending.push_back(
                    configure_export(std::move(instance_value), group.sample, std::move(selected_options), invocation));
            }
            selections.clear();
        }
        auto configured = jobs::all(std::move(pending));
        promise.on_cancel([promise, configured] {
            configured.cancel();
            promise.resolve(diagnostics::cancellation_failure(), true);
        });
        configured.consume(executor.dispatcher(jobs::Lane::io, promise.context()),
            [&executor,
                &service,
                request = std::move(request),
                choices = std::move(choices),
                promise,
                progress = invocation.progress](tasks::Result<std::vector<exporting::Options>> options) mutable {
            // 接手组合流程后不再允许等待期取消提前结算借用服务的根任务。
            promise.running();
            if (promise.task().ready()) {
                return;
            }
            if (promise.context().stop_token().stop_requested()) {
                promise.resolve(diagnostics::cancellation_failure());
                return;
            }
            if (!options) {
                promise.resolve(options.error());
                return;
            }
            for (std::size_t i = 0; i < choices.size(); ++i) {
                request.targets[choices[i].target].selections.push_back(
                    {choices[i].binding, choices[i].exporter, std::move(options.value()[i])});
            }
            launch_export(executor, service, std::move(request), promise, std::move(progress));
        });
        return operation;
    }

}
