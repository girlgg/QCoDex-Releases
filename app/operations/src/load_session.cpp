#include <qcodex/assets/log.hpp>
#include <qcodex/application/load_session.hpp>
#include <qcodex/database/records.hpp>
#include <qcodex/delegates/event.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/localization/message.hpp>
#include <algorithm>
#include <mutex>
#include <set>
#include <chrono>
#include <qcodex/measurement/scope.hpp>

namespace qcodex::application {
    localization::Text catalog_progress_text(const catalog::CatalogProgress &progress) {
        const auto phase = progress.phase == "names_inputs"
            ? localization::message("message.catalog-controller.names_inputs")
            : progress.phase == "names_wait"    ? localization::message("message.catalog-controller.names_wait")
            : progress.phase == "names_verify"  ? localization::message("message.catalog-controller.names_verify")
            : progress.phase == "names_ready"   ? localization::message("message.catalog-controller.names_ready")
            : progress.phase == "names_summary" ? localization::message("message.catalog-controller.names_summary")
            : progress.phase == "names_commit"  ? localization::message("message.catalog-controller.names_commit")
            : progress.phase == "check_removed" ? localization::message("message.catalog-controller.check_removed")
            : progress.phase == "index_wait"    ? localization::message("message.catalog-controller.index_wait")
            : progress.phase == "index_type"    ? localization::message("message.catalog-controller.index_type")
            : progress.phase == "index_name"    ? localization::message("message.catalog-controller.index_name")
            : progress.phase == "index_native"  ? localization::message("message.catalog-controller.index_native")
            : progress.phase == "index_locator" ? localization::message("message.catalog-controller.index_locator")
            : progress.phase == "search_texts"  ? localization::message("message.catalog-controller.search_texts")
            : progress.phase == "index_commit"  ? localization::message("message.catalog-controller.index_commit")
            : progress.phase == "names_publish" ? localization::message("message.catalog-controller.names_publish")
            : progress.phase == "names_status"  ? localization::message("message.catalog-controller.names_status")
            : progress.phase == "display_names_targets"
            ? localization::message("message.catalog-controller.display_targets")
            : progress.phase == "display_names_prepare"
            ? localization::message("message.catalog-controller.preparing_name_sources")
            : progress.phase == "display_names_read" || progress.phase == "business_names" ||
                progress.phase == "display_names_sources" || progress.phase == "business"
            ? localization::message("message.catalog-controller.reading_display_names")
            : progress.phase == "display_names_verify"
            ? localization::message("message.catalog-controller.verifying_display_names")
            : progress.phase == "display_names_publish"
            ? localization::message("message.catalog-controller.publishing_display_names")
            : progress.phase == "definitions"
            ? localization::message("message.catalog-controller.preparing_complete_definitions")
            : progress.phase == "complete"
            ? localization::message("message.catalog-controller.catalog_loading_complete")
            : progress.phase == "names_targets"
            ? localization::message("message.file-names-controller.preparing_name_index")
            : progress.phase == "names_finish"
            ? localization::message("message.catalog-controller.reading_in_file_names")
            : progress.phase == "checkpoint"
            ? localization::message("message.catalog-controller.finalizing_catalog_results")
            : progress.phase == "query_indexes"
            ? localization::message("message.catalog-controller.building_search_index")
            : progress.phase == "names_read" || progress.phase == "names_last"
            ? localization::message("message.catalog-controller.reading_in_file_names")
            : progress.phase == "check"   ? localization::message("message.catalog-controller.verifying_asset_sources")
            : progress.phase == "names"   ? localization::message("message.catalog-controller.indexing_in_file_names")
            : progress.phase == "index"   ? localization::message("message.catalog-controller.indexing_asset_sources")
            : progress.phase == "publish" ? localization::message("message.catalog-controller.publishing_catalog")
            : progress.phase == "catalog_ready"
            ? localization::message("message.catalog-controller.verifying_asset_sources")
            : progress.phase == "cancelled" ? localization::message("message.catalog-controller.finishing_task")
            : progress.phase == "discover"  ? localization::message("message.catalog-controller.discovering_sources")
                                            : localization::message("message.catalog-controller.load_asset_catalog");
        if (progress.display_counts) {
            const auto &counts = *progress.display_counts;
            const auto summary = !counts.map_total ? localization::message("message.catalog-controller.assembly_count",
                                                         {counts.assembly, counts.assembly_total})
                : !counts.assembly_total
                ? localization::message("message.catalog-controller.map_count", {counts.maps, counts.map_total})
                : localization::message("message.catalog-controller.display_counts",
                      {counts.assembly, counts.assembly_total, counts.maps, counts.map_total});
            if (progress.phase == "business_names" && counts.map_total && counts.assembly_total) {
                return summary;
            }
            if (progress.phase == "business_names" || counts.maps < counts.map_total ||
                counts.assembly < counts.assembly_total) {
                return phase + (progress.current.empty() ? std::string{} : " · " + progress.current) + " · " + summary;
            }
        }
        return phase + (progress.current.empty() ? std::string{} : " · " + progress.current);
    }
    using catalog::CatalogRefresh;
    using catalog::DisplayNameRefresh;
    using catalog::RefreshRequest;
    namespace {
        /** @brief 每个需求订阅的通知端；Event 快照保留在途 callable，断开跳过尚未开始的通知。 */
        template<class T> struct Observer {
            delegates::Event<void(const T &)> event;
            delegates::Connection connection;
            explicit Observer(std::function<void(const T &)> callback)
                : connection(event.Subscriptions().Subscribe(std::move(callback))) {}
            void send(const T &snapshot) {
                event.Broadcast(snapshot);
            }
            void close() {
                event.DisconnectAll();
            }
        };
        void add(DisplayNameRefresh &to, const DisplayNameRefresh &from) {
            to.read += from.read;
            to.reused += from.reused;
            to.unavailable += from.unavailable;
            to.failed += from.failed;
            to.source_failures += from.source_failures;
            to.changed |= from.changed;
            to.cancelled |= from.cancelled;
            if (to.error.empty()) {
                to.error = from.error;
            }
            if (to.diagnostic.empty()) {
                to.diagnostic = from.diagnostic;
            }
            to.check_ms += from.check_ms;
            to.read_ms += from.read_ms;
            to.publish_ms += from.publish_ms;
            to.wait_ms += from.wait_ms;
        }
    }
    struct LoadSession::Impl : std::enable_shared_from_this<Impl> {
        struct Names {
            std::uint64_t id = 0;
            NameDemand demand;
            std::map<std::uint64_t, std::shared_ptr<Observer<NameSnapshot>>> observers;
            std::map<std::uint64_t, std::vector<asset::DisplayNameTarget>> priorities;
            std::set<std::uint64_t> enabled_listeners, paused_listeners;
            NameSnapshot snapshot;
            std::vector<asset::DisplayNameTarget> priority;
            std::map<std::string, asset::AssetRef> attempted;
            catalog::DisplayNameOutcomes outcomes;
            std::string name_revision;
            std::map<std::size_t, catalog::CatalogProgress> working;
            std::vector<jobs::TaskHandle> tasks;
            std::uint64_t total = 0;
            bool enabled = false, dirty = false, paused = false, collecting = false, retry_failed = false;
            std::chrono::steady_clock::time_point started = std::chrono::steady_clock::now();
        };
        const catalog::Service &service;
        const CatalogLoading &loading;
        jobs::Executor &jobs;
        std::mutex mutex;
        ScanSnapshot scan;
        /// @brief 桌面外层刷新传入的只读计划。订阅仍须核对当前安装、词库和目录修订。
        std::shared_ptr<const catalog::DisplayNamePlan> activated_plan;
        std::map<std::uint64_t, std::shared_ptr<Observer<ScanSnapshot>>> observers;
        std::map<std::uint64_t, std::shared_ptr<Names>> names;
        std::vector<jobs::TaskHandle> tasks;
        jobs::TaskHandle scan_task;
        void cancel_scan();
        std::uint64_t next_id = 0;
        bool closing = false, file_names_enabled = true;
        jobs::TaskScope task_scope;
        Impl(const catalog::Service &service, jobs::Executor &jobs, const CatalogLoading &loading)
            : service(service), loading(loading), jobs(jobs), task_scope(jobs, jobs::Lane::io) {}
        static void demand_changed(Names &state) {
            state.enabled = false;
            state.priority.clear();
            for (const auto id : state.enabled_listeners) {
                if (!state.paused_listeners.contains(id)) {
                    state.enabled = true;
                    const auto &priority = state.priorities[id];
                    state.priority.insert(state.priority.end(), priority.begin(), priority.end());
                }
            }
        }
        void scan_changed() {
            ScanSnapshot snapshot;
            std::vector<std::shared_ptr<Observer<ScanSnapshot>>> sinks;
            {
                const std::lock_guard lock(mutex);
                snapshot = scan;
                for (const auto &[id, sink] : observers) {
                    sinks.push_back(sink);
                }
            }
            for (const auto &sink : sinks) {
                sink->send(snapshot);
            }
        }
        void name_changed(const std::shared_ptr<Names> &state) {
            NameSnapshot snapshot;
            std::vector<std::shared_ptr<Observer<NameSnapshot>>> sinks;
            {
                const std::lock_guard lock(mutex);
                state->snapshot.producer = state->id;
                state->snapshot.result.total_ms =
                    std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - state->started)
                        .count();
                state->snapshot.active_sources.clear();
                for (const auto &[id, value] : state->working) {
                    if (!value.current.empty()) {
                        state->snapshot.active_sources.push_back(value.current);
                    }
                }
                snapshot = state->snapshot;
            }
            {
                const std::lock_guard lock(mutex);
                for (const auto &[id, sink] : state->observers) {
                    if (state->enabled_listeners.contains(id) && !state->paused_listeners.contains(id)) {
                        sinks.push_back(sink);
                    }
                }
            }
            for (const auto &sink : sinks) {
                sink->send(snapshot);
            }
        }
        void retain(const jobs::TaskHandle &task, const std::shared_ptr<Names> &state = {}) {
            bool cancel;
            {
                const std::lock_guard lock(mutex);
                std::erase_if(tasks, [](const auto &value) {
                    return value.ready();
                });
                tasks.push_back(task);
                cancel = closing || (state && state->paused);
                if (state) {
                    std::erase_if(state->tasks, [](const auto &value) {
                        return value.ready();
                    });
                    state->tasks.push_back(task);
                }
            }
            if (cancel) {
                task.cancel();
            }
        }
        bool collect_targets(const source::SourceContext &installation,
            const NameDemand &demand,
            std::vector<asset::DisplayNameTarget> priority,
            std::map<std::string, asset::AssetRef> &attempted,
            catalog::DisplayNameOutcomes &outcomes,
            std::string &name_revision,
            const std::shared_ptr<const catalog::DisplayNamePlan> &plan,
            DisplayNameRefresh &covered,
            std::vector<asset::DisplayNameTarget> &output,
            diagnostics::Failure &failure,
            std::stop_token stop,
            bool retry_failed) {
            QCODEX_MEASURE_SCOPE(Catalog::CollectDisplayNameTargets);
            catalog::ReadSession view;
            if (!service.read_session(installation, view, failure, stop)) {
                return false;
            }
            std::string revision;
            database::DefinitionInputs inputs;
            if (!view.definition_revision(revision, inputs, failure)) {
                return false;
            }
            if (name_revision != revision) {
                attempted.clear();
                outcomes.clear();
                name_revision = revision;
            }
            const bool current_plan = plan && plan->revision == revision;
            // 借用不可变计划中的完整引用，只为本次补齐建立小型索引。
            std::map<std::string_view, const asset::AssetRef *> planned;
            if (current_plan) {
                for (const auto &target : plan->targets) {
                    planned.emplace(target.asset.asset_id, &target.asset);
                }
            }
            const auto wanted = [&](const asset::AssetRef &ref) {
                if (!demand.types.empty() && std::ranges::find(demand.types, ref.type_id) == demand.types.end()) {
                    return false;
                }
                const auto domain = service.domain(installation, ref.type_id);
                return demand.domain.empty() || (domain && domain->id == demand.domain);
            };
            std::vector<asset::DisplayNameTarget> targets;
            std::set<std::string> seen, failed_sources;
            const auto append = [&](asset::DisplayNameTarget target) {
                const auto &ref = target.asset;
                if (!seen.insert(ref.asset_id).second) {
                    if (attempted.at(ref.asset_id) != ref) {
                        failure = {"source_changed", "Display name request contains conflicting asset identities"};
                        return false;
                    }
                    return true;
                }
                const catalog::DisplayNameOutcome *known = nullptr;
                const auto old = attempted.find(ref.asset_id);
                const auto prior = outcomes.find(ref.asset_id);
                // 显式重试可能在同一目录修订得到较新的结算；该需求的真实结果优先于加载计划。
                if (old != attempted.end() && old->second == ref && prior != outcomes.end()) {
                    known = &prior->second;
                }
                if (!known && current_plan) {
                    const auto planned_ref = planned.find(ref.asset_id);
                    const auto result = plan->outcomes.find(ref.asset_id);
                    if (planned_ref != planned.end() && *planned_ref->second == ref && result != plan->outcomes.end()) {
                        known = &result->second;
                    }
                }
                attempted.insert_or_assign(ref.asset_id, ref);
                if (known) {
                    const auto value = *known;
                    outcomes.insert_or_assign(ref.asset_id, value);
                    if (value.failure) {
                        ++covered.failed;
                        if (covered.error.empty()) {
                            covered.error = value.failure->message;
                        }
                        if (value.failed_source_batch) {
                            failed_sources.insert(*value.failed_source_batch);
                        }
                    } else {
                        ++covered.reused;
                        covered.unavailable += value.unavailable;
                    }
                } else {
                    targets.push_back(std::move(target));
                }
                return true;
            };
            for (auto &target : priority) {
                if (!append(std::move(target))) {
                    return false;
                }
            }
            if (demand.complete_domain) {
                catalog::CatalogQuery query;
                query.domain = demand.domain;
                query.type_ids = demand.types;
                query.limit = 1000;
                bool complete = false;
                if (current_plan) {
                    for (const auto &target : plan->targets) {
                        if (wanted(target.asset) && !append(target)) {
                            return false;
                        }
                    }
                    const bool covered_types =
                        !demand.types.empty() && std::ranges::all_of(demand.types, [&](const auto &type) {
                        return std::ranges::find(plan->types, type) != plan->types.end();
                    });
                    const bool covered_domain = std::ranges::find(plan->domains, demand.domain) != plan->domains.end();
                    if (!plan->full_scope && (covered_types || covered_domain)) {
                        query.excluded_source_paths = plan->source_paths;
                    }
                    if (plan->full_scope) {
                        if (!query.type_ids.empty()) {
                            std::erase_if(query.type_ids, [&](const auto &type) {
                                return std::ranges::find(plan->types, type) != plan->types.end();
                            });
                            complete = query.type_ids.empty();
                        } else {
                            complete = covered_domain;
                        }
                    }
                }
                // 已登记的目录也使用持久覆盖标记，只枚举可能缺少名称的来源。
                if (!complete && !retry_failed && !query.type_ids.empty() && query.excluded_source_paths.empty()) {
                    if (!service.pending_display_name_sources(
                            installation, query.type_ids, {}, query.source_paths, failure, stop)) {
                        return false;
                    }
                    complete = query.source_paths.empty();
                }
                if (!complete) {
                    do {
                        if (stop.stop_requested()) {
                            failure = diagnostics::cancellation_failure();
                            return false;
                        }
                        catalog::CatalogPage page;
                        if (!view.query(page, failure, query)) {
                            return false;
                        }
                        for (auto &entry : page.entries) {
                            if (!append({std::move(entry.ref)})) {
                                return false;
                            }
                        }
                        query.cursor = std::move(page.next_cursor);
                    } while (query.cursor);
                }
            }
            covered.source_failures = failed_sources.size();
            // 页面优先项先合批核对持久名称；有效结果直接结算，不再为每个来源启动重复任务。
            if (!targets.empty()) {
                std::vector<asset::DisplayNameTarget> pending;
                DisplayNameRefresh cached;
                if (!service.pending_display_names(
                        installation, targets, pending, cached, failure, stop, retry_failed)) {
                    return false;
                }
                if (cached.outcomes) {
                    for (const auto &[id, outcome] : *cached.outcomes) {
                        outcomes.insert_or_assign(id, outcome);
                    }
                }
                add(covered, cached);
                targets = std::move(pending);
            }
            QCODEX_MEASURE_COUNT(Catalog::DisplayNameTargets, targets.size());
            QCODEX_MEASURE_COUNT(Catalog::CoveredDisplayNameTargets, covered.reused + covered.failed);
            output = std::move(targets);
            return true;
        }
        void collect(const std::shared_ptr<Names> &state) {
            source::SourceContext installation;
            NameSnapshot previous;
            std::vector<asset::DisplayNameTarget> priority;
            std::map<std::string, asset::AssetRef> attempted;
            catalog::DisplayNameOutcomes outcomes;
            std::string name_revision;
            std::shared_ptr<const catalog::DisplayNamePlan> plan;
            std::uint64_t batch;
            bool retry_failed;
            {
                const std::lock_guard lock(mutex);
                if (closing || scan.active || !scan.installation || !state->enabled || state->paused ||
                    (!scan.directory_ready && state->demand.complete_domain) || state->collecting || !state->dirty) {
                    return;
                }
                previous = state->snapshot;
                state->dirty = false;
                state->collecting = true;
                state->total = 0;
                state->working.clear();
                retry_failed = std::exchange(state->retry_failed, false);
                state->started = std::chrono::steady_clock::now();
                batch = previous.batch + 1;
                state->snapshot = {};
                state->snapshot.producer = state->id;
                state->snapshot.batch = batch;
                state->snapshot.revision = previous.revision + 1;
                state->snapshot.active = true;
                state->snapshot.progress.phase = "display_names_targets";
                installation = *scan.installation;
                priority = state->priority;
                attempted = state->attempted;
                outcomes = state->outcomes;
                name_revision = state->name_revision;
                if (retry_failed) {
                    attempted.clear();
                    outcomes.clear();
                }
                if (!retry_failed) {
                    plan = scan.result ? scan.result->name_plan : activated_plan;
                }
            }
            const auto self = shared_from_this();
            // 将根任务登记与扫描准入串行化；launch 只提交，不执行或等待业务回调。
            std::unique_lock registration(mutex);
            if (closing || scan.active || state->paused || !state->enabled) {
                state->collecting = false;
                state->snapshot.active = false;
                state->dirty |= state->enabled && !state->paused;
                ++state->snapshot.revision;
                registration.unlock();
                name_changed(state);
                return;
            }
            auto root = task_scope.launch("catalog.display_names",
                [self,
                    state,
                    installation,
                    batch,
                    retry_failed,
                    plan = std::move(plan),
                    priority = std::move(priority),
                    attempted = std::move(attempted),
                    outcomes = std::move(outcomes),
                    name_revision = std::move(name_revision)](jobs::TaskContext context) mutable -> DisplayNameRefresh {
                if (context.stop_token().stop_requested()) {
                    DisplayNameRefresh report;
                    report.cancelled = true;
                    return report;
                }
                std::vector<asset::DisplayNameTarget> targets;
                diagnostics::Failure failure;
                DisplayNameRefresh covered;
                if (!self->collect_targets(installation,
                        state->demand,
                        std::move(priority),
                        attempted,
                        outcomes,
                        name_revision,
                        plan,
                        covered,
                        targets,
                        failure,
                        context.stop_token(),
                        retry_failed)) {
                    DisplayNameRefresh report;
                    QCODEX_LOG_ERROR("Catalog.DisplayNames",
                        failure,
                        "source={} stage=collect-targets",
                        diagnostics::path_text(installation.input));
                    report.cancelled = failure.kind == diagnostics::FailureKind::cancelled;
                    report.error = failure.message;
                    report.source_failures = report.cancelled ? 0 : 1;
                    return report;
                }
                {
                    const std::lock_guard lock(self->mutex);
                    state->attempted = std::move(attempted);
                    state->outcomes = std::move(outcomes);
                    state->name_revision = std::move(name_revision);
                    state->total = targets.size() + covered.reused + covered.failed;
                    state->snapshot.result = covered;
                }
                if (targets.empty()) {
                    return covered;
                }
                std::map<std::string, std::size_t> source_groups;
                std::vector<std::vector<asset::DisplayNameTarget>> groups;
                for (auto &target : targets) {
                    const auto &ref = target.asset;
                    const auto key = ref.source_id + ":" + ref.object_key.value_or("") + ":" + ref.source_revision;
                    const auto [at, inserted] = source_groups.emplace(key, groups.size());
                    if (inserted) {
                        groups.emplace_back();
                    }
                    groups[at->second].push_back(std::move(target));
                }
                {
                    const std::lock_guard lock(self->mutex);
                    state->total = targets.size() + covered.reused + covered.failed;
                }
                DisplayNameRefresh report = covered;
                jobs::Executor::BatchOptions options;
                options.concurrency = std::max(
                    std::size_t{1}, self->jobs.worker_counts().concurrency[static_cast<std::size_t>(jobs::Lane::cpu)]);
                const auto &policy = self->service.memory_budget()->policy();
                options.bytes = policy.in_flight;
                std::vector<std::uint64_t> costs;
                costs.reserve(groups.size());
                for (const auto &group : groups) {
                    std::error_code error;
                    const auto size = std::filesystem::file_size(group.front().asset.source_path, error);
                    costs.push_back(error ? policy.preparation
                                          : std::max(policy.preparation, std::min(size, options.bytes / 4) * 4));
                }
                std::size_t next = 0;
                jobs::Executor::BatchCallbacks callbacks;
                callbacks.safe_point = [context] {
                    return context.checkpoint();
                };
                callbacks.next = [&](std::uint64_t available, jobs::Executor::BatchWork &work) {
                    if (next == groups.size()) {
                        return jobs::Executor::BatchNext::done;
                    }
                    const auto cost = std::min(costs[next], options.bytes);
                    if (cost > available) {
                        return jobs::Executor::BatchNext::blocked;
                    }
                    work.bytes = cost;
                    const auto index = next++;
                    // 工作与结算共同借用同一组完整引用，不为完成回调另复制目标。
                    auto group = std::make_shared<std::vector<asset::DisplayNameTarget>>(std::move(groups[index]));
                    {
                        const std::lock_guard lock(self->mutex);
                        for (const auto &target : *group) {
                            state->attempted.insert_or_assign(target.asset.asset_id, target.asset);
                        }
                    }
                    struct NameRead {
                        DisplayNameRefresh report;
                        diagnostics::Failure failure;
                        bool succeeded = false;
                    };
                    const auto anchor = group->front().asset;
                    const auto target_count = group->size();
                    auto read = std::make_shared<NameRead>();
                    work.run = [self, state, installation, batch, index, retry_failed, group, read](
                                   std::stop_token stop) {
                        read->succeeded = self->service.refresh_display_names(installation,
                            *group,
                            read->report,
                            read->failure,
                            stop,
                            true,
                            [self, state, index, batch](const auto &value) {
                            self->progress(state, index, batch, value);
                        },
                            retry_failed);
                    };
                    work.complete = [&, read, index, anchor, target_count, group, batch](
                                        const std::optional<diagnostics::Failure> &dispatch_failure, bool) {
                        std::shared_ptr<const catalog::DisplayNameOutcomes> settled_outcomes;
                        if (read->succeeded && !dispatch_failure) {
                            add(report, read->report);
                            settled_outcomes = read->report.outcomes;
                        } else {
                            const auto &failure = dispatch_failure ? *dispatch_failure : read->failure;
                            if (failure.kind == diagnostics::FailureKind::cancelled) {
                                report.cancelled = true;
                            } else {
                                assets::log_asset_failure(diagnostics::Severity::warning,
                                    "Catalog.DisplayNames",
                                    failure,
                                    anchor,
                                    std::format("display-name batch targets={}", target_count));
                                report.failed += target_count;
                                ++report.source_failures;
                                if (report.error.empty()) {
                                    report.error = failure.message;
                                }
                                auto failed = std::make_shared<catalog::DisplayNameOutcomes>();
                                const auto source_batch =
                                    "demand:" + std::to_string(batch) + ":" + std::to_string(index);
                                for (const auto &target : *group) {
                                    failed->emplace(target.asset.asset_id,
                                        catalog::DisplayNameOutcome{
                                            asset::DataDiagnostic{failure.code, failure.message}, false, source_batch});
                                }
                                settled_outcomes = std::move(failed);
                            }
                        }
                        {
                            const std::lock_guard lock(self->mutex);
                            if (settled_outcomes) {
                                for (const auto &[id, outcome] : *settled_outcomes) {
                                    state->outcomes.insert_or_assign(id, outcome);
                                }
                            }
                            state->working.erase(index);
                            state->snapshot.result = report;
                        }
                    };
                    return jobs::Executor::BatchNext::ready;
                };
                if (!self->jobs.run_batch(
                        jobs::Lane::cpu, std::move(options), std::move(callbacks), failure, context.stop_token())) {
                    QCODEX_LOG_ERROR("Catalog.DisplayNames",
                        failure,
                        "source={} stage=batch-execution",
                        diagnostics::path_text(installation.input));
                    report.cancelled |= failure.kind == diagnostics::FailureKind::cancelled;
                    if (report.error.empty() && !report.cancelled) {
                        report.error = failure.message;
                    }
                }
                return report;
            });
            state->snapshot.task = root.view();
            registration.unlock();
            retain(root.view(), state);
            name_changed(state);
            root.when_ready([self, state, root, batch] {
                auto result = root.get();
                bool again;
                {
                    const std::lock_guard lock(self->mutex);
                    if (state->snapshot.batch != batch) {
                        return;
                    }
                    state->collecting = false;
                    state->snapshot.active = false;
                    state->snapshot.outcome = root.outcome();
                    if (result.has_value()) {
                        state->snapshot.result = std::move(result).value();
                    } else {
                        state->snapshot.result.cancelled = result.error().kind == diagnostics::FailureKind::cancelled;
                        state->snapshot.result.error = result.error().message;
                    }
                    const auto &report = state->snapshot.result;
                    state->snapshot.progress = {
                        "display_names_complete", {}, report.read + report.reused + report.failed, state->total};
                    state->working.clear();
                    ++state->snapshot.revision;
                    again = state->dirty && !state->paused && !self->closing;
                }
                self->name_changed(state);
                if (again) {
                    self->collect(state);
                }
            });
        }
        void progress(const std::shared_ptr<Names> &state,
            std::size_t index,
            std::uint64_t batch,
            const catalog::CatalogProgress &progress) {
            {
                const std::lock_guard lock(mutex);
                if (state->snapshot.batch != batch) {
                    return;
                }
                state->working[index] = progress;
                auto value = progress;
                value.completed =
                    state->snapshot.result.read + state->snapshot.result.reused + state->snapshot.result.failed;
                for (const auto &[id, work] : state->working) {
                    value.completed += work.completed;
                }
                value.total = state->total;
                state->snapshot.task.report({value.phase, value.current, "assets", value.completed, value.total});
                state->snapshot.progress = std::move(value);
                ++state->snapshot.revision;
            }
            name_changed(state);
        }
        void pause(const std::shared_ptr<Names> &state) {
            std::vector<jobs::TaskHandle> pending;
            {
                const std::lock_guard lock(mutex);
                state->paused = true;
                state->dirty = false;
                state->snapshot.result.cancelled = true;
                // Cancellation delivers a terminal snapshot to the current listeners
                // when work settles; subsequent queries cannot resume the batch.
                pending = state->tasks;
            }
            for (const auto &task : pending) {
                task.cancel();
            }
        }
    };
    LoadSession::LoadSession(const catalog::Service &service, jobs::Executor &jobs, const CatalogLoading &loading)
        : impl(std::make_shared<Impl>(service, jobs, loading)) {}
    LoadSession::~LoadSession() {
        request_shutdown();
        impl->task_scope.shutdown();
    }
    void LoadSession::request_shutdown() {
        {
            const std::lock_guard lock(impl->mutex);
            if (impl->closing) {
                return;
            }
            impl->closing = true;
        }
        cancel();
        impl->task_scope.request_shutdown();
    }
    bool LoadSession::idle() const {
        return impl->task_scope.idle();
    }
    void LoadSession::activate(std::optional<source::SourceContext> installation,
        bool directory_ready,
        std::shared_ptr<const catalog::DisplayNamePlan> plan) {
        cancel();
        {
            const std::lock_guard lock(impl->mutex);
            const auto epoch = impl->scan.epoch + 1, revision = impl->scan.revision + 1;
            impl->scan = {};
            impl->scan.epoch = epoch;
            impl->scan.revision = revision;
            impl->scan.installation = std::move(installation);
            impl->scan.directory_ready = directory_ready;
            impl->activated_plan = std::move(plan);
        }
        impl->scan_changed();
    }
    void LoadSession::dictionary_changed() {
        std::vector<std::shared_ptr<Impl::Names>> demands;
        {
            const std::lock_guard lock(impl->mutex);
            for (const auto &[id, demand] : impl->names) {
                if (demand->enabled && !demand->paused) {
                    demand->dirty = true;
                    demands.push_back(demand);
                }
            }
        }
        for (const auto &demand : demands) {
            impl->collect(demand);
        }
    }
    LoadSubscription LoadSession::subscribe_scan(std::function<void(const ScanSnapshot &)> callback) {
        const auto observer = std::make_shared<Observer<ScanSnapshot>>(std::move(callback));
        std::uint64_t id;
        {
            const std::lock_guard lock(impl->mutex);
            id = ++impl->next_id;
            impl->observers.emplace(id, observer);
        }
        impl->scan_changed();
        const std::weak_ptr<Impl> owner = impl;
        return {id, [owner, id, observer] {
            if (auto self = owner.lock()) {
                const std::lock_guard lock(self->mutex);
                self->observers.erase(id);
            }
            observer->close();
        }};
    }
    LoadSubscription LoadSession::subscribe_names(
        NameDemand demand, std::function<void(const NameSnapshot &)> callback) {
        std::ranges::sort(demand.types);
        demand.types.erase(std::unique(demand.types.begin(), demand.types.end()), demand.types.end());
        const auto observer = std::make_shared<Observer<NameSnapshot>>(std::move(callback));
        std::shared_ptr<Impl::Names> state;
        std::uint64_t id;
        {
            const std::lock_guard lock(impl->mutex);
            id = ++impl->next_id;
            for (const auto &entry : impl->names) {
                const auto &value = entry.second->demand;
                if (value.domain == demand.domain && value.types == demand.types &&
                    value.complete_domain == demand.complete_domain) {
                    state = entry.second;
                    break;
                }
            }
            if (!state) {
                state = std::make_shared<Impl::Names>();
                state->id = id;
                state->demand = std::move(demand);
            }
            state->observers.emplace(id, observer);
            impl->names.emplace(id, state);
        }
        const std::weak_ptr<Impl> owner = impl;
        return {id, [owner, state, observer, id] {
            if (auto self = owner.lock()) {
                bool pause;
                {
                    const std::lock_guard lock(self->mutex);
                    self->names.erase(id);
                    state->observers.erase(id);
                    state->priorities.erase(id);
                    state->enabled_listeners.erase(id);
                    state->paused_listeners.erase(id);
                    Impl::demand_changed(*state);
                    pause = !state->enabled;
                }
                if (pause) {
                    self->pause(state);
                }
            }
            observer->close();
        }};
    }
    bool LoadSession::refresh(
        std::vector<std::filesystem::path> paths, std::optional<bool> names_enabled, bool background) {
        const auto self = impl;
        source::SourceContext installation;
        std::uint64_t epoch;
        bool with_names;
        std::vector<jobs::TaskView> previous_names;
        {
            const std::lock_guard lock(self->mutex);
            if (self->closing || !self->scan.installation || self->scan.active) {
                return false;
            }
            if (names_enabled) {
                self->file_names_enabled = *names_enabled;
            }
            with_names = self->file_names_enabled;
            std::set<jobs::TaskId> seen_names;
            for (const auto &[id, state] : self->names) {
                if (state->snapshot.active && state->snapshot.task.valid() &&
                    seen_names.insert(state->snapshot.task.id()).second) {
                    previous_names.push_back(state->snapshot.task);
                }
                state->paused = false;
                state->paused_listeners.clear();
                Impl::demand_changed(*state);
                state->dirty = state->enabled;
            }
            installation = *self->scan.installation;
            epoch = self->scan.epoch;
            self->scan.active = true;
            self->scan.directory_ready = false;
            self->scan.cancel_requested = false;
            self->scan.background = background;
            self->scan.task = {};
            self->scan.result.reset();
            self->activated_plan.reset();
            self->scan.outcome = {jobs::State::running, {}};
            self->scan.progress = {"discover", {}, 0, std::nullopt};
            ++self->scan.revision;
        }
        for (const auto &task : previous_names) {
            task.cancel();
        }
        const std::weak_ptr<Impl> owner = self;
        const auto cancel = [owner] {
            if (const auto operation = owner.lock()) {
                operation->cancel_scan();
            }
        };
        const auto notice = NotificationCenter::begin(
            localization::message(background ? "message.catalog-controller.verifying_asset_sources"
                                             : "message.catalog-controller.load_asset_catalog"),
            {.cancel = cancel});
        {
            const std::lock_guard lock(self->mutex);
            self->scan.notification = notice;
        }
        self->scan_changed();
        catalog::RefreshRequest request{installation,
            {paths.empty() ? catalog::SourceScope::all : catalog::SourceScope::selected, std::move(paths)},
            false,
            with_names,
            [self, epoch](const catalog::CatalogProgress &value) {
            {
                const std::lock_guard lock(self->mutex);
                if (self->scan.epoch != epoch) {
                    return;
                }
                ++self->scan.revision;
                const bool ready = value.directory_ready && !self->scan.directory_ready;
                self->scan.directory_ready |= value.directory_ready;
                for (const auto &domain : value.published_domains) {
                    ++self->scan.publications[domain];
                }
                if (!self->scan.cancel_requested) {
                    for (const auto &entry : self->names) {
                        const auto &demand = entry.second;
                        if (ready ||
                            std::ranges::find(value.published_domains, demand->demand.domain) !=
                                value.published_domains.end()) {
                            demand->dirty = true;
                        }
                    }
                }
            }
            self->scan_changed();
        }};
        const auto task = self->task_scope.launch("catalog.load",
            [self, epoch, notice, request = std::move(request), previous_names = std::move(previous_names)](
                jobs::TaskContext context) mutable {
            // 只在应用的异步边界结清旧请求；Jobs 等待让出池名额并帮助执行，不消费名称报告。
            for (const auto &task : previous_names) {
                task.wait();
            }
            return self->loading.refresh(std::move(request),
                context.stop_token(),
                [self, epoch, notice, context, definitions = request.refresh_definitions](
                    const catalog::CatalogProgress &value) {
                {
                    const std::lock_guard lock(self->mutex);
                    if (self->scan.epoch != epoch) {
                        return;
                    }
                    self->scan.progress = value;
                    ++self->scan.revision;
                }
                const bool business = value.phase == "definitions" || value.phase == "business_names" ||
                    value.phase == "display_names_targets" || value.phase == "business" || value.phase == "complete" ||
                    value.phase == "cancelled";
                const std::string unit = business ? (definitions ? "roots" : "assets") : "files";
                notice.update({.progress = NotificationProgress{
                                   value.phase, catalog_progress_text(value), unit, value.completed, value.total}});
                self->scan_changed();
                std::uint32_t stage = context.snapshot().progress.stage;
                if (value.phase == "discover" || value.phase == "check" || value.phase == "check_removed") {
                    stage = 1;
                } else if (value.phase == "index" || value.phase.starts_with("index_") ||
                    value.phase == "search_texts" || value.phase == "query_indexes" || value.phase == "publish") {
                    stage = 2;
                } else if (value.phase.starts_with("names_")) {
                    stage = 3;
                } else if (value.phase == "business" || value.phase == "business_names" ||
                    value.phase == "display_names_targets" || value.phase == "definitions" ||
                    value.phase == "complete") {
                    stage = 4;
                }
                context.report({value.phase, value.current, unit, value.completed, value.total, stage, 4});
            },
                [context] {
                return context.checkpoint();
            });
        },
            background ? jobs::Priority::background : jobs::Priority::foreground);
        bool cancelled;
        {
            const std::lock_guard lock(self->mutex);
            self->scan_task = task.view();
            self->scan.task = task.view();
            cancelled = self->scan.cancel_requested || self->scan.epoch != epoch;
        }
        if (cancelled) {
            task.cancel();
        }
        notice.update({.actions = NotificationActions{.cancel = cancel, .pause = [task] {
            task.pause();
        }, .resume = [task] {
            task.resume();
        }}});
        self->retain(task.view());
        self->scan_changed();
        task.when_ready([self, task, epoch, notice] {
            auto report = task.get();
            const auto outcome = task.outcome();
            if (report.has_value()) {
                const auto &value = report.value();
                const auto detail = localization::message(
                    "message.catalog-controller.catalog_refresh_finished_updated_reused_failed_removed",
                    {value.indexed, value.reused, value.failed, value.removed});
                if (value.cancelled) {
                    notice.finish({.detail = detail, .cancelled = true});
                } else if (value.failure) {
                    notice.finish({.detail = detail, .failure = *value.failure});
                } else if (value.failed) {
                    notice.finish(
                        {.detail = detail, .failure = diagnostics::Failure{"catalog_refresh_failed", detail}});
                } else {
                    notice.finish({.detail = detail});
                }
            } else if (report.error().kind == diagnostics::FailureKind::cancelled) {
                notice.finish({.detail = report.error().message, .cancelled = true});
            } else {
                notice.finish({.failure = report.error()});
            }
            std::vector<std::shared_ptr<Impl::Names>> demands;
            {
                const std::lock_guard lock(self->mutex);
                if (self->scan.epoch != epoch) {
                    return;
                }
                self->scan.active = false;
                self->scan.outcome = outcome;
                if (report.has_value()) {
                    self->scan.result = std::make_shared<catalog::CatalogRefresh>(std::move(report).value());
                    const auto &value = *self->scan.result;
                    if (!value.cancelled && !self->scan.cancel_requested) {
                        for (const auto &entry : self->names) {
                            const auto &demand = entry.second;
                            // 本次加载的计划在收集时按目录和词库修订核验，成功覆盖直接投影给面板。
                            demand->dirty |= demand->enabled;
                            if (demand->dirty && demand->enabled && !demand->paused) {
                                demands.push_back(demand);
                            }
                        }
                    }
                }
                ++self->scan.revision;
            }
            self->scan_changed();
            for (const auto &state : demands) {
                self->collect(state);
            }
        });
        return true;
    }
    void LoadSession::Impl::cancel_scan() {
        std::vector<std::shared_ptr<Names>> demands;
        jobs::TaskHandle scan;
        NotificationTask notice;
        bool notify;
        {
            const std::lock_guard lock(this->mutex);
            notify = this->scan.active;
            this->scan.cancel_requested = true;
            notice = this->scan.notification;
            scan = this->scan_task;
            for (const auto &[id, state] : this->names) {
                demands.push_back(state);
            }
            if (notify) {
                ++this->scan.revision;
            }
        }
        if (notice) {
            notice.update({.cancelling = true});
        }
        scan.cancel();
        for (const auto &state : demands) {
            this->pause(state);
        }
        if (notify) {
            this->scan_changed();
        }
    }
    void LoadSession::cancel() {
        impl->cancel_scan();
    }
    void LoadSession::request_names(std::uint64_t id, std::vector<asset::DisplayNameTarget> priority, bool retry) {
        std::shared_ptr<Impl::Names> state;
        {
            const std::lock_guard lock(impl->mutex);
            const auto at = impl->names.find(id);
            if (at == impl->names.end()) {
                return;
            }
            state = at->second;
            if ((state->paused || state->paused_listeners.contains(id)) && !retry) {
                return;
            }
            if (retry) {
                state->paused = false;
                state->paused_listeners.erase(id);
                state->attempted.clear();
                state->outcomes.clear();
                state->name_revision.clear();
                state->retry_failed = true;
            }
            state->enabled_listeners.insert(id);
            state->priorities[id] = std::move(priority);
            Impl::demand_changed(*state);
            state->dirty = true;
            ++state->snapshot.revision;
        }
        impl->collect(state);
        impl->name_changed(state);
    }
    void LoadSession::pause_names(std::uint64_t id) {
        std::shared_ptr<Impl::Names> state;
        std::shared_ptr<Observer<NameSnapshot>> observer;
        NameSnapshot terminal;
        bool pause;
        {
            const std::lock_guard lock(impl->mutex);
            const auto at = impl->names.find(id);
            if (at == impl->names.end()) {
                return;
            }
            state = at->second;
            state->paused_listeners.insert(id);
            Impl::demand_changed(*state);
            pause = !state->enabled;
            observer = state->observers.at(id);
            terminal = state->snapshot;
            terminal.active = false;
            terminal.outcome.state = jobs::State::cancelled;
            terminal.result.cancelled = true;
            terminal.progress.phase = "display_names_cancelled";
            terminal.active_sources.clear();
            terminal.revision = ++state->snapshot.revision;
        }
        observer->send(terminal);
        if (pause) {
            impl->pause(state);
        }
    }
}
