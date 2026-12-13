#include <qcodex/localization/message.hpp>
#include "dependencies.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <format>
#include <chrono>
namespace qcodex::asset_readers::ff24::catalog_detail {
    namespace {
        using Clock = std::chrono::steady_clock;
        double elapsed(Clock::time_point from) {
            return std::chrono::duration<double, std::milli>(Clock::now() - from).count();
        }
    } // namespace
    bool ReferenceCandidates::load_owned(std::span<const std::uint32_t> kinds, diagnostics::Failure &failure) {
        if (kinds.empty()) {
            return true;
        }
        catalog::CatalogQuery query;
        query.source_id = root.source_id;
        query.limit = 500;
        query.references_only = true;
        for (const auto kind : kinds) {
            query.type_ids.push_back(std::format("native:24:{:08x}", kind));
        }
        decltype(matches) loaded;
        do {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            catalog::CatalogPage page;
            if (!catalog.query(page, failure, query)) {
                return false;
            }
            for (auto &entry : page.entries) {
                if (entry.ref.source_id != root.source_id || entry.ref.source_generation != root.source_generation ||
                    entry.ref.source_revision != root.source_revision) {
                    continue;
                }
                Occurrence item;
                if (!occurrence(entry.ref, item, failure)) {
                    return false;
                }
                if (item.key && !(item.key >> 63)) {
                    loaded[{item.kind, item.key, false}].push_back(std::move(entry));
                }
            }
            query.cursor = page.next_cursor;
        } while (query.cursor);
        matches.merge(loaded);
        loaded_owned_kinds.insert(kinds.begin(), kinds.end());
        return true;
    }

    bool ReferenceCandidates::find(std::uint32_t kind,
        std::uint64_t raw_key,
        std::optional<std::size_t> owned_header,
        std::vector<const catalog::CatalogEntry *> &output,
        diagnostics::Failure &failure) {
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        const bool reference_only = (raw_key >> 63) || !owned_header;
        const auto identity = std::tuple{kind, raw_key & 0x7fffffffffffffff, reference_only};
        if (!matches.contains(identity)) {
            if (!reference_only && loaded_owned_kinds.contains(kind)) {
                output.clear();
                return true;
            }
            catalog::CatalogQuery query;
            query.type_ids = {std::format("native:24:{:08x}", kind)};
            query.name_key =
                catalog::NameKeyFilter{"native:24:asset", std::format("{:016x}", std::get<1>(identity)), 63};
            query.limit = 500;
            if (!reference_only) {
                query.source_id = root.source_id;
            }
            std::vector<catalog::CatalogEntry> values;
            do {
                catalog::CatalogPage page;
                if (!catalog.query(page, failure, query)) {
                    return false;
                }
                for (auto &entry : page.entries) {
                    Occurrence candidate;
                    if (!occurrence(entry.ref, candidate, failure)) {
                        return false;
                    }
                    if (candidate.kind != kind || (candidate.key & 0x7fffffffffffffff) != std::get<1>(identity)) {
                        failure = {
                            "invalid_catalog_reference", "FF24 declaration candidate differs from its typed key"};
                        return false;
                    }
                    if (!(candidate.key >> 63)) {
                        values.push_back(std::move(entry));
                    }
                }
                if (values.size() > 100000 || stop.stop_requested()) {
                    failure = stop.stop_requested()
                        ? diagnostics::cancellation_failure()
                        : diagnostics::Failure{"resource_limit", "FF24 declaration has too many reference candidates"};
                    return false;
                }
                query.cursor = page.next_cursor;
            } while (query.cursor);
            matches.emplace(identity, std::move(values));
        }
        std::vector<const catalog::CatalogEntry *> result;
        for (const auto &candidate : matches.at(identity)) {
            if (!reference_only) {
                const auto owner_kind = source.records.kinds.find(*owned_header);
                const auto origin = source.records.header_origins.find(*owned_header);
                Occurrence selected;
                if (!occurrence(candidate.ref, selected, failure)) {
                    return false;
                }
                if (owner_kind == source.records.kinds.end() || owner_kind->second != kind ||
                    origin == source.records.header_origins.end() || !selected.origin ||
                    *selected.origin != origin->second || candidate.ref.source_id != root.source_id ||
                    candidate.ref.source_generation != root.source_generation ||
                    candidate.ref.source_revision != root.source_revision) {
                    continue;
                }
            }
            result.push_back(&candidate);
        }
        output = std::move(result);
        return true;
    }
    bool Dependencies::set_selections(std::span<const asset::AssetRef> selections, diagnostics::Failure &failure) {
        std::map<std::pair<std::uint32_t, std::uint64_t>, asset::AssetRef> frozen;
        for (const auto &ref : selections) {
            if (cancel.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            if (!references) {
                failure = {"dependency_index_pending",
                    localization::message(
                        "message.dependencies.iw_ff24_dependency_requires_a_catalog_reference_snapshot")};
                return false;
            }
            catalog::CatalogEntry current;
            if (!references->asset(ref.asset_id, current, failure)) {
                return false;
            }
            if (current.ref != ref) {
                failure = {"source_changed", "Explicit model dependency differs from its frozen catalog reference"};
                return false;
            }
            Occurrence selected;
            if (!occurrence(ref, selected, failure)) {
                return false;
            }
            if (selected.key >> 63) {
                failure = {"invalid_dependency_selection", "Explicit model dependencies require real definitions"};
                return false;
            }
            const auto identity = std::pair{selected.kind, selected.key};
            const auto [found, inserted] = frozen.try_emplace(identity, ref);
            if (!inserted && found->second != ref) {
                failure = {"conflicting_dependency_selections",
                    std::format("Explicit FF24 kind {} / key {:016x} has more than one complete source selection",
                        selected.kind,
                        selected.key)};
                return false;
            }
        }
        explicit_selections = std::move(frozen);
        return true;
    }
    bool Dependencies::resolve(std::uint32_t kind,
        std::uint64_t raw,
        ResolvedRecord &output,
        diagnostics::Failure &failure) {
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        const auto key = raw & 0x7fffffffffffffff;
        const auto identity = std::pair{kind, key};
        if (const auto selected = explicit_selections.find(identity); selected != explicit_selections.end()) {
            return read_candidate(selected->second, output, failure);
        }
        if (const auto chosen = choices.find(identity); chosen != choices.end()) {
            return load_candidate(chosen->second, kind, key, output, failure);
        }
        asset::AssetRef candidate;
        if (!find_definition(kind, key, candidate, failure) || !read_candidate(candidate, output, failure)) {
            return false;
        }
        choices.emplace(identity, std::move(candidate));
        return true;
    }

    bool Dependencies::find_definition(std::uint32_t kind,
        std::uint64_t key,
        asset::AssetRef &output,
        diagnostics::Failure &failure) {
        if (!references) {
            failure = {"dependency_index_pending",
                localization::message("message.dependencies.iw_ff24_dependency_requires_a_catalog_reference_snapshot")};
            return false;
        }
        catalog::CatalogQuery query;
        query.type_ids = {std::format("native:24:{:08x}", kind)};
        query.name_key = catalog::NameKeyFilter{"native:24:asset", std::format("{:016x}", key), 63};
        query.limit = 64;
        do {
            catalog::CatalogPage page;
            const auto querying = Clock::now();
            if (!references->query(page, failure, query)) {
                return false;
            }
            dependency_statistics.query_ms += elapsed(querying);
            if (cancel.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            for (auto &entry : page.entries) {
                Occurrence candidate;
                if (!occurrence(entry.ref, candidate, failure)) {
                    return false;
                }
                if (candidate.kind != kind || (candidate.key & 0x7fffffffffffffff) != key) {
                    failure = {"invalid_catalog_reference", "FF24 dependency candidate differs from its typed key"};
                    return false;
                }
                if (!(candidate.key >> 63)) {
                    output = std::move(entry.ref);
                    return true;
                }
            }
            query.cursor = std::move(page.next_cursor);
        } while (query.cursor);

        // 仅在缺少真实定义时读取目录状态，区分待索引、已变化与确实缺失的依赖。
        query.include_summary = true;
        query.count_only = true;
        catalog::CatalogPage summary;
        const auto querying = Clock::now();
        if (!references->query(summary, failure, query)) {
            return false;
        }
        dependency_statistics.query_ms += elapsed(querying);
        const auto &status = summary.status;
        std::string code;
        localization::Text reason;
        if (!status.generation) {
            code = "dependency_index_pending";
            reason = localization::message("message.dependencies.native_identity_index_is_not_ready");
        } else if (status.source_errors) {
            code = "dependency_index_incomplete";
            reason = localization::message("message.dependencies.native_identity_index_has_failed_sources");
        } else if (status.freshness == "changed") {
            code = "dependency_index_stale";
            reason = localization::message("message.dependencies.native_identity_index_needs_refresh");
        } else if (!status.complete) {
            code = "dependency_index_incomplete";
            reason = localization::message("message.dependencies.native_identity_index_is_not_completely_published");
        } else {
            code = "missing_dependency";
            reason = localization::message("message.dependencies.no_real_local_body_exists");
        }
        failure = {code,
            localization::message(
                "message.dependencies.iw_ff24_dependency", {std::format("kind {} / {:016x}", kind, key), reason})};
        return false;
    }

    bool Dependencies::read_candidate(
        const asset::AssetRef &ref, ResolvedRecord &operation_output, diagnostics::Failure &operation_failure) {
        if (cancel.stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }
        if (!references) {
            operation_failure = {"dependency_index_pending",
                localization::message("message.dependencies.iw_ff24_dependency_requires_a_catalog_reference_snapshot")};
            return false;
        }
        catalog::CatalogEntry entry;
        if (!references->asset(ref.asset_id, entry, operation_failure)) {
            return false;
        }
        if (entry.ref != ref) {
            operation_failure = {"source_changed",
                localization::message("message.dependencies.iw_ff24_dependency_occurrence_changed_during_selection")};
            return false;
        }
        Occurrence selected;
        if (!occurrence(ref, selected, operation_failure)) {
            return false;
        }
        if (selected.key >> 63) {
            operation_failure = {"missing_dependency", "FF24 explicit candidate is a reference-only record"};
            return false;
        }
        return load_candidate(ref, selected.kind, selected.key, operation_output, operation_failure);
    }
    bool Dependencies::load_candidate(const asset::AssetRef &ref,
        std::uint32_t kind,
        std::uint64_t key,
        ResolvedRecord &operation_output,
        diagnostics::Failure &operation_failure) {

        Occurrence verified_occurrence;
        if (!occurrence(ref, verified_occurrence, operation_failure)) {
            return false;
        }
        if (std::move(verified_occurrence).kind != kind) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.dependencies.iw_ff24_dependency_kind_changed")};
            return false;
        }

        std::shared_ptr<const LoadedSource> source;
        if (const auto found = bodies.find(ref.source_id); found != bodies.end()) {
            source = found->second;
            ++dependency_statistics.reused;
        } else {
            const auto loading = Clock::now();
            std::shared_ptr<const LoadedSource> read_2;
            if (!load_records(cpu_cache, game, ref, decoder, read_2, operation_failure, cancel)) {
                return false;
            }
            source = std::move(read_2);
            dependency_statistics.load_ms += elapsed(loading);
            ++dependency_statistics.loads;
            if (!source->complete) {
                operation_failure = diagnostics::Failure{"semantic_unknown",
                    qcodex::localization::message(
                        "message.dependencies.partial_iw_ff24_records_cannot_satisfy_a_complete_dependency")};
                return false;
            }
            std::uint64_t retained = 0;
            for (const auto &[id, body] : bodies) {
                retained += body->original_storage_bytes;
            }
            if (bodies.size() >= 16 || retained + source->original_storage_bytes > (1ull << 30)) {
                bodies.clear();
            }
            bodies.emplace(ref.source_id, source);
        }
        std::size_t at;
        if (!source->header(ref, at, operation_failure)) {
            return false;
        }
        qcodex::asset_readers::ff24::native::ByteSpan read_3;
        if (!source->records.bytes(at, 8, read_3, operation_failure)) {
            return false;
        }
        std::uint64_t actual;
        if (!native::u64(std::move(read_3), 0, actual, operation_failure)) {
            return false;
        }
        if ((actual & 0x7fffffffffffffff) != key || (actual >> 63)) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.dependencies.iw_ff24_dependency_registered_identity_changed")};
            return false;
        }
        source_observations.try_emplace(ref.asset_id, SourceObservation{ref, source->receipt});
        consumed_definitions.try_emplace(ref.asset_id, ref);
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = ResolvedRecord{std::move(source), at, ref};
        return true;
    }
} // namespace qcodex::asset_readers::ff24::catalog_detail
