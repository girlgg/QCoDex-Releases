#include <qcodex/application/catalog_loading.hpp>
#include <qcodex/diagnostics/log.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/measurement/scope.hpp>
#include <chrono>
#include <algorithm>
namespace qcodex::application {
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
    catalog::CatalogRefresh CatalogLoading::refresh(catalog::RefreshRequest request,
        std::stop_token stop,
        const catalog::CatalogProgressSink &progress,
        const std::function<bool()> &safe_point) const {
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
        execution.progress = [progress](const catalog::CatalogProgress &value) {
            if (progress && value.phase != "complete") {
                progress(value);
            }
        };
        execution.prepare_sources = [this](const catalog::SourcePreparations &preparations,
                                        diagnostics::Failure &failure,
                                        std::stop_token cancel) {
            return prepare_sources(executor, preparations, failure, cancel);
        };
        auto report = catalog.refresh(request, execution, stop);
        report.names_ready =
            report.names && !report.names->cancelled && !report.names->failed && !report.names->failure;
        if (report.cancelled || stop.stop_requested()) {
            report.cancelled = true;
            if (!report.failure) {
                report.failure = diagnostics::cancellation_failure();
            }
            report.total_ms = std::chrono::duration<double, std::milli>(Clock::now() - started).count();
            return report;
        }
        if (safe_point && !safe_point()) {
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
        composition::IndexExecution business;
        business.safe_point = safe_point;
        business.prepare_sources = [this](const composition::SourcePreparations &preparations,
                                       diagnostics::Failure &failure,
                                       std::stop_token cancel) {
            return prepare_sources(executor, preparations, failure, cancel);
        };
        business.progress = [progress](const composition::RosterProgress &value) {
            if (progress) {
                progress({value.phase, localization::render(value.message), value.completed, value.total});
            }
        };
        const auto result =
            definitions.index(context, std::move(selected), request.refresh_definitions, business, stop);
        report.name_plan = result.name_plan;
        report.business_ms = std::chrono::duration<double, std::milli>(Clock::now() - business_started).count();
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
