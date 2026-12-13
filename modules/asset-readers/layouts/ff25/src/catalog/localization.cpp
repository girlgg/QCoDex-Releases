#include <qcodex/measurement/scope.hpp>
#include "localization.hpp"
#include "bounded.hpp"
#include "../native/fastfile/localization.hpp"
#include "../native/model_record.hpp"
#include <qcodex/io/path.hpp>
#include <qcodex/io/error.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/catalog/contracts.hpp>
#include <format>

namespace qcodex::asset_readers::ff25::catalog_detail {
    namespace ff = native::fastfile;
    namespace {
        std::uint64_t table_cost(const LocalizationTable &value) {
            std::uint64_t size = sizeof(LocalizationTable);
            const auto row_bytes = [](const asset::LocalizedEntry &row) {
                return sizeof(row) + 64 + (row.raw ? row.raw->capacity() : 0) + (row.text ? row.text->capacity() : 0) +
                    (row.decode_error ? row.decode_error->code.capacity() + row.decode_error->message.storage_bytes()
                                      : 0);
            };
            for (const auto &row : value.source.entries) {
                size += row_bytes(row);
            }
            size += value.rows.size() * (sizeof(LocalizationTable::Index) + sizeof(std::uint64_t) + 4 * sizeof(void *));
            return size;
        }
    }
    const asset::LocalizedEntry *LocalizationTable::find(
        std::uint64_t key, std::optional<asset::DataDiagnostic> &diagnostic) const {
        const auto at = rows.find(key);
        if (at == rows.end()) {
            return nullptr;
        }
        const auto &row = source.entries[at->second.row];
        diagnostic = at->second.conflict
            ? std::optional{asset::DataDiagnostic{"localize_key_conflict",
                  localization::message("message.roster-names.the_same_localization_key_has_different_texts")}}
            : row.decode_error;
        return &row;
    }
    LocalizationCache::LocalizationCache(const memory::Policy &policy, bool shared)
        : byte_limit(policy.cache / (shared ? 2 : 16)),
          entry_limit(std::max<std::size_t>(1, policy.cache_entries / (shared ? 2 : 16))) {}

    std::shared_ptr<const LocalizationTable> LocalizationCache::get(const std::string &key) {
        const std::lock_guard lock(mutex);
        const auto at = std::ranges::find(items, key, &Item::key);
        if (at == items.end()) {
            return {};
        }
        auto item = std::move(*at);
        items.erase(at);
        auto value = item.value;
        items.push_back(std::move(item));
        return value;
    }
    void LocalizationCache::retain(std::string key, std::shared_ptr<const LocalizationTable> value) {
        const auto size = value->retained_bytes;
        if (size > byte_limit) {
            return;
        }
        // 并发来源共用一个额度。被淘汰表可能持有文件租约，在解锁后释放。
        std::vector<Item> retired;
        const std::lock_guard lock(mutex);
        if (std::ranges::find(items, key, &Item::key) != items.end()) {
            return;
        }
        while (!items.empty() && (items.size() >= entry_limit || this->bytes + size > byte_limit)) {
            this->bytes -= items.front().bytes;
            retired.push_back(std::move(items.front()));
            items.erase(items.begin());
        }
        this->bytes += size;
        items.push_back({std::move(key), std::move(value), size});
    }
    bool deterministic_name_error(std::string_view code) {
        return code == "semantic_unknown" || code == "unsupported_layout" || code == "unsupported_reference_state" ||
            native::strings::isolatable_decode_error(code) || code == "migration_pending" || code == "input_missing";
    }
    bool localization_lookups_current(std::span<const asset::DisplayNameLookup> lookups,
        const catalog::IReferences &view,
        bool &operation_output,
        diagnostics::Failure &operation_failure) {
        for (const auto &lookup : lookups) {
            catalog::CatalogQuery query;
            query.references_only = true;
            query.source_directory = lookup.directory;
            query.type_ids = lookup.type_ids;
            query.name_key = catalog::NameKeyFilter{lookup.domain, lookup.key, lookup.bit_width};
            query.limit = 500;
            std::map<std::string, asset::AssetRef> expected;
            for (const auto &ref : lookup.matches) {
                expected.emplace(ref.asset_id, ref);
            }
            std::size_t count = 0;
            do {
                catalog::CatalogPage page;
                if (!view.query(page, operation_failure, query)) {
                    return false;
                }
                for (const auto &entry : page.entries) {
                    const auto found = expected.find(entry.ref.asset_id);
                    if (found == expected.end() || found->second != entry.ref) {
                        operation_output = bool(false);
                        return true;
                    }
                    ++count;
                }
                query.cursor = page.next_cursor;
            } while (query.cursor);
            if (count != expected.size()) {
                operation_output = bool(false);
                return true;
            }
        }
        operation_output = bool(true);
        return true;
    }
    bool localization_table(const source::SourceContext &installation,
        const std::filesystem::path &selected,
        const ff::PackageLoader &packages,
        const std::shared_ptr<cache::ICache> &cache,
        std::shared_ptr<const LocalizationTable> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        std::optional<native::EmbeddedRegion> region,
        const asset::SourceProgressSink &progress,
        const asset::LocalizationReadOptions &options,
        LocalizationCache *task_cache) try {
        QCODEX_MEASURE_SCOPE(Ff25::Localization);
        const auto cache_scope = io::path_scope(installation.dependency_root);
        const auto cache_epoch = cache->generation(cache_scope);
        qcodex::asset_readers::ff25::native::strings::Codec selected_codec;
        if (!native::strings::codec(options.encoding.empty() ? installation.text_encoding : options.encoding,
                selected_codec,
                operation_failure)) {
            return false;
        }
        std::filesystem::path path;
        if (!ff::checked_source_path(installation, selected, path, operation_failure)) {
            return false;
        }
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }
        const auto layouts = packages.model_configuration(installation);
        if (!layouts->feature_failure.code.empty()) {
            operation_failure = layouts->feature_failure;
            return false;
        }

        io::ReadOnlyFile observed;
        if (!io::ReadOnlyFile::open(path, observed, operation_failure)) {
            return false;
        }
        const auto &seen = observed.opened_observation();
        auto patch = path;
        patch.replace_extension(L".fp");
        bool patched = false;
        if (!region) {
            std::filesystem::file_status status;
            if (!io::query_status(patch, status, operation_failure)) {
                return false;
            }
            patched = std::filesystem::exists(status);
        }
        std::unique_ptr<io::ReadOnlyFile> patch_file;
        if (patched) {
            io::ReadOnlyFile read_1;
            if (!io::ReadOnlyFile::open(patch, read_1, operation_failure)) {
                return false;
            }
            patch_file = std::make_unique<io::ReadOnlyFile>(std::move(read_1));
        }
        std::string read_2;
        if (!io::encode_path(path, read_2, operation_failure)) {
            return false;
        }
        auto stamp = std::format("ff25.localize/6:{}:{}:{}:{}:{}:{}:{}",
            read_2,
            seen.revision_key().value_or(""),
            seen.size,
            patch_file ? patch_file->opened_observation().revision_key().value_or("") : "none",
            installation.adapter_revision,
            region ? std::format("{}:{}:{}:{}", region->key, region->ordinal, region->offset, region->size) : "",
            native::strings::codec_id(selected_codec));
        io::FieldWriter context_key;
        if (!append_reader_context(context_key, installation, operation_failure)) {
            return false;
        }
        context_key.number(cache_epoch);
        context_key.text(stamp);
        stamp.assign(context_key.bytes.begin(), context_key.bytes.end());
        const bool reusable = seen.revision_key().has_value() &&
            (!patch_file || patch_file->opened_observation().revision_key().has_value());
        ReadBuilds::Read<LocalizationTable> build(packages.read_builds(), stamp, cache_epoch, stop, reusable);
        if (!build.can_read(operation_failure)) {
            return false;
        }
        if (reusable) {
            auto old = task_cache ? task_cache->get(stamp) : nullptr;
            if (!old) {
                old = build.value ? build.value : cache->get<LocalizationTable>(stamp, cache_scope);
            }
            if (old) {
                if (!old->source.lease->verify(operation_failure)) {
                    return false;
                }

                if (!observed.verify(operation_failure)) {
                    return false;
                }

                if (patch_file) {
                    if (!patch_file->verify(operation_failure)) {
                        return false;
                    }
                }
                if (stop.stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (task_cache) {
                    task_cache->retain(stamp, old);
                }
                QCODEX_MEASURE_COUNT(Ff25::Localization::CacheHit, 1);
                build.publish(old);
                operation_output = std::move(old);
                return true;
            }
        }
        std::shared_ptr<const ff::SourceInput> prepared;
        if (!packages.inputs().read(installation, path, prepared, operation_failure, stop, progress, region)) {
            return false;
        }
        const auto &input = *prepared;
        const auto &directory = input.directory;
        auto value = std::make_shared<LocalizationTable>();
        auto &result = value->source;
        static_cast<asset::SourceReceipt &>(result) = input.receipt;
        result.encoding = native::strings::codec_id(selected_codec);
        result.declared_asset_slots = result.parsed_asset_slots = directory.assets.size();
        result.consumed_bytes = input.payload.body.size();
        for (std::size_t n = 0; n < directory.assets.size(); ++n) {
            if (const auto kind = localized_kind(directory.assets[n].type_hash)) {
                asset::LocalizedEntry read_4;
                const auto &range = directory.assets[n];
                if (!bounded_localize(ff::ByteSpan(input.payload.body).subspan(range.offset, range.size),
                        range,
                        layouts->features.roots.at(*kind).fallback->wire,
                        n,
                        read_4,
                        operation_failure,
                        stop,
                        selected_codec)) {
                    return false;
                }
                result.entries.push_back(read_4);
            }
        }

        if (std::ranges::any_of(result.entries, [](const auto &e) {
            return e.decode_error && e.decode_error->code == "unsupported_reference_state";
        })) {
            const ff::zone::Scope scope{.mode = ff::zone::Scope::Mode::through_exact,
                .type_hash = directory.assets[result.entries.back().ordinal].type_hash,
                .isolate_failures = true};
            if (diagnostics::Failure fallback_failure; ![&]() -> bool {
                QCODEX_MEASURE_SCOPE(Ff25::Localization::NativeFallback);
                std::shared_ptr<const qcodex::asset_readers::ff25::native::fastfile::PackageGraph> graph;
                if (!packages.open(installation, path, scope, false, graph, fallback_failure, stop, progress, region)) {
                    return false;
                }
                if (graph->zones()[0].source.input_sha256 != input.receipt.input_sha256) {
                    fallback_failure = diagnostics::Failure{
                        "source_changed", localization::message("message.source.source_changed_while_reading_text")};
                    return false;
                }
                for (auto &entry : result.entries) {
                    if (entry.decode_error && entry.decode_error->code == "unsupported_reference_state") {
                        asset::LocalizedEntry decoded_value;
                        diagnostics::Failure decoded_failure;
                        const bool decoded = ff::localization_record(*graph->zones()[0].session,
                            graph->model_layouts(),
                            static_cast<std::size_t>(entry.ordinal),
                            decoded_value,
                            decoded_failure,
                            stop,
                            selected_codec);
                        if (!decoded) {
                            const auto &error = decoded_failure;
                            if (error.kind == diagnostics::FailureKind::cancelled ||
                                (!asset::isolatable_content_error(error.code) &&
                                    !deterministic_name_error(error.code))) {
                                fallback_failure = diagnostics::Failure(error);
                                return false;
                            }
                            entry.decode_error = asset::DataDiagnostic{error.code, error.message};
                        } else {
                            auto row = std::move(decoded_value);
                            if (row.key != entry.key) {
                                fallback_failure = diagnostics::Failure{"source_changed",
                                    localization::message("message.source.native_text_occurrence_identity_changed")};
                                return false;
                            }
                            entry = std::move(row);
                        }
                    }
                }
                result.lease = graph->source_lease();
                return true;
            }()) {
                const auto &error = fallback_failure;
                if (error.kind == diagnostics::FailureKind::cancelled ||
                    (!deterministic_name_error(error.code) && error.code != "invalid_input")) {
                    operation_failure = diagnostics::Failure(error);
                    return false;
                }
                for (auto &entry : result.entries) {
                    if (entry.decode_error && entry.decode_error->code == "unsupported_reference_state") {
                        entry.decode_error = asset::DataDiagnostic{error.code, error.message};
                    }
                }
            }
        }

        if (result.entries.empty()) {
            operation_failure = diagnostics::Failure{"localize_source_missing",
                qcodex::localization::message("message.source.source_contains_no_localization_records")};
            return false;
        }
        for (std::size_t index = 0; index < result.entries.size(); ++index) {
            const auto &row = result.entries[index];
            auto [at, inserted] = value->rows.emplace(row.key, LocalizationTable::Index{index});
            const auto &first = result.entries[at->second.row];
            if (!inserted &&
                (first.text != row.text || bool(first.decode_error) != bool(row.decode_error) ||
                    first.decode_error && row.decode_error &&
                        (first.decode_error->code != row.decode_error->code ||
                            first.decode_error->message != row.decode_error->message))) {
                at->second.conflict = true;
            }
        }
        if (!result.lease->verify(operation_failure)) {
            return false;
        }

        if (!observed.verify(operation_failure)) {
            return false;
        }

        if (patch_file) {
            if (!patch_file->verify(operation_failure)) {
                return false;
            }
        }
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        value->retained_bytes = table_cost(*value);
        if (!cache->manage(value, value->retained_bytes, operation_failure)) {
            return false;
        }
        if (reusable) {
            cache->retain(stamp, value, value->retained_bytes, cache_epoch, cache_scope);
            if (cache->generation(cache_scope) == cache_epoch) {
                build.publish(value);
            }
            if (task_cache) {
                task_cache->retain(stamp, value);
            }
        }
        QCODEX_MEASURE_COUNT(Ff25::Localization::CacheMiss, 1);
        operation_output = std::move(value);
        return true;

    } catch (const std::system_error &error) {
        operation_failure = diagnostics::Failure{
            "io_error", io::error_message(error.code()), diagnostics::FailureKind::error, error.code()};
        return false;
    }
} // namespace qcodex::asset_readers::ff25::catalog_detail
