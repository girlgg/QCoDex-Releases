#include <qcodex/measurement/scope.hpp>
#include <qcodex/localization/message.hpp>
#include "roster_names.hpp"
#include <qcodex/asset/display_name.hpp>
#include <qcodex/asset_readers/iw_fastfile/localization.hpp>
#include "../catalog/occurrence.hpp"
#include "../catalog/localization.hpp"
#include "../native/fastfile/localization.hpp"
#include <qcodex/io/path.hpp>
#include <qcodex/io/error.hpp>
#include <format>
#include <set>

namespace qcodex::asset_readers::ff25::roster_names {
    namespace {
        namespace ff = native::fastfile;
        using Language = catalog_detail::LocalizationTable;
        bool language(const source::SourceContext &installation,
            const asset::AssetRef &ref,
            const ff::PackageLoader &packages,
            const std::shared_ptr<cache::ICache> &cache,
            std::shared_ptr<const Language> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop,
            catalog_detail::LocalizationCache *task_cache,
            LookupCache *lookups) {
            qcodex::asset_readers::ff25::catalog_detail::Occurrence locator;
            if (!catalog_detail::occurrence(ref, locator, operation_failure)) {
                return false;
            }
            std::shared_ptr<const qcodex::asset_readers::ff25::catalog_detail::LocalizationTable> result;
            const LookupCache::SourceKey key{ref.source_id, ref.object_key, ref.source_revision, ref.reader_revision};
            if (lookups) {
                const auto found = lookups->tables.find(key);
                if (found != lookups->tables.end()) {
                    result = found->second.lock();
                }
            }
            if (result) {
                if (!lookups->verify_on_publish && !result->source.lease->verify(operation_failure)) {
                    return false;
                }
                QCODEX_MEASURE_COUNT(Ff25::ReusedRosterTable, 1);
            } else if (!catalog_detail::localization_table(installation,
                           ref.source_path,
                           packages,
                           cache,
                           result,
                           operation_failure,
                           stop,
                           locator.region,
                           {},
                           {},
                           task_cache)) {
                return false;
            }
            if (result->source.input_sha256 != ref.source_revision ||
                result->source.reader_revision != ref.reader_revision) {
                operation_failure = diagnostics::Failure{"source_changed",
                    qcodex::localization::message(
                        "message.roster-names.localization_source_does_not_match_the_catalog_reference")};
                return false;
            }
            const auto found =
                std::ranges::find(result->source.entries, locator.ordinal, &asset::LocalizedEntry::ordinal);
            if (found == result->source.entries.end() || !found->registered_key ||
                ref.native_key != std::format("0x{:016x}", *found->registered_key)) {
                operation_failure = diagnostics::Failure{"source_changed",
                    qcodex::localization::message("message.roster-names.localization_record_identity_changed")};
                return false;
            }
            if (lookups) {
                lookups->tables.insert_or_assign(key, result);
                if (lookups->verify_on_publish) {
                    lookups->inputs.insert(result->source.lease);
                }
            }
            operation_output = std::move(result);
            return true;
        }
        std::string trimmed(const std::string &value) {
            const auto first = value.find_first_not_of(" \t\r\n\v\f"), last = value.find_last_not_of(" \t\r\n\v\f");
            return first == std::string::npos ? std::string{} : value.substr(first, last - first + 1);
        }
    } // namespace
    bool read(const source::SourceContext &installation,
        const asset::AssetRef &root,
        const catalog::IReferences &view,
        const ff::PackageLoader &packages,
        std::span<const std::uint64_t> keys,
        const std::shared_ptr<cache::ICache> &cache,
        Tables &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        catalog_detail::LocalizationCache *task_cache,
        LookupCache *lookups) {
        QCODEX_MEASURE_SCOPE(Ff25::ReadRosterLabels);
        Tables out;
        LookupCache local;
        auto &queries = lookups ? lookups->matches : local.matches;
        std::set<std::uint64_t> unique(keys.begin(), keys.end());
        std::set<std::string> receipts;
        for (const auto key : unique) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            if (!key) {
                continue;
            }
            catalog::CatalogQuery query;
            query.type_ids = {"native:25:2f640f0a", "native:25:ad8ae19d"};
            query.references_only = true;
            query.source_directory = root.source_path.parent_path();
            query.name_key = catalog::NameKeyFilter{"asset", std::format("{:016x}", key & 0x7fffffffffffffff), 63};
            query.limit = 500;
            asset::DisplayNameLookup lookup{query.source_directory,
                query.type_ids,
                query.name_key->domain,
                query.name_key->key,
                query.name_key->bit_width,
                {}};
            lookup.owner_asset_id = root.asset_id;
            const auto lookup_key = std::pair{query.source_directory, key & 0x7fffffffffffffffULL};
            auto &matches = lookup.matches;
            if (const auto cached = queries.find(lookup_key); cached != queries.end()) {
                matches = cached->second;
            } else {
                do {
                    catalog::CatalogPage page;
                    if (!view.query(page, operation_failure, query)) {
                        return false;
                    }
                    for (auto &entry : page.entries) {
                        matches.push_back(std::move(entry.ref));
                    }
                    query.cursor = page.next_cursor;
                } while (query.cursor);
                queries.emplace(lookup_key, matches);
            }
            for (const auto &ref : matches) {
                if (ref.source_path.parent_path() != root.source_path.parent_path()) {
                    continue;
                }
                std::shared_ptr<const Language> values;
                if (!language(
                        installation, ref, packages, cache, values, operation_failure, stop, task_cache, lookups)) {
                    return false;
                }
                std::optional<asset::DataDiagnostic> row_error;
                const auto *row = values->find(key, row_error);
                if (!row) {
                    continue;
                }
                if (receipts.insert(ref.source_id + ref.object_key.value_or("") + ref.source_revision).second) {
                    out.sources.push_back(values->source);
                }
                auto &names = out.entries[key];
                std::string package;
                if (!io::encode_path(values->source.path.stem(), package, operation_failure)) {
                    return false;
                }
                const auto language = iw_fastfile::localization_language(package);
                const auto error = row_error ? row_error
                    : !row->text
                    ? std::optional{asset::DataDiagnostic{"localize_text_missing", "Localization record has no text"}}
                    : std::nullopt;
                const auto value = row->text ? trimmed(*row->text) : std::string{};
                asset::DisplayNameText text{
                    value, std::format("{:016x}", key), values->source.input_sha256, values->source.path, row->ordinal};
                asset::merge_display_name(names, language, std::move(text), error);
            }
            out.lookups.push_back(std::move(lookup));
        }
        for (const auto &source : out.sources) {
            if ((!lookups || !lookups->verify_on_publish) && !source.lease->verify(operation_failure)) {
                return false;
            }
        }
        operation_output = std::move(out);
        return true;
    }
    asset::DisplayNames Tables::lookup(std::uint64_t key, std::string internal) const {
        const auto found = entries.find(key);
        auto out = found == entries.end() ? asset::DisplayNames{} : found->second;
        out.internal_name = std::move(internal);
        if (!key) {
            return out;
        }
        if (!out.chinese && !out.chinese_error) {
            out.chinese_error = asset::DataDiagnostic{"localize_key_missing",
                qcodex::localization::message("message.roster-names.no_available_chinese_name_records_in_the_catalog")};
        }
        if (!out.english && !out.english_error) {
            out.english_error = asset::DataDiagnostic{"localize_key_missing",
                qcodex::localization::message("message.roster-names.no_available_english_name_records_in_the_catalog")};
        }
        return out;
    }
    std::optional<std::string> preferred(const asset::DisplayNames &names) {
        auto display = names.internal_name;
        return display.empty() ? std::nullopt : std::optional{std::move(display)};
    }
} // namespace qcodex::asset_readers::ff25::roster_names
