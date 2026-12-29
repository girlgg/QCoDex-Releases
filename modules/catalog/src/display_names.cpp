#include "catalog_state.hpp"
#include <qcodex/names/service.hpp>
#include <algorithm>
#include <chrono>
#include <charconv>
#include <set>
#include <tuple>
#include <qcodex/measurement/scope.hpp>

namespace qcodex::catalog {
    bool Service::display_names_available(const source::SourceContext &context,
        std::string_view domain,
        bool &operation_output,
        diagnostics::Failure &operation_failure) const {
        asset::SourceAdapterDescription description_input_value;
        if (!source_service.descriptor(context, description_input_value, operation_failure)) {
            return false;
        }
        auto description = std::move(description_input_value);
        operation_output = std::move(
            std::ranges::find(description.display_name_domains, domain) != description.display_name_domains.end());
        return true;
    }
    bool Service::pending_display_name_sources(const source::SourceContext &context,
        std::span<const std::string> types,
        std::span<const std::string> browser_types,
        std::set<std::string> &missing_roots,
        const SourceSelection &selection,
        std::vector<std::filesystem::path> &output,
        diagnostics::Failure &failure,
        std::stop_token stop) const {
        QCODEX_MEASURE_SCOPE(Catalog::CheckDisplayNameCoverage);
        output.clear();
        missing_roots.clear();
        if (selection.scope == SourceScope::none ||
            (selection.scope == SourceScope::selected && selection.paths.empty())) {
            return true;
        }
        database::ReadSession view;
        database::Version version;
        std::vector<database::DisplayNameCoverage> coverage;
        if (!database.read(view, failure, stop) || !detail::version(view, context, version, failure) ||
            !view.display_name_coverage(version.id, types, coverage, failure)) {
            return false;
        }
        std::set<std::filesystem::path> selected, pending;
        for (const auto &path : selection.paths) {
            selected.insert(io::path_key(path));
        }
        std::map<const source::SourceContext *, asset::SourceAdapterDescription> descriptions;
        std::uint64_t verified = 0;
        for (const auto &group : coverage) {
            std::filesystem::path relative;
            if (!io::decode_path(group.relative_path, relative, failure)) {
                return false;
            }
            const auto path = io::path_key(version.root / relative);
            if (selection.scope == SourceScope::selected && !selected.contains(path)) {
                continue;
            }
            if (!group.missing_roots.empty() && std::ranges::contains(browser_types, group.type_id)) {
                pending.insert(path);
                missing_roots.insert(group.missing_roots.begin(), group.missing_roots.end());
            }
            const source::FormatIdentity identity{group.provider, group.family, group.format_version};
            const source::SourceContext *member;
            if (!source_service.context(context, path, member, failure, group.source_reader, stop, &identity)) {
                return false;
            }
            auto description = descriptions.find(member);
            if (description == descriptions.end()) {
                asset::SourceAdapterDescription value;
                if (!source_service.descriptor(*member, value, failure)) {
                    return false;
                }
                description = descriptions.emplace(member, std::move(value)).first;
            }
            const auto domain = this->domain(context, group.type_id);
            if (!domain ||
                std::ranges::find(description->second.display_name_domains, domain->id) ==
                    description->second.display_name_domains.end()) {
                continue;
            }
            const auto reader = description->second.display_name_reader_revision;
            if (!reader.empty() &&
                (!detail::persist_display_names(context) ||
                    !detail::current_display_reader(group.name_reader, reader))) {
                pending.insert(path);
            } else {
                verified += group.assets;
            }
        }
        QCODEX_MEASURE_COUNT(Catalog::VerifiedDisplayNameTargets, verified);
        output.assign(pending.begin(), pending.end());
        QCODEX_MEASURE_COUNT(Catalog::PendingNameSources, output.size());
        return true;
    }
    bool Service::pending_display_names(const source::SourceContext &context,
        std::span<const asset::DisplayNameTarget> targets,
        std::vector<asset::DisplayNameTarget> &operation_output,
        DisplayNameRefresh &reused,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        bool retry_failed,
        database::DefinitionInputs *checked_inputs) const {
        QCODEX_MEASURE_SCOPE(Catalog::PendingDisplayNames);
        std::vector<asset::DisplayNameTarget> result;
        DisplayNameRefresh cached;
        database::ReadSession view;
        database::Version version;
        database::Id dictionary = 0;
        names::Snapshot snapshot;
        if (!database.read(view, operation_failure, stop) ||
            !detail::version(view, context, version, operation_failure) ||
            !names.selected_source_id(view, dictionary, operation_failure) ||
            !view.lookup(dictionary, {"asset", {}}, snapshot, operation_failure)) {
            return false;
        }
        std::vector<asset::DisplayNameTarget> unique_targets;
        std::map<std::string, asset::AssetRef> seen;
        for (const auto &target : targets) {
            const auto [old, inserted] = seen.emplace(target.asset.asset_id, target.asset);
            if (inserted) {
                unique_targets.push_back(target);
            } else if (old->second != target.asset) {
                operation_failure = {"source_changed", "Display name request contains conflicting asset identities"};
                return false;
            }
        }
        targets = unique_targets;
        std::map<const source::SourceContext *, asset::SourceAdapterDescription> descriptions;
        for (std::size_t begin = 0; begin < targets.size(); begin += 512) {
            if (stop.stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto batch = targets.subspan(begin, std::min(std::size_t{512}, targets.size() - begin));
            std::vector<std::vector<std::uint8_t>> identities;
            for (const auto &target : batch) {
                std::vector<std::uint8_t> identity;
                if (!detail::unhex(target.asset.asset_id, identity, operation_failure)) {
                    return false;
                }
                identities.push_back(std::move(identity));
            }
            std::vector<database::DisplayNameState> states;
            if (!view.display_name_states(version.id, identities, states, operation_failure)) {
                return false;
            }
            std::map<std::string, std::pair<const database::DisplayNameState *, asset::AssetRef>> current;
            for (const auto &stored : states) {
                catalog::CatalogEntry entry;
                if (!detail::entry(stored.asset, source_service, context, entry, operation_failure)) {
                    return false;
                }
                const auto key = entry.ref.asset_id;
                current.emplace(key, std::pair{&stored, std::move(entry.ref)});
            }
            for (const auto &target : batch) {
                const auto found = current.find(target.asset.asset_id);
                if (found == current.end()) {
                    operation_failure = {"asset_not_found", "Asset occurrence is absent or changed"};
                    return false;
                }
                if (found->second.second != target.asset) {
                    operation_failure = {"source_changed", "Display name target changed"};
                    return false;
                }
                const source::SourceContext *member;
                if (!source_service.context(context, target.asset, member, operation_failure, stop)) {
                    return false;
                }
                auto description = descriptions.find(member);
                if (description == descriptions.end()) {
                    asset::SourceAdapterDescription value;
                    if (!source_service.descriptor(*member, value, operation_failure)) {
                        return false;
                    }
                    description = descriptions.emplace(member, std::move(value)).first;
                }
                const auto reader = description->second.display_name_reader_revision;
                const std::lock_guard lock(state->mutex);
                const auto memory = state->display_names->find(target.asset.asset_id);
                if (memory != state->display_names->end() && memory->second.entry.asset == target.asset &&
                    memory->second.reader_revision == reader &&
                    memory->second.inputs.catalog_revision == version.catalog_revision &&
                    memory->second.inputs.dictionary == dictionary &&
                    memory->second.inputs.dictionary_generation == snapshot.identity.generation) {
                    if (memory->second.entry.read_error) {
                        if (retry_failed) {
                            result.push_back(target);
                        } else {
                            ++cached.failed;
                            if (cached.error.empty()) {
                                cached.error = memory->second.entry.read_error->message;
                            }
                        }
                    } else {
                        ++cached.reused;
                        const bool untranslated =
                            !memory->second.entry.names.chinese && !memory->second.entry.names.english;
                        cached.unavailable += untranslated;
                    }
                } else if (detail::persist_display_names(context) &&
                    detail::current_display_reader(found->second.first->reader_revision, reader)) {
                    const bool untranslated =
                        std::ranges::none_of(found->second.first->asset.names, [](const auto &name) {
                        return name.language == "zh-CN" || name.language == "en-US";
                    });
                    ++cached.reused;
                    cached.unavailable += untranslated;
                } else {
                    result.push_back(target);
                }
            }
        }
        operation_output = std::move(result);
        reused = std::move(cached);
        if (checked_inputs) {
            *checked_inputs = {version.id, dictionary, version.catalog_revision, snapshot.identity.generation};
        }
        return true;
    }
    bool Service::publish_display_names(const source::SourceContext &context,
        const asset::SourceDisplayNames &names,
        bool &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const CatalogProgressSink &progress,
        const database::DefinitionInputs *read_inputs) const {
        QCODEX_MEASURE_SCOPE(Catalog::PublishDisplayNames);
        if (progress) {
            progress({"display_names_verify", {}, 0, names.entries.size()});
        }
        database::ReadSession view;
        if (!database.read(view, operation_failure, stop)) {
            return false;
        }
        database::Version version;
        if (!detail::version(view, context, version, operation_failure)) {
            return false;
        }
        catalog::ReadSession references;
        database::DefinitionInputs inputs;
        std::string revision;
        if (!read_session(context, references, operation_failure, stop) ||
            !references.definition_revision(revision, inputs, operation_failure)) {
            return false;
        }
        if (inputs.catalog_revision != version.catalog_revision) {
            operation_failure = {"source_changed", "Display name directory changed during verification"};
            return false;
        }
        if (read_inputs &&
            (read_inputs->version != inputs.version || read_inputs->catalog_revision != inputs.catalog_revision)) {
            operation_failure = {"source_changed", "Display name directory changed after reading"};
            return false;
        }
        if (read_inputs &&
            (read_inputs->dictionary != inputs.dictionary ||
                read_inputs->dictionary_generation != inputs.dictionary_generation)) {
            operation_failure = {"name_source_changed", "Display name dictionary changed after reading"};
            return false;
        }
        std::set<const asset::ISourceLease *> verified_leases;
        std::map<std::filesystem::path, asset::SourceCandidate> observed_sources;
        for (const auto &source : names.sources) {
            QCODEX_MEASURE_SCOPE(Catalog::VerifyDisplayNameLease);
            if (!source.lease) {
                operation_failure = diagnostics::Failure{"invalid_name_evidence", "Display name input has no lease"};
                return false;
            }
            if (verified_leases.insert(source.lease.get()).second && !source.lease->verify(operation_failure)) {
                return false;
            }

            const auto path = io::path_key(source.path);
            auto observed = observed_sources.find(path);
            if (observed == observed_sources.end()) {
                asset::SourceCandidate value;
                if (!source_service.observe(context, source.path, value, operation_failure, stop)) {
                    return false;
                }
                observed = observed_sources.emplace(path, std::move(value)).first;
            }
            if (source.observation_key && source.observation_key != observed->second.observation_key) {
                operation_failure = diagnostics::Failure{"source_changed", "Display name input changed"};
                return false;
            }
        }
        for (const auto &membership : names.membership) {
            std::filesystem::file_status status;
            if (!io::query_status(membership.path, status, operation_failure)) {
                return false;
            }
            if (std::filesystem::exists(status) != membership.exists) {
                operation_failure = diagnostics::Failure{"source_changed", "Display name input membership changed"};
                return false;
            }
        }
        using LookupKey =
            std::tuple<std::filesystem::path, std::vector<std::string>, std::string, std::string, std::uint16_t>;
        std::map<LookupKey, std::vector<asset::AssetRef>> lookups;
        std::map<std::string, std::vector<database::NameLookupInput>> lookup_inputs;
        std::map<std::filesystem::path, std::set<std::string>> language_consumers;
        for (const auto &lookup : names.lookups) {
            QCODEX_MEASURE_SCOPE(Catalog::VerifyDisplayNameLookup);
            auto types = lookup.type_ids;
            std::ranges::sort(types);
            types.erase(std::unique(types.begin(), types.end()), types.end());
            auto [saved, inserted] = lookups.try_emplace(
                LookupKey{io::path_key(lookup.directory), types, lookup.domain, lookup.key, lookup.bit_width});
            auto &matches = saved->second;
            const auto order = [](const auto &a, const auto &b) {
                return a.asset_id < b.asset_id;
            };
            if (inserted) {
                catalog::CatalogQuery query;
                query.references_only = true;
                query.source_directory = lookup.directory;
                query.type_ids = std::move(types);
                query.name_key = catalog::NameKeyFilter{lookup.domain, lookup.key, lookup.bit_width};
                query.limit = 1000;
                do {
                    catalog::CatalogPage page;
                    if (!references.query(page, operation_failure, query)) {
                        return false;
                    }
                    for (auto &value : page.entries) {
                        matches.push_back(std::move(value.ref));
                    }
                    query.cursor = page.next_cursor;
                } while (query.cursor);
                std::ranges::sort(matches, order);
                QCODEX_MEASURE_COUNT(Catalog::DisplayNameLookupQueries, 1);
            }
            if (!lookup.owner_asset_id.empty()) {
                std::uint64_t key = 0;
                std::string_view digits = lookup.key;
                if (digits.starts_with("0x")) {
                    digits.remove_prefix(2);
                }
                const auto parsed = std::from_chars(digits.data(), digits.data() + digits.size(), key, 16);
                if (parsed.ec != std::errc{} || parsed.ptr != digits.data() + digits.size() || key > INT64_MAX) {
                    operation_failure = {"invalid_name_evidence", "Invalid localization lookup key"};
                    return false;
                }
                for (const auto &candidate : matches) {
                    language_consumers[io::path_key(candidate.source_path)].insert(lookup.owner_asset_id);
                }
                for (const auto &type : lookup.type_ids) {
                    lookup_inputs[lookup.owner_asset_id].push_back({type, lookup.domain, key});
                }
            }
            auto expected = lookup.matches;
            std::ranges::sort(expected, order);
            if (matches != expected) {
                operation_failure = {"source_changed", "Display name lookup inputs changed"};
                return false;
            }
        }
        references = {};
        std::vector<database::NameUpdate> updates;
        auto common_inputs = std::make_shared<std::vector<database::NameInput>>();
        std::set<std::string> input_paths;
        const auto relative_input = [&](const std::filesystem::path &path, std::string &relative) {
            const auto local = detail::relative(path, version.root);
            if (local.empty() || *local.begin() == L".." || !io::encode_path(local, relative, operation_failure)) {
                if (operation_failure.code.empty()) {
                    operation_failure = {
                        "invalid_name_evidence", "Display name input is outside its registered installation"};
                }
                return false;
            }
            return true;
        };
        const auto add_input = [&](const std::filesystem::path &path) {
            std::string relative;
            if (!relative_input(path, relative)) {
                return false;
            }
            if (input_paths.insert(relative).second) {
                common_inputs->push_back({version.id, std::move(relative)});
            }
            return true;
        };
        // 同一来源批次可含多个独立语言键。只让查询过该候选的目标依赖它的实际文件和补丁。
        std::map<std::string, std::set<std::string>> target_inputs;
        for (const auto &[path, consumers] : language_consumers) {
            std::string relative;
            if (!relative_input(path, relative)) {
                return false;
            }
            for (const auto &consumer : consumers) {
                target_inputs[consumer].insert(relative);
            }
        }
        for (const auto &source : names.sources) {
            const auto consumers = language_consumers.find(io::path_key(source.path));
            for (const auto &component : source.components) {
                if (consumers != language_consumers.end()) {
                    std::string relative;
                    if (!relative_input(component.path, relative)) {
                        return false;
                    }
                    for (const auto &consumer : consumers->second) {
                        target_inputs[consumer].insert(relative);
                    }
                    continue;
                }
                if (!add_input(component.path)) {
                    return false;
                }
            }
        }
        for (const auto &membership : names.membership) {
            if (!add_input(membership.path)) {
                return false;
            }
        }
        std::map<std::string, std::string> readers;
        std::map<const source::SourceContext *, asset::SourceAdapterDescription> descriptions;
        std::map<std::string, database::Asset> assets;
        for (std::size_t begin = 0; begin < names.entries.size(); begin += 512) {
            std::vector<std::vector<std::uint8_t>> identities;
            for (std::size_t at = begin; at < std::min(begin + 512, names.entries.size()); ++at) {
                std::vector<std::uint8_t> identity;
                if (!detail::unhex(names.entries[at].asset.asset_id, identity, operation_failure)) {
                    return false;
                }
                identities.push_back(std::move(identity));
            }
            std::vector<database::DisplayNameState> states;
            if (!view.display_name_states(version.id, identities, states, operation_failure)) {
                return false;
            }
            for (auto &stored : states) {
                const auto key = detail::hex(std::span(stored.asset.locator).first(32));
                assets.emplace(key, std::move(stored.asset));
            }
        }
        for (const auto &entry : names.entries) {
            const auto found = assets.find(entry.asset.asset_id);
            if (found == assets.end()) {
                operation_failure = {"asset_not_found", "Asset occurrence is absent or changed"};
                return false;
            }
            const auto &stored = found->second;
            catalog::CatalogEntry current;
            if (!detail::entry(stored, source_service, context, current, operation_failure)) {
                return false;
            }
            if (current.ref != entry.asset) {
                operation_failure = diagnostics::Failure{"source_changed", "Display name occurrence changed"};
                return false;
            }
            const source::SourceContext *entry_member;
            if (!source_service.context(context, entry.asset, entry_member, operation_failure, stop)) {
                return false;
            }
            auto description = descriptions.find(entry_member);
            if (description == descriptions.end()) {
                asset::SourceAdapterDescription value;
                if (!source_service.descriptor(*entry_member, value, operation_failure)) {
                    return false;
                }
                description = descriptions.emplace(entry_member, std::move(value)).first;
            }
            const auto &entry_description = description->second;
            const auto reader_revision = entry_description.display_name_reader_revision;
            readers.emplace(entry.asset.asset_id, reader_revision);
            database::NameUpdate update{stored.id, stored.locator};
            const bool publish_internal = (!entry.read_error || entry.internal_name_verified) &&
                (!entry.read_error || entry.read_error->code != "source_changed") && !entry.names.internal_name.empty();
            if (detail::persist_display_names(context) && publish_internal) {
                update.replace_languages = {"x-qcodex-internal"};
                update.names.push_back({"x-qcodex-internal", entry.names.internal_name, "direct", ""});
            }
            if (detail::persist_display_names(context)) {
                update.replace_languages.insert(update.replace_languages.end(), {"zh-CN", "en-US", "und"});
                if (entry.names.chinese) {
                    update.names.push_back({"zh-CN", entry.names.chinese->text, "direct", ""});
                }
                if (entry.names.english) {
                    update.names.push_back({"en-US", entry.names.english->text, "direct", ""});
                }
                for (const auto &text : entry.names.unbound) {
                    update.names.push_back({"und", text.text, "direct", ""});
                }
            }
            if (detail::persist_display_names(context)) {
                update.display_details.emplace();
                const auto add_text = [&](std::string language, const asset::DisplayNameText &text) {
                    std::string relative;
                    if (!relative_input(text.source, relative)) {
                        return false;
                    }
                    update.display_details->push_back({std::move(language),
                        text.text,
                        text.key,
                        std::move(relative),
                        text.input_sha256,
                        text.ordinal,
                        {},
                        {}});
                    return true;
                };
                if (entry.names.chinese && !add_text("zh-CN", *entry.names.chinese)) {
                    return false;
                }
                if (entry.names.english && !add_text("en-US", *entry.names.english)) {
                    return false;
                }
                for (const auto &text : entry.names.unbound) {
                    if (!add_text("und", text)) {
                        return false;
                    }
                }
                const auto add_error = [&](std::string language, const std::optional<asset::DataDiagnostic> &error) {
                    if (error) {
                        update.display_details->push_back({std::move(language),
                            {},
                            {},
                            {},
                            {},
                            0,
                            error->code,
                            localization::render(error->message, "en")});
                    }
                };
                add_error("zh-CN", entry.names.chinese_error);
                add_error("en-US", entry.names.english_error);
            }
            if (detail::persist_display_names(context) && !entry.read_error) {
                update.reader_revision = reader_revision;
                if (const auto keys = lookup_inputs.find(entry.asset.asset_id); keys != lookup_inputs.end()) {
                    update.lookups = std::move(keys->second);
                }
                update.shared_inputs = common_inputs;
                if (const auto own = target_inputs.find(entry.asset.asset_id); own != target_inputs.end()) {
                    for (const auto &path : own->second) {
                        update.inputs.push_back({version.id, path});
                    }
                }
                std::string relative;
                if (!relative_input(entry.asset.source_path, relative)) {
                    return false;
                }
                if (!input_paths.contains(relative)) {
                    update.inputs.push_back({version.id, std::move(relative)});
                }
            }
            updates.push_back(std::move(update));
        }
        verified_leases.clear();
        QCODEX_MEASURE_COUNT(Catalog::VerifiedNameLookupSignatures, lookups.size());
        for (const auto &source : names.sources) {
            if (verified_leases.insert(source.lease.get()).second && !source.lease->verify(operation_failure)) {
                return false;
            }
        }
        view = {};
        if (progress) {
            progress({"display_names_publish", {}, 0, names.entries.size()});
        }
        std::unique_lock names_guard(state->names_view_mutex);
        bool changed;
        const auto publish = [&] {
            return database.assets().publish_names(
                updates, changed, operation_failure, stop, {}, 0, {}, nullptr, &inputs);
        };
        if (!this->names.publish_with_source(inputs.dictionary, publish, operation_failure, stop)) {
            return false;
        }
        {
            const std::lock_guard lock(state->mutex);
            bool memory_changed = false, values_changed = false;
            for (const auto &entry : names.entries) {
                if (!entry.read_error || entry.reusable_failure) {
                    const auto &key = entry.asset.asset_id;
                    const auto old = state->display_names->find(key);
                    const auto reader =
                        readers.contains(entry.asset.asset_id) ? readers.at(entry.asset.asset_id) : std::string{};
                    if (old != state->display_names->end() && old->second.entry == entry &&
                        old->second.inputs.catalog_revision == inputs.catalog_revision &&
                        old->second.inputs.dictionary == inputs.dictionary &&
                        old->second.inputs.dictionary_generation == inputs.dictionary_generation &&
                        old->second.reader_revision == reader) {
                        continue;
                    }
                    values_changed |= old == state->display_names->end() || old->second.entry != entry;
                    if (!memory_changed && state->display_names.use_count() != 1) {
                        QCODEX_MEASURE_COUNT(Catalog::DisplayNameCacheCopies, 1);
                        QCODEX_MEASURE_COUNT(Catalog::DisplayNameCacheCopiedEntries, state->display_names->size());
                        state->display_names = std::make_shared<CatalogState::DisplayNames>(*state->display_names);
                    }
                    memory_changed = true;
                    state->display_names->insert_or_assign(key, CatalogState::CachedDisplayName{entry, inputs, reader});
                }
            }
            if (values_changed) {
                ++state->display_revision;
            }
            changed |= values_changed;
        }
        names_guard.unlock();
        if (changed) {
            std::set<std::pair<std::filesystem::path, std::string>> committed;
            for (const auto &entry : names.entries) {
                if (!entry.read_error || entry.reusable_failure || entry.internal_name_verified) {
                    committed.emplace(entry.asset.source_path, entry.asset.source_revision);
                }
            }
            for (const auto &[path, revision] : committed) {
                names_commit.Broadcast({path, revision, 1});
            }
        }
        operation_output = changed;
        return true;
    }
    bool Service::refresh_display_names(const source::SourceContext &context,
        std::span<const asset::DisplayNameTarget> targets,
        DisplayNameRefresh &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        bool reuse,
        const CatalogProgressSink &progress,
        bool retry_failed,
        asset::ISourceDisplayNamesReader *reader) const {
        const auto started = std::chrono::steady_clock::now();
        while (!stop.stop_requested()) {
            diagnostics::Failure attempt_failure;
            if (refresh_display_names_once(
                    context, targets, output, attempt_failure, stop, reuse, progress, retry_failed, reader)) {
                output.total_ms =
                    std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
                return true;
            }
            if (attempt_failure.code != "name_source_changed") {
                failure = std::move(attempt_failure);
                return false;
            }
        }
        failure = diagnostics::cancellation_failure();
        return false;
    }
    bool Service::refresh_display_names_once(const source::SourceContext &context,
        std::span<const asset::DisplayNameTarget> targets,
        DisplayNameRefresh &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        bool reuse,
        const catalog::CatalogProgressSink &progress,
        bool retry_failed,
        asset::ISourceDisplayNamesReader *reader) const {
        QCODEX_MEASURE_SCOPE(Catalog::RefreshDisplayNames);
        const auto started = std::chrono::steady_clock::now();
        DisplayNameRefresh result;
        std::vector<asset::DisplayNameTarget> unique_targets;
        std::map<std::string, asset::AssetRef> expected;
        for (const auto &target : targets) {
            const auto [existing, inserted] = expected.emplace(target.asset.asset_id, target.asset);
            if (inserted) {
                unique_targets.push_back(target);
            } else if (existing->second != target.asset) {
                operation_failure = {"source_changed", "Display name request contains conflicting asset identities"};
                return false;
            }
        }
        targets = unique_targets;
        std::vector<asset::DisplayNameTarget> pending;
        database::DefinitionInputs checked_inputs;
        if (reuse) {
            if (!pending_display_names(
                    context, targets, pending, result, operation_failure, stop, retry_failed, &checked_inputs)) {
                return false;
            }
        } else {
            pending.assign(targets.begin(), targets.end());
        }
        result.check_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
        if (pending.empty()) {
            result.total_ms = result.check_ms;
            if (progress) {
                progress({"display_names_complete", {}, result.reused + result.failed, targets.size()});
            }
            operation_output = std::move(result);
            return true;
        }
        catalog::ReadSession references;
        database::DefinitionInputs read_inputs;
        std::string read_revision;
        if (!read_session(context, references, operation_failure, stop) ||
            !references.definition_revision(read_revision, read_inputs, operation_failure)) {
            return false;
        }
        if (reuse &&
            (checked_inputs.version != read_inputs.version ||
                checked_inputs.catalog_revision != read_inputs.catalog_revision)) {
            operation_failure = {"source_changed", "Display name directory changed before reading"};
            return false;
        }
        if (reuse &&
            (checked_inputs.dictionary != read_inputs.dictionary ||
                checked_inputs.dictionary_generation != read_inputs.dictionary_generation)) {
            operation_failure = {"name_source_changed", "Display name dictionary changed before reading"};
            return false;
        }
        if (progress) {
            progress({"display_names_read", {}, result.reused + result.failed, targets.size()});
        }
        expected.clear();
        for (const auto &target : pending) {
            expected.emplace(target.asset.asset_id, target.asset);
        }
        asset::SourceDisplayNames names_input_value;
        const auto read_started = std::chrono::steady_clock::now();
        const auto read_progress = [progress, completed = result.reused + result.failed, total = targets.size()](
                                       const asset::DisplayNameProgress &value) {
            if (progress) {
                std::string source;
                diagnostics::Failure failure;
                io::encode_path(value.source, source, failure);
                // 提供方只读取未命中的目标，复用和已判定失败的目标已计入 completed。
                const auto read = std::min<std::uint64_t>(value.completed, total - completed);
                progress({value.phase, source, completed + read, total});
            }
        };
        bool read;
        if (reader) {
            reader->set_progress(read_progress);
            read = reader->read(pending, names_input_value, operation_failure, stop, &references);
            reader->set_progress({});
        } else {
            read = source_service.display_names(
                context, pending, names_input_value, operation_failure, stop, &references, read_progress);
        }
        if (!read) {
            return false;
        }
        result.read_ms =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - read_started).count();
        auto names = std::move(names_input_value);
        std::set<std::string> returned;
        for (const auto &entry : names.entries) {
            const auto at = expected.find(entry.asset.asset_id);
            if (at == expected.end() || at->second != entry.asset || !returned.insert(entry.asset.asset_id).second) {
                operation_failure = {
                    "invalid_name_evidence", "Display name result does not match its unique pending targets"};
                return false;
            }
        }
        if (returned.size() != pending.size()) {
            operation_failure = {"invalid_name_evidence", "Display name result is missing requested targets"};
            return false;
        }
        references = {};
        const auto publish_started = std::chrono::steady_clock::now();
        bool changed;
        const auto publication_progress = [&](const CatalogProgress &value) {
            if (progress) {
                progress({value.phase, value.current, result.reused + result.failed, targets.size()});
            }
        };
        if (!publish_display_names(
                context, names, changed, operation_failure, stop, publication_progress, &read_inputs)) {
            return false;
        }

        result.publish_ms =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - publish_started).count();
        result.changed = changed;
        for (const auto &entry : names.entries) {
            if (entry.read_error) {
                ++result.failed;
                if (result.error.empty()) {
                    result.error = entry.read_error->message;
                }
            } else {
                ++result.read;
                result.unavailable += !entry.names.chinese && !entry.names.english;
            }
        }
        result.total_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
        if (progress) {
            progress({"display_names_complete", {}, result.read + result.reused + result.failed, targets.size()});
        }
        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::catalog
