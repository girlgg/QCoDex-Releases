#include <qcodex/sources/library.hpp>
#include <qcodex/database/database.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/io/fields.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <charconv>
#include <map>
#include <mutex>
#include <tuple>

namespace qcodex::sources {
    namespace {
        std::string version_id(std::uint64_t id) {
            return "version-" + std::to_string(id);
        }
        std::uint64_t numeric_id(std::string_view id) {
            std::uint64_t value = 0;
            std::from_chars(id.data() + 8, id.data() + id.size(), value);
            return value;
        }
        bool identity(const source::SourceContext &context,
            std::string &operation_output,
            diagnostics::Failure &operation_failure) {
            io::FieldWriter fields;
            for (const auto *path : {&context.input, &context.asset_root, &context.dependency_root}) {
                std::string value;
                if (!io::encode_path(*path, value, operation_failure)) {
                    return false;
                }
                fields.text(value);
            }
            fields.text(context.identity.provider_id);
            fields.text(context.identity.family_id);
            fields.text(context.identity.format_version);
            fields.text(context.adapter_revision);
            std::string hash_value;
            if (!crypto::sha256(std::as_bytes(std::span(fields.bytes)), hash_value, operation_failure)) {
                return false;
            }
            operation_output = std::move(hash_value);
            return true;
        }
        /** @brief 一次发现的不可变发布值；身份摘要只在准备时计算，不在普通查询中重算。 */
        struct PublishedDiscovery {
            source::InstallationFolder folder;
            std::vector<source::Registration> games;
        };
        bool prepare_discovery(const database::Version &version,
            source::FolderDiscovery discovery,
            std::shared_ptr<const PublishedDiscovery> &output,
            diagnostics::Failure &failure) {
            auto result = std::make_shared<PublishedDiscovery>();
            const auto id = version_id(version.id);
            std::string name;
            if (!io::encode_path(version.root.filename(), name, failure)) {
                return false;
            }
            result->folder = {id, std::move(name), version.root, std::move(discovery.diagnostics), {}, true};
            io::FieldWriter revision;
            for (auto &context : discovery.sources) {
                std::string key;
                if (!identity(context, key, failure)) {
                    return false;
                }
                revision.text(key);
                result->games.push_back({id + "-" + key.substr(0, 16), key, std::move(context), 0, id});
            }
            if (!crypto::sha256(std::as_bytes(std::span(revision.bytes)), result->folder.revision, failure)) {
                return false;
            }
            output = std::move(result);
            return true;
        }
        bool folder(const source::LibrarySnapshot &state,
            std::string_view id,
            source::InstallationFolder &operation_output,
            diagnostics::Failure &operation_failure,
            bool allow_unpublished_member = false) {
            auto found = std::ranges::find(state.folders, id, &source::InstallationFolder::id);
            if (found != state.folders.end()) {
                operation_output = *found;
                return true;
            }
            const auto resource = std::ranges::find(state.games, id, &source::Registration::id);
            if (resource != state.games.end()) {
                found = std::ranges::find(state.folders, resource->folder_id, &source::InstallationFolder::id);
                if (found != state.folders.end()) {
                    operation_output = *found;
                    return true;
                }
            }
            if (allow_unpublished_member) {
                const auto owner = std::ranges::find_if(state.folders, [&](const auto &candidate) {
                    return id.starts_with(candidate.id + "-");
                });
                if (owner != state.folders.end()) {
                    operation_output = *owner;
                    return true;
                }
            }
            operation_failure = diagnostics::Failure{"game_not_found", "Resource registration is absent or removed"};
            return false;
        }
        bool aggregate(const source::LibrarySnapshot &state,
            const source::InstallationFolder &folder,
            std::span<const source::FormatDescriptor> formats,
            source::Registration &operation_output,
            diagnostics::Failure &operation_failure) {
            std::vector<source::SourceContext> members;
            for (const auto &game : state.games) {
                if (game.folder_id == folder.id) {
                    members.push_back(game.installation);
                }
            }
            if (members.empty()) {
                source::SourceContext unavailable;
                unavailable.input = folder.root;
                unavailable.asset_root = folder.root;
                unavailable.dependency_root = folder.root;
                operation_output =
                    std::move(source::Registration{folder.id, folder.revision, std::move(unavailable), 0, folder.id});
                return true;
            }
            source::SourceContext context;
            if (!aggregate_installation(folder.root, std::move(members), formats, context, operation_failure)) {
                return false;
            }
            operation_output =
                std::move(source::Registration{folder.id, folder.revision, std::move(context), 0, folder.id});
            return true;
        }
        bool registration_from(const source::LibrarySnapshot &state,
            std::string_view id,
            std::span<const source::FormatDescriptor> formats,
            source::Registration &operation_output,
            diagnostics::Failure &operation_failure) {
            const auto group = std::ranges::find(state.folders, id, &source::InstallationFolder::id);
            if (group != state.folders.end()) {
                return aggregate(state, *group, formats, operation_output, operation_failure);
            }
            const auto found = std::ranges::find(state.games, id, &source::Registration::id);
            if (found == state.games.end()) {
                operation_failure =
                    diagnostics::Failure{"game_not_found", "Resource registration is absent or removed"};
                return false;
            }
            auto result = *found;
            std::vector<source::SourceContext> members;
            for (const auto &other : state.games) {
                if (other.folder_id == result.folder_id) {
                    members.push_back(other.installation);
                }
            }
            bind_installation_sources(result.installation, members);
            operation_output = std::move(result);
            return true;
        }
        bool restore_indexed(database::VersionRepository &version_repository,
            const ResourceService &resources,
            const database::Version &expected,
            std::optional<source::Registration> &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            std::vector<database::IndexedSource> indexed;
            if (!version_repository.indexed_sources(expected, indexed, failure, stop)) {
                return false;
            }
            if (indexed.empty()) {
                return true;
            }
            std::vector<source::SourceContext> members;
            for (const auto &binding : indexed) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                std::optional<source::SourceContext> member;
                if (!resources.indexed_member({binding.provider, binding.family, binding.format_version},
                        binding.adapter_revision,
                        expected.root,
                        binding.path,
                        binding.first_dependency,
                        member,
                        failure)) {
                    return false;
                }
                if (!member) {
                    return true;
                }
                if (std::ranges::find(members, *member) == members.end()) {
                    members.push_back(std::move(*member));
                }
            }
            std::ranges::sort(members, [](const auto &left, const auto &right) {
                return std::tie(left.asset_root,
                           left.identity.provider_id,
                           left.identity.family_id,
                           left.identity.format_version) < std::tie(right.asset_root,
                                                               right.identity.provider_id,
                                                               right.identity.family_id,
                                                               right.identity.format_version);
            });
            source::Registration selection;
            selection.id = selection.folder_id = version_id(expected.id);
            selection.indexed_only = true;
            if (!aggregate_installation(
                    expected.root, std::move(members), resources.formats(), selection.installation, failure)) {
                return false;
            }
            output = std::move(selection);
            return true;
        }
    } // namespace
    struct Library::Impl {
        std::mutex mutex;
        std::map<std::uint64_t, std::shared_ptr<const PublishedDiscovery>> discoveries;
        std::map<std::string, std::string> labels;
        std::map<std::uint64_t, std::filesystem::path> known_roots;
        std::optional<std::string> selected;
        std::optional<source::Registration> indexed_selection;
        database::Version catalog_version;
        std::optional<source::Registration> catalog_selection;
        std::uint64_t generation = 1;
    };
    Library::Library(database::VersionRepository &versions, const ResourceService &resources)
        : impl(std::make_unique<Impl>()), version_repository(versions), resources(resources) {}
    Library::~Library() = default;
    bool Library::probe(const std::filesystem::path &path,
        source::SourceContext &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const source::LibraryProgressSink &progress) const {
        return resources.probe(path, operation_output, operation_failure, stop, [&](const auto &value) {
            if (progress) {
                progress({"probe", value.completed, value.total});
            }
        });
    }
    bool Library::snapshot(source::LibrarySnapshot &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        std::vector<database::Version> versions;
        std::map<std::uint64_t, std::shared_ptr<const PublishedDiscovery>> discoveries;
        std::map<std::string, std::string> labels;
        source::LibrarySnapshot result;
        {
            const std::lock_guard lock(impl->mutex);
            if (!version_repository.list(versions, operation_failure, stop)) {
                return false;
            }
            std::map<std::uint64_t, std::filesystem::path> current_roots;
            for (const auto &version : versions) {
                current_roots.emplace(version.id, version.root);
            }
            if (impl->known_roots != current_roots) {
                for (const auto &[id, old_root] : impl->known_roots) {
                    const auto current = current_roots.find(id);
                    if (current == current_roots.end() || current->second != old_root) {
                        impl->discoveries.erase(id);
                        impl->labels.erase(version_id(id));
                        if (impl->selected == version_id(id)) {
                            impl->selected.reset();
                            impl->indexed_selection.reset();
                        }
                    }
                }
                impl->known_roots = std::move(current_roots);
                ++impl->generation;
            }
            result.generation = impl->generation;
            result.selected = impl->selected;
            labels = impl->labels;
            for (const auto &version : versions) {
                const auto at = impl->discoveries.find(version.id);
                if (at != impl->discoveries.end() && at->second->folder.root == version.root) {
                    discoveries.emplace(version.id, at->second);
                }
            }
        }
        for (const auto &version : versions) {
            if (stop.stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto id = version_id(version.id);
            source::InstallationFolder folder;
            if (const auto at = discoveries.find(version.id); at != discoveries.end()) {
                folder = at->second->folder;
                result.games.insert(result.games.end(), at->second->games.begin(), at->second->games.end());
            } else {
                folder.id = id;
                folder.root = version.root;
                if (!io::encode_path(version.root.filename(), folder.display_name, operation_failure)) {
                    return false;
                }
            }
            if (const auto label = labels.find(id); label != labels.end()) {
                folder.display_name = label->second;
            }
            result.folders.push_back(std::move(folder));
        }
        if (result.selected && std::ranges::none_of(result.folders, [&](const auto &f) {
            return f.id == *result.selected;
        })) {
            result.selected.reset();
        }
        operation_output = std::move(result);
        return true;
    }
    bool Library::registration(std::string_view id,
        source::Registration &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        source::LibrarySnapshot state;
        if (!snapshot(state, operation_failure, stop)) {
            return false;
        }
        const auto root = std::ranges::find(state.folders, id, &source::InstallationFolder::id);
        if (root != state.folders.end() && !root->discovered && state.selected == id) {
            const std::lock_guard lock(impl->mutex);
            if (impl->generation == state.generation && impl->indexed_selection) {
                operation_output = *impl->indexed_selection;
                return true;
            }
        }
        return registration_from(state, id, resources.formats(), operation_output, operation_failure);
    }
    bool Library::catalog_registration(
        std::string_view id, source::Registration &output, diagnostics::Failure &failure, std::stop_token stop) const {
        std::vector<database::Version> versions;
        if (!version_repository.list(versions, failure, stop)) {
            return false;
        }
        const auto version = std::ranges::find_if(versions, [&](const auto &item) {
            return version_id(item.id) == id;
        });
        if (version == versions.end()) {
            return inspect(id, output, failure, stop);
        }
        {
            const std::lock_guard lock(impl->mutex);
            const auto &cached = impl->catalog_version;
            if (impl->catalog_selection && cached.id == version->id && cached.root == version->root &&
                cached.catalog_revision == version->catalog_revision) {
                output = *impl->catalog_selection;
                return true;
            }
        }
        std::optional<source::Registration> restored;
        if (!restore_indexed(version_repository, resources, *version, restored, failure, stop)) {
            return false;
        }
        if (!restored) {
            return inspect(id, output, failure, stop);
        }
        {
            const std::lock_guard lock(impl->mutex);
            if (!version_repository.matches(*version, failure, stop)) {
                return false;
            }
            impl->catalog_version = *version;
            impl->catalog_selection = *restored;
        }
        output = std::move(*restored);
        return true;
    }
    bool Library::inspect(std::string_view id,
        source::Registration &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const source::LibraryProgressSink &progress) const {
        source::LibrarySnapshot state;
        if (!snapshot(state, operation_failure, stop)) {
            return false;
        }
        return inspect_registration(std::move(state), id, operation_output, operation_failure, stop, progress, false);
    }
    bool Library::inspect_registration(source::LibrarySnapshot state,
        std::string_view id,
        source::Registration &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const source::LibraryProgressSink &progress,
        bool select_installation) const {
        source::InstallationFolder root;
        if (!folder(state, id, root, operation_failure, true)) {
            return false;
        }
        if (!root.discovered) {
            const auto discovered = update(root.id, stop, progress);
            if (discovered.failure) {
                operation_failure = *discovered.failure;
                return false;
            }
            if (!snapshot(state, operation_failure, stop) || !folder(state, id, root, operation_failure)) {
                return false;
            }
        }
        source::Registration result;
        if (!registration_from(state, id, resources.formats(), result, operation_failure)) {
            return false;
        }
        if (select_installation && result.id != root.id) {
            if (!registration_from(state, root.id, resources.formats(), result, operation_failure)) {
                return false;
            }
        }
        bool verified = false;
        if (result.installation.members.empty()) {
            if (!resources.verify(result.installation, root.root, operation_failure, stop)) {
                return false;
            }

            verified = true;
        } else {
            for (const auto &member : result.installation.members) {
                diagnostics::Failure checked_failure;
                const bool checked = this->resources.verify(member, root.root, checked_failure, stop);
                if (checked) {
                    verified = true;
                    continue;
                }
                result.diagnostics.push_back({member.input, checked_failure.code, checked_failure.message});
                if (checked_failure.kind == diagnostics::FailureKind::cancelled) {
                    operation_failure = checked_failure;
                    return false;
                }
            }
        }
        if (!verified) {
            if (!result.diagnostics.empty()) {
                const auto &first = result.diagnostics.front();
                operation_failure = {first.code, first.message};
            } else {
                operation_failure = {
                    "source_changed", "No registered format remains available; rescan the resource root"};
            }
            return false;
        }
        if (progress) {
            progress({"probe", 1, 1});
        }
        {
            const std::lock_guard lock(impl->mutex);
            if (impl->generation != state.generation) {
                operation_failure = {"library_changed", "Registration state changed during verification"};
                return false;
            }
            if (!version_repository.matches({numeric_id(root.id), root.root}, operation_failure, stop)) {
                return false;
            }
        }
        operation_output = std::move(result);
        return true;
    }
    source::RegistrationChange Library::add(
        const std::filesystem::path &path, std::stop_token stop, const source::LibraryProgressSink &progress) const {
        source::RegistrationChange report;
        diagnostics::Failure mutation_failure;
        source::Registration mutation_value;
        const auto apply = [&]() -> bool {
            std::filesystem::file_status status;
            if (!io::query_status(path, status, mutation_failure)) {
                return false;
            }
            source::FolderDiscovery discovery;
            if (std::filesystem::is_regular_file(status)) {
                source::SourceContext context;
                if (!probe(path, context, mutation_failure, stop, progress)) {
                    return false;
                }
                if (!resources.scan(context.dependency_root, discovery, mutation_failure, stop, progress)) {
                    return false;
                }
            } else {
                source::FolderDiscovery scanned;
                if (!this->resources.scan(path, scanned, mutation_failure, stop, progress)) {
                    return false;
                }
                discovery = std::move(scanned);
            }
            if (discovery.sources.empty()) {
                mutation_failure = diagnostics::Failure{"unsupported_source", "No supported resource header was found"};
                return false;
            }
            std::vector<database::Version> existing;
            if (!version_repository.list(existing, mutation_failure, stop)) {
                return false;
            }
            for (const auto &version : existing) {
                if (_wcsicmp(version.root.c_str(), discovery.root.c_str()) == 0) {
                    mutation_failure = diagnostics::Failure{
                        "already_registered", "Resource root is already registered; rescan it instead"};
                    return false;
                }
            }
            database::Version version;
            if (!version_repository.add(discovery.root, version, mutation_failure, stop)) {
                return false;
            }
            report.changed = report.committed = true;
            std::shared_ptr<const PublishedDiscovery> published;
            if (!prepare_discovery(version, std::move(discovery), published, mutation_failure)) {
                return false;
            }
            {
                const std::lock_guard lock(impl->mutex);
                if (!version_repository.matches(version, mutation_failure)) {
                    return false;
                }
                impl->known_roots[version.id] = version.root;
                impl->discoveries[version.id] = std::move(published);
                ++impl->generation;
            }
            return registration(version_id(version.id), mutation_value, mutation_failure, {});
        };
        if (!apply()) {
            report.failure = std::move(mutation_failure);
        } else {
            report.game = std::move(mutation_value);
        }
        return report;
    }
    source::RegistrationChange Library::select(
        std::string_view id, std::stop_token stop, const source::LibraryProgressSink &progress) const {
        source::RegistrationChange report;
        diagnostics::Failure mutation_failure;
        const auto apply = [&]() -> bool {
            source::LibrarySnapshot state;
            if (!snapshot(state, mutation_failure, stop)) {
                return false;
            }
            source::InstallationFolder root;
            if (!folder(state, id, root, mutation_failure, true)) {
                return false;
            }
            // 选择始终激活安装聚合；成员 ID 仅用于定位目标安装。
            source::Registration result;
            if (!inspect_registration(std::move(state), id, result, mutation_failure, stop, progress, true)) {
                return false;
            }
            const auto selected_id = result.folder_id;
            bool changed;
            {
                const std::lock_guard lock(impl->mutex);
                if (!version_repository.matches(
                        {numeric_id(selected_id), result.installation.dependency_root}, mutation_failure, stop)) {
                    return false;
                }
                changed = impl->selected != selected_id;
                impl->selected = selected_id;
                impl->indexed_selection.reset();
                if (changed) {
                    ++impl->generation;
                }
            }
            report.changed = report.committed = changed;
            report.game = std::move(result);
            return true;
        };
        if (!apply()) {
            report.failure = std::move(mutation_failure);
        }
        return report;
    }
    source::RegistrationChange Library::select_indexed(std::string_view id, std::stop_token stop) const {
        source::RegistrationChange report;
        diagnostics::Failure failure;
        const auto apply = [&]() -> bool {
            source::LibrarySnapshot state;
            source::InstallationFolder root;
            if (!snapshot(state, failure, stop) || !folder(state, id, root, failure)) {
                return false;
            }
            if (root.discovered) {
                return true;
            }
            const database::Version expected{numeric_id(root.id), root.root};
            std::optional<source::Registration> restored;
            if (!restore_indexed(version_repository, resources, expected, restored, failure, stop)) {
                return false;
            }
            if (!restored) {
                return true;
            }
            auto selection = std::move(*restored);
            {
                const std::lock_guard lock(impl->mutex);
                if (impl->generation != state.generation) {
                    failure = {"library_changed", "Registration state changed during catalog restoration"};
                    return false;
                }
                if (!version_repository.matches(expected, failure, stop)) {
                    return false;
                }
                report.changed = report.committed = impl->selected != root.id;
                impl->selected = root.id;
                impl->indexed_selection = selection;
                ++impl->generation;
            }
            report.game = std::move(selection);
            return true;
        };
        if (!apply()) {
            report.failure = std::move(failure);
        }
        return report;
    }
    source::RegistrationChange Library::update(
        std::string_view id, std::stop_token stop, const source::LibraryProgressSink &progress) const {
        source::RegistrationChange report;
        diagnostics::Failure mutation_failure;
        const auto apply = [&]() -> bool {
            source::LibrarySnapshot state;
            if (!snapshot(state, mutation_failure, stop)) {
                return false;
            }
            source::InstallationFolder root;
            if (!folder(state, id, root, mutation_failure)) {
                return false;
            }
            source::FolderDiscovery discovery;
            if (!this->resources.scan(root.root, discovery, mutation_failure, stop, progress)) {
                return false;
            }
            if (discovery.sources.empty()) {
                mutation_failure =
                    diagnostics::Failure{"unsupported_source", "No supported resources were rediscovered"};
                return false;
            }
            const database::Version expected{numeric_id(root.id), root.root};
            std::shared_ptr<const PublishedDiscovery> published;
            const database::Version prepared{expected.id, discovery.root};
            if (!prepare_discovery(prepared, std::move(discovery), published, mutation_failure)) {
                return false;
            }
            {
                const std::lock_guard lock(impl->mutex);
                if (impl->generation != state.generation) {
                    mutation_failure = {"library_changed", "Registration state changed during discovery"};
                    return false;
                }
                if (!version_repository.matches(expected, mutation_failure, stop)) {
                    return false;
                }
                impl->discoveries[expected.id] = std::move(published);
                if (impl->selected == root.id) {
                    impl->indexed_selection.reset();
                }
                ++impl->generation;
            }
            report.changed = report.committed = true;
            report.retired_roots.push_back(root.root);
            source::Registration result;
            if (!registration(root.id, result, mutation_failure, {})) {
                return false;
            }
            report.game = std::move(result);
            return true;
        };
        if (!apply()) {
            report.failure = std::move(mutation_failure);
        }
        return report;
    }
    source::RegistrationChange Library::relocate(std::string_view id,
        const std::filesystem::path &path,
        std::stop_token stop,
        const source::LibraryProgressSink &progress) const {
        source::RegistrationChange report;
        diagnostics::Failure mutation_failure;
        const auto apply = [&]() -> bool {
            source::LibrarySnapshot state;
            if (!snapshot(state, mutation_failure, stop)) {
                return false;
            }
            source::InstallationFolder root;
            if (!folder(state, id, root, mutation_failure)) {
                return false;
            }
            source::FolderDiscovery discovery;
            if (!this->resources.scan(path, discovery, mutation_failure, stop, progress)) {
                return false;
            }
            if (discovery.sources.empty()) {
                mutation_failure =
                    diagnostics::Failure{"unsupported_source", "New root has no supported resource headers"};
                return false;
            }
            const database::Version expected{numeric_id(root.id), root.root};
            std::shared_ptr<const PublishedDiscovery> published;
            const database::Version prepared{expected.id, discovery.root};
            if (!prepare_discovery(prepared, std::move(discovery), published, mutation_failure)) {
                return false;
            }
            {
                const std::lock_guard lock(impl->mutex);
                if (impl->generation != state.generation) {
                    mutation_failure = {"library_changed", "Registration state changed during discovery"};
                    return false;
                }
                if (!version_repository.relocate(expected, published->folder.root, mutation_failure, stop)) {
                    return false;
                }
                report.changed = report.committed = true;
                impl->known_roots[expected.id] = published->folder.root;
                impl->discoveries[expected.id] = std::move(published);
                if (impl->selected == root.id) {
                    impl->indexed_selection.reset();
                }
                ++impl->generation;
            }
            report.retired_roots.push_back(root.root);
            source::Registration result;
            if (!registration(root.id, result, mutation_failure, {})) {
                return false;
            }
            report.game = std::move(result);
            return true;
        };
        if (!apply()) {
            report.failure = std::move(mutation_failure);
        }
        return report;
    }
    source::RegistrationChange Library::rename(std::string_view id, std::string name, std::stop_token stop) const {
        source::RegistrationChange report;
        diagnostics::Failure mutation_failure;
        const auto apply = [&]() -> bool {
            if (name.empty()) {
                mutation_failure = diagnostics::Failure{"invalid_name", "Display name cannot be empty"};
                return false;
            }
            source::LibrarySnapshot state;
            if (!snapshot(state, mutation_failure, stop)) {
                return false;
            }
            source::InstallationFolder root;
            if (!folder(state, id, root, mutation_failure)) {
                return false;
            }
            const std::lock_guard lock(impl->mutex);
            if (!version_repository.matches({numeric_id(root.id), root.root}, mutation_failure, stop)) {
                return false;
            }
            impl->labels[root.id] = std::move(name);
            ++impl->generation;
            report.changed = report.committed = true;
            return true;
        };
        if (!apply()) {
            report.failure = std::move(mutation_failure);
        }
        return report;
    }
    source::RegistrationChange Library::remove(std::string_view id, std::stop_token stop) const {
        source::RegistrationChange report;
        diagnostics::Failure mutation_failure;
        const auto apply = [&]() -> bool {
            source::LibrarySnapshot state;
            if (!snapshot(state, mutation_failure, stop)) {
                return false;
            }
            source::InstallationFolder root;
            if (!folder(state, id, root, mutation_failure)) {
                return false;
            }
            const database::Version expected{numeric_id(root.id), root.root};
            {
                const std::lock_guard lock(impl->mutex);
                if (!version_repository.remove(expected, mutation_failure, stop)) {
                    return false;
                }
                report.changed = report.committed = true;
                impl->discoveries.erase(expected.id);
                impl->known_roots.erase(expected.id);
                impl->labels.erase(root.id);
                if (impl->selected == root.id) {
                    impl->selected.reset();
                    impl->indexed_selection.reset();
                }
                ++impl->generation;
            }
            report.retired_roots.push_back(root.root);
            return true;
        };
        if (!apply()) {
            report.failure = std::move(mutation_failure);
        }
        return report;
    }
    source::LibraryUpdates Library::discover_missing(
        std::stop_token stop, const source::LibraryProgressSink &progress) const {
        source::LibraryUpdates result;
        source::LibrarySnapshot state;
        diagnostics::Failure failure;
        if (!snapshot(state, failure, stop)) {
            result.failure = std::move(failure);
            return result;
        }
        for (const auto &root : state.folders) {
            if (root.discovered) {
                continue;
            }
            if (stop.stop_requested()) {
                result.cancelled = true;
                break;
            }
            auto change = update(root.id, stop, progress);
            source::LibraryUpdate entry;
            entry.id = root.id;
            if (change.failure) {
                entry.error_code = change.failure->code;
                entry.error_message = change.failure->message;
                result.cancelled = change.failure->kind == diagnostics::FailureKind::cancelled;
            }
            entry.change = std::move(change);
            result.entries.push_back(std::move(entry));
            if (result.cancelled) {
                break;
            }
        }
        return result;
    }
    source::LibraryUpdates Library::update_all(
        const std::optional<std::string> &id, std::stop_token stop, const source::LibraryProgressSink &progress) const {
        source::LibraryUpdates result;
        source::LibrarySnapshot state;
        diagnostics::Failure failure;
        if (!snapshot(state, failure, stop)) {
            result.failure = std::move(failure);
            return result;
        }
        std::vector<std::string> ids;
        if (id) {
            ids.push_back(*id);
        } else {
            for (const auto &folder : state.folders) {
                ids.push_back(folder.id);
            }
        }
        for (const auto &item : ids) {
            if (stop.stop_requested()) {
                result.cancelled = true;
                break;
            }
            auto changed = update(item, stop, progress);
            source::LibraryUpdate entry;
            entry.id = item;
            if (changed.failure) {
                entry.error_code = changed.failure->code;
                entry.error_message = changed.failure->message;
                const bool cancelled = changed.failure->kind == diagnostics::FailureKind::cancelled;
                if (changed.committed) {
                    entry.change = std::move(changed);
                }
                if (cancelled) {
                    if (entry.change) {
                        result.entries.push_back(std::move(entry));
                    }
                    result.cancelled = true;
                    break;
                }
            } else {
                entry.change = std::move(changed);
            }
            result.entries.push_back(std::move(entry));
        }
        return result;
    }
} // namespace qcodex::sources
