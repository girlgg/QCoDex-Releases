#include <qcodex/diagnostics/log.hpp>
#include "catalog_state.hpp"
#include <qcodex/measurement/scope.hpp>
#include <algorithm>
#include <chrono>
#include <qcodex/io/path.hpp>
#include <qcodex/io/read_only_file.hpp>

namespace qcodex::catalog {
    bool Service::name_status(const source::SourceContext &context,
        asset::NameIndexStatus &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        asset::NameIndexStatus result;
        database::ReadSession view;
        database::Version version;
        if (!database.read(view, operation_failure, stop) ||
            !detail::version(view, context, version, operation_failure) ||
            !view.name_counts(version.id, result.named, result.completed, operation_failure)) {
            return false;
        }
        operation_output = std::move(result);
        return true;
    }
    bool Service::name_index_available(
        const source::SourceContext &context, bool &operation_output, diagnostics::Failure &operation_failure) const {
        asset::SourceAdapterDescription description_input_value;
        if (!source_service.descriptor(context, description_input_value, operation_failure)) {
            return false;
        }
        auto description = std::move(description_input_value);
        operation_output = std::move(!description.name_reader_revision.empty());
        return true;
    }
    bool Service::asset_names(const source::SourceContext &context,
        std::string_view id,
        names::ResolvedName &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        catalog::CatalogEntry entry;
        if (!asset(context, id, entry, operation_failure, stop)) {
            return false;
        }
        names::ResolvedName result;
        result.fallback_name = entry.ref.native_key;
        result.evidence = entry.name_evidence;
        result.ambiguous = entry.name_ambiguous;
        if (!result.ambiguous && !entry.name_evidence.empty()) {
            result.display_name = entry.name_evidence.front().name;
        } else if (entry.shared_name && !entry.shared_name->name.empty()) {
            result.display_name = entry.shared_name->name;
            result.ambiguous = entry.shared_name->candidates > 1 && !entry.shared_name->manual;
        }
        operation_output = std::move(result);
        return true;
    }
    struct Service::NameRun {
        const Service &service;
        const source::SourceContext &context;
        bool retry_failed;
        const std::optional<std::vector<std::filesystem::path>> &discovered_sources;
        catalog::CatalogProgressSink observe;
        std::stop_token stop;
        catalog::CatalogProgressSink sink;
        database::Database &database;
        const assets::SourceService &source_service;
        const std::filesystem::path &root;
        std::shared_ptr<CatalogState> state;
        asset::NameIndexReport report;
        database::Version version;
        std::vector<database::File> files;
        std::map<database::Id, std::filesystem::path> input_roots;
        std::string catalog, reader_revision;
        /** @brief 一项已核验名称事实及其来源 lease，持有至本批提交或丢弃。 */
        struct PreparedNames {
            database::File file;
            asset::SourceRef source;
            std::string bookkeeping, reader_revision;
            std::vector<database::NameUpdate> updates;
            std::vector<io::ReadOnlyFile> leases;
            std::vector<std::shared_ptr<const asset::ISourceLease>> source_leases;
        };
        /** @brief 名称读取任务的私有结果；进度、计数和写入由调用线程消费。 */
        struct FileRead {
            PreparedNames prepared;
            diagnostics::Failure failure;
            bool reused = false;
            bool ready = false;
            double targets_ms = 0, read_ms = 0, transport_ms = 0, hash_ms = 0, patch_ms = 0, directory_ms = 0;
        };
        memory::Lease publication_charge;
        std::vector<PreparedNames> pending;
        std::uint64_t pending_bytes = 0;
        std::size_t pending_updates = 0, update_limit = 4096;
        std::chrono::steady_clock::time_point started = std::chrono::steady_clock::now();
        NameRun(const Service &service,
            const NameIndexRequest &request,
            catalog::CatalogProgressSink observe,
            std::stop_token stop)
            : service(service), context(request.source), retry_failed(request.retry_failed),
              discovered_sources(request.discovered_sources), observe(std::move(observe)), stop(stop),
              sink(request.progress), database(service.database), source_service(service.source_service),
              root(service.root), state(service.state) {}
        void progress(const catalog::CatalogProgress &value) const {
            if (observe) {
                observe(value);
            }
            if (sink) {
                sink(value);
            }
        }
        /** @brief 发布前复核本批全部来源 lease，并由 Database 核对期望文件后原子提交。 */
        bool publish(
            std::span<const PreparedNames> sources, std::vector<database::Id> &changed, diagnostics::Failure &failure) {
            std::vector<database::NameUpdate> updates;
            std::vector<database::File> expected;
            std::vector<database::NameReadiness> readiness;
            {
                QCODEX_MEASURE_SCOPE(Catalog::PrepareNamePublication);
                std::size_t verified = 0;
                for (const auto &source : sources) {
                    if (verified % 64 == 0) {
                        progress({"names_inputs", {}, verified, sources.size()});
                    }
                    ++verified;
                    for (const auto &lease : source.leases) {
                        if (!lease.verify(failure)) {
                            return false;
                        }
                    }
                    for (const auto &lease : source.source_leases) {
                        if (!lease->verify(failure)) {
                            return false;
                        }
                    }
                    updates.insert(updates.end(), source.updates.begin(), source.updates.end());
                    expected.push_back(source.file);
                    readiness.push_back({source.file.id, source.source.revision, source.reader_revision});
                }
            }
            const auto write_progress = [&](database::NameWriteStep step, std::size_t done, std::size_t total) {
                using enum database::NameWriteStep;
                switch (step) {
                case waiting:
                    progress({"names_wait", {}, 0, {}});
                    break;
                case verify:
                    progress({"names_verify", {}, done, total});
                    break;
                case update:
                    progress({"names_publish", {}, done, total});
                    break;
                case readiness:
                    progress({"names_ready", {}, done, total});
                    break;
                case summarize:
                    progress({"names_summary", {}, done, total});
                    break;
                case commit:
                    progress({"names_commit", {}, 0, {}});
                    break;
                }
            };
            bool any_changed;
            return database.assets().publish_names(
                updates, any_changed, failure, stop, expected, 0, readiness, &changed, nullptr, write_progress);
        }
        /** @brief 仅按已提交来源更新实际计数、名称缓存修订及同步提交通知。 */
        void committed(std::span<const PreparedNames> sources, std::vector<database::Id> &changed) {
            std::ranges::sort(changed);
            ++report.commits;
            QCODEX_MEASURE_COUNT(Catalog::NameCommits, 1);
            for (const auto &source : sources) {
                {
                    const std::lock_guard lock(state->mutex);
                    state->named_files[source.bookkeeping] = source.source.revision + source.reader_revision;
                }
                ++report.processed;
                ++report.completed;
                std::uint64_t count = 0;
                for (const auto &update : source.updates) {
                    count += std::ranges::binary_search(changed, update.asset);
                }
                report.changed += count;
                service.names_commit.Broadcast({source.source.path, source.source.revision, count});
            }
        }
        /** @brief 串行提交当前有界批次；普通失败逐来源隔离，取消保留此前已提交成果。 */
        bool flush(diagnostics::Failure &failure) {
            if (pending.empty()) {
                return true;
            }
            // 先声明额度，再转移输入，确保来源与更新缓冲先析构、额度最后归还。
            auto charge = std::move(publication_charge);
            auto sources = std::exchange(pending, {});
            pending_bytes = 0;
            const auto published_updates = std::exchange(pending_updates, 0);
            QCODEX_MEASURE_SCOPE(Catalog::PublishFileNames);
            const auto publish_started = std::chrono::steady_clock::now();
            std::vector<database::Id> changed;
            diagnostics::Failure publication_failure;
            if (publish(sources, changed, publication_failure)) {
                committed(sources, changed);
            } else if (publication_failure.kind == diagnostics::FailureKind::cancelled) {
                report.cancelled = true;
                report.failure = std::move(publication_failure);
            } else {
                for (const auto &source : sources) {
                    const auto one = std::span(&source, 1);
                    if (publish(one, changed, publication_failure)) {
                        committed(one, changed);
                    } else if (publication_failure.kind == diagnostics::FailureKind::cancelled) {
                        report.cancelled = true;
                        report.failure = std::move(publication_failure);
                        break;
                    } else {
                        QCODEX_LOG_ERROR("Catalog.Names",
                            publication_failure,
                            "source={} stage=publish",
                            diagnostics::path_text(version.root / source.file.relative_path));
                        ++report.failed;
                        report.failures.push_back(
                            {source.file.relative_path, {}, publication_failure.code, publication_failure.message});
                    }
                }
            }
            const auto elapsed =
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - publish_started).count();
            report.publish_ms += elapsed;
            // 根据最近实际发布耗时调整下一批准入上限，单一来源始终原子提交。
            if (elapsed > 1500 && published_updates) {
                update_limit = std::max<std::size_t>(512, update_limit / 2);
            } else if (elapsed < 500 && published_updates >= update_limit / 2) {
                update_limit = std::min<std::size_t>(8192, update_limit * 2);
            }
            if (report.failure && report.failure->kind == diagnostics::FailureKind::cancelled) {
                failure = *report.failure;
                return false;
            }
            return true;
        }
        bool discover(diagnostics::Failure &failure) {
            QCODEX_MEASURE_SCOPE(Catalog::PlanFileNames);
            asset::SourceAdapterDescription descriptor_input_value;
            if (!source_service.descriptor(context, descriptor_input_value, failure)) {
                return false;
            }
            auto descriptor = std::move(descriptor_input_value);
            const auto &description = descriptor;
            reader_revision = description.name_reader_revision;
            if (description.name_reader_revision.empty()) {
                return true;
            }
            {
                database::ReadSession view_input_value;
                if (!database.read(view_input_value, failure, stop)) {
                    return false;
                }
                auto view = std::move(view_input_value);
                database::Version found_input_value;
                if (!detail::version(view, context, found_input_value, failure)) {
                    return false;
                }
                auto found = std::move(found_input_value);
                std::vector<database::File> known_input_value;
                if (discovered_sources) {
                    std::set<std::string> selected;
                    for (const auto &path : *discovered_sources) {
                        std::string relative;
                        if (!io::encode_path(detail::relative(path, found.root), relative, failure)) {
                            return false;
                        }
                        if (!selected.insert(relative).second) {
                            continue;
                        }
                        std::optional<database::File> file;
                        if (!view.file(found.id, relative, file, failure)) {
                            return false;
                        }
                        if (file) {
                            known_input_value.push_back(std::move(*file));
                        }
                    }
                } else if (!view.files(found.id, known_input_value, failure)) {
                    return false;
                }
                auto known = std::move(known_input_value);
                version = std::move(found);
                files = std::move(known);
                if (files.size() > 1) {
                    std::vector<std::pair<database::Id, std::uint64_t>> weights;
                    if (!view.object_counts(version.id, weights, failure)) {
                        return false;
                    }
                    const std::map<database::Id, std::uint64_t> objects(weights.begin(), weights.end());
                    const auto weight = [&](const database::File &file) {
                        const auto found = objects.find(file.id);
                        return std::pair(found == objects.end() ? std::uint64_t{0} : found->second, file.size);
                    };
                    std::ranges::stable_sort(files, std::greater{}, weight);
                }
                std::vector<database::Version> versions;
                if (!view.versions(versions, failure)) {
                    return false;
                }
                for (const auto &version : versions) {
                    input_roots.emplace(version.id, version.root);
                }
            }
            std::set<std::string> owned;
            const auto own = [&](const std::filesystem::path &path) {
                std::string relative;
                if (!io::encode_path(detail::relative(path, version.root), relative, failure)) {
                    return false;
                }
                owned.insert(std::move(relative));
                return true;
            };
            if (discovered_sources) {
                for (const auto &path : *discovered_sources) {
                    if (!own(path)) {
                        return false;
                    }
                }
            } else {
                assets::SourceDiscovery discovered;
                if (!source_service.discover(context, discovered, failure, stop)) {
                    return false;
                }
                if (!discovered.failures.empty()) {
                    failure = discovered.failures.front().failure;
                    return false;
                }
                for (const auto &candidate : discovered.candidates) {
                    if (!own(candidate.path)) {
                        return false;
                    }
                }
            }
            std::erase_if(files, [&](const auto &file) {
                return !owned.contains(file.relative_path);
            });
            std::string id_input_value;
            if (!detail::catalog_id(version, id_input_value, failure)) {
                return false;
            }
            auto id = std::move(id_input_value);
            catalog = std::move(id);
            report.total = files.size();
            return true;
        }
        bool index_file(const database::File &file, FileRead &result, std::stop_token cancel) const {
            auto &failure = result.failure;
            database::ReadSession view;
            if (!database.read(view, failure, cancel)) {
                return false;
            }
            asset::SourceRef ref;
            if (!detail::source_ref(view, file, ref, failure)) {
                return false;
            }
            const auto bookkeeping = catalog + ":" + ref.source_id;
            {
                const std::lock_guard lock(state->mutex);
                const auto known = state->named_files.find(bookkeeping);
                result.reused = !retry_failed && known != state->named_files.end() &&
                    known->second == ref.revision + reader_revision;
            }
            if (result.reused) {
                return true;
            }
            if (!view.derivation_ready({file.id, ref.revision, reader_revision}, result.reused, failure)) {
                return false;
            }
            if (result.reused) {
                return true;
            }
            return read_file(file, view, ref, bookkeeping, result, cancel);
        }
        bool read_file(const database::File &file,
            database::ReadSession &view,
            const asset::SourceRef &ref,
            const std::string &bookkeeping,
            FileRead &result,
            std::stop_token cancel) const {
            auto &failure = result.failure;
            QCODEX_MEASURE_SCOPE(Catalog::ReadFileNames);
            const auto targets_started = std::chrono::steady_clock::now();
            std::vector<database::File> inputs;
            std::vector<io::ReadOnlyFile> leases;
            if (!view.inputs_for_file(file.id, inputs, failure)) {
                return false;
            }
            for (const auto &input : inputs) {
                const auto root = input_roots.find(input.version);
                std::filesystem::path relative;
                if (root == input_roots.end() || !io::decode_path(input.relative_path, relative, failure)) {
                    if (failure.code.empty()) {
                        failure = {"source_changed", "A name input root was removed"};
                    }
                    return false;
                }
                io::ReadOnlyFile lease;
                if (!io::ReadOnlyFile::open(root->second / relative, lease, failure)) {
                    return false;
                }
                if (lease.opened_observation().size != input.size ||
                    lease.opened_observation().modified != input.modified_time) {
                    failure = {"source_changed", "A name input differs from its indexed file facts"};
                    return false;
                }
                leases.push_back(std::move(lease));
            }
            std::map<database::Id, database::NameUpdate> updates;
            std::vector<std::shared_ptr<const asset::ISourceLease>> source_leases;
            std::vector<database::NameTargetKey> keys;
            std::vector<asset::OccurrenceName> evidence;
            const auto verify_batch = [&] {
                if (keys.empty()) {
                    return true;
                }
                std::vector<database::NameIdentity> identities;
                if (!view.name_identities(file.id, keys, identities, failure)) {
                    return false;
                }
                for (std::size_t i = 0; i < identities.size(); ++i) {
                    auto &stored = identities[i];
                    auto &named = evidence[i];
                    if (stored.type != named.type_id || stored.native_key != named.native_key) {
                        failure = {
                            "invalid_name_evidence", "Name evidence does not identify its current asset and input"};
                        return false;
                    }
                    auto &update = updates[stored.asset];
                    update.asset = stored.asset;
                    update.expected_locator = std::move(stored.locator);
                    update.names.push_back({"",
                        std::move(named.evidence.name),
                        named.evidence.kind == names::EvidenceKind::direct ? "direct" : "verified_hash",
                        ""});
                }
                keys.clear();
                evidence.clear();
                return true;
            };
            const auto read_target = [&](const asset::FileNameTarget &input) {
                if (cancel.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                bool needed;
                if (!source_service.file_names_needed(context, input, needed, failure)) {
                    return false;
                }

                if (!needed) {
                    return true;
                }
                const auto read_started = std::chrono::steady_clock::now();
                asset::SourceNames names_input_value;
                if (!source_service.file_names(context, input, names_input_value, failure, cancel)) {
                    return false;
                }
                auto names = std::move(names_input_value);
                source_leases.push_back(names.lease);
                result.read_ms +=
                    std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - read_started).count();
                result.transport_ms += names.timings.transport_ms;
                result.hash_ms += names.timings.input_hash_ms;
                result.patch_ms += names.timings.patch_ms;
                result.directory_ms += names.timings.directory_ms;
                if (!names.lease || names.input_sha256 != input.input_sha256) {
                    failure = {"source_changed", "Name reader input differs from its target"};
                    return false;
                }
                // 先按各自的内容摘要验证证据，再跨对象合批；保留全部来源 lease 直至发布。
                for (auto &named : names.names) {
                    if (named.evidence.input_sha256 != input.input_sha256 || named.evidence.name.empty() ||
                        named.evidence.domain.empty() || named.evidence.rule.empty()) {
                        failure = {
                            "invalid_name_evidence", "Name evidence does not identify its current asset and input"};
                        return false;
                    }
                    keys.push_back({input.object ? input.object->key : std::string{}, named.ordinal});
                    evidence.push_back(std::move(named));
                    if (keys.size() == 512 && !verify_batch()) {
                        return false;
                    }
                }
                return names.lease->verify(failure);
            };
            std::vector<std::pair<std::string, std::uint64_t>> counts;
            if (!view.unit_types(file.id, {}, counts, failure)) {
                return false;
            }
            asset::FileNameTarget target;
            target.source = ref;
            target.input_sha256 = ref.revision;
            for (const auto &[type, count] : counts) {
                target.type_ids.push_back(type);
                target.declared_slots += count;
            }
            result.targets_ms +=
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - targets_started).count();
            if (!read_target(target)) {
                return false;
            }
            std::optional<std::uint64_t> after;
            for (;;) {
                std::vector<database::NameObject> page;
                const auto page_started = std::chrono::steady_clock::now();
                if (!view.name_objects(file.id, after, page, failure)) {
                    return false;
                }
                result.targets_ms +=
                    std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - page_started).count();
                if (page.empty()) {
                    break;
                }
                for (auto &entry : page) {
                    const auto &object = entry.object;
                    asset::FileNameTarget embedded;
                    embedded.source = ref;
                    embedded.object = asset::SourceObject{object.key,
                        object.format,
                        object.ordinal,
                        object.offset,
                        object.size,
                        object.remote_only,
                        asset::SourceObjectContent{
                            *object.content_revision, *object.ordinal_base, object.declared_slots}};
                    embedded.input_sha256 = *object.content_revision;
                    embedded.ordinal_base = *object.ordinal_base;
                    embedded.declared_slots = object.declared_slots;
                    embedded.type_ids = std::move(entry.types);
                    if (!read_target(embedded)) {
                        return false;
                    }
                }
                after = page.back().object.ordinal;
            }
            if (!verify_batch()) {
                return false;
            }
            for (const auto &lease : leases) {
                if (!lease.verify(failure)) {
                    return false;
                }
            }

            std::vector<database::NameUpdate> publication;
            for (auto &[id, update] : updates) {
                publication.push_back(std::move(update));
            }
            result.prepared = {file,
                ref,
                bookkeeping,
                reader_revision,
                std::move(publication),
                std::move(leases),
                std::move(source_leases)};
            return true;
        }
        /** @brief 消费读取完成的来源，达到字节上限时提交积累的名称。 */
        bool enqueue(PreparedNames source, diagnostics::Failure &failure) {
            std::uint64_t bytes = sizeof(PreparedNames) + 4096 + source.leases.capacity() * sizeof(io::ReadOnlyFile);
            for (const auto &update : source.updates) {
                bytes += sizeof(database::NameUpdate) + update.expected_locator.capacity();
                bytes += update.inputs.capacity() * sizeof(database::NameInput) +
                    update.replace_languages.capacity() * sizeof(std::string) +
                    update.reader_revision.value_or("").size();
                for (const auto &input : update.inputs) {
                    bytes += input.relative_path.capacity();
                }
                for (const auto &language : update.replace_languages) {
                    bytes += language.capacity();
                }
                for (const auto &name : update.names) {
                    bytes += sizeof(database::AssetName) + name.name.capacity() + name.language.capacity() +
                        name.origin.capacity() + name.import_key.capacity();
                }
            }
            const auto cpu = service.memory_budget();
            const auto byte_limit = std::min<std::uint64_t>(cpu->policy().publication, 16ULL << 20);
            if (!pending.empty() &&
                (pending_bytes + bytes > byte_limit || pending_updates + source.updates.size() > update_limit) &&
                !flush(failure)) {
                return false;
            }
            if (!cpu->grow(publication_charge, (pending_bytes + bytes) * 2, failure)) {
                if (!flush(failure) || !cpu->reserve(bytes * 2, publication_charge, failure)) {
                    return false;
                }
            }
            pending_updates += source.updates.size();
            pending.push_back(std::move(source));
            pending_bytes += bytes;
            publication_charge.observe(pending_bytes * 2);
            return (pending_bytes < byte_limit && pending_updates < update_limit) || flush(failure);
        }
        asset::NameIndexReport fail(diagnostics::Failure failure) {
            QCODEX_LOG_ERROR("Catalog.Names", failure, "source={} stage=names", diagnostics::path_text(context.input));
            report.cancelled = failure.kind == diagnostics::FailureKind::cancelled;
            report.failure = std::move(failure);
            report.total_ms =
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
            return std::move(report);
        }
        asset::NameIndexReport finish() {
            diagnostics::Failure failure;
            if (!report.cancelled && !flush(failure)) {
                return fail(std::move(failure));
            }
            QCODEX_MEASURE_SCOPE(Catalog::FileNameStatus);
            progress({"names_status", {}, 0, {}});
            asset::NameIndexStatus status_value;
            if (diagnostics::Failure status_failure; !service.name_status(context, status_value, status_failure, {})) {
                return fail(status_failure);
            }
            report.named = status_value.named;
            report.total_ms =
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
            if (observe) {
                observe({"complete", {}, report.processed + report.reused + report.failed, report.total});
            }
            if (report.cancelled || report.failed) {
                report.failure = diagnostics::Failure{report.cancelled ? "names_cancelled" : "names_incomplete",
                    report.failures.empty()
                        ? localization::message(
                              report.cancelled ? "message.transfer-tasks.cancelled" : "ui.TransferTasksPane.failed")
                        : report.failures.front().message,
                    report.cancelled ? diagnostics::FailureKind::cancelled : diagnostics::FailureKind::error,
                    {},
                    true};
            }
            return std::move(report);
        }
    };
    asset::NameIndexReport Service::run_names(NameIndexRequest request,
        std::stop_token stop,
        const CatalogProgressSink &observe,
        const std::function<bool()> &safe_point,
        const RunSourcePreparations &prepare_sources) const {
        NameRun run(*this, request, observe, stop);
        diagnostics::Failure failure;
        if (!run.discover(failure)) {
            return run.fail(std::move(failure));
        }
        auto read_count = run.report.reused;
        run.progress({"names_read", {}, read_count, run.report.total});
        bool publication_failed = false;
        const auto allowed = [&] {
            if (publication_failed || run.report.cancelled) {
                return false;
            }
            if (stop.stop_requested() || (safe_point && !safe_point())) {
                run.report.cancelled = true;
                return false;
            }
            return true;
        };
        const auto consume = [&](const database::File &file, NameRun::FileRead &result) {
            run.report.targets_ms += result.targets_ms;
            run.report.read_ms += result.read_ms;
            run.report.transport_work_ms += result.transport_ms;
            run.report.input_hash_work_ms += result.hash_ms;
            run.report.patch_work_ms += result.patch_ms;
            run.report.directory_work_ms += result.directory_ms;
            if (publication_failed || run.report.cancelled) {
                return;
            }
            if (result.reused) {
                ++run.report.reused;
            } else if (result.ready) {
                publication_failed = !run.enqueue(std::move(result.prepared), failure);
            } else if (result.failure.kind == diagnostics::FailureKind::cancelled) {
                run.report.cancelled = true;
            } else {
                QCODEX_LOG_ERROR("Catalog.Names",
                    result.failure,
                    "source={} reader={} stage=file-names",
                    diagnostics::path_text(run.version.root / file.relative_path),
                    run.reader_revision);
                ++run.report.failed;
                run.report.failures.push_back({file.relative_path, {}, result.failure.code, result.failure.message});
            }
            run.progress({"names_read", file.relative_path, ++read_count, run.report.total});
        };
        if (prepare_sources && !run.files.empty()) {
            const auto &policy = memory_budget()->policy();
            std::size_t next_file = 0;
            // 准入与完成回调串行。最后一个在途文件可能比前面整批更慢，不能沿用上一个完成文件的名称。
            std::set<const database::File *> active_files;
            const auto show_last_file = [&] {
                if (next_file == run.files.size() && active_files.size() == 1 && !run.report.cancelled &&
                    !publication_failed) {
                    const auto &path = (*active_files.begin())->relative_path;
                    run.progress(
                        {"names_last", path.substr(path.find_last_of("/\\") + 1), read_count, run.report.total});
                }
            };
            SourcePreparations reads;
            reads.byte_limit = policy.in_flight;
            reads.retained_bytes = [&] {
                return run.publication_charge.bytes();
            };
            reads.safe_point = allowed;
            const auto maximum_read_charge = std::max<std::uint64_t>(1, std::min(policy.preparation, reads.byte_limit));
            reads.next = [&](std::uint64_t available, SourcePreparation &work) {
                if (next_file == run.files.size()) {
                    return PreparationNext::done;
                }
                const auto *file = &run.files[next_file];
                work.bytes = std::clamp<std::uint64_t>(file->size, 1, maximum_read_charge);
                if (work.bytes > available && !run.pending.empty()) {
                    available += run.publication_charge.bytes();
                    if (!run.flush(failure)) {
                        publication_failed = true;
                        return PreparationNext::done;
                    }
                    run.progress({"names_read", {}, read_count, run.report.total});
                }
                if (work.bytes > available) {
                    return PreparationNext::blocked;
                }
                ++next_file;
                active_files.insert(file);
                show_last_file();
                auto result = std::make_shared<NameRun::FileRead>();
                work.prepare = [&, file, result](std::stop_token cancel) {
                    result->ready = run.index_file(*file, *result, cancel);
                };
                work.complete = [&, file, result](const std::optional<diagnostics::Failure> &error, bool) {
                    if (error && result->failure.code.empty()) {
                        result->failure = *error;
                    }
                    active_files.erase(file);
                    consume(*file, *result);
                    show_last_file();
                };
                return PreparationNext::ready;
            };
            diagnostics::Failure scheduling_failure;
            if (!prepare_sources(reads, scheduling_failure, stop) && !publication_failed && !run.report.cancelled) {
                return run.fail(std::move(scheduling_failure));
            }
        } else {
            for (const auto &file : run.files) {
                if (!allowed()) {
                    break;
                }
                NameRun::FileRead result;
                result.ready = run.index_file(file, result, stop);
                consume(file, result);
            }
        }
        if (publication_failed) {
            return run.fail(std::move(failure));
        }
        return run.finish();
    }
    asset::NameIndexReport Service::index_names(NameIndexRequest request,
        std::stop_token stop,
        const CatalogProgressSink &observe,
        const std::function<bool()> &safe_point) const {
        return run_names(std::move(request), stop, observe, safe_point);
    }
} // namespace qcodex::catalog
