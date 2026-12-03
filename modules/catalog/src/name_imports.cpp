#include "catalog_state.hpp"
#include <qcodex/io/read_only_file.hpp>
#include <algorithm>

namespace qcodex::catalog {
    bool Service::resolve_name_targets(const source::SourceContext &context,
        std::string_view domain,
        std::span<const std::string> hashes,
        bool,
        std::vector<names::ResolvedTarget> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        catalog::ReadSession view;
        if (!read_session(context, view, operation_failure, stop)) {
            return false;
        }
        std::vector<names::ResolvedTarget> result;
        for (const auto &hash : hashes) {
            catalog::CatalogQuery query;
            query.limit = 1000;
            query.name_key = catalog::NameKeyFilter{std::string(domain), hash, 63};
            do {
                catalog::CatalogPage page;
                if (!view.query(page, operation_failure, query)) {
                    return false;
                }
                for (const auto &entry : page.entries) {
                    if (!entry.normalized_name_key || !entry.normalized_name_key->solvable) {
                        continue;
                    }
                    if (!verify_indexed_source(context, entry.ref, operation_failure, stop)) {
                        return false;
                    }

                    asset::SourceCandidate observed_input_value;
                    if (!source_service.observe(
                            context, entry.ref.source_path, observed_input_value, operation_failure, stop)) {
                        return false;
                    }
                    auto observed = std::move(observed_input_value);
                    if (entry.ref.source_observation && entry.ref.source_observation != observed.observation_key) {
                        operation_failure =
                            diagnostics::Failure{"source_changed", "Name import target changed; refresh its catalog"};
                        return false;
                    }
                    names::ResolvedTarget target;
                    target.domain = std::string(domain);
                    target.key = entry.normalized_name_key->key;
                    target.asset_id = entry.ref.asset_id;
                    target.source_id = entry.ref.source_id;
                    target.source_revision = entry.ref.source_revision;
                    target.input_sha256 = entry.name_input_sha256.value_or(entry.ref.source_revision);
                    target.fallback = entry.ref.native_key.value_or(entry.name);
                    target.version = entry.ref.source_generation;
                    target.ordinal = entry.ref.ordinal;
                    target.object_key = entry.ref.object_key;
                    target.evidence = entry.name_evidence;
                    result.push_back(std::move(target));
                }
                query.cursor = page.next_cursor;
            } while (query.cursor);
        }
        operation_output = std::move(result);
        return true;
    }
    bool Service::apply_name_import(const source::SourceContext &context,
        std::span<const names::ImportApplication> applications,
        const names::FinalizeImport &finalize,
        names::ResultsImportReport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        database::ReadSession view;
        if (!database.read(view, operation_failure, stop)) {
            return false;
        }
        database::Version version;
        if (!detail::version(view, context, version, operation_failure)) {
            return false;
        }
        std::vector<database::File> files;
        if (!view.files(version.id, files, operation_failure)) {
            return false;
        }
        std::vector<names::AppliedEntry> outcomes;
        std::map<database::Id, database::NameUpdate> updates;
        std::vector<io::ReadOnlyFile> leases;
        for (const auto &app : applications) {
            std::vector<std::uint8_t> identity;
            if (!detail::unhex(app.target.asset_id, identity, operation_failure)) {
                return false;
            }
            database::Asset stored;
            if (!view.asset(identity, stored, operation_failure)) {
                return false;
            }
            catalog::CatalogEntry entry;
            if (!detail::entry(stored, source_service, context, entry, operation_failure)) {
                return false;
            }
            if (!verify_indexed_source(context, entry.ref, operation_failure, stop)) {
                return false;
            }

            if (entry.ref.source_generation != app.target.version || entry.ref.ordinal != app.target.ordinal ||
                entry.ref.source_id != app.target.source_id ||
                entry.ref.source_revision != app.target.source_revision ||
                entry.name_input_sha256.value_or(entry.ref.source_revision) != app.target.input_sha256 ||
                entry.ref.object_key != app.target.object_key || app.evidence.input_sha256 != app.target.input_sha256 ||
                app.evidence.name.empty() || app.evidence.rule.empty() || app.evidence.logical_key != app.target.key) {
                operation_failure =
                    diagnostics::Failure{"source_changed", "Name import no longer identifies its prepared target"};
                return false;
            }
            asset::SourceCandidate observed_input_value;
            if (!source_service.observe(
                    context, entry.ref.source_path, observed_input_value, operation_failure, stop)) {
                return false;
            }
            auto observed = std::move(observed_input_value);
            if (entry.ref.source_observation && entry.ref.source_observation != observed.observation_key) {
                operation_failure = diagnostics::Failure{"source_changed", "Name import input changed"};
                return false;
            }
            io::ReadOnlyFile lease;
            if (!io::ReadOnlyFile::open(entry.ref.source_path, lease, operation_failure)) {
                return false;
            }
            leases.push_back(std::move(lease));
            auto &update = updates[stored.id];
            update.asset = stored.id;
            update.expected_locator = stored.locator;
            const auto duplicate = std::ranges::any_of(stored.names, [&](const auto &name) {
                return name.language.empty() && name.name == app.evidence.name;
            });
            std::set<std::string> names;
            for (const auto &name : stored.names) {
                if (name.language.empty()) {
                    names.insert(name.name);
                }
            }
            for (const auto &name : update.names) {
                names.insert(name.name);
            }
            names.insert(app.evidence.name);
            outcomes.push_back({app.entry_index, !duplicate, names.size() > 1, {}});
            update.names.push_back({"", app.evidence.name, "imported", ""});
        }
        names::ResultsImportReport report;
        if (!finalize(outcomes, report, operation_failure)) {
            return false;
        }
        if (report.envelope_sha256.empty()) {
            operation_failure = diagnostics::Failure{"invalid_name_import", "Import has no envelope identity"};
            return false;
        }
        std::vector<database::NameUpdate> publication;
        for (auto &[id, update] : updates) {
            for (auto &name : update.names) {
                name.import_key = report.envelope_sha256;
            }
            publication.push_back(std::move(update));
        }
        for (const auto &lease : leases) {
            if (!lease.verify(operation_failure)) {
                return false;
            }
        }
        bool repository_operation;
        if (!database.assets().publish_names(
                publication, repository_operation, operation_failure, stop, files, version.id)) {
            return false;
        }

        operation_output = std::move(report);
        return true;
    }
    bool Service::applied_name_imports(const source::SourceContext &context,
        names::AppliedImportView &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        names::AppliedImportView result;
        database::ReadSession view;
        if (!database.read(view, operation_failure, stop)) {
            return false;
        }
        database::Version version;
        if (!detail::version(view, context, version, operation_failure)) {
            return false;
        }
        std::string catalog;
        if (!detail::catalog_id(version, catalog, operation_failure)) {
            return false;
        }
        result.catalog_id = std::move(catalog);
        database::AssetQuery query;
        query.version = version.id;
        query.limit = 10000;
        for (;;) {
            database::AssetPage page;
            if (!view.query(query, page, operation_failure)) {
                return false;
            }
            for (const auto &stored : page.assets) {
                if (std::ranges::none_of(stored.names, [](const auto &n) {
                    return n.origin == "imported";
                })) {
                    continue;
                }
                catalog::CatalogEntry entry;
                if (!detail::entry(stored, source_service, context, entry, operation_failure)) {
                    return false;
                }
                diagnostics::Failure current_failure;
                bool current = verify_indexed_source(context, entry.ref, current_failure, stop);
                asset::SourceCandidate observed_value;
                if (diagnostics::Failure observed_failure;
                    !source_service.observe(context, entry.ref.source_path, observed_value, observed_failure, stop)) {
                    if (observed_failure.kind == diagnostics::FailureKind::cancelled) {
                        operation_failure = observed_failure;
                        return false;
                    }
                    current = false;
                } else if (entry.ref.source_observation &&
                    entry.ref.source_observation != observed_value.observation_key) {
                    current = false;
                }
                for (const auto &name : stored.names) {
                    if (name.origin == "imported") {
                        result.entries.push_back({name.import_key,
                            entry.ref.asset_id,
                            entry.normalized_name_key ? entry.normalized_name_key->domain : "",
                            entry.normalized_name_key ? entry.normalized_name_key->key
                                                      : entry.ref.native_key.value_or(""),
                            name.name,
                            entry.name_input_sha256.value_or(entry.ref.source_revision),
                            entry.ref.identity,
                            current});
                    }
                }
            }
            query.offset += page.assets.size();
            if (query.offset >= page.matched) {
                break;
            }
        }
        operation_output = std::move(result);
        return true;
    }
    bool Service::clear_name_imports(const source::SourceContext &context,
        std::string_view key,
        names::ClearImports &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        if (!key.empty()) {
            std::vector<std::uint8_t> bytes;
            if (!detail::unhex(key, bytes, operation_failure)) {
                return false;
            }
        }
        database::ReadSession view;
        if (!database.read(view, operation_failure, stop)) {
            return false;
        }
        database::Version version;
        if (!detail::version(view, context, version, operation_failure)) {
            return false;
        }
        std::string catalog;
        if (!detail::catalog_id(version, catalog, operation_failure)) {
            return false;
        }
        names::AppliedImportView existing_input_value;
        if (!applied_name_imports(context, existing_input_value, operation_failure, stop)) {
            return false;
        }
        auto existing = std::move(existing_input_value);
        std::set<std::string> groups;
        for (const auto &entry : existing.entries) {
            if (key.empty() || entry.import_key == key) {
                groups.insert(entry.import_key);
            }
        }
        const auto envelopes = groups.size();
        std::uint64_t removed;
        if (!database.assets().clear_import(version.id, key, removed, operation_failure, stop)) {
            return false;
        }
        operation_output = std::move(names::ClearImports{catalog, envelopes, removed, removed});
        return true;
    }
} // namespace qcodex::catalog
