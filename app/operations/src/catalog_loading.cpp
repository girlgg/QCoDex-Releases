#include <qcodex/application/catalog_loading.hpp>
#include <qcodex/diagnostics/log.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/measurement/scope.hpp>
#include <chrono>
#include <algorithm>
#include <cmath>
#include <numeric>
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
            : progress.phase == "assembly_rosters"
            ? localization::message("message.catalog-controller.preparing_assembly_rosters")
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
    CatalogLoadDurations catalog_load_durations(const catalog::CatalogRefresh &report) {
        const auto discovery = report.discover_ms + report.check_ms;
        const auto sources = std::max(0.0, report.index_ms - report.query_indexes_ms);
        // 两条名称流水线在目录提交后并行。只取一次剩余墙钟，不能相加线程用时。
        const auto tail = std::max(0.0, report.total_ms - discovery - report.index_ms);
        return {discovery, sources, report.query_indexes_ms, tail};
    }

    CatalogLoadEstimate::CatalogLoadEstimate(std::optional<CatalogLoadDurations> previous)
        // 无历史时采用首次建库实测的阶段比例；批次内的进度不参与阶段间权重计算。
        : estimates(previous.value_or(CatalogLoadDurations{4000, 150000, 55000, 160000})) {}

    unsigned CatalogLoadEstimate::observe(const catalog::CatalogProgress &progress) {
        const std::lock_guard lock(mutex);
        const std::string_view phase = progress.phase;
        const auto fraction = [](std::uint64_t done, std::uint64_t total) {
            return total ? double(std::min(done, total)) / double(total) : 0.0;
        };
        const auto count = fraction(progress.completed, progress.total.value_or(0));
        const auto &[discovery, sources, indexes, names] = estimates;
        const auto total = std::max(1.0, discovery + sources + indexes + names);
        double done = 0;
        if (phase == "check" || phase == "check_removed") {
            done = discovery * (phase == "check_removed" ? 1.0 : count);
        } else if (phase == "index") {
            done = discovery + sources * count;
        } else if (phase.starts_with("index_") || phase == "search_texts" || phase == "query_indexes" ||
            phase == "publish" || phase == "catalog_ready") {
            // 各索引耗时不等。只在收到下一个真实阶段时计入上一项，重建搜索与提交单独留量。
            const auto built = phase == "index_name"             ? 0.09
                : phase == "index_native"                        ? 0.29
                : phase == "index_locator"                       ? 0.55
                : phase == "search_texts"                        ? 0.79
                : phase == "query_indexes"                       ? 0.89
                : phase == "index_commit"                        ? 0.95
                : phase == "publish" || phase == "catalog_ready" ? 1.0
                                                                 : 0.0;
            done = discovery + sources + indexes * built;
        } else if (phase.starts_with("names_") || phase.starts_with("display_names_") ||
            phase.starts_with("business") || phase == "definitions") {
            // 写入、核验与汇总的分母仅属于当前事务。全局只采纳按来源及按目标累计的计数。
            if (phase == "names_read" || phase == "names_last") {
                files = std::max(files, count);
            } else if (phase == "names_status" || !phase.starts_with("names_")) {
                files = 1;
            }
            if (progress.display_counts) {
                const auto &counts = *progress.display_counts;
                business = std::max(
                    business, fraction(counts.assembly + counts.maps, counts.assembly_total + counts.map_total));
            }
            done = discovery + sources + indexes + names * std::lerp(files, business, 0.75);
        }
        // 保留最终列表发布的进度，活动阶段的计数满格也只表示该阶段已处理。
        percent = std::max(percent, static_cast<unsigned>(std::min(98.0, 100.0 * done / total)));
        return percent;
    }

    CatalogLoading::CatalogLoading(
        jobs::Executor &executor, const catalog::Service &catalog, const composition::IndexService &definitions)
        : catalog(catalog), definitions(definitions), executor(executor),
          index_connection(catalog.index_committed().Subscribe([this](const catalog::IndexCommit &commit) {
              const std::lock_guard lock(mutex);
              committed_sources.insert(io::path_key(commit.path));
              for (const auto &path : commit.affected_sources) {
                  committed_sources.insert(io::path_key(path));
              }
          })),
          names_connection(catalog.names_committed().Subscribe([this](const catalog::NamesCommit &commit) {
              const std::lock_guard lock(mutex);
              named_sources.insert(io::path_key(commit.path));
          })) {}
    namespace {
        /** @brief 将领域普通回调交给执行器；不解释来源、数据库或发布条件。 */
        template<class Preparations>
        bool prepare_sources(jobs::Executor &executor,
            const Preparations &preparations,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            jobs::Executor::BatchOptions options;
            options.concurrency = std::max(
                std::size_t{1}, executor.worker_counts().concurrency[static_cast<std::size_t>(jobs::Lane::cpu)]);
            options.bytes = preparations.byte_limit;
            jobs::Executor::BatchCallbacks callbacks;
            callbacks.retained_bytes = preparations.retained_bytes;
            callbacks.safe_point = preparations.safe_point;
            callbacks.next = [&preparations](std::uint64_t available, jobs::Executor::BatchWork &work) {
                using Work = std::conditional_t<std::same_as<Preparations, catalog::SourcePreparations>,
                    catalog::SourcePreparation,
                    composition::SourcePreparation>;
                Work source;
                const auto next = preparations.next(available, source);
                work.bytes = source.bytes;
                work.run = std::move(source.prepare);
                work.complete = std::move(source.complete);
                return static_cast<jobs::Executor::BatchNext>(next);
            };
            return executor.run_batch(jobs::Lane::cpu, std::move(options), std::move(callbacks), failure, stop);
        }
    }
    bool CatalogLoading::prepare_assembly(const source::SourceContext &context,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const composition::RosterProgressSink &progress,
        const catalog::SourceSelection &selection,
        bool force) const {
        std::unique_lock loading(load_mutex, std::try_to_lock);
        if (!loading.owns_lock()) {
            failure = {"catalog_busy", "Catalog indexing in progress"};
            return false;
        }
        composition::IndexExecution execution;
        execution.progress = progress;
        execution.prepare_sources =
            [this](const composition::SourcePreparations &work, diagnostics::Failure &issue, std::stop_token cancel) {
            return prepare_sources(executor, work, issue, cancel);
        };
        return definitions.prepare_rosters(context, selection, execution, failure, stop, force);
    }
    catalog::CatalogRefresh CatalogLoading::refresh(catalog::RefreshRequest request,
        std::stop_token stop,
        const catalog::CatalogProgressSink &progress,
        const std::function<bool()> &safe_point,
        bool overlap_names) const {
        using Clock = std::chrono::steady_clock;
        const auto started = Clock::now();
        std::unique_lock loading(load_mutex, std::try_to_lock);
        if (!loading.owns_lock()) {
            catalog::CatalogRefresh busy;
            busy.failure =
                diagnostics::Failure{"catalog_busy", "A catalog load and its business indexing are already active"};
            return busy;
        }
        {
            const std::lock_guard lock(mutex);
            committed_sources.clear();
            named_sources.clear();
        }
        request.refresh_names = true;
        catalog::RefreshExecution execution;
        execution.safe_point = safe_point;
        // 两路读名称各有自己的分母。目录未结清时只附带业务计数，切换时立即重放最新进度。
        std::mutex progress_mutex;
        catalog::CatalogProgress directory, display;
        bool directory_finished = false;
        execution.progress = [&](const catalog::CatalogProgress &value) {
            if (progress && value.phase != "complete") {
                const std::lock_guard lock(progress_mutex);
                directory = value;
                directory.display_counts = display.display_counts;
                progress(directory);
            }
        };
        execution.prepare_sources = [this](const catalog::SourcePreparations &preparations,
                                        diagnostics::Failure &failure,
                                        std::stop_token cancel) {
            return prepare_sources(executor, preparations, failure, cancel);
        };
        composition::IndexExecution business;
        business.prepare_browser = true;
        business.safe_point = safe_point;
        business.prepare_sources = [this](const composition::SourcePreparations &preparations,
                                       diagnostics::Failure &failure,
                                       std::stop_token cancel) {
            return prepare_sources(executor, preparations, failure, cancel);
        };
        business.progress = [&](const composition::RosterProgress &value) {
            if (!progress) {
                return;
            }
            const std::lock_guard lock(progress_mutex);
            display = {value.phase, localization::render(value.message), value.completed, value.total};
            display.display_counts = value.display_counts;
            if (directory_finished) {
                progress(display);
            } else if (display.display_counts && !directory.phase.empty()) {
                directory.display_counts = display.display_counts;
                progress(directory);
            }
        };
        // 只有全范围普通加载没有待合并的局部提交范围。未稳定的目录不能提前解析跨来源引用。
        jobs::TaskScope name_jobs(executor, jobs::Lane::io);
        jobs::Task<composition::IndexReport> concurrent_names;
        double parallel_names_ms = 0;
        if (overlap_names && !request.refresh_definitions && request.sources.scope == catalog::SourceScope::all) {
            execution.directory_committed = [&](const source::SourceContext &source) {
                concurrent_names = name_jobs.launch(
                    "catalog.prepare-display-names", [&, source, work = business](jobs::TaskContext &task) mutable {
                    const auto names_started = Clock::now();
                    std::stop_source combined;
                    const auto cancel = [&] {
                        combined.request_stop();
                    };
                    std::stop_callback requested(stop, cancel);
                    std::stop_callback shutdown(task.stop_token(), cancel);
                    work.safe_point = [&] {
                        return !combined.stop_requested();
                    };
                    auto indexed = definitions.index(source, {}, false, work, combined.get_token());
                    parallel_names_ms = std::chrono::duration<double, std::milli>(Clock::now() - names_started).count();
                    return indexed;
                });
            };
        }
        auto report = catalog.refresh(request, execution, stop);
        {
            const std::lock_guard lock(progress_mutex);
            directory_finished = true;
            if (progress && concurrent_names.valid() && !report.cancelled && !stop.stop_requested()) {
                if (display.phase.empty()) {
                    progress({"display_names_targets", {}, 0, {}});
                } else {
                    progress(display);
                }
            }
        }
        report.names_ready =
            report.names && !report.names->cancelled && !report.names->failed && !report.names->failure;
        if (!concurrent_names.valid() && (report.cancelled || stop.stop_requested())) {
            report.cancelled = true;
            if (!report.failure) {
                report.failure = diagnostics::cancellation_failure();
            }
            report.total_ms = std::chrono::duration<double, std::milli>(Clock::now() - started).count();
            return report;
        }
        if (!concurrent_names.valid() && safe_point && !safe_point()) {
            report.cancelled = true;
            report.failure = diagnostics::cancellation_failure();
            report.total_ms = std::chrono::duration<double, std::milli>(Clock::now() - started).count();
            return report;
        }
        const auto context = report.source.value_or(request.source);
        auto selected = request.sources;
        {
            const std::lock_guard lock(mutex);
            if (selected.scope == catalog::SourceScope::selected) {
                for (const auto &path : committed_sources) {
                    const auto relative = path.lexically_relative(
                        io::path_key(context.members.empty() ? context.asset_root : context.input));
                    if (!relative.empty() && *relative.begin() != L".." &&
                        std::ranges::none_of(selected.paths, [&](const auto &candidate) {
                        return io::path_key(candidate) == path;
                    })) {
                        selected.paths.push_back(path);
                    }
                }
                for (const auto &path : named_sources) {
                    const auto relative = path.lexically_relative(
                        io::path_key(context.members.empty() ? context.asset_root : context.input));
                    if (!relative.empty() && *relative.begin() != L".." &&
                        std::ranges::none_of(selected.paths, [&](const auto &candidate) {
                        return io::path_key(candidate) == path;
                    })) {
                        selected.paths.push_back(path);
                    }
                }
            }
            committed_sources.clear();
            named_sources.clear();
        }
        const auto business_started = Clock::now();
        composition::IndexReport result;
        if (concurrent_names.valid()) {
            auto completed = concurrent_names.get();
            if (completed) {
                result = std::move(completed).value();
            } else {
                result.failure = completed.error();
                result.cancelled = result.failure->kind == diagnostics::FailureKind::cancelled;
                result.names_ready = false;
            }
        } else {
            result = definitions.index(context, std::move(selected), request.refresh_definitions, business, stop);
        }
        const auto roster_started = Clock::now();
        if (!report.failure && !report.cancelled && !result.cancelled && !stop.stop_requested()) {
            diagnostics::Failure roster_failure;
            // 依赖变化会使所选文件以外的根失效，扫描后统一查询当前安装的缺项。
            const bool requested = request.sources.scope == catalog::SourceScope::all ||
                (request.sources.scope == catalog::SourceScope::selected && !request.sources.paths.empty());
            if (requested && !definitions.prepare_rosters(context, {}, business, roster_failure, stop)) {
                if (roster_failure.kind == diagnostics::FailureKind::cancelled) {
                    result.cancelled = true;
                } else {
                    report.failure = roster_failure;
                }
            }
        }
        report.business_ms = concurrent_names.valid()
            ? parallel_names_ms + std::chrono::duration<double, std::milli>(Clock::now() - roster_started).count()
            : std::chrono::duration<double, std::milli>(Clock::now() - business_started).count();
        report.names_ready = report.names_ready && result.names_ready;
        report.business = {result.requested,
            result.processed,
            result.reused,
            result.unavailable,
            result.failed,
            result.ready,
            result.cancelled};
        report.business.definitions_requested = request.refresh_definitions;
        report.business.names_read = result.names_read;
        report.business.names_reused = result.names_reused;
        report.business.names_failed = result.names_failed;
        report.composition_names_ms = result.names_ms;
        report.definitions_ms = result.definitions_ms;
        report.composition_source_prepare_ms = result.source_prepare_ms;
        report.business_publish_ms = result.publish_ms;
        report.business_verify_ms = result.verify_ms;
        report.business_source_batches = result.source_batches;
        report.business_budget_retries = result.budget_retries;
        report.cancelled |= result.cancelled;
        if (result.failure) {
            if (request.refresh_definitions || result.cancelled) {
                if (!report.failure) {
                    report.failure = result.failure;
                }
            } else {
                QCODEX_LOG_WARNING(
                    "Catalog.LoadNames", *result.failure, "source={}", diagnostics::path_text(context.input));
            }
        }
        if (result.failed && !report.failure) {
            report.failure = diagnostics::Failure{"business_index_incomplete",
                "Some requested composition or map definitions could not be indexed",
                diagnostics::FailureKind::error,
                {},
                true};
        }
        report.failures.insert(report.failures.end(), result.failures.begin(), result.failures.end());
        if (report.cancelled && !report.failure) {
            report.failure = diagnostics::cancellation_failure();
        }
        report.total_ms = std::chrono::duration<double, std::milli>(Clock::now() - started).count();
        {
            const std::lock_guard lock(mutex);
            committed_sources.clear();
            named_sources.clear();
        }
        const auto completed = request.refresh_definitions
            ? report.business.processed + report.business.reused
            : report.business.names_read + report.business.names_reused + report.business.names_failed;
        const auto requested = request.refresh_definitions ? report.business.requested : result.names_requested;
        if (request.publications) {
            request.publications(
                {report.cancelled ? "cancelled" : "business_complete", {}, completed, requested, 0, {}, true});
        }
        if (progress) {
            progress({report.cancelled ? "cancelled" : "complete", {}, completed, requested});
        }
        return report;
    }
}
