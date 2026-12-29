#include <qcodex/io/error.hpp>
#include <qcodex/diagnostics/crash.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/sources/resource_service.hpp>
#include <qcodex/io/path.hpp>
#include <algorithm>
#include <set>
#include <tuple>
#include <qcodex/diagnostics/cancellation.hpp>
namespace qcodex::sources {
    namespace {
        diagnostics::Failure file_error(const std::error_code &error) {
            return {"io_error", io::error_message(error), diagnostics::FailureKind::error, error};
        }
        bool canonical_path(const std::filesystem::path &path,
            std::filesystem::path &operation_output,
            diagnostics::Failure &operation_failure) {
            std::error_code error;
            auto result = std::filesystem::canonical(path, error);
            if (error) {
                operation_failure = file_error(error);
                return false;
            }
            operation_output = std::move(result);
            return true;
        }
        /** @brief 比较物理格式、修订及全部路径范围；聚合成员和上层绑定由独立流程核验。 */
        bool same_physical_source(const source::SourceContext &a, const source::SourceContext &b) {
            return a.identity == b.identity && a.adapter_revision == b.adapter_revision &&
                io::path_key(a.input) == io::path_key(b.input) &&
                io::path_key(a.asset_root) == io::path_key(b.asset_root) &&
                io::path_key(a.dependency_root) == io::path_key(b.dependency_root);
        }
        bool regular_file(
            const std::filesystem::path &path, bool &operation_output, diagnostics::Failure &operation_failure) {
            std::filesystem::file_status status;
            if (!io::query_status(path, status, operation_failure)) {
                return false;
            }
            operation_output = std::filesystem::is_regular_file(status);
            return true;
        }
    } // namespace
    bool files(const source::SourceContext &context,
        bool recursive,
        std::vector<std::filesystem::directory_entry> &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        std::vector<std::filesystem::directory_entry> entries;
        std::error_code error;
        if (context.discovered_files) {
            for (const auto &path : *context.discovered_files) {
                const auto relative = io::path_key(path).lexically_relative(io::path_key(context.asset_root));
                if (relative.empty() || *relative.begin() == L".." || (!recursive && relative.has_parent_path())) {
                    continue;
                }
                entries.emplace_back(path, error);
                if (error) {
                    failure = file_error(error);
                    return false;
                }
            }
        } else {
            std::vector<std::filesystem::path> pending{context.asset_root};
            while (!pending.empty()) {
                auto directory = std::move(pending.back());
                pending.pop_back();
                std::filesystem::directory_iterator cursor(directory, error), end;
                if (error) {
                    failure = file_error(error);
                    return false;
                }
                for (; cursor != end; cursor.increment(error)) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    if (error) {
                        failure = file_error(error);
                        return false;
                    }
                    const auto type = cursor->symlink_status(error);
                    if (error) {
                        failure = file_error(error);
                        return false;
                    }
                    if (std::filesystem::is_symlink(type)) {
                        continue;
                    }
                    if (std::filesystem::is_regular_file(type)) {
                        entries.push_back(*cursor);
                    } else if (recursive && std::filesystem::is_directory(type)) {
                        pending.push_back(cursor->path());
                    }
                }
                if (error) {
                    failure = file_error(error);
                    return false;
                }
            }
        }
        std::ranges::sort(entries, {}, &std::filesystem::directory_entry::path);
        output = std::move(entries);
        return true;
    }
    void bind_installation_sources(source::SourceContext &member, std::span<const source::SourceContext> sources) {
        member.ancestor_sources.clear();
        member.shared_sources.clear();
        for (const auto &candidate : sources) {
            if (candidate.asset_root == member.asset_root) {
                continue;
            }
            const auto relative = member.asset_root.lexically_relative(candidate.asset_root);
            source::SourceContext physical;
            physical.identity = candidate.identity;
            physical.adapter_revision = candidate.adapter_revision;
            physical.input = candidate.input;
            physical.asset_root = candidate.asset_root;
            physical.dependency_root = candidate.dependency_root;
            physical.text_encoding = candidate.text_encoding;
            physical.text_encoding_from_settings = candidate.text_encoding_from_settings;
            physical.format_layout = candidate.format_layout;
            if (!relative.empty() && *relative.begin() != L"..") {
                member.ancestor_sources.push_back(std::move(physical));
            } else {
                member.shared_sources.push_back(std::move(physical));
            }
        }
    }
    bool aggregate_installation(const std::filesystem::path &root,
        std::vector<source::SourceContext> members,
        std::span<const source::FormatDescriptor> formats,
        source::SourceContext &operation_output,
        diagnostics::Failure &operation_failure) {
        if (members.empty()) {
            operation_failure = diagnostics::Failure{"unsupported_source",
                qcodex::localization::message("message.resource-service.no_supported_resource_folder_was_found")};
            return false;
        }
        for (auto &member : members) {
            bind_installation_sources(member, members);
        }
        const auto primary = std::ranges::min_element(members, [&](const auto &a, const auto &b) {
            const auto priority = [&](const auto &context) {
                const auto d = std::ranges::find(formats, context.identity, &source::FormatDescriptor::identity);
                return d == formats.end() ? 0 : d->installation_priority;
            };
            if (priority(a) != priority(b)) {
                return priority(a) < priority(b);
            }
            return std::pair(a.asset_root.native().size(), a.asset_root) <
                std::pair(b.asset_root.native().size(), b.asset_root);
        });
        // 仅复制兼容导航字段；聚合包装不冒充主来源的物理路径或上层绑定。
        source::SourceContext result;
        result.identity = primary->identity;
        result.adapter_revision = primary->adapter_revision;
        result.input = root;
        result.asset_root = root;
        result.dependency_root = root;
        result.members = std::move(members);
        operation_output = std::move(result);
        return true;
    }

    ResourceService::ResourceService(std::vector<std::unique_ptr<source::IFormatAdapter>> adapters,
        std::shared_ptr<memory::Budget> cpu,
        std::map<std::string, std::string> text_encodings,
        std::shared_ptr<const source::IndexedRevision> indexed_revision)
        : text_encodings(std::move(text_encodings)), indexed_revision(std::move(indexed_revision)), cpu(std::move(cpu)),
          adapters(std::move(adapters)) {
        std::set<std::string> seen;
        for (const auto &adapter : this->adapters) {
            if (!adapter) {
                diagnostics::fatal(localization::render(
                    qcodex::localization::message("message.resource-service.format_adapter_is_null")));
            }
            auto d = adapter->descriptor();
            if (d.adapter_revision.empty() || d.identity.provider_id.empty() || d.identity.family_id.empty() ||
                d.identity.format_version.empty() ||
                !seen.insert(d.identity.provider_id + ":" + d.identity.family_id + ":" + d.identity.format_version)
                    .second) {
                diagnostics::fatal(localization::render(
                    qcodex::localization::message("message.resource-service.invalid_or_duplicate_source_format")));
            }
            format_service.push_back(std::move(d));
        }
    }

    bool ResourceService::bind_context(
        source::SourceContext &context, const source::IFormatAdapter &adapter, diagnostics::Failure &failure) const {
        std::string directory;
        if (!io::encode_path(context.asset_root.filename(), directory, failure)) {
            return false;
        }
        const auto format =
            context.identity.provider_id + "/" + context.identity.family_id + "/" + context.identity.format_version;
        auto selected = text_encodings.find(format + ":" + directory);
        if (selected == text_encodings.end()) {
            selected = text_encodings.find(format);
        }
        if (selected != text_encodings.end()) {
            context.text_encoding = selected->second;
            context.text_encoding_from_settings = true;
        }
        context.indexed_revision = indexed_revision;
        context.format_layout = adapter.layout_for(context);
        return true;
    }
    bool ResourceService::indexed_member(const source::FormatIdentity &identity,
        std::string_view adapter_revision,
        const std::filesystem::path &installation_root,
        const std::filesystem::path &source_path,
        const std::filesystem::path &first_dependency,
        std::optional<source::SourceContext> &output,
        diagnostics::Failure &failure) const {
        output.reset();
        for (std::size_t i = 0; i < format_service.size(); ++i) {
            const auto &format = format_service[i];
            if (format.identity != identity || format.adapter_revision != adapter_revision) {
                continue;
            }
            auto root = adapters[i]->indexed_asset_root(source_path, first_dependency);
            if (root.empty()) {
                return true;
            }
            root = io::path_key(root);
            const auto within = root.lexically_relative(installation_root);
            const auto member_path = source_path.lexically_relative(root);
            if (within.empty() || *within.begin() == L".." || member_path.empty() || *member_path.begin() == L"..") {
                return true;
            }
            source::SourceContext context{identity, format.adapter_revision, root, installation_root, root};
            if (!adapters[i]->validate_record(context, failure) || !bind_context(context, *adapters[i], failure)) {
                return false;
            }
            output = std::move(context);
            return true;
        }
        return true;
    }
    bool ResourceService::validate_record(
        const source::SourceContext &context, diagnostics::Failure &operation_failure) const {
        for (const auto &adapter : this->adapters) {
            if (adapter->descriptor().identity == context.identity) {
                return adapter->validate_record(context, operation_failure);
            }
        }
        operation_failure = diagnostics::Failure{"unsupported_source",
            qcodex::localization::message("message.resource-service.no_adapter_handles_this_resource_format")};
        return false;
    }
    bool ResourceService::scan(const std::filesystem::path &location,
        source::FolderDiscovery &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const source::LibraryProgressSink &progress,
        DiscoveryInputs *prior) const {
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        source::FolderDiscovery result;
        std::filesystem::path root;
        if (!canonical_path(location, root, operation_failure)) {
            return false;
        }
        result.root = io::path_key(root);
        std::error_code root_error;
        const auto directory = std::filesystem::is_directory(result.root, root_error);
        if (root_error) {
            operation_failure = file_error(root_error);
            return false;
        }
        if (!directory) {
            operation_failure = diagnostics::Failure{"invalid_source",
                qcodex::localization::message("message.resource-service.choose_a_game_installation_folder")};
            return false;
        }
        std::vector<std::filesystem::path> pending{result.root}, candidates;
        struct ScanStorage {
            std::vector<memory::Lease> charges;
            std::vector<std::filesystem::path> files;
        };
        auto storage = std::make_shared<ScanStorage>();
        auto manifest = std::shared_ptr<std::vector<std::filesystem::path>>(storage, &storage->files);
        std::uint64_t charged = 0, cost = 0;
        const auto admit_path = [&](const std::filesystem::path &path) {
            // 路径列表、候选/待查目录和有序索引的自有存储估计，不含文件正文。
            cost += sizeof(std::filesystem::path) * 8 + path.native().size() * sizeof(wchar_t) * 8;
            while (cost > charged) {
                memory::Lease lease;
                const auto bytes = std::max<std::uint64_t>(cpu->policy().batch, cost - charged);
                if (!cpu->reserve(bytes, lease, operation_failure)) {
                    return false;
                }
                lease.observe(bytes, true);
                charged += bytes;
                storage->charges.push_back(std::move(lease));
            }
            return true;
        };
        std::map<std::filesystem::path, source::ObservedFile> observations;
        std::uint64_t visited = 0;
        while (!pending.empty()) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto root = std::move(pending.back());
            pending.pop_back();
            std::error_code error;
            std::filesystem::directory_iterator it(root, error), end;
            if (error) {
                result.diagnostics.push_back({root, "scan_io_error", error.message()});
                continue;
            }
            for (; it != end; it.increment(error)) {
                if (error) {
                    break;
                }
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto &entry = *it;
                const auto status = entry.symlink_status(error);
                if (error) {
                    result.diagnostics.push_back({entry.path(), "scan_io_error", error.message()});
                    error.clear();
                    continue;
                }
                if (std::filesystem::is_symlink(status)) {
                    continue;
                }
                if (!admit_path(entry.path())) {
                    return false;
                }
                if (std::filesystem::is_directory(status)) {
                    pending.push_back(entry.path());
                } else if (std::filesystem::is_regular_file(status)) {
                    manifest->push_back(entry.path());
                    if (std::ranges::any_of(this->adapters, [&](const auto &adapter) {
                        return adapter->candidate(entry.path());
                    })) {
                        candidates.push_back(entry.path());
                        if (prior && !prior->empty()) {
                            // MSVC 的目录项保留 Win32 枚举时的 FILETIME，和 ReadOnlyFile 使用同一 100ns 时间基准。
                            std::error_code metadata_error;
                            const auto size = entry.file_size(metadata_error);
                            if (!metadata_error) {
                                const auto modified = entry.last_write_time(metadata_error);
                                if (!metadata_error) {
                                    const auto key = io::path_key(entry.path());
                                    observations.emplace(
                                        key, source::ObservedFile{key, size, modified.time_since_epoch().count()});
                                }
                            }
                            if (metadata_error) {
                                prior = nullptr;
                            }
                        }
                    }
                }
                if (progress && ++visited % 128 == 0) {
                    progress({"scan", visited, 0});
                }
            }
            if (error) {
                result.diagnostics.push_back({root, "scan_io_error", error.message()});
            }
        }
        std::ranges::sort(candidates);

        using SourceKey = std::tuple<std::string, std::string, std::string, std::filesystem::path>;
        std::vector<std::pair<SourceKey, source::DiscoveryDiagnostic>> unbound_companions;
        const auto inspect = [&](const std::filesystem::path &path,
                                 std::optional<source::SourceContext> &inspect_output,
                                 diagnostics::Failure &inspect_failure,
                                 std::stop_token token) -> bool {
            for (const auto &adapter : this->adapters) {
                if (!adapter->candidate(path)) {
                    continue;
                }
                source::SourceContext context;
                if (!adapter->probe(path, context, inspect_failure, token, {})) {
                    if (inspect_failure.code == "unsupported_source") {
                        continue;
                    }
                    if (inspect_failure.code == source::unbound_empty_companion) {
                        const auto identity = adapter->descriptor().identity;
                        unbound_companions.emplace_back(SourceKey{identity.provider_id,
                                                            identity.family_id,
                                                            identity.format_version,
                                                            io::path_key(path.parent_path())},
                            source::DiscoveryDiagnostic{path, inspect_failure.code, inspect_failure.message});
                        return true;
                    }
                    return false;
                }
                // Stream roots come from the explicitly selected installation.
                if (!result.root.empty()) {
                    context.dependency_root = result.root;
                }
                context.asset_root = io::path_key(context.asset_root);
                context.probe_path = context.input;
                context.input = context.asset_root;
                context.discovered_files = manifest;
                if (!bind_context(context, *adapter, inspect_failure)) {
                    return false;
                }
                inspect_output = std::move(context);
                return true;
            }
            result.diagnostics.push_back({path,
                "unsupported_source",
                localization::message("message.resource-service.no_supported_resource_header_was_found")});
            return true;
        };
        std::set<SourceKey> discovered;
        std::set<std::filesystem::path> verified;
        if (prior && result.diagnostics.empty()) {
            for (auto &[key, previous] : *prior) {
                if (stop.stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }
                previous.verified = false;
                const auto found = observations.find(key);
                if (found == observations.end() || found->second != previous.primary) {
                    continue;
                }
                const auto format =
                    std::ranges::find(format_service, previous.identity, &source::FormatDescriptor::identity);
                if (format == format_service.end() || format->adapter_revision != previous.adapter_revision) {
                    continue;
                }
                const auto &adapter = adapters[format - format_service.begin()];
                std::filesystem::path companion;
                if (!adapter->discovery_inputs(key, companion)) {
                    continue;
                }
                const auto other = companion.empty() ? observations.end() : observations.find(io::path_key(companion));
                if ((other != observations.end()) != previous.companion.has_value() ||
                    (previous.companion && other->second != *previous.companion)) {
                    continue;
                }
                const auto &id = previous.identity;
                const auto scope = adapter->indexed_asset_root(
                    key, previous.companion ? previous.companion->path : std::filesystem::path{});
                const SourceKey binding{id.provider_id, id.family_id, id.format_version, scope};
                if (!discovered.contains(binding)) {
                    std::optional<source::SourceContext> member;
                    if (!indexed_member(id,
                            previous.adapter_revision,
                            result.root,
                            key,
                            previous.companion ? previous.companion->path : std::filesystem::path{},
                            member,
                            operation_failure)) {
                        return false;
                    }
                    if (!member) {
                        continue;
                    }
                    member->discovered_files = manifest;
                    member->probe_path = key;
                    result.sources.push_back(std::move(*member));
                    discovered.insert(binding);
                }
                previous.verified = true;
                verified.insert(key);
                if (previous.companion) {
                    verified.insert(previous.companion->path);
                }
            }
        }
        std::uint64_t completed = 0;
        for (const auto &path : candidates) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            std::optional<source::SourceContext> context;
            diagnostics::Failure failure;
            if (!verified.empty() && verified.contains(io::path_key(path))) {
                ++completed;
                continue;
            }
            if (!inspect(path, context, failure, stop)) {
                if (failure.kind == diagnostics::FailureKind::cancelled) {
                    operation_failure = std::move(failure);
                    return false;
                }
                result.diagnostics.push_back({path, failure.code, failure.message});
            } else if (context) {
                if (discovered
                        .emplace(context->identity.provider_id,
                            context->identity.family_id,
                            context->identity.format_version,
                            context->asset_root)
                        .second) {
                    result.sources.push_back(std::move(*context));
                }
            }
            if (progress) {
                progress({"probe", ++completed, candidates.size()});
            }
        }
        for (auto &[scope, diagnostic] : unbound_companions) {
            if (!discovered.contains(scope)) {
                result.diagnostics.push_back(std::move(diagnostic));
            }
        }
        // 覆盖只应用于提供方明确声明的同根组合，互补格式继续保留。
        std::set<SourceKey> covered;
        for (const auto &context : result.sources) {
            const auto d = std::ranges::find(format_service, context.identity, &source::FormatDescriptor::identity);
            if (d != format_service.end()) {
                for (const auto &format : d->covered_formats) {
                    covered.emplace(format.provider_id, format.family_id, format.format_version, context.asset_root);
                }
            }
        }
        std::erase_if(result.sources, [&](const auto &context) {
            return covered.contains({context.identity.provider_id,
                context.identity.family_id,
                context.identity.format_version,
                context.asset_root});
        });
        std::ranges::sort(result.sources, [](const auto &a, const auto &b) {
            return std::tuple(a.asset_root, a.identity.provider_id, a.identity.family_id, a.identity.format_version) <
                std::tuple(b.asset_root, b.identity.provider_id, b.identity.family_id, b.identity.format_version);
        });
        if (progress) {
            progress({"probe", completed, completed});
        }
        std::vector<std::filesystem::path>().swap(pending);
        std::vector<std::filesystem::path>().swap(candidates);
        discovered.clear();
        covered.clear();
        std::uint64_t retained = manifest->capacity() * sizeof(std::filesystem::path);
        for (const auto &path : *manifest) {
            retained += path.native().capacity() * sizeof(wchar_t);
        }
        for (auto &lease : storage->charges) {
            const auto bytes = std::min(retained, lease.bytes());
            lease.observe(bytes, true);
            lease.shrink(bytes);
            retained -= bytes;
        }
        operation_output = std::move(result);
        return true;
    }
    bool ResourceService::probe(const std::filesystem::path &location,
        source::SourceContext &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const source::ProbeProgressSink &progress,
        const std::filesystem::path &installation_root) const {
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        std::filesystem::path path;
        if (!canonical_path(location, path, operation_failure)) {
            return false;
        }
        bool file;
        if (!regular_file(path, file, operation_failure)) {
            return false;
        }
        if (file) {
            for (const auto &adapter : this->adapters) {
                if (!adapter->candidate(path)) {
                    continue;
                }
                source::SourceContext context;
                if (!adapter->probe(path, context, operation_failure, stop, progress)) {
                    if (operation_failure.code == "unsupported_source") {
                        continue;
                    }
                    return false;
                }
                // Stream roots come from the explicitly selected installation.
                if (!installation_root.empty()) {
                    context.dependency_root = installation_root;
                }
                if (!bind_context(context, *adapter, operation_failure)) {
                    return false;
                }
                operation_output = std::move(context);
                return true;
            }
            operation_failure = diagnostics::Failure{"unsupported_source",
                qcodex::localization::message(
                    "message.resource-service.no_supported_resource_container_header_was_found")};
            return false;
        }
        source::FolderDiscovery scan_result;
        if (!scan(path, scan_result, operation_failure, stop, [&](const auto &value) {
            if (progress) {
                progress({source::ProbePhase::inspecting, value.completed, value.total});
            }
        })) {
            return false;
        }
        return aggregate_installation(
            scan_result.root, std::move(scan_result.sources), format_service, operation_output, operation_failure);
    }

    bool ResourceService::verify(const source::SourceContext &record,
        const std::filesystem::path &installation_root,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        if (!record.members.empty()) {
            operation_failure = {"invalid_source_context", "Verify individual installation members explicitly"};
            return false;
        }
        for (const auto &ancestor : record.ancestor_sources) {
            const auto relation = record.asset_root.lexically_relative(ancestor.asset_root);
            if (!ancestor.members.empty() || !ancestor.ancestor_sources.empty() || !ancestor.shared_sources.empty() ||
                ancestor.asset_root == record.asset_root || relation.empty() || *relation.begin() == L"..") {
                operation_failure = {"invalid_source_context", "Invalid explicit ancestor source binding"};
                return false;
            }
            if (!verify(ancestor, installation_root, operation_failure, stop)) {
                return false;
            }
        }
        for (const auto &shared : record.shared_sources) {
            const auto relation = record.asset_root.lexically_relative(shared.asset_root);
            if (!shared.members.empty() || !shared.ancestor_sources.empty() || !shared.shared_sources.empty() ||
                shared.asset_root == record.asset_root || (!relation.empty() && *relation.begin() != L"..")) {
                operation_failure = {"invalid_source_context", "Invalid explicit shared source binding"};
                return false;
            }
            const auto format = std::ranges::find(format_service, shared.identity, &source::FormatDescriptor::identity);
            const auto scope = io::path_key(shared.asset_root).lexically_relative(io::path_key(installation_root));
            if (format == format_service.end() || format->adapter_revision != shared.adapter_revision ||
                scope.empty() || *scope.begin() == L"..") {
                operation_failure = {"invalid_source_context", "Shared source is outside its declared installation"};
                return false;
            }
        }
        if (!validate_record(record, operation_failure)) {
            return false;
        }

        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        std::filesystem::path root;
        if (!canonical_path(installation_root, root, operation_failure)) {
            return false;
        }
        std::filesystem::path assets;
        if (!canonical_path(record.asset_root, assets, operation_failure)) {
            return false;
        }
        const auto relative = io::path_key(assets).lexically_relative(io::path_key(root));
        if (relative.empty() || *relative.begin() == L"..") {
            operation_failure = diagnostics::Failure{"source_changed",
                localization::message(
                    "message.resource-service.resource_directory_is_outside_its_installation_folder")};
            return false;
        }
        for (const auto &adapter : this->adapters) {
            if (adapter->descriptor().identity == record.identity) {
                const auto inspect = [&](const std::filesystem::path &path,
                                         bool &inspect_output,
                                         diagnostics::Failure &inspect_failure) -> bool {
                    if (!adapter->candidate(path)) {
                        inspect_output = false;
                        return true;
                    }
                    source::SourceContext current;
                    if (!adapter->probe(path, current, inspect_failure, stop, {})) {
                        if (inspect_failure.code == "unsupported_source" ||
                            inspect_failure.code == source::unbound_empty_companion) {
                            inspect_output = false;
                            return true;
                        }
                        return false;
                    }
                    // Stream roots come from the explicitly selected installation.
                    if (!root.empty()) {
                        current.dependency_root = root;
                    }
                    std::filesystem::file_status status;
                    if (!io::query_status(record.input, status, inspect_failure)) {
                        return false;
                    }
                    if (std::filesystem::is_directory(status)) {
                        std::filesystem::path input;
                        if (!canonical_path(record.input, input, inspect_failure)) {
                            return false;
                        }
                        const auto scope = io::path_key(assets).lexically_relative(io::path_key(input));
                        const auto within = io::path_key(input).lexically_relative(io::path_key(root));
                        if (scope.empty() || *scope.begin() == L".." || within.empty() || *within.begin() == L"..") {
                            inspect_failure = diagnostics::Failure{"source_changed",
                                localization::message(
                                    "message.resource-service.resource_input_is_outside_its_registered_folder")};
                            return false;
                        }
                        current.input = record.input;
                    }
                    if (!same_physical_source(current, record)) {
                        inspect_failure = diagnostics::Failure{"source_changed",
                            localization::message(
                                "message.resource-service.resource_context_changed_rescan_its_installation_folder")};
                        return false;
                    }
                    inspect_output = true;
                    return true;
                };
                if (!record.probe_path.empty()) {
                    bool accepted;
                    diagnostics::Failure probe_failure;
                    if (inspect(record.probe_path, accepted, probe_failure) && accepted) {
                        return true;
                    }
                    if (probe_failure.kind == diagnostics::FailureKind::cancelled) {
                        operation_failure = std::move(probe_failure);
                        return false;
                    }
                }
                bool file;
                if (!regular_file(record.input, file, operation_failure)) {
                    return false;
                }
                if (file) {
                    bool verified;
                    if (!inspect(record.input, verified, operation_failure)) {
                        return false;
                    }
                    if (verified) {
                        return true;
                    }
                } else {
                    std::optional<diagnostics::Failure> first_failure;
                    std::error_code error;
                    std::filesystem::directory_iterator it(assets, error), end;
                    if (error) {
                        operation_failure = file_error(error);
                        return false;
                    }
                    for (; it != end; it.increment(error)) {
                        if (error) {
                            operation_failure = file_error(error);
                            return false;
                        }
                        if ((stop).stop_requested()) {
                            operation_failure = diagnostics::cancellation_failure();
                            return false;
                        }

                        const auto status = it->symlink_status(error);
                        if (error) {
                            if (!first_failure) {
                                first_failure = file_error(error);
                            }
                            error.clear();
                            continue;
                        }
                        if (!std::filesystem::is_regular_file(status) || std::filesystem::is_symlink(status)) {
                            continue;
                        }
                        bool verified_value;
                        diagnostics::Failure verified_failure;
                        const bool verified = inspect(it->path(), verified_value, verified_failure);
                        if (verified && verified_value) {
                            return true;
                        }
                        if (!verified && !first_failure) {
                            first_failure = verified_failure;
                        }
                        if (!verified && verified_failure.kind == diagnostics::FailureKind::cancelled) {
                            operation_failure = verified_failure;
                            return false;
                        }
                    }
                    if (error) {
                        operation_failure = file_error(error);
                        return false;
                    }
                    if (first_failure) {
                        operation_failure = std::move(*first_failure);
                        return false;
                    }
                }
            }
        }
        operation_failure = diagnostics::Failure{"source_changed",
            localization::message(
                "message.resource-service.no_matching_resource_header_remains_rescan_its_installation_folder")};
        return false;
    }
} // namespace qcodex::sources
