#include <format>
#include <qcodex/diagnostics/log.hpp>
#include <qcodex/io/file_lock.hpp>
#include <qcodex/measurement/scope.hpp>
#include "catalog_state.hpp"
#include <qcodex/sources/resource_service.hpp>
#include <qcodex/io/read_only_file.hpp>
#include <qcodex/io/error.hpp>
#include <qcodex/io/atomic_file.hpp>
#include <algorithm>
#include <chrono>
#include <map>
#include <set>
#include <deque>

namespace qcodex::catalog {
    namespace {
        bool inside(const std::filesystem::path &path, const std::filesystem::path &root) {
            const auto relative = detail::relative(path, root);
            return !relative.empty() && *relative.begin() != L"..";
        }

        bool fingerprint(const database::Version &version,
                         const std::filesystem::path &path,
                         database::File &output,
                         diagnostics::Failure &failure) {
            io::ReadOnlyFile file_input_value;
            if (!io::ReadOnlyFile::open(path, file_input_value, failure)) {
                return false;
            }
            auto file = std::move(file_input_value);
            database::File result;
            result.version = version.id;
            std::string relative;
            if (!io::encode_path(detail::relative(path, version.root), relative, failure)) {
                return false;
            }
            result.relative_path = std::move(relative);
            result.size = file.opened_observation().size;
            result.modified_time = file.opened_observation().modified;
            if (!file.verify(failure)) {
                return false;
            }

            output = std::move(result);
            return true;
        }
    } // namespace
    using Clock = std::chrono::steady_clock;

    namespace {
        /** @brief 把提供方目录直接变换为 Database 有界批次；不保留全目录数组或中间日志。 */
        class IndexPreparation final : public asset::ISourceIndexSink {
        public:
            IndexPreparation(database::FileIndexImport &incoming,
                             const source::SourceContext &context,
                             std::vector<asset::SourceTypeCount> types,
                             std::string catalog,
                             std::string source_id,
                             memory::Lease batch_quota)
                : incoming(incoming), context(context), types(std::move(types)), catalog(std::move(catalog)),
                  source_id(std::move(source_id)), batch_charge(std::move(batch_quota)),
                  batch_budget(batch_charge.bytes()) {
                batch.reserve(std::max<std::size_t>(1, batch_budget / (sizeof(database::Asset) * 2)));
                batch_charge.observe(batch.capacity() * sizeof(database::Asset), true);
            }

            bool begin(const asset::SourceIndex &value, diagnostics::Failure &failure) override {
                source = value;
                source.types = types;
                for (const auto &type: value.types) {
                    if (std::ranges::find(source.types, type.type_id, &asset::SourceTypeCount::type_id) ==
                        source.types.end()) {
                        source.types.push_back(type);
                    }
                }
                started = true;
                return incoming.source({
                                           value.identity.provider_id,
                                           value.identity.family_id,
                                           value.identity.format_version,
                                           value.adapter_revision,
                                           value.reader_revision,
                                           value.input_sha256,
                                           value.format,
                                           {},
                                           {}
                                       },
                                       failure);
            }

            bool unit(const asset::SourceIndexUnit &value, diagnostics::Failure &failure) override {
                database::IndexBinding binding{
                    source.identity.provider_id,
                    source.identity.family_id,
                    source.identity.format_version,
                    source.adapter_revision,
                    source.reader_revision,
                    source.input_sha256,
                    source.format,
                    value.key,
                    source.input_sha256
                };
                std::vector<database::AssetLocation> locations;
                for (const auto &location: value.locations) {
                    locations.push_back({
                        location.component,
                        0,
                        {},
                        location.offset,
                        location.stored_size,
                        location.logical_offset,
                        location.logical_size,
                        location.content_token,
                        location.metadata,
                        location.native_key,
                        location.type_id
                    });
                }
                return incoming.unit(binding, value.ordinal, locations, failure);
            }

            bool entry(asset::SourceIdentityEntry value, diagnostics::Failure &failure) override {
                if (!started) {
                    failure = {
                        "invalid_index_preparation", "Provider must declare its source before directory entries"
                    };
                    return false;
                }
                database::Asset asset;
                if (!detail::prepare(context, source, value, source_id, catalog, asset, failure)) {
                    return false;
                }
                const auto bytes =
                        asset.locator.size() + asset.type_id.size() + asset.native_key.value_or("").size() + sizeof(
                            asset);
                if (!batch.empty() && buffered + bytes > batch_budget / 2 && !flush(failure)) {

                    return false;
                }
                buffered += bytes;
                batch.push_back(std::move(asset));
                return buffered < batch_budget / 2 ? true : flush(failure);
            }

            bool object(asset::SourceObject value, diagnostics::Failure &failure) override {
                if (!started) {
                    failure = {
                        "invalid_index_preparation", "Provider must declare its source before directory objects"
                    };
                    return false;
                }
                database::IndexBinding binding{
                    source.identity.provider_id,
                    source.identity.family_id,
                    source.identity.format_version,
                    source.adapter_revision,
                    source.reader_revision,
                    source.input_sha256,
                    source.format,
                    value.key,
                    {}
                };
                database::SourceObject object;
                object.key = std::move(value.key);
                object.format = std::move(value.format);
                object.ordinal = value.ordinal;
                object.offset = value.offset;
                object.size = value.size;
                object.remote_only = value.remote_only;
                if (value.content) {
                    binding.object_revision = value.content->input_sha256;
                    object.ordinal_base = value.content->ordinal_base;
                }
                return incoming.object(binding, object, failure);
            }

            bool flush(diagnostics::Failure &failure) {
                if (batch.empty()) {
                    return true;
                }
                QCODEX_MEASURE_SCOPE(Catalog::StageBatch);
                QCODEX_MEASURE_COUNT(Catalog::StagedRows, batch.size());
                QCODEX_MEASURE_COUNT(Catalog::StagedBytes, buffered);
                batch_charge.observe(buffered + batch.capacity() * sizeof(database::Asset), true);
                if (!incoming.append(batch, failure)) {
                    return false;
                }
                batch.clear();
                batch_charge.observe(batch.capacity() * sizeof(database::Asset), true);
                buffered = 0;
                return true;
            }

        private:
            database::FileIndexImport &incoming;
            const source::SourceContext &context;
            std::vector<asset::SourceTypeCount> types;
            std::string catalog, source_id;
            asset::SourceIndex source;
            memory::Lease batch_charge;
            std::vector<database::Asset> batch;
            std::size_t batch_budget;
            std::size_t buffered = 0;
            bool started = false;
        };

        using JobKey = std::pair<database::Id, std::string>;

        enum class FileOutcome {
            published,
            waiting,
            failed
        };

        enum class DependencyState {
            ready,
            waiting,
            failed
        };

        // One record owns each job's state and its dependency edges. Only newly ready
        // jobs enter the queue; completion wakes its direct dependents.
        class RefreshPlan {
            enum class State {
                ready,
                running,
                waiting,
                succeeded,
                failed
            };

            struct Job {
                std::filesystem::path path;
                State state = State::ready;
                std::optional<JobKey> dependency;
                std::set<JobKey> dependents;
            };

            std::map<JobKey, Job> records;
            std::deque<JobKey> ready;

        public:
            void add(JobKey key, std::filesystem::path path) {
                if (records.try_emplace(key, Job{std::move(path)}).second) {
                    ready.push_back(std::move(key));
                }
            }

            bool contains(const JobKey &key) const {
                return records.contains(key);
            }

            std::set<JobKey> targets() const {
                std::set<JobKey> result;
                for (const auto &[key, job] : records) {
                    result.insert(key);
                }
                return result;
            }

            std::optional<JobKey> next() {
                if (ready.empty()) {
                    return {};
                }
                auto key = std::move(ready.front());
                ready.pop_front();
                records.at(key).state = State::running;
                return key;
            }

            const std::filesystem::path &path(const JobKey &key) const {
                return records.at(key).path;
            }

            bool wait_for(const JobKey &key,
                          const JobKey &dependency,
                          const std::filesystem::path &path,
                          diagnostics::Failure &failure) {
                add(dependency, path);
                auto &input = records.at(dependency);
                if (input.state == State::failed) {
                    failure = {"dependency_index_failed", "An asset-bearing input failed to reindex"};
                    return false;
                }
                if (input.state == State::succeeded) {
                    failure = {"source_changed", "An indexed input changed again during this refresh"};
                    return false;
                }
                auto cursor = dependency;
                while (true) {
                    if (cursor == key) {
                        failure = {"dependency_cycle", "The source files form a cyclic indexing dependency"};
                        return false;
                    }
                    const auto &edge = records.at(cursor).dependency;
                    if (!edge) {
                        break;
                    }
                    cursor = *edge;
                }
                auto &job = records.at(key);
                job.dependency = dependency;
                job.state = State::waiting;
                input.dependents.insert(key);
                return true;
            }

            void finish(const JobKey &key, bool success) {
                auto &job = records.at(key);
                job.state = success ? State::succeeded : State::failed;
                job.dependency.reset();
                for (const auto &dependent: job.dependents) {
                    auto &waiting = records.at(dependent);
                    waiting.state = State::ready;
                    ready.push_back(dependent);
                }
                job.dependents.clear();
            }
        };
    } // namespace
    /** @brief 一次普通目录刷新拥有发现、依赖准备、串行发布与最终报告，不拥有执行器或任务。 */
    struct Service::RefreshOperation {
        const Service &service;
        const RefreshRequest &request;
        source::SourceContext context;
        const std::vector<std::filesystem::path> &selected;
        bool force;
        std::stop_token stop;
        const RefreshExecution &execution;
        bool admitted = false;
        database::Database &database;
        const sources::ResourceService &formats;
        const assets::SourceService &source_service;
        const std::filesystem::path &root;
        std::shared_ptr<CatalogState> state;
        std::shared_ptr<cache::ICache> memory;
        Clock::time_point started = Clock::now();
        catalog::CatalogRefresh report;
        database::Version root_version;
        database::FileIndexPublication publication;
        std::string catalog;
        std::map<database::Id, database::Version> roots;
        std::map<database::Id, source::SourceContext> contexts;
        std::vector<database::File> previous;
        std::vector<database::File> known_inputs;
        std::map<std::filesystem::path, database::IndexBinding> verified_bindings;
        std::vector<asset::SourceCandidate> candidates;
        /// @brief 发现时固定候选的内存估算；规范路径只计算一次，重复候选保留首项。
        std::map<std::filesystem::path, std::uint64_t> candidate_charges;
        std::vector<std::filesystem::path> name_ready_sources;
        /// @brief 目录事务已一起提交完整文件名称的来源，不重复进行名称读取。
        std::set<std::filesystem::path> fused_names;
        std::vector<assets::DiscoveryFailure> discovery_failures;
        std::set<std::filesystem::path> unavailable_files;
        RefreshPlan plan;
        /// @brief 规划后冻结的来源目标及已结算身份；依赖重读不重复增加主进度。
        std::set<JobKey> progress_targets, settled_targets;
        std::uint64_t completed = 0;
        RefreshOperation(const Service &service,
            const RefreshRequest &request,
            const RefreshExecution &execution,
            std::stop_token stop)
            : service(service), request(request), context(request.source), selected(request.sources.paths),
              force(request.force_reindex), stop(stop), execution(execution), database(service.database),
              formats(service.formats), source_service(service.source_service), root(service.root),
              state(service.state), memory(service.memory) {}
        ~RefreshOperation() {
            if (admitted) {
                {
                    const std::lock_guard lock(state->mutex);
                    state->refresh_active.store(false);
                }
                state->scan_changed.notify_all();
            }
        }
        catalog::CatalogRefresh execute();
        void progress(const catalog::CatalogProgress &value) const {
            // 来源提交事实与调用者观察的阶段进度各自通知。
            if (request.publications) {
                request.publications(value);
            }
        }

        void stage(std::string id,
            std::string detail,
            std::uint64_t done,
            std::optional<std::uint64_t> total,
            std::uint32_t) const {
            if (execution.progress) {
                execution.progress({std::move(id), std::move(detail), done, total});
            }
        }

        bool initialize(diagnostics::Failure &failure) {
            QCODEX_MEASURE_SCOPE(Catalog::Initialize);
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
                root_version = std::move(found);
            }
            if (!root_version.id) {
                database::Version added_input_value;
                if (!database.versions().add(detail::root(context), added_input_value, failure, stop)) {
                    return false;
                }
                auto added = std::move(added_input_value);
                root_version = std::move(added);
            }
            std::string id_input_value;
            if (!detail::catalog_id(root_version, id_input_value, failure)) {
                return false;
            }
            auto id = std::move(id_input_value);
            catalog = std::move(id);
            {
                const std::lock_guard lock(state->mutex);
                state->scans.erase(catalog);
            }
            std::vector<database::Version> versions_input_value;
            if (!database.versions().list(versions_input_value, failure, stop)) {
                return false;
            }
            auto versions = std::move(versions_input_value);
            for (const auto &version: versions) {
                roots.emplace(version.id, version);
            }
            std::vector<database::File> known_input_value;
            if (!database.versions().files(root_version.id, known_input_value, failure, stop)) {
                return false;
            }
            auto known = std::move(known_input_value);
            previous = std::move(known);
            contexts.emplace(root_version.id, context);
            return true;
        }

        void report_discovery_failure(const source::SourceContext &owner,
            const std::filesystem::path &file,
            const diagnostics::Failure &failure) {
            const auto &path = file.empty() ? owner.asset_root : file;
            if (!file.empty()) {
                unavailable_files.insert(io::path_key(file));
            }
            QCODEX_LOG_ERROR("Catalog.Discovery",
                failure,
                "source={} provider={} family={} format_version={} stage=discovery",
                diagnostics::path_text(path),
                owner.identity.provider_id,
                owner.identity.family_id,
                owner.identity.format_version);
            ++report.failed;
            report.failures.push_back({path, failure});
            progress({"failed", localization::render(failure.message), 0, std::nullopt});
        }

        /// @brief 仅成功绑定的文件允许复用。目录新成员、修订变化和可选输入变化仍走提供方的完整观察。
        bool discovery_inputs(sources::DiscoveryInputs &prior, diagnostics::Failure &failure) {
            if (!database.versions().inputs(root_version.id, known_inputs, failure, stop)) {
                return false;
            }
            if (force || previous.empty()) {
                return true;
            }
            std::vector<database::IndexedSource> bindings;
            if (!database.versions().indexed_sources(root_version, bindings, failure, stop)) {
                return false;
            }
            std::map<std::filesystem::path, const database::File *> observations;
            for (const auto &file : known_inputs) {
                std::filesystem::path relative;
                if (!io::decode_path(file.relative_path, relative, failure)) {
                    return false;
                }
                observations.emplace(io::path_key(roots.at(file.version).root / relative), &file);
            }
            for (const auto &binding : bindings) {
                const auto path = io::path_key(binding.path);
                const auto file = observations.find(path);
                if (file == observations.end() || binding.extra_inputs) {
                    continue;
                }
                sources::DiscoveryInput input;
                input.identity = {binding.provider, binding.family, binding.format_version};
                input.adapter_revision = binding.adapter_revision;
                input.primary = {path, file->second->size, file->second->modified_time};
                if (!binding.first_dependency.empty()) {
                    const auto dep = observations.find(io::path_key(binding.first_dependency));
                    if (dep == observations.end()) {
                        continue;
                    }
                    input.companion = source::ObservedFile{dep->first, dep->second->size, dep->second->modified_time};
                }
                auto &saved = verified_bindings[path];
                saved.provider = binding.provider;
                saved.family = binding.family;
                saved.format_version = binding.format_version;
                saved.adapter_revision = binding.adapter_revision;
                saved.reader_revision = binding.reader_revision;
                saved.layout_revision = binding.layout_revision;
                prior.emplace(path, std::move(input));
            }
            return true;
        }

        bool discover(diagnostics::Failure &failure) {
            QCODEX_MEASURE_SCOPE(Catalog::DiscoverFiles);
            stage("discover", {}, 0, {}, 1);
            const auto discover_started = Clock::now();
            progress({"discover", {}, 0, std::nullopt});
            if (request.sources.scope == SourceScope::all) {
                source::FolderDiscovery discovery;
                sources::DiscoveryInputs prior;
                const bool fresh = request.fresh_discovery && !context.members.empty() &&
                    context.dependency_root == root_version.root &&
                    std::ranges::all_of(context.members, [](const auto &member) {
                    return member.discovered_files != nullptr;
                });
                if (fresh) {
                    if (!database.versions().inputs(root_version.id, known_inputs, failure, stop)) {
                        return false;
                    }
                } else if (!discovery_inputs(prior, failure) ||
                    !formats.scan(root_version.root, discovery, failure, stop, {}, &prior) ||
                    !sources::aggregate_installation(
                        root_version.root, std::move(discovery.sources), formats.formats(), context, failure)) {
                    return false;
                }
                contexts[root_version.id] = context;
                if (!context.identity.provider_id.empty()) {
                    assets::SourceDiscovery discovered_input_value;
                    // 完整清单仍随绑定交给预览和索引。仅本次提供方发现跳过已核验的物理输入。
                    auto remaining = context;
                    std::set<std::filesystem::path> verified;
                    for (const auto &[path, input] : prior) {
                        if (!input.verified) {
                            verified_bindings.erase(path);
                            continue;
                        }
                        auto &candidate = candidates.emplace_back();
                        candidate.path = path;
                        candidate.components.push_back({path, input.primary.size, {}, input.primary.modified});
                        verified.insert(path);
                        if (input.companion) {
                            const auto &other = *input.companion;
                            candidate.components.push_back({other.path, other.size, {}, other.modified});
                            verified.insert(other.path);
                        }
                    }
                    QCODEX_MEASURE_COUNT(Catalog::VerifiedDiscoveryFiles, verified.size());
                    if (!verified.empty()) {
                        std::shared_ptr<std::vector<std::filesystem::path>> pending;
                        const auto restrict_files = [&](source::SourceContext &member) {
                            if (!member.discovered_files) {
                                return;
                            }
                            if (!pending) {
                                pending = std::make_shared<std::vector<std::filesystem::path>>();
                                for (const auto &path : *member.discovered_files) {
                                    if (!verified.contains(io::path_key(path))) {
                                        pending->push_back(path);
                                    }
                                }
                            }
                            member.discovered_files = pending;
                        };
                        restrict_files(remaining);
                        for (auto &member : remaining.members) {
                            restrict_files(member);
                        }
                    }
                    if (!source_service.discover(remaining, discovered_input_value, failure, stop)) {
                        return false;
                    }
                    for (auto &candidate : discovered_input_value.candidates) {
                        candidates.push_back(std::move(candidate));
                    }
                    discovery_failures = std::move(discovered_input_value.failures);
                    for (const auto &unavailable: discovery_failures) {
                        report_discovery_failure(unavailable.source, unavailable.file, unavailable.failure);
                    }
                    if (!discovered_input_value.completed_sources && !discovery_failures.empty()) {
                        report.failure = discovery_failures.front().failure;
                    }
                }
            } else {
                for (const auto &path: selected) {
                    asset::SourceCandidate candidate;
                    diagnostics::Failure file_failure;
                    if (!source_service.observe(context, path, candidate, file_failure, stop)) {
                        if (stop.stop_requested() || file_failure.kind == diagnostics::FailureKind::cancelled) {
                            failure = diagnostics::cancellation_failure();
                            return false;
                        }
                        if (selected.size() == 1) {
                            failure = std::move(file_failure);
                            return false;
                        }
                        report_discovery_failure(context, path, file_failure);
                        continue;
                    }
                    candidates.push_back(std::move(candidate));
                }
            }
            report.discovered = candidates.size() + unavailable_files.size();
            for (const auto &candidate: candidates) {
                if (!candidate.provider_key.empty()) {
                    candidate_charges.emplace(io::path_key(candidate.path), candidate.index_memory_bytes);
                }
            }
            report.discover_ms = std::chrono::duration<double, std::milli>(Clock::now() - discover_started).count();
            return true;
        }

        bool affect_dependents(const database::File &file,
                               diagnostics::Failure &failure,
                               const database::FileIndexPublication *published_view = nullptr) {
            std::vector<database::File> dependents_input_value;
            const bool read = published_view
                                  ? published_view->dependents(file.id, dependents_input_value, failure, stop)
                                  : database.versions().dependents(file.id, dependents_input_value, failure, stop);
            if (!read) {
                return false;
            }
            auto dependents = std::move(dependents_input_value);
            for (const auto &dependent: dependents) {
                const auto root = roots.find(dependent.version);
                if (root == roots.end()) {
                    continue;
                }
                std::filesystem::path relative;
                if (!io::decode_path(dependent.relative_path, relative, failure)) {
                    return false;
                }
                const auto path = root->second.root / relative;
                if (!discovery_unavailable(path)) {
                    plan.add({dependent.version, dependent.relative_path}, path);
                }
            }
            return true;
        }

        /// @brief 保留发现失败的文件或成员最后一次成功提交的目录，供后续刷新重试。
        bool discovery_unavailable(const std::filesystem::path &path) const {
            return (!unavailable_files.empty() && unavailable_files.contains(io::path_key(path))) ||
                std::ranges::any_of(discovery_failures, [&](const auto &item) {
                    return item.file.empty() && inside(path, item.source.asset_root);
                });
        }

        bool detect_changes(diagnostics::Failure &failure) {
            QCODEX_MEASURE_SCOPE(Catalog::CheckSources);
            const auto check_started = Clock::now();
            stage("check", {}, 0, {}, 1);
            std::set<std::string> discovered;
            std::set<database::Id> changed, removed;
            database::ReadSession bindings;
            if (!database.read(bindings, failure, stop)) {
                return false;
            }
            std::map<const source::SourceContext *, asset::SourceAdapterDescription> descriptions;
            std::map<std::string, const database::File *> previous_paths;
            for (const auto &file : previous) {
                previous_paths.emplace(file.relative_path, &file);
            }
            std::map<std::filesystem::path, const asset::SourceComponent *> observed_inputs;
            for (const auto &candidate : candidates) {
                for (const auto &component : candidate.components) {
                    if (component.modified_time) {
                        const auto [found, inserted] =
                            observed_inputs.emplace(io::path_key(component.path), &component);
                        if (!inserted && found->second &&
                            (found->second->size != component.size ||
                                found->second->modified_time != component.modified_time)) {
                            found->second = nullptr;
                        }
                    }
                }
            }

            // Observe dependency inputs as well as discoverable asset files. Compare the
            // raw Windows write time (100 ns) and size before reading any file bytes.
            if (request.sources.scope != SourceScope::all &&
                !database.versions().inputs(root_version.id, known_inputs, failure, stop)) {
                return false;
            }
            auto inputs = std::move(known_inputs);
            for (const auto &old : inputs) {
                if ((stop).stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }

                std::filesystem::path relative;
                if (!io::decode_path(old.relative_path, relative, failure)) {
                    return false;
                }
                const auto input_root = roots.at(old.version);
                const auto path = input_root.root / relative;
                if (discovery_unavailable(path)) {
                    continue;
                }
                if (const auto found = observed_inputs.find(io::path_key(path));
                    found != observed_inputs.end() && found->second) {
                    const auto &observed = *found->second;
                    if (observed.size != old.size || *observed.modified_time != old.modified_time) {
                        changed.insert(old.id);
                        if (!affect_dependents(old, failure)) {
                            return false;
                        }
                    }
                    continue;
                }
                std::error_code error;
                const auto exists = std::filesystem::exists(path, error);
                if (error) {
                    failure = {"catalog_io", io::error_message(error)};
                    return false;
                }
                if (!exists) {
                    removed.insert(old.id);
                    if (!affect_dependents(old, failure)) {
                        return false;
                    }
                    continue;
                }
                database::File now;
                if (!fingerprint(input_root, path, now, failure)) {
                    return false;
                }
                if (now.size == old.size && now.modified_time == old.modified_time) {
                    continue;
                }
                changed.insert(old.id);
                if (!affect_dependents(old, failure)) {
                    return false;
                }
            }
            std::size_t checked = 0;
            stage("check", {}, 0, candidates.size(), 1);
            for (const auto &candidate : candidates) {
                std::string relative;
                if (!io::encode_path(detail::relative(candidate.path, root_version.root), relative, failure)) {
                    return false;
                }
                discovered.insert(relative);
                const auto previous_path = previous_paths.find(relative);
                const auto *old = previous_path == previous_paths.end() ? nullptr : previous_path->second;
                bool membership_changed = false, reader_changed = false;
                if (old) {
                    // 依赖文件记录不等于成功目录；格式读取器变更也须重新准备并通知反向依赖。
                    database::IndexBinding binding;
                    diagnostics::Failure binding_failure;
                    const auto prior = verified_bindings.find(candidate.path);
                    if (prior != verified_bindings.end()) {
                        binding = prior->second;
                    }
                    if (prior == verified_bindings.end() && !bindings.source(old->id, binding, binding_failure)) {
                        if (binding_failure.code != "source_changed") {
                            failure = std::move(binding_failure);
                            return false;
                        }
                        reader_changed = true;
                    } else {
                        const source::FormatIdentity identity{binding.provider, binding.family, binding.format_version};
                        const source::SourceContext *member;
                        if (!source_service.context(context, candidate.path, member, failure, {}, stop, &identity)) {
                            if (failure.code != "source_changed" ||
                                !source_service.context(context, candidate.path, member, failure, {}, stop)) {
                                return false;
                            }
                            failure = {};
                        }
                        auto description = descriptions.find(member);
                        if (description == descriptions.end()) {
                            asset::SourceAdapterDescription value;
                            if (!source_service.descriptor(*member, value, failure)) {
                                return false;
                            }
                            description = descriptions.emplace(member, std::move(value)).first;
                        }
                        const auto &current = description->second;
                        const auto layout = member->format_layout ? std::string_view(member->format_layout->revision)
                                                                  : std::string_view{};
                        reader_changed = member->identity != identity ||
                            binding.adapter_revision != current.adapter_revision ||
                            binding.reader_revision != current.reader_revision || binding.layout_revision != layout;
                    }
                    if (reader_changed && !affect_dependents(*old, failure)) {
                        return false;
                    }
                    if (prior == verified_bindings.end()) {
                        std::vector<database::File> expected_input_value;
                        if (!bindings.inputs_for_file(old->id, expected_input_value, failure)) {
                            return false;
                        }
                        auto expected = std::move(expected_input_value);
                        std::set<std::filesystem::path> before, after;
                        for (const auto &input : expected) {
                            std::filesystem::path path;
                            if (!io::decode_path(input.relative_path, path, failure)) {
                                return false;
                            }
                            before.insert(io::path_key(roots.at(input.version).root / path));
                        }
                        for (const auto &component : candidate.components) {
                            after.insert(io::path_key(component.path));
                        }
                        membership_changed = before != after;
                    }
                }
                if (force || !old || changed.contains(old->id) || membership_changed || reader_changed ||
                    plan.contains({root_version.id, relative})) {
                    plan.add({root_version.id, relative}, candidate.path);
                } else {
                    ++report.reused;
                }
                ++checked;
                if (checked % 32 == 0 || checked == candidates.size()) {
                    stage("check", {}, checked, candidates.size(), 1);
                }
            }
            stage("check_removed", {}, 0, {}, 1);
            // Only physical deletion removes a successful file record. An existing
            // source whose header is no longer recognized must fail preparation while
            // preserving its last successful index.
            if (request.sources.scope == SourceScope::all) {
                for (const auto &old : previous) {
                    if (discovered.contains(old.relative_path) || removed.contains(old.id)) {
                        continue;
                    }
                    database::AssetQuery query;
                    query.version = root_version.id;
                    query.file = old.id;
                    query.limit = 1;
                    database::AssetPage page_input_value;
                    if (!database.assets().query(query, page_input_value, failure, stop)) {
                        return false;
                    }
                    auto page = std::move(page_input_value);
                    if (page.matched) {
                        std::filesystem::path relative;
                        if (!io::decode_path(old.relative_path, relative, failure)) {
                            return false;
                        }
                        const auto path = root_version.root / relative;
                        if (!discovery_unavailable(path)) {
                            plan.add({root_version.id, old.relative_path}, path);
                        }
                    }
                }
            }
            std::vector<database::Id> removal_ids(removed.begin(), removed.end());
            if (!removal_ids.empty()) {
                if (!database.versions().remove_files(removal_ids, failure, stop)) {
                    return false;
                }

                report.removed = removal_ids.size();
                report.changed = true;
            }
            report.check_ms = std::chrono::duration<double, std::milli>(Clock::now() - check_started).count();
            return true;
        }

        DependencyState prepare_dependencies(const JobKey &key,
                                             const asset::SourceIndex &source,
                                             database::PreparedFileIndex &prepared,
                                             std::vector<io::ReadOnlyFile> &leases,
                                             diagnostics::Failure &failure) {
            const auto &path = plan.path(key);
            for (std::size_t slot = 0; slot < source.components.size(); ++slot) {
                const auto &component = source.components[slot];
                if (io::path_key(component.path) == io::path_key(path)) {
                    continue;
                }
                const database::Version *owner = nullptr;
                for (const auto &[id, version]: roots) {
                    if (inside(component.path, version.root) &&
                        (!owner || version.root.native().size() > owner->root.native().size())) {
                        owner = &version;
                    }
                }
                if (!owner) {
                    failure = {"dependency_unregistered", "Indexed input is outside the registered resource roots"};
                    return DependencyState::failed;
                }
                if (std::ranges::none_of(prepared.expected_versions, [&](const auto &version) {
                    return version.id == owner->id;
                })) {
                    prepared.expected_versions.push_back(*owner);
                }
                database::File file;
                std::string relative;
                if (!io::encode_path(detail::relative(component.path, owner->root), relative, failure)) {
                    return DependencyState::failed;
                }
                if (!fingerprint(*owner, component.path, file, failure)) {
                    return DependencyState::failed;
                }
                std::optional<database::File> previous_input_value;
                if (diagnostics::Failure previous_input_failure; !publication.file(
                    owner->id, file.relative_path, previous_input_value, previous_input_failure, stop)) {
                    failure = previous_input_failure;
                    return DependencyState::failed;
                }
                auto previous = std::move(previous_input_value);
                if (previous) {
                    file.id = previous->id;
                    prepared.expected_dependencies.push_back(*previous);
                    if (file.size != previous->size || file.modified_time != previous->modified_time) {
                        if (!affect_dependents(*previous, failure, &publication)) {
                            return DependencyState::failed;
                        }
                        bool has_assets;
                        if (!publication.has_assets(file.id, has_assets, failure, stop)) {
                            return DependencyState::failed;
                        }
                        if (has_assets) {
                            const JobKey dependency{owner->id, file.relative_path};
                            if (!plan.wait_for(key, dependency, component.path, failure)) {
                                return DependencyState::failed;
                            }
                            return DependencyState::waiting;
                        }
                    }
                }
                // The file record is published together with the dependent
                // index; its raw lease prevents a late physical input change.
                io::ReadOnlyFile lease_input_value;
                if (diagnostics::Failure lease_input_failure;
                    !io::ReadOnlyFile::open(component.path, lease_input_value, lease_input_failure)) {
                    failure = lease_input_failure;
                    return DependencyState::failed;
                }
                auto lease = std::move(lease_input_value);
                leases.push_back(std::move(lease));
                prepared.dependencies.push_back(std::move(file));
                prepared.dependency_slots.push_back(static_cast<std::uint32_t>(slot));
            }
            return DependencyState::ready;
        }

        struct PreparedSource {
            memory::Lease workspace;
            memory::Lease batch_quota;
            JobKey key;
            source::SourceContext bound;
            std::filesystem::path path;
            std::string catalog, source_id;
            database::PreparedFileIndex prepared;
            asset::SourceIndex source;
            std::uint64_t charge = 0;
            double parser_ms = 0;
            diagnostics::Failure failure;
            bool parsed = false;
            /** @brief 串行消费后释放不再提交的准备资源，额度与真实持有资源一同归还。 */
            void release_inputs() {
                prepared.assets = {};
                source = {};
                batch_quota = {};
                workspace = {};
            }
        };

        bool prepare_assets(const source::SourceContext &bound,
                            const std::filesystem::path &path,
                            asset::SourceIndex &source,
                            database::PreparedFileIndex &prepared,
                            const std::string &bound_catalog,
                            const std::string &source_id,
                            diagnostics::Failure &failure,
                            std::stop_token stop,
                            double &parser_ms,
                            memory::Lease batch_quota) const {
            QCODEX_MEASURE_SCOPE(Catalog::ReadDirectory);
            std::vector<asset::SourceTypeCount> types;
            if (!source_service.declared_types(bound, types, failure)) {
                return false;
            }
            prepared.assets.set_stop_token(stop);
            IndexPreparation sink(
                prepared.assets, bound, std::move(types), bound_catalog, source_id, std::move(batch_quota));
            const auto parser_started = Clock::now();
            asset::SourceIndex index_input_value;
            if (!source_service.index(bound, path, sink, index_input_value, failure, stop)) {
                return false;
            }
            auto index = std::move(index_input_value);
            parser_ms = std::chrono::duration<double, std::milli>(Clock::now() - parser_started).count();
            if (!index.lease) {
                failure = {"invalid_source", "Indexed source has no lease"};
                return false;
            }
            if (!index.index_complete) {
                if (index.identity_diagnostic) {
                    failure = {index.identity_diagnostic->code,
                        index.identity_diagnostic->message +
                            std::format(" [walk_ordinal={} consumed_bytes={}]",
                                index.identity_diagnostic->ordinal,
                                index.identity_diagnostic->consumed_bytes)};
                    return false;
                }
                failure = {"incomplete_index", "Provider did not finish indexing the file"};
                return false;
            }
            if (!sink.flush(failure)) {
                return false;
            }
            source = std::move(index);
            const source::SourceContext *member;
            if (!source_service.context(bound, path, member, failure, {}, stop, &source.identity)) {
                return false;
            }
            if (member->format_layout) {
                prepared.layout_revision = member->format_layout->revision;
            }
            if (source.file_name_reader_revision) {
                asset::SourceAdapterDescription description;
                if (!source_service.descriptor(bound, description, failure)) {
                    return false;
                }
                prepared.file_name_reader_revision = description.name_reader_revision;
            }
            return true;
        }

        bool prepare_file(const database::Version &root,
                          const std::filesystem::path &path,
                          const std::string &relative,
                          database::PreparedFileIndex &prepared,
                          diagnostics::Failure &failure) const {
            database::ReadSession view;
            std::optional<database::File> old_input_value;
            if (!database.read(view, failure, stop) || !view.file(root.id, relative, old_input_value, failure)) {
                return false;
            }
            auto old = std::move(old_input_value);
            prepared.expected_versions.push_back(root);
            database::File observed;
            if (!fingerprint(root, path, observed, failure)) {
                return false;
            }
            prepared.file = std::move(observed);
            if (old.has_value()) {
                prepared.expected = *old;
            }
            return true;
        }

        bool prepare_source(const JobKey &key, PreparedSource &output, diagnostics::Failure &failure) {
            const auto &path = plan.path(key);
            const auto version_id = key.first;
            const auto root = roots.at(version_id);
            if (!contexts.contains(version_id)) {
                source::FolderDiscovery discovery_input_value;
                if (diagnostics::Failure discovery_input_failure;
                    !formats.scan(root.root, discovery_input_value, discovery_input_failure, stop)) {
                    failure = discovery_input_failure;
                    return false;
                }
                auto discovery = std::move(discovery_input_value);
                source::SourceContext bound_input_value;
                if (diagnostics::Failure bound_input_failure; !sources::aggregate_installation(root.root,
                    std::move(discovery.sources),
                    formats.formats(),
                    bound_input_value,
                    bound_input_failure)) {
                    failure = bound_input_failure;
                    return false;
                }
                auto bound = std::move(bound_input_value);
                contexts.emplace(version_id, std::move(bound));
            }
            const auto &bound = contexts.at(version_id);
            std::string bound_catalog_input_value;
            if (diagnostics::Failure bound_catalog_input_failure;
                !detail::catalog_id(root, bound_catalog_input_value, bound_catalog_input_failure)) {
                failure = bound_catalog_input_failure;
                return false;
            }
            auto bound_catalog = std::move(bound_catalog_input_value);
            std::string source_id_input_value;
            if (diagnostics::Failure source_id_input_failure;
                !detail::digest({bound_catalog, key.second}, source_id_input_value, source_id_input_failure)) {
                failure = source_id_input_failure;
                return false;
            }
            auto source_id = std::move(source_id_input_value);
            output.key = key;
            output.bound = bound;
            output.path = path;
            output.catalog = std::move(bound_catalog);
            output.source_id = std::move(source_id);
            if (!prepare_file(root, path, key.second, output.prepared, failure)) {
                return false;
            }
            const auto candidate = candidate_charges.find(io::path_key(path));
            if (candidate != candidate_charges.end()) {
                output.charge = candidate->second;
            } else {
                asset::SourceCandidate observed;
                if (!source_service.observe(bound, path, observed, failure, stop)) {
                    return false;
                }
                output.charge = observed.index_memory_bytes;
            }
            if (!output.charge) {
                output.charge = memory->budget()->policy().preparation;
            }
            return true;
        }

        void settle(PreparedSource &work, FileOutcome outcome, const diagnostics::Failure &failure) {
            if (outcome == FileOutcome::waiting) {
                return;
            }
            plan.finish(work.key, outcome == FileOutcome::published);
            if (outcome == FileOutcome::failed) {
                if (failure.kind == diagnostics::FailureKind::cancelled) {
                    report.cancelled = true;
                    return;
                }
                QCODEX_LOG_ERROR("Catalog.Refresh",
                    failure,
                    "source={} provider={} family={} format_version={} stage=source-publication",
                    diagnostics::path_text(work.path),
                    work.bound.identity.provider_id,
                    work.bound.identity.family_id,
                    work.bound.identity.format_version);
                ++report.failed;
                report.failures.push_back({work.path, failure});
                progress({"failed",
                    work.key.second + ": " + localization::render(failure.message),
                    completed,
                    progress_targets.size()});
            }
            if (progress_targets.contains(work.key) && settled_targets.insert(work.key).second) {
                ++completed;
            }
            stage("index", work.key.second, completed, progress_targets.size(), 2);
        }

        void published(PreparedSource &work, std::vector<std::filesystem::path> affected_sources) {
            if (request.refresh_names) {
                if (work.prepared.file_name_reader_revision) {
                    fused_names.insert(io::path_key(work.path));
                } else {
                    name_ready_sources.push_back(work.path);
                }
            }
            const auto &key = work.key;
            const auto &bound = work.bound;
            const auto &source = work.source;
            const auto &prepared = work.prepared;
            const auto &path = work.path;
            const auto &bound_catalog = work.catalog;
            const auto &source_id = work.source_id;
            if (!prepared.changed) {
                ++report.reused;
                return;
            }
            service.index_commit.Broadcast({
                path,
                bound_catalog,
                source_id,
                source.input_sha256,
                prepared.assets.types(),
                prepared.assets.count(),
                std::move(affected_sources)
            });
            ++report.indexed;
            if (!report.first_publish_ms) {
                report.first_publish_ms = std::chrono::duration<double, std::milli>(Clock::now() - started).count();
            }
            report.changed = true;
            {
                const std::lock_guard guard(state->mutex);
                state->display_names = std::make_shared<CatalogState::DisplayNames>();
                state->named_files.erase(bound_catalog + ":" + source_id);
            }
            std::vector<std::string> published_domains;
            for (const auto &type: prepared.assets.types()) {
                if (const auto *domain = source_service.domain(bound, type);
                    domain && std::ranges::find(published_domains, domain->id) == published_domains.end()) {
                    published_domains.push_back(domain->id);
                }
            }
            progress({
                "publish",
                key.second,
                completed + (progress_targets.contains(key) && !settled_targets.contains(key) ? 1 : 0),
                progress_targets.size(),
                prepared.assets.count(),
                std::move(published_domains)
            });
        }

        /** @brief 保留一个已核验来源的写入输入与物理 lease，提交结束后由调用线程发出事件。 */
        struct PublicationInput {
            std::shared_ptr<PreparedSource> work;
            std::vector<io::ReadOnlyFile> leases;
            io::ReadOnlyFile raw;
            std::vector<std::filesystem::path> affected;
            std::optional<diagnostics::Failure> failure;
            bool committed = false;
        };

        /** @brief 串行更新依赖计划并取得本批提交所需 lease。 */
        void prepare_publication(
            std::span<const std::shared_ptr<PreparedSource>> batch, std::vector<PublicationInput> &ready) {
            ready.reserve(batch.size());
            for (const auto &work: batch) {
                if (stop.stop_requested()) {
                    report.cancelled = true;
                    return;
                }
                report.parser_work_ms += work->parser_ms;
                report.transport_work_ms += work->source.timings.transport_ms;
                report.input_hash_work_ms += work->source.timings.input_hash_ms;
                report.patch_work_ms += work->source.timings.patch_ms;
                report.directory_work_ms += work->source.timings.directory_ms;
                PublicationInput input{work};
                diagnostics::Failure failure;
                const auto dependencies =
                        prepare_dependencies(work->key, work->source, work->prepared, input.leases, failure);
                if (dependencies == DependencyState::waiting) {
                    continue;
                }
                const auto verify = [&] {
                    if (dependencies == DependencyState::failed ||
                        !io::ReadOnlyFile::open(work->path, input.raw, failure)) {
                        return false;
                    }
                    const auto &observed = input.raw.opened_observation();
                    if (observed.size != work->prepared.file.size ||
                        observed.modified != work->prepared.file.modified_time) {
                        failure = {"source_changed", "Source changed between observation and indexing"};
                        return false;
                    }
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    return true;
                };
                if (!verify()) {
                    settle(*work, FileOutcome::failed, failure);
                    continue;
                }
                ready.push_back(std::move(input));
            }
        }

        /** @brief 在写入任务中串行提交数据库，失败时隔离来源；不访问刷新计划或发送事件。 */
        std::size_t write_publication(std::span<PublicationInput> ready, std::stop_token cancel) {
            QCODEX_MEASURE_SCOPE(Catalog::PublishFiles);
            const auto verify = [](const PublicationInput &input, diagnostics::Failure &failure) {
                return input.raw.verify(failure) && input.work->source.lease->verify(failure) &&
                    std::ranges::all_of(input.leases, [&](const auto &lease) {
                    return lease.verify(failure);
                });
            };
            std::vector<PublicationInput *> verified;
            std::vector<database::PreparedFileIndex *> files;
            for (auto &input: ready) {
                if (cancel.stop_requested()) {
                    return 0;
                }
                diagnostics::Failure failure;
                if (verify(input, failure)) {
                    verified.push_back(&input);
                    files.push_back(&input.work->prepared);
                } else {
                    input.failure = std::move(failure);
                }
            }
            if (files.empty()) {
                return 0;
            }
            std::vector<std::vector<std::filesystem::path>> affected;
            diagnostics::Failure failure;
            if (publication.publish(files, affected, failure, cancel)) {
                for (std::size_t n = 0; n < verified.size(); ++n) {
                    verified[n]->committed = true;
                    verified[n]->affected = std::move(affected[n]);
                }
                return std::ranges::any_of(files,
                           [](const auto *file) {
                    return file->changed;
                })
                    ? 1
                    : 0;
            }
            if (failure.kind == diagnostics::FailureKind::cancelled || files.size() == 1) {
                verified.front()->failure = std::move(failure);
                return 0;
            }
            std::size_t commits = 0;
            // 本批已回滚。复核各来源 lease 后独立重试，保存仍可提交的来源。
            for (std::size_t n = 0; n < files.size(); ++n) {
                if (cancel.stop_requested()) {
                    break;
                }
                auto &input = *verified[n];
                failure = {};
                if (verify(input, failure) &&
                    publication.publish(
                        std::span<database::PreparedFileIndex *const>(&files[n], 1), affected, failure, cancel)) {
                    input.committed = true;
                    input.affected = std::move(affected.front());
                    commits += files[n]->changed ? 1 : 0;
                } else {
                    input.failure = failure;
                    if (failure.kind == diagnostics::FailureKind::cancelled) {
                        break;
                    }
                }
            }
            return commits;
        }

        bool finish_directory(diagnostics::Failure &failure) {
            QCODEX_MEASURE_SCOPE(Catalog::PublishDirectory);
            {
                database::ReadSession view_input_value;
                if (!database.read(view_input_value, failure, {})) {
                    return false;
                }
                auto view = std::move(view_input_value);
                catalog::CatalogStatus status_input_value;
                if (!view.version(root_version.id, root_version, failure) ||
                    !detail::status(view, root_version, context, source_service, status_input_value, failure)) {
                    return false;
                }
                auto status = std::move(status_input_value);
                report.status = std::move(status);
            }
            report.status.full_scan = request.sources.scope == SourceScope::all && !report.cancelled &&
                !report.failure && !stop.stop_requested() &&
                std::ranges::none_of(discovery_failures, [](const auto &item) {
                return item.file.empty();
            });
            report.status.complete = report.status.full_scan && !report.failed;
            report.status.source_errors = report.failed;
            report.status.freshness = report.cancelled || report.failed || report.failure ? "unverified" : "current";
            if (!catalog.empty()) {
                auto scan = std::make_shared<CatalogState::Scan>(
                    root_version.id, root_version.catalog_revision, context, report.status, report.failures);
                {
                    const std::lock_guard lock(state->mutex);
                    state->scans.insert_or_assign(catalog, std::move(scan));
                }
                state->scan_changed.notify_all();
            }
            return true;
        }

        catalog::CatalogRefresh fail(diagnostics::Failure failure) {
            QCODEX_LOG_ERROR(
                "Catalog.Refresh", failure, "source={} stage=refresh", diagnostics::path_text(context.input));
            report.cancelled = report.cancelled || failure.kind == diagnostics::FailureKind::cancelled;
            report.failure = std::move(failure);
            return finish();
        }

        catalog::CatalogRefresh finish() {
            if (report.failure && root_version.id) {
                diagnostics::Failure status_failure;
                finish_directory(status_failure);
            }
            report.source = context;
            report.cancelled = report.cancelled || (report.names && report.names->cancelled);
            report.total_ms = std::chrono::duration<double, std::milli>(Clock::now() - started).count();
            if (!report.failure && (report.cancelled || report.failed)) {
                report.failure = diagnostics::Failure{
                    report.cancelled ? "catalog_cancelled" : "catalog_incomplete",
                    localization::message(
                        "message.catalog-controller.catalog_refresh_finished_updated_reused_failed_removed",
                        {report.indexed, report.reused, report.failed, report.removed}),
                    report.cancelled ? diagnostics::FailureKind::cancelled : diagnostics::FailureKind::error,
                    {},
                    true
                };
            }
            return std::move(report);
        }
    };
    catalog::CatalogRefresh Service::RefreshOperation::execute() {
        if (state->refresh_active.exchange(true)) {
            return fail({"catalog_busy", "A catalog refresh is already active"});
        }
        admitted = true;
        if (stop.stop_requested()) {
            return fail(diagnostics::cancellation_failure());
        }
        if (request.sources.scope == SourceScope::none ||
            (request.sources.scope == SourceScope::selected && selected.empty())) {
            if (request.refresh_names) {
                report.names.emplace();
            }
            report.source = context;
            return finish();
        }
        io::FileLock physical_publication;
        diagnostics::Failure failure;
        if (!io::FileLock::acquire(root / L"refresh.lock", physical_publication, failure, stop)) {
            return fail(std::move(failure));
        }
        if (!initialize(failure) || !discover(failure) || !detect_changes(failure) ||
            !database.begin_file_publication(publication, failure, stop)) {
            return fail(std::move(failure));
        }
        progress_targets = plan.targets();
        const bool has_index_work = !progress_targets.empty();
        for (const auto &candidate : candidates) {
            std::string relative;
            if (!io::encode_path(detail::relative(candidate.path, root_version.root), relative, failure)) {
                return fail(std::move(failure));
            }
            JobKey key{root_version.id, std::move(relative)};
            progress_targets.insert(key);
            if (!plan.contains(key)) {
                settled_targets.insert(std::move(key));
            }
        }
        completed = settled_targets.size();
        if (has_index_work) {
            stage("index", {}, completed, progress_targets.size(), 2);
        }
        const auto cpu = memory->budget();
        const auto &policy = cpu->policy();
        const auto preparation_budget = policy.in_flight;
        report.preparation_budget = preparation_budget;
        std::shared_ptr<PreparedSource> deferred;
        std::uint64_t reserved = 0;
        std::size_t active_preparations = 0;
        std::deque<std::shared_ptr<PreparedSource>> publications;
        std::uint64_t publication_bytes = 0;
        std::uint64_t publication_charge = 0;
        std::uint64_t writing_charge = 0;
        // 小来源的载荷远小于连接、语句和文件句柄的成本。读、待写和在写共享名额。
        constexpr std::size_t source_limit = 192;
        constexpr std::size_t max_batch_files = 96;
        std::size_t batch_files = max_batch_files;
        std::size_t writing = 0;
        std::vector<database::FileIndexImport> idle_staging;
        const auto occupied = [&] {
            return active_preparations + publications.size() + writing;
        };
        auto publication_started = Clock::now();
        asset::NameIndexReport name_report;

        const auto observe_names = [&](const CatalogProgress &value) {
            if (value.phase != "complete" && execution.progress) {
                execution.progress(value);
            }
        };
        const auto finish_names_report = [&] {
            if (request.refresh_names) {
                name_report.reused += fused_names.size();
                name_report.total += fused_names.size();
                report.names = std::move(name_report);
            }
        };
        const auto queue_publication = [&](SourcePreparation &work) {
            while (!writing && !publications.empty() && !report.cancelled && !stop.stop_requested()) {
                auto inputs = std::make_shared<std::vector<PublicationInput>>();
                std::vector<std::shared_ptr<PreparedSource>> batch;
                std::uint64_t bytes = 0;
                std::uint64_t charge = 0;
                while (!publications.empty() && batch.size() < batch_files) {
                    const auto &source = publications.front();
                    const auto staged = source->prepared.assets.bytes();
                    if (!batch.empty() && bytes + staged > policy.publication) {
                        break;
                    }
                    bytes += staged;
                    charge += source->charge;
                    batch.push_back(std::move(publications.front()));
                    publications.pop_front();
                }
                publication_bytes -= bytes;
                publication_charge -= charge;
                publication_started = Clock::now();
                prepare_publication(batch, *inputs);
                if (inputs->empty() || report.cancelled) {
                    reserved -= charge;
                    continue;
                }
                struct BatchResult {
                    std::size_t commits = 0;
                    double elapsed_ms = 0;
                };
                auto result = std::make_shared<BatchResult>();
                writing = batch.size();
                writing_charge = charge;
                work.prepare = [this, inputs, result](std::stop_token cancel) {
                    const auto writing_started = Clock::now();
                    result->commits = write_publication(*inputs, cancel);
                    result->elapsed_ms =
                        std::chrono::duration<double, std::milli>(Clock::now() - writing_started).count();
                };
                work.complete = [&, inputs, result, batch = std::move(batch)](
                                    const std::optional<diagnostics::Failure> &error, bool) {
                    report.publish_ms += result->elapsed_ms;
                    report.commits += result->commits;
                    // 以约 300 ms 为下一批目标。单来源不可拆分，避免一次慢提交导致批量长期过小。
                    if (result->commits && result->elapsed_ms > 0) {
                        const auto estimate = 300.0 * inputs->size() / result->elapsed_ms;
                        batch_files = static_cast<std::size_t>(std::clamp(estimate,
                            double(std::max<std::size_t>(1, batch_files / 2)),
                            double(std::min(max_batch_files, batch_files * 2))));
                    }
                    if (memory && result->commits) {
                        std::set<std::filesystem::path> changed_roots;
                        for (const auto &input : *inputs) {
                            if (input.committed && input.work->prepared.changed) {
                                for (const auto &version : input.work->prepared.expected_versions) {
                                    changed_roots.insert(version.root);
                                }
                            }
                        }
                        for (const auto &root : changed_roots) {
                            memory->clear(io::path_scope(root));
                        }
                    }
                    for (auto &input : *inputs) {
                        if (input.committed) {
                            published(*input.work, std::move(input.affected));
                            settle(*input.work, FileOutcome::published, {});
                        } else if (input.failure) {
                            settle(*input.work, FileOutcome::failed, *input.failure);
                        } else if (error) {
                            settle(*input.work, FileOutcome::failed, *error);
                        }
                    }
                    inputs->clear();
                    for (const auto &source : batch) {
                        if (!stop.stop_requested() && source->prepared.assets.reusable()) {
                            idle_staging.push_back(std::move(source->prepared.assets));
                        }
                        source->release_inputs();
                    }
                    reserved -= writing_charge;
                    writing_charge = 0;
                    writing = 0;
                };
                return true;
            }
            return false;
        };
        const auto admit_source = [&](PreparedSource &source) {
            if (!cpu->reserve(source.charge, source.workspace, failure)) {
                return false;
            }
            if (!source.failure.code.empty()) {
                return true;
            }
            const auto prepare_started = Clock::now();
            if (!idle_staging.empty()) {
                source.prepared.assets = std::move(idle_staging.back());
                idle_staging.pop_back();
            }
            const bool prepared = database.prepare_file_index(source.prepared.assets, failure, stop);
            bool buffered = prepared && cpu->reserve(policy.batch, source.batch_quota, failure);
            if (prepared && !buffered) {
                buffered = cpu->reserve(policy.batch / 2, source.batch_quota, failure);
            }
            report.prepare_ms += std::chrono::duration<double, std::milli>(Clock::now() - prepare_started).count();
            if (!prepared || !buffered) {
                source.prepared.assets = {};
                source.workspace = {};
                return false;
            }
            return true;
        };
        const auto indexing_started = Clock::now();
        SourcePreparations preparations;
        preparations.byte_limit = preparation_budget;
        preparations.retained_bytes = [&] {
            return publication_charge + writing_charge;
        };
        preparations.safe_point = [&] {
            if (stop.stop_requested() || report.cancelled || (execution.safe_point && !execution.safe_point())) {
                report.cancelled = true;
                return false;
            }
            return true;
        };
        const auto read_batch_bytes = std::min<std::uint64_t>(policy.preparation, preparation_budget);
        // 小来源在同一个 Jobs 任务里顺序消费，多个任务并行；大的来源独占自己的读取任务。
        constexpr std::size_t read_batch_files = 8;
        preparations.next = [&](std::uint64_t available_bytes, SourcePreparation &work) {
            if (stop.stop_requested() || report.cancelled) {
                report.cancelled = true;
                return PreparationNext::done;
            }
            if (!publications.empty() &&
                (!report.commits || publications.size() >= batch_files || publication_bytes >= policy.publication ||
                    Clock::now() - publication_started >= std::chrono::milliseconds(100))) {
                if (queue_publication(work)) {
                    return PreparationNext::ready;
                }
                if (report.cancelled) {
                    return PreparationNext::done;
                }
                available_bytes = preparation_budget - std::min(preparation_budget, reserved);
            }

            auto batch = std::make_shared<std::vector<std::shared_ptr<PreparedSource>>>();
            while (batch->empty()) {
                while (batch->size() < read_batch_files && occupied() < source_limit && !report.cancelled &&
                    !stop.stop_requested()) {
                    if (!deferred) {
                        const auto key = plan.next();
                        if (!key) {
                            break;
                        }
                        deferred = std::make_shared<PreparedSource>();
                        deferred->key = *key;
                        const auto prepare_started = Clock::now();
                        if (!prepare_source(*key, *deferred, deferred->failure)) {
                            deferred->charge = 1;
                        }
                        report.prepare_ms +=
                            std::chrono::duration<double, std::milli>(Clock::now() - prepare_started).count();
                    }
                    const auto charge = std::min(deferred->charge, preparation_budget);
                    if (charge > available_bytes - work.bytes ||
                        (!batch->empty() && work.bytes + charge > read_batch_bytes)) {
                        break;
                    }
                    if (!admit_source(*deferred)) {
                        settle(*deferred, FileOutcome::failed, failure);
                        deferred.reset();
                        continue;
                    }
                    deferred->workspace.observe(deferred->charge, true);
                    ++active_preparations;
                    reserved += deferred->charge;
                    work.bytes += charge;
                    batch->push_back(std::move(deferred));
                }
                if (!batch->empty()) {
                    break;
                }
                if (report.cancelled || stop.stop_requested()) {
                    report.cancelled = true;
                    return PreparationNext::done;
                }
                if (publications.empty() || writing) {
                    return active_preparations || writing || deferred ? PreparationNext::blocked
                                                                      : PreparationNext::done;
                }
                if (queue_publication(work)) {
                    return PreparationNext::ready;
                }
                // 依赖核验可能退回整批并加入新任务；按归还后的额度重试准入。
                available_bytes = preparation_budget - std::min(preparation_budget, reserved);
            }

            report.preparation_peak = std::max(report.preparation_peak, reserved);
            report.preparations_peak = std::max(report.preparations_peak, std::uint64_t(active_preparations));
            QCODEX_MEASURE_COUNT(Catalog::PreparationReservedBytes, reserved);
            QCODEX_MEASURE_COUNT(Catalog::ReadBatchSources, batch->size());
            stage("index", batch->front()->key.second, completed, progress_targets.size(), 2);
            work.prepare = [this, batch](std::stop_token cancel) {
                QCODEX_MEASURE_SCOPE(Catalog::ReadBatch);
                for (const auto &source : *batch) {
                    if (cancel.stop_requested()) {
                        return;
                    }
                    if (!source->failure.code.empty()) {
                        continue;
                    }
                    source->parsed = prepare_assets(source->bound,
                        source->path,
                        source->source,
                        source->prepared,
                        source->catalog,
                        source->source_id,
                        source->failure,
                        cancel,
                        source->parser_ms,
                        std::move(source->batch_quota));
                    if (source->parsed && source->source.retained_memory_bytes) {
                        const auto retained = *source->source.retained_memory_bytes + sizeof(PreparedSource) + 8192;
                        source->workspace.observe(retained, true);
                        source->workspace.shrink(retained);
                    }
                }
            };
            work.complete = [&, batch](const std::optional<diagnostics::Failure> &error, bool) {
                active_preparations -= batch->size();
                for (const auto &source : *batch) {
                    reserved -= source->charge;
                    if (report.cancelled || stop.stop_requested()) {
                        report.cancelled = true;
                        source->release_inputs();
                    } else if (!source->parsed) {
                        settle(*source,
                            FileOutcome::failed,
                            source->failure.code.empty() && error ? *error : source->failure);
                        source->release_inputs();
                    } else {
                        source->charge = source->workspace.bytes();
                        reserved += source->charge;
                        if (publications.empty()) {
                            publication_started = Clock::now();
                        }
                        publication_bytes += source->prepared.assets.bytes();
                        publication_charge += source->charge;
                        publications.push_back(source);
                    }
                }
            };
            return PreparationNext::ready;
        };
        const auto run_directly = [&](diagnostics::Failure &error) {
            while (preparations.safe_point()) {
                SourcePreparation source;
                const auto next = preparations.next(preparation_budget - preparations.retained_bytes(), source);
                if (next == PreparationNext::done) {
                    return true;
                }
                if (next == PreparationNext::blocked) {
                    error = {
                         "batch_stalled" ,  "Source preparation cannot make progress within its byte window" };
                    return false;
                }
                source.prepare(stop);
                source.complete({}, false);
            }
            return true;
        };
        const auto index_sources = [&] {
            QCODEX_MEASURE_SCOPE(Catalog::IndexSources);
            return execution.prepare_sources ? execution.prepare_sources(preparations, failure, stop)
                                             : run_directly(failure);
        };
        const bool prepared = index_sources();
        idle_staging.clear();
        if (!prepared) {
            report.index_ms = std::chrono::duration<double, std::milli>(Clock::now() - indexing_started).count();
            finish_names_report();
            return fail(std::move(failure));
        }
        const auto index_finish_started = Clock::now();
        const auto observe_index = [&](database::IndexStep step) {
            using enum database::IndexStep;
            switch (step) {
            case waiting:
                stage("index_wait", {}, 0, {}, 2);
                break;
            case type:
                stage("index_type", {}, 0, 4, 2);
                break;
            case name:
                stage("index_name", {}, 1, 4, 2);
                break;
            case native_key:
                stage("index_native", {}, 2, 4, 2);
                break;
            case locator:
                stage("index_locator", {}, 3, 4, 2);
                break;
            case search_texts:
                stage("search_texts", {}, 0, {}, 2);
                break;
            case full_text:
                stage("query_indexes", {}, 0, {}, 2);
                break;
            case commit:
                stage("index_commit", {}, 0, {}, 2);
                break;
            }
        };
        const bool indexes_finished = publication.finish_indexes(failure, stop, observe_index);
        const auto index_finish_ms =
            std::chrono::duration<double, std::milli>(Clock::now() - index_finish_started).count();
        report.query_indexes_ms += index_finish_ms;
        report.publish_ms += index_finish_ms;
        if (!indexes_finished) {
            report.index_ms = std::chrono::duration<double, std::milli>(Clock::now() - indexing_started).count();
            finish_names_report();
            return fail(std::move(failure));
        }
        publication = {};
        stage("publish", {}, 0, {}, 2);
        report.index_ms = std::chrono::duration<double, std::milli>(Clock::now() - indexing_started).count();
        if (!finish_directory(failure)) {
            finish_names_report();
            return fail(std::move(failure));
        }
        // 缺失引用的判定依赖本次扫描完整性，必须先发布已提交的目录事实。
        // 名称与最终加载报告尚未结清，不能把上次扫描的状态带入本轮并发读取。
        if (execution.directory_committed && !report.cancelled && !stop.stop_requested()) {
            execution.directory_committed(context);
        }
        progress({report.cancelled ? "cancelled" : "catalog_ready",
            {},
            completed,
            progress_targets.size(),
            0,
            {},
            !report.cancelled});
        const auto names_finish_started = Clock::now();
        const auto refresh_names = [&] {
            QCODEX_MEASURE_SCOPE(Catalog::FinishFileNames);
            stage("names_targets", {}, 0, {}, 3);
            std::set<std::filesystem::path> scheduled_names;
            for (const auto &path : name_ready_sources) {
                scheduled_names.insert(io::path_key(path));
            }
            database::ReadSession names_view;
            asset::SourceAdapterDescription description;
            std::vector<std::string> pending_paths;
            if (!database.read(names_view, failure, stop) ||
                !source_service.descriptor(context, description, failure) ||
                !names_view.pending_file_names(
                    root_version.id, description.name_reader_revision, pending_paths, failure)) {
                return false;
            }
            const std::set<std::string> pending(pending_paths.begin(), pending_paths.end());
            for (const auto &candidate : candidates) {
                const auto path_key = io::path_key(candidate.path);
                if (scheduled_names.contains(path_key) || fused_names.contains(path_key)) {
                    continue;
                }
                std::string relative;
                if (!io::encode_path(detail::relative(candidate.path, root_version.root), relative, failure)) {
                    return false;
                }
                if (!description.name_reader_revision.empty() && pending.contains(relative)) {
                    name_ready_sources.push_back(candidate.path);
                } else {
                    ++name_report.reused;
                    ++name_report.total;
                }
            }
            names_view = {};
            if (!report.cancelled && !name_ready_sources.empty()) {
                const auto reused = name_report.reused;
                name_report = service.run_names({context, false, request.publications, std::move(name_ready_sources)},
                    stop,
                    observe_names,
                    execution.safe_point,
                    execution.prepare_sources);
                name_report.reused += reused;
                name_report.total += reused;
                return true;
            }
            stage("names_status", {}, 0, {}, 3);
            asset::NameIndexStatus names_status;
            if (!service.name_status(context, names_status, failure, {})) {
                return false;
            }
            name_report.named = names_status.named;
            return true;
        };
        if (request.refresh_names && !refresh_names()) {
            name_report.cancelled = failure.kind == diagnostics::FailureKind::cancelled;
            if (!name_report.cancelled) {
                QCODEX_LOG_WARNING("Catalog.FileNames", failure, "source={}", diagnostics::path_text(context.input));
            }
            name_report.failure = std::move(failure);
        }
        finish_names_report();
        report.names_finish_ms = std::chrono::duration<double, std::milli>(Clock::now() - names_finish_started).count();
        stage("complete", {}, completed, progress_targets.size(), 2);
        return finish();
    }
    catalog::CatalogRefresh Service::refresh(
        RefreshRequest request, const RefreshExecution &execution, std::stop_token stop) const {
        RefreshOperation operation(*this, request, execution, stop);
        return operation.execute();
    }

    bool detail::ensure_directory(const Service &service,
        CatalogState &state,
        database::Database &database,
        const source::SourceContext &source,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        QCODEX_MEASURE_SCOPE(Catalog::EnsureGeometryDirectory);
        while (!stop.stop_requested()) {
            database::Version version;
            std::string id;
            {
                database::ReadSession view;
                if (!database.read(view, failure, stop) || !detail::version(view, source, version, failure) ||
                    !detail::catalog_id(version, id, failure)) {
                    return false;
                }
            }
            {
                std::unique_lock lock(state.mutex);
                const auto ready = [&] {
                    const auto found = state.scans.find(id);
                    return found != state.scans.end() && found->second->status.complete &&
                        found->second->matches(version, source);
                };
                if (ready()) {
                    return true;
                }
                if (state.refresh_active.load()) {
                    state.scan_changed.wait(lock, stop, [&] {
                        return !state.refresh_active.load() || ready();
                    });
                    continue;
                }
            }
            RefreshRequest request;
            request.source = source;
            auto report = service.refresh(std::move(request), {}, stop);
            if (report.failure && report.failure->code == "catalog_busy") {
                continue;
            }
            if (report.failure) {
                failure = std::move(*report.failure);
                return false;
            }
            if (!report.status.complete) {
                failure = {"dependency_index_incomplete", "Directory scan did not establish complete coverage"};
                return false;
            }
            return true;
        }
        failure = diagnostics::cancellation_failure();
        return false;
    }

    bool Service::compact(const source::SourceContext &,
                          database::Maintenance &operation_output,
                          diagnostics::Failure &operation_failure,
                          std::stop_token stop) const {
        return database.maintain(operation_output, operation_failure, stop);
    }
} // namespace qcodex::catalog
