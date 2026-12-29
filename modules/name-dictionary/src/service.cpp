#include <qcodex/measurement/scope.hpp>
#include <qcodex/names/service.hpp>
#include <mutex>
#include <qcodex/database/database.hpp>
#include <qcodex/io/atomic_file.hpp>
#include <qcodex/io/fields.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include "input.hpp"
#include "files.hpp"
#include "remote.hpp"
#include <algorithm>
#include <charconv>
#include <map>

namespace qcodex::names {
    namespace {
        std::string repository_name(std::string_view raw) {
            std::string value(raw);
            for (const auto prefix :
                {std::string_view("https://github.com/"), std::string_view("http://github.com/")}) {
                if (value.starts_with(prefix)) {
                    value.erase(0, prefix.size());
                    break;
                }
            }
            while (value.ends_with('/')) {
                value.pop_back();
            }
            if (value.ends_with(".git")) {
                value.resize(value.size() - 4);
            }
            return value;
        }
        bool source_id(
            std::string_view text, std::uint64_t &operation_output, diagnostics::Failure &operation_failure) {
            std::uint64_t id = 0;
            const auto parsed = std::from_chars(text.data(), text.data() + text.size(), id);
            if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size() || !id) {
                operation_failure = diagnostics::Failure{"invalid_name_source", "Invalid dictionary source id"};
                return false;
            }
            operation_output = id;
            return true;
        }
    } // namespace
    DictionaryService::DictionaryService(
        database::Database &database, std::filesystem::path root, std::vector<DictionaryFile> files)
        : database(database), root(std::move(root)), files(std::move(files)) {}
    bool DictionaryService::initialize(diagnostics::Failure &failure) {
        QCODEX_MEASURE_SCOPE(Names::InitializeRepository);
        std::vector<database::DictionarySource> items_value;
        if (!database.dictionary().sources(items_value, failure)) {
            return false;
        }
        if (!items_value.empty()) {
            const auto ready = std::ranges::find_if(items_value, [](const auto &item) {
                return !item.content_revision.empty();
            });
            selected_source = ready == items_value.end() ? items_value.front().id : ready->id;
        }
        return database.dictionary().prepare_variants(files, failure);
    }
    bool DictionaryService::selected_source_id(
        database::ReadSession &view, std::uint64_t &id, diagnostics::Failure &failure) const {
        Sources sources;
        return selected(view, id, sources, failure);
    }
    bool DictionaryService::publish_with_source(std::uint64_t expected,
        const std::function<bool()> &publish,
        diagnostics::Failure &failure,
        std::stop_token stop) const {
        const std::shared_lock lock(selection_mutex);
        {
            database::ReadSession view;
            std::uint64_t id;
            if (!database.read(view, failure, stop) || !selected_source_id(view, id, failure)) {
                return false;
            }
            if (expected != id) {
                failure = {"name_source_changed", "Display name dictionary selection changed before publication"};
                return false;
            }
        }
        return publish();
    }
    bool DictionaryService::selected(
        database::ReadSession &view, std::uint64_t &id, Sources &result, diagnostics::Failure &failure) const {
        std::vector<database::DictionarySource> items;
        if (!view.dictionary_sources(items, failure)) {
            return false;
        }
        id = selected_source.load();
        if (std::ranges::find(items, id, &database::DictionarySource::id) == items.end()) {
            id = items.empty() ? 0 : items.front().id;
        }
        result = {};
        for (const auto &item : items) {
            result.items.push_back({std::to_string(item.id), item.source});
        }
        if (id) {
            result.active = std::to_string(id);
        }
        return true;
    }
    bool DictionaryService::selected(
        database::DictionarySource &output, diagnostics::Failure &failure, std::stop_token stop) const {
        database::ReadSession view;
        if (!database.read(view, failure, stop)) {
            return false;
        }
        Sources sources;
        std::uint64_t id;
        if (!selected(view, id, sources, failure)) {
            return false;
        }
        std::vector<database::DictionarySource> items;
        if (!view.dictionary_sources(items, failure)) {
            return false;
        }
        output = *std::ranges::find(items, id, &database::DictionarySource::id);
        return true;
    }
    bool DictionaryService::sources(Sources &output, diagnostics::Failure &failure, std::stop_token stop) const {
        database::ReadSession view;
        if (!database.read(view, failure, stop)) {
            return false;
        }
        std::uint64_t id;
        return selected(view, id, output, failure);
    }
    SourceChange DictionaryService::select_source(std::string_view text, std::stop_token stop) const {
        SourceChange settlement;
        Sources changed_sources;
        diagnostics::Failure change_failure;
        const auto apply = [&]() -> bool {
            std::uint64_t id;
            if (!source_id(text, id, change_failure)) {
                return false;
            }
            {
                const std::unique_lock lock(selection_mutex);
                std::vector<database::DictionarySource> items;
                if (!database.dictionary().sources(items, change_failure, stop)) {
                    return false;
                }
                if (std::ranges::none_of(items, [&](const auto &item) {
                    return item.id == id;
                })) {
                    change_failure = diagnostics::Failure{"name_source_not_found", "Dictionary source was removed"};
                    return false;
                }
                selected_source = id;
            }
            settlement.committed = true;
            changes.Broadcast();
            return sources(changed_sources, change_failure, {});
        };
        if (!apply()) {
            settlement.failure = std::move(change_failure);
        } else {
            settlement.sources = std::move(changed_sources);
        }
        return settlement;
    }
    SourceChange DictionaryService::add_source(
        std::string_view repository, std::string_view branch, std::stop_token stop, const ProgressSink &) const {
        SourceChange settlement;
        Sources changed_sources;
        diagnostics::Failure change_failure;
        const auto apply = [&]() -> bool {
            Source source{repository_name(repository), std::string(branch)};
            if (source.branch.empty()) {
                Source resolved;
                if (!detail::resolve_source(std::move(source), resolved, change_failure, stop)) {
                    return false;
                }
                source = std::move(resolved);
            }
            if (!detail::validate_source(source, change_failure)) {
                return false;
            }

            {
                const std::unique_lock lock(selection_mutex);
                database::DictionarySource added;
                if (!database.dictionary().add_source(source, added, change_failure, stop)) {
                    return false;
                }
                selected_source = added.id;
            }
            settlement.committed = true;
            changes.Broadcast();
            return sources(changed_sources, change_failure, {});
        };
        if (!apply()) {
            settlement.failure = std::move(change_failure);
        } else {
            settlement.sources = std::move(changed_sources);
        }
        return settlement;
    }
    SourceChange DictionaryService::update_source(
        std::string_view text, std::string_view repository, std::string_view branch, std::stop_token stop) const {
        SourceChange settlement;
        Sources changed_sources;
        diagnostics::Failure change_failure;
        const auto apply = [&]() -> bool {
            std::uint64_t id;
            if (!source_id(text, id, change_failure)) {
                return false;
            }
            Source source{repository_name(repository), std::string(branch)};
            if (!detail::validate_source(source, change_failure)) {
                return false;
            }

            if (!database.dictionary().update_source(id, source, change_failure, stop)) {
                return false;
            }

            settlement.committed = true;
            changes.Broadcast();
            return sources(changed_sources, change_failure, {});
        };
        if (!apply()) {
            settlement.failure = std::move(change_failure);
        } else {
            settlement.sources = std::move(changed_sources);
        }
        return settlement;
    }
    SourceChange DictionaryService::remove_source(std::string_view text, std::stop_token stop) const {
        SourceChange settlement;
        Sources changed_sources;
        diagnostics::Failure change_failure;
        const auto apply = [&]() -> bool {
            std::uint64_t id;
            if (!source_id(text, id, change_failure)) {
                return false;
            }
            {
                const std::unique_lock lock(selection_mutex);
                if (!database.dictionary().remove_source(id, change_failure, stop)) {
                    return false;
                }
                if (selected_source == id) {
                    selected_source = 0;
                }
            }

            settlement.committed = true;
            changes.Broadcast();
            return sources(changed_sources, change_failure, {});
        };
        if (!apply()) {
            settlement.failure = std::move(change_failure);
        } else {
            settlement.sources = std::move(changed_sources);
        }
        return settlement;
    }
    bool DictionaryService::status(Status &output, diagnostics::Failure &failure, std::stop_token stop) const {
        database::ReadSession view;
        Sources sources;
        std::uint64_t id;
        if (!database.read(view, failure, stop) || !selected(view, id, sources, failure)) {
            return false;
        }
        return view.dictionary_status(id, output, failure);
    }
    bool DictionaryService::page(
        const Query &query, Page &output, diagnostics::Failure &failure, std::stop_token stop) const {
        Browse result;
        if (!browse(query, result, failure, stop)) {
            return false;
        }
        output = std::move(result.page);
        return true;
    }
    bool DictionaryService::browse(const Query &query,
        Browse &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const Status *known_status) const {
        database::ReadSession view;
        Browse result;
        std::uint64_t id;
        if (!database.read(view, failure, stop) || !selected(view, id, result.sources, failure)) {
            return false;
        }
        if (id && known_status && known_status->identity.source_id == id) {
            std::vector<database::DictionarySource> sources;
            if (!view.dictionary_sources(sources, failure)) {
                return false;
            }
            const auto source = std::ranges::find(sources, id, &database::DictionarySource::id);
            if (source != sources.end() && source->source == known_status->identity.source &&
                source->generation == known_status->identity.generation &&
                source->content_revision == known_status->commit) {
                result.status = *known_status;
            }
        }
        if ((!result.status.identity.source_id && !view.dictionary_status(id, result.status, failure)) ||
            !view.dictionary_page(id, query, result.page, failure)) {
            return false;
        }
        output = std::move(result);
        return true;
    }
    bool DictionaryService::snapshot(std::span<const Key> keys,
        Snapshot &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        std::vector<LookupKey> requests;
        requests.reserve(keys.size());
        for (auto key : keys) {
            requests.push_back({"asset", key});
        }
        return lookup(requests, operation_output, operation_failure, stop);
    }
    bool DictionaryService::lookup(std::span<const LookupKey> keys,
        Snapshot &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        database::ReadSession view;
        if (!database.read(view, operation_failure, stop)) {
            return false;
        }
        std::uint64_t active;
        Sources sources;
        if (!selected(view, active, sources, operation_failure)) {
            return false;
        }
        Snapshot result;
        result.names.resize(keys.size());
        std::map<std::string, std::vector<std::size_t>> groups;
        for (std::size_t n = 0; n < keys.size(); ++n) {
            groups[keys[n].domain].push_back(n);
        }
        if (groups.empty()) {
            groups["asset"] = {};
        }
        for (const auto &[domain, indices] : groups) {
            database::DictionaryLookup request;
            request.domain = domain;
            for (auto index : indices) {
                request.keys.push_back(keys[index].key);
            }
            names::Snapshot snapshot;
            if (!view.lookup(active, request, snapshot, operation_failure)) {
                return false;
            }
            static_cast<SnapshotState &>(result) = static_cast<const SnapshotState &>(snapshot);
            for (std::size_t n = 0; n < indices.size(); ++n) {
                result.names[indices[n]] = std::move(snapshot.names[n]);
            }
        }
        operation_output = std::move(result);
        return true;
    }
    bool DictionaryService::candidates(Key key,
        std::vector<std::string> &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        std::string_view domain) const {
        CandidateView result;
        if (!inspect(key, result, failure, stop, domain)) {
            return false;
        }
        output = std::move(result.candidates);
        return true;
    }
    bool DictionaryService::inspect(Key key,
        CandidateView &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        std::string_view domain) const {
        database::ReadSession view;
        Sources sources;
        std::uint64_t id;
        if (!database.read(view, failure, stop) || !selected(view, id, sources, failure)) {
            return false;
        }
        CandidateView result;
        Snapshot snapshot;
        if (!view.dictionary_candidates(id, domain, key, result.candidates, failure) ||
            !view.lookup(id, {std::string(domain), {key}}, snapshot, failure)) {
            return false;
        }
        result.identity = snapshot.identity;
        if (!snapshot.names.empty()) {
            result.selection = std::move(snapshot.names.front());
        }
        output = std::move(result);
        return true;
    }
    bool DictionaryService::choose(Key key,
        const std::optional<std::string> &name,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        std::string_view domain) const {
        database::DictionarySource source;
        {
            database::ReadSession view;
            if (!database.read(view, operation_failure, stop) ||
                !selected_source_id(view, source.id, operation_failure)) {
                return false;
            }
        }
        if (!database.dictionary().select_name(source.id, domain, key, name, operation_failure, stop)) {
            return false;
        }
        changes.Broadcast();
        return true;
    }
    ChoiceUpdate DictionaryService::choose_and_refresh(Key key,
        const std::optional<std::string> &name,
        const Identity &expected,
        std::stop_token stop,
        std::string_view domain) const {
        ChoiceUpdate result;
        diagnostics::Failure failure;
        database::DictionarySource source;
        {
            database::ReadSession current;
            if (!database.read(current, failure, stop) || !selected_source_id(current, source.id, failure)) {
                result.failure = std::move(failure);
                return result;
            }
        }
        if (source.id != expected.source_id) {
            result.failure = diagnostics::Failure{"name_source_changed", "Selected dictionary source changed"};
            return result;
        }
        if (!database.dictionary().select_name(source.id, domain, key, name, failure, stop, &expected)) {
            result.failure = std::move(failure);
            return result;
        }
        result.committed = true;
        changes.Broadcast();
        database::ReadSession view;
        Snapshot snapshot;
        Status status;
        if (!database.read(view, failure) || !view.lookup(source.id, {std::string(domain), {key}}, snapshot, failure) ||
            !view.dictionary_status(source.id, status, failure)) {
            result.failure = std::move(failure);
            return result;
        }
        if (!snapshot.names.empty()) {
            result.selection = std::move(snapshot.names.front());
        }
        result.status = std::move(status);
        return result;
    }
    Addition DictionaryService::add_candidates(
        const Identity &expected, std::span<const Candidate> candidates, std::stop_token stop) const {
        Addition report;
        diagnostics::Failure failure;
        std::vector<Candidate> checked;
        for (const auto &item : candidates) {
            if (stop.stop_requested()) {
                report.failure = diagnostics::Failure{"cancelled", "Name addition cancelled"};
                return report;
            }
            const auto rule = std::ranges::find(files, item.domain, &DictionaryFile::domain);
            bool valid = false;
            if (!detail::valid_name(item.name, valid, failure)) {
                report.failure = failure;
                return report;
            }
            if (!valid || item.name.empty() || item.name.find('\0') != std::string::npos ||
                item.asset_id.size() != 64 || (item.domain != "asset" && item.domain != "native:24:asset") ||
                rule == files.end() || !rule->hash_name || item.key > INT64_MAX ||
                rule->hash_name(item.name) != item.key) {
                ++report.rejected;
                continue;
            }
            checked.push_back(item);
        }
        if (checked.empty()) {
            return report;
        }
        if (!publish_with_source(expected.source_id, [&] {
            return database.dictionary().add_candidates(expected, checked, report, failure, stop);
        }, failure, stop)) {
            report.failure = failure;
            return report;
        }
        if (report.added) {
            changes.Broadcast();
        }
        return report;
    }
    ImportReport DictionaryService::import_directory(const std::filesystem::path &directory,
        std::string_view revision,
        std::stop_token stop,
        const ProgressSink &progress) const {
        ImportReport settlement;
        diagnostics::Failure prepare_failure;
        const auto prepare = [&]() -> bool {
            if (!detail::is_sha(revision)) {
                prepare_failure =
                    diagnostics::Failure{"invalid_name_commit", "Offline import requires a 40 digit commit"};
                return false;
            }
            database::DictionarySource source;
            if (!selected(source, prepare_failure, stop)) {
                return false;
            }
            std::filesystem::path root;
            if (!detail::canonical(directory, root, prepare_failure)) {
                return false;
            }
            if (progress) {
                progress({"fingerprint", {}, 0, 0});
            }
            std::vector<Input> inputs;
            std::vector<std::string> unknown;
            std::map<std::string, std::filesystem::path> local_paths;
            std::error_code error;
            std::filesystem::directory_iterator at(root, error), end;
            if (error) {
                prepare_failure = diagnostics::Failure{"name_dictionary_io", io::error_message(error)};
                return false;
            }
            for (; at != end; at.increment(error)) {
                if (error) {
                    prepare_failure = diagnostics::Failure{"name_dictionary_io", io::error_message(error)};
                    return false;
                }
                if ((stop).stop_requested()) {
                    prepare_failure = diagnostics::cancellation_failure();
                    return false;
                }

                if (!at->is_regular_file(error)) {
                    continue;
                }
                const auto extension = at->path().extension();
                const bool cdb = io::filename_equals(extension, L".cdb");
                if (!cdb && !io::filename_equals(extension, L".csv")) {
                    continue;
                }
                auto lookup_filename = at->path().filename();
                if (cdb) {
                    lookup_filename.replace_extension(L".csv");
                }
                std::string filename;
                if (!io::encode_path(lookup_filename, filename, prepare_failure)) {
                    return false;
                }
                const auto path = "csv/" + filename;
                const auto spec = std::ranges::find(files, path, &DictionaryFile::path);
                if (spec == files.end()) {
                    unknown.push_back(cdb ? path.substr(0, path.size() - 3) + "cdb" : path);
                    continue;
                }
                if (cdb) {
                    local_paths.try_emplace(path, at->path());
                } else {
                    local_paths.insert_or_assign(path, at->path());
                }
            }
            if (error) {
                prepare_failure = diagnostics::Failure{"name_dictionary_io", io::error_message(error)};
                return false;
            }
            for (const auto &[path, local_path] : local_paths) {
                if (stop.stop_requested()) {
                    prepare_failure = diagnostics::cancellation_failure();
                    return false;
                }
                io::ReadOnlyFile file;
                if (!io::ReadOnlyFile::open(local_path, file, prepare_failure)) {
                    return false;
                }
                const bool cdb = io::filename_equals(local_path.extension(), L".cdb");
                if (file.opened_observation().size > 256ull * 1024 * 1024) {
                    prepare_failure = diagnostics::Failure{"name_dictionary_limit", "Dictionary file exceeds 256 MiB"};
                    return false;
                }
                std::string canonical;
                if (!io::encode_path(io::path_key(file.path()), canonical, prepare_failure)) {
                    return false;
                }
                io::FieldWriter observed;
                observed.text(cdb ? "local-cdb/1" : "local-csv/1");
                observed.text(canonical);
                observed.text(*file.opened_observation().revision_key());
                const auto file_revision = observed.token();
                auto local_file = std::make_shared<const io::ReadOnlyFile>(std::move(file));
                for (const auto &configured : files) {
                    if (configured.path == path) {
                        inputs.push_back({configured, local_file->path(), file_revision, local_file, cdb});
                    }
                }
            }
            if (inputs.empty()) {
                prepare_failure =
                    diagnostics::Failure{"name_dictionary_failed", "No configured CSV or CDB in this directory"};
                return false;
            }
            settlement = merge(source, std::move(inputs), std::string(revision), std::move(unknown), stop, progress);
            return true;
        };
        if (!prepare()) {
            settlement.failure = std::move(prepare_failure);
        }
        return settlement;
    }
    ImportReport DictionaryService::merge(database::DictionarySource source,
        std::vector<Input> inputs,
        std::string revision,
        std::vector<std::string> unknown,
        std::stop_token stop,
        const ProgressSink &progress,
        const PrepareInputs &prepare_inputs,
        const SyncTarget *review) const {
        ImportReport report;
        diagnostics::Failure failure;
        const auto apply = [&]() -> bool {
            std::vector<database::DictionaryInput> manifests;
            // 同一缓存文件可能承载多个 Git 树路径；解析按实际文件复用，变化清单仍按输入路径保留。
            std::map<std::string, std::vector<const Input *>> declarations;
            for (const auto &input : inputs) {
                declarations[input.spec.path].push_back(&input);
            }
            for (const auto &[input_path, bindings] : declarations) {
                std::vector<std::pair<std::string, std::string>> rules;
                for (const auto *binding : bindings) {
                    if (!binding->spec.hash_name || binding->spec.domain.empty() || binding->spec.revision.empty()) {
                        failure = {
                            "invalid_name_rule", "Dictionary file has no provider hash rule, revision or key domain"};
                        return false;
                    }
                    rules.emplace_back(binding->spec.domain, binding->spec.revision);
                }
                std::ranges::sort(rules);
                rules.erase(std::unique(rules.begin(), rules.end()), rules.end());
                io::FieldWriter rule_identity;
                for (const auto &[domain, rule_revision] : rules) {
                    rule_identity.text(domain);
                    rule_identity.text(rule_revision);
                }
                manifests.push_back({input_path, bindings.front()->blob, rule_identity.token()});
            }
            if (progress) {
                progress({"compare_manifest", {}, 0, 0});
            }
            const auto repository = database.dictionary();
            std::vector<database::DictionaryInput> committed_inputs;
            if (!repository.compare_import(
                    source, manifests, revision, committed_inputs, report, failure, stop, progress)) {
                return false;
            }
            if (!report.changed_files) {
                return true;
            }
            // 输入清单只决定本轮需要读取的文件，永远不决定词条的寿命。
            std::erase_if(inputs, [&](const Input &input) {
                const auto manifest = std::ranges::find(manifests, input.spec.path, &database::DictionaryInput::path);
                return manifest != manifests.end() &&
                    std::ranges::find(committed_inputs, *manifest) != committed_inputs.end();
            });
            if (prepare_inputs && !prepare_inputs(inputs, failure)) {
                return false;
            }
            std::map<std::pair<std::filesystem::path, std::string>, std::vector<const Input *>> groups;
            for (const auto &input : inputs) {
                groups[{input.path, input.archive_entry ? input.archive_entry->name : std::string{}}].push_back(&input);
            }
            if (progress) {
                progress({"parse", {}, 0, groups.size()});
            }
            database::DictionaryImport staged;
            if (!repository.prepare_import(staged, failure, stop)) {
                return false;
            }
            const auto cpu = database.memory_budget();
            memory::Lease batch_memory;
            auto batch_budget = cpu->policy().batch;
            if (!cpu->reserve(batch_budget, batch_memory, failure)) {
                batch_budget /= 2;
                if (!cpu->reserve(batch_budget, batch_memory, failure)) {
                    return false;
                }
            }
            std::vector<database::DictionaryEntry> batch;
            batch.reserve(std::max<std::size_t>(1, batch_budget / (sizeof(database::DictionaryEntry) * 4)));
            std::uint64_t batch_bytes = 0;
            const auto batch_size = batch.capacity();
            const auto flush = [&](diagnostics::Failure &failure) {
                if (!staged.append(batch, failure)) {
                    return false;
                }
                batch.clear();
                batch_bytes = 0;
                batch_memory.observe(batch.capacity() * sizeof(database::DictionaryEntry), true);
                return true;
            };
            const auto asset24 = std::ranges::find(files, "native:24:asset", &DictionaryFile::domain);
            std::uint64_t skipped = 0, completed = 0;
            for (const auto &[physical, bindings] : groups) {
                if (progress) {
                    progress({"parse", bindings.front()->spec.path, completed, groups.size()});
                }
                const auto &local_file = bindings.front()->local_file;
                io::ReadOnlyFile remote_file;
                if (!local_file && !io::ReadOnlyFile::open(physical.first, remote_file, failure)) {
                    return false;
                }
                const auto accept_name =
                    [&](std::string_view name, std::uint64_t declared, diagnostics::Failure &failure) {
                    bool valid = false;
                    if (!detail::valid_name(name, valid, failure)) {
                        return false;
                    }
                    if (!valid) {
                        ++skipped;
                        return true;
                    }
                    bool accepted = false;
                    const auto key = declared & 0x7fffffffffffffffULL;
                    for (const auto *binding : bindings) {
                        if (binding->spec.hash_name(name) != key) {
                            continue;
                        }
                        accepted = true;
                        const auto &domain = binding->spec.domain;
                        if (domain == "native:24:asset" && std::ranges::any_of(bindings, [&](const auto *other) {
                            return other->spec.domain == "asset" && other->spec.hash_name(name) == key;
                        })) {
                            continue;
                        }
                        const auto bytes =
                            sizeof(database::DictionaryEntry) + binding->spec.domain.size() + name.size();
                        if (!batch.empty() && batch_bytes + bytes > batch_budget / 2 && !flush(failure)) {
                            return false;
                        }
                        batch_bytes += bytes;
                        const auto exclusive =
                            domain == "asset" && asset24 != files.end() && asset24->hash_name(name) != key;
                        batch.push_back({exclusive ? "asset:25" : domain, key, std::string(name)});
                        batch_memory.observe(batch_bytes + batch.capacity() * sizeof(database::DictionaryEntry), true);
                        if (batch.size() == batch_size && !flush(failure)) {
                            return false;
                        }
                    }
                    if (!accepted) {
                        ++skipped;
                    }
                    return true;
                };
                detail::CsvResult parsed;
                const auto &file = local_file ? *local_file : remote_file;
                if (const auto &entry = bindings.front()->archive_entry; entry) {
                    memory::Lease workspace;
                    std::vector<std::byte> data;
                    if (!cpu->reserve(std::uint64_t{entry->compressed_size} + entry->size, workspace, failure) ||
                        !compression::read_zip_entry(file, *entry, data, failure, stop)) {
                        return false;
                    }
                    workspace.shrink(entry->size);
                    if (!detail::read_cdb(data, cpu, failure, stop, accept_name)) {
                        return false;
                    }
                } else if (bindings.front()->cdb) {
                    if (!detail::read_cdb(file, cpu, failure, stop, accept_name)) {
                        return false;
                    }
                } else if (!detail::read_csv(file,
                               cpu,
                               !local_file,
                               parsed,
                               failure,
                               stop,
                               [&](std::vector<std::string> row, diagnostics::Failure &failure) {
                    if (row.size() != 2) {
                        ++skipped;
                        return true;
                    }
                    std::string_view field = row[0];
                    if (field.starts_with("0x") || field.starts_with("0X")) {
                        field.remove_prefix(2);
                    }
                    std::uint64_t declared;
                    const auto parsed_key = std::from_chars(field.data(), field.data() + field.size(), declared, 16);
                    if (parsed_key.ec != std::errc{} || parsed_key.ptr != field.data() + field.size()) {
                        ++skipped;
                        return true;
                    }
                    return accept_name(row[1], declared, failure);
                })) {
                    return false;
                }
                for (const auto *binding : bindings) {
                    if (!binding->local_file && parsed.blob != binding->blob) {
                        failure = {"name_source_changed", "CSV differs from its Git blob"};
                        return false;
                    }
                }
                ++completed;
            }
            if (!flush(failure)) {
                return false;
            }
            if (progress) {
                progress({"parse", {}, completed, groups.size()});
            }
            for (const auto &[physical, bindings] : groups) {
                const auto &local = bindings.front()->local_file;
                if (local && !local->verify(failure)) {
                    return false;
                }
            }
            if (!repository.replace_source_entries(source,
                    staged,
                    committed_inputs,
                    manifests,
                    revision,
                    report.changed_files,
                    report,
                    failure,
                    stop,
                    progress,
                    !review)) {
                return false;
            }
            if (!report.committed && review && report.discarded_choices) {
                report.review = SyncReview{*review, report.discarded_choices};
                return true;
            }
            if (report.content_changed) {
                changes.Broadcast();
            }
            report.status.skipped_rows = skipped;
            return true;
        };
        if (apply()) {
            report.status.unconfigured_files = std::move(unknown);
        } else {
            report.failure = std::move(failure);
        }
        return report;
    }
} // namespace qcodex::names
