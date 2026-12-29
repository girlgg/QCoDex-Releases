#include "roster_names.hpp"
#include "../catalog/names.hpp"
#include <qcodex/asset/display_name.hpp>
#include <qcodex/asset_readers/iw_fastfile/localization.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/io/path.hpp>
#include <algorithm>
#include <format>

namespace qcodex::asset_readers::ff24::roster_names {
    asset::DisplayNames Tables::lookup(std::uint64_t key, std::string internal) const {
        const auto found = entries.find(key & 0x7fffffffffffffff);
        auto result = found == entries.end() ? asset::DisplayNames{} : found->second;
        result.internal_name = std::move(internal);
        const asset::DataDiagnostic missing{
            "localize_key_missing", "No matching language record for the declared localization key"};
        if (!result.chinese && !result.chinese_error) {
            result.chinese_error = missing;
        }
        if (!result.english && !result.english_error) {
            result.english_error = missing;
        }
        return result;
    }
    bool read(const std::shared_ptr<cache::ICache> &memory,
        const source::SourceContext &game,
        const asset::AssetRef &root,
        const catalog::IReferences &view,
        std::span<const std::uint64_t> keys,
        Tables &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        Cache &cache) {
        Tables result;
        std::set<std::uint64_t> unique;
        for (const auto key : keys) {
            if (key) {
                unique.insert(key & 0x7fffffffffffffff);
            }
        }
        std::set<std::filesystem::path> receipts;
        for (const auto key : unique) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto directory = root.source_path.parent_path();
            const auto lookup_key = std::pair{directory, key};
            auto found = cache.lookups.find(lookup_key);
            if (found == cache.lookups.end()) {
                catalog::CatalogQuery query;
                query.type_ids = {"native:24:0000003b"};
                query.source_directory = directory;
                query.name_key = catalog::NameKeyFilter{"native:24:asset", std::format("{:016x}", key), 63};
                query.limit = 500;
                std::vector<catalog::CatalogEntry> matches;
                do {
                    catalog::CatalogPage page;
                    if (!view.query(page, failure, query)) {
                        return false;
                    }
                    for (auto &entry : page.entries) {
                        matches.push_back(std::move(entry));
                    }
                    query.cursor = page.next_cursor;
                } while (query.cursor);
                found = cache.lookups.emplace(lookup_key, std::move(matches)).first;
            }
            asset::DisplayNameLookup lookup{
                directory, {"native:24:0000003b"}, "native:24:asset", std::format("{:016x}", key), 63, {}};
            lookup.owner_asset_id = root.asset_id;
            for (const auto &entry : found->second) {
                lookup.matches.push_back(entry.ref);
                if (entry.ref.source_path.parent_path() != directory) {
                    continue;
                }
                auto table = cache.sources.find(entry.ref.source_path);
                if (table == cache.sources.end()) {
                    auto loaded = std::make_shared<Cache::Table>();
                    if (!catalog_detail::localize(
                            memory, game, entry.ref.source_path, loaded->source, failure, stop, {}, {})) {
                        return false;
                    }
                    for (std::size_t index = 0; index < loaded->source.entries.size(); ++index) {
                        const auto &row = loaded->source.entries[index];
                        auto [position, inserted] = loaded->rows.emplace(row.key, index);
                        if (!inserted && loaded->source.entries[position->second].text != row.text) {
                            loaded->conflicts.insert(row.key);
                        }
                    }
                    std::uint64_t cost = sizeof(Cache::Table) +
                        loaded->source.entries.capacity() * sizeof(asset::LocalizedEntry) + loaded->rows.size() * 96;
                    for (const auto &row : loaded->source.entries) {
                        cost += (row.text ? row.text->capacity() : 0) + (row.raw ? row.raw->capacity() : 0);
                    }
                    if (!memory->manage(loaded, cost, failure)) {
                        return false;
                    }
                    table = cache.sources.emplace(entry.ref.source_path, std::move(loaded)).first;
                }
                const auto &source = table->second->source;
                if (source.input_sha256 != entry.ref.source_revision ||
                    source.reader_revision != entry.ref.reader_revision) {
                    failure = {"source_changed", "FF24 localization source differs from its catalog reference"};
                    return false;
                }
                const auto row =
                    std::ranges::lower_bound(source.entries, entry.ref.ordinal, {}, &asset::LocalizedEntry::ordinal);
                if (row == source.entries.end() || row->ordinal != entry.ref.ordinal || !row->registered_key ||
                    row->key != key || entry.ref.native_key != std::format("0x{:016x}", *row->registered_key)) {
                    failure = {"source_changed", "FF24 localization record identity changed"};
                    return false;
                }
                if (receipts.insert(source.path).second) {
                    result.sources.push_back(source);
                }
                std::string package;
                if (!io::encode_path(source.path.stem(), package, failure)) {
                    return false;
                }
                auto error = row->decode_error;
                if (table->second->conflicts.contains(key)) {
                    error = asset::DataDiagnostic{
                        "localize_key_conflict", "Localization key has conflicting records in the same source"};
                }
                std::optional<asset::DisplayNameText> text;
                if (row->text && !error) {
                    const auto first = row->text->find_first_not_of(" \t\r\n\v\f");
                    const auto last = row->text->find_last_not_of(" \t\r\n\v\f");
                    const auto value =
                        first == std::string::npos ? std::string{} : row->text->substr(first, last - first + 1);
                    if (std::ranges::any_of(value, [](unsigned char byte) {
                        return byte < 0x20 || byte == 0x7f;
                    })) {
                        error = asset::DataDiagnostic{
                            "invalid_string_control", "FF24 display text contains control characters"};
                    } else {
                        text = asset::DisplayNameText{
                            value, std::format("{:016x}", key), source.input_sha256, source.path, row->ordinal};
                    }
                }
                asset::merge_display_name(result.entries[key],
                    iw_fastfile::localization_language(package),
                    std::move(text),
                    std::move(error));
            }
            result.lookups.push_back(std::move(lookup));
        }
        for (const auto &source : result.sources) {
            if (!source.lease->verify(failure)) {
                return false;
            }
        }
        output = std::move(result);
        return true;
    }
}
