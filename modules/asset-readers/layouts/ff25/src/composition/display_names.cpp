#include <qcodex/measurement/scope.hpp>
#include <qcodex/assets/log.hpp>
#include <qcodex/localization/message.hpp>
#include "display_names.hpp"
#include "characters.hpp"
#include "weapons.hpp"
#include "../catalog/occurrence.hpp"
#include "../catalog/localization.hpp"
#include "../name_exchange_rules.hpp"
#include <qcodex/io/path.hpp>
#include <format>
#include <map>

namespace qcodex::asset_readers::ff25 {
    namespace ff = native::fastfile;
    namespace {
        class CompositionNames final : public asset::ISourceDisplayNamesReader {
        public:
            CompositionNames(source::SourceContext context,
                const ff::PackageLoader &loader,
                std::shared_ptr<cache::ICache> memory,
                std::shared_ptr<const ff::PackageGraph> prepared)
                : installation(std::move(context)), packages(loader), cache(std::move(memory)),
                  prepared(std::move(prepared)) {}
            void set_progress(const asset::DisplayNameProgressSink &sink) override {
                progress = sink;
            }
            bool read(std::span<const asset::DisplayNameTarget> targets,
                asset::SourceDisplayNames &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const catalog::IReferences *view) override;

        private:
            struct Prefix {
                std::shared_ptr<const ff::PackageGraph> graph;
                std::optional<asset::DataDiagnostic> error;
                std::vector<asset::SourceReceipt> inputs;
            };
            source::SourceContext installation;
            const ff::PackageLoader &packages;
            std::shared_ptr<cache::ICache> cache;
            std::shared_ptr<const ff::PackageGraph> prepared;
            catalog_detail::LocalizationCache languages;
            asset::DisplayNameProgressSink progress;
        };
        bool CompositionNames::read(std::span<const asset::DisplayNameTarget> targets,
            asset::SourceDisplayNames &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop,
            const catalog::IReferences *view) {
            if (!view) {
                operation_failure = diagnostics::Failure{"references_required",
                    qcodex::localization::message("message.source.assembly_names_require_the_same_catalog_snapshot")};
                return false;
            }
            const auto &references = *view;
            ff::PackageRequest request(packages, installation, view, stop);
            // Prefix graphs belong to the current frozen directory. Immutable
            // native sessions remain reusable through PackageLoader's cache.
            std::map<std::string, Prefix> prefixes;
            ff::PackageReuse reads;
            std::shared_ptr<const ff::PackageGraph> prepared_graph;
            if (prepared && !request.bind(*prepared, prepared_graph, operation_failure)) {
                return false;
            }
            asset::SourceDisplayNames out;
            std::map<std::string, std::size_t> receipts;
            roster_names::LookupCache label_lookups;
            const auto retain = [&](asset::SourceReceipt receipt) -> bool {
                std::string read_1;
                if (!io::encode_path(receipt.path, read_1, operation_failure)) {
                    return false;
                }
                const auto key = read_1 + ":" + receipt.input_sha256;
                const auto [at, inserted] = receipts.emplace(key, out.sources.size());
                if (inserted) {
                    out.sources.push_back(std::move(receipt));
                } else {
                    auto &saved = out.sources[at->second];
                    saved.membership.insert(
                        saved.membership.end(), receipt.membership.begin(), receipt.membership.end());
                }
                return true;
            };
            for (const auto &target : targets) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto &ref = target.asset;
                if (progress) {
                    progress({"display_names_prepare", ref.source_path, out.entries.size(), targets.size()});
                }
                const bool character_root = ref.type_id == "native:25:fbd4eefd" || ref.type_id == "native:25:8b3aa710";
                const auto expected_kind = ref.type_id == "native:25:8b3aa710" ? 61u : character_root ? 211u : 57u;
                if (!character_root && ref.type_id != "native:25:6f332041") {
                    continue;
                }
                QCODEX_MEASURE_SCOPE(Ff25::DisplayNames);
                catalog::CatalogEntry entry;
                if (!references.asset(ref.asset_id, entry, operation_failure)) {
                    return false;
                }
                if (entry.ref != ref) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message("message.display-names.name_root_asset_reference_changed")};
                    return false;
                }
                qcodex::asset_readers::ff25::catalog_detail::Occurrence locator_input_value;
                if (!catalog_detail::occurrence(ref, locator_input_value, operation_failure)) {
                    return false;
                }
                auto locator = std::move(locator_input_value);
                std::vector<asset::SourceReceipt> observed;
                asset::DisplayNames names;
                std::optional<asset::DataDiagnostic> read_error;
                bool reusable_failure = false, resolving_labels = false, native_proof_complete = true;
                bool ordered_read = false, internal_verified = false;
                const auto decode_name = [&](bool force_ordered) -> bool {
                    auto graph = prepared_graph;
                    const auto source_prefix =
                        ref.source_id + ":" + ref.object_key.value_or("") + ":" + ref.source_revision + ":";
                    const auto prefix_key = source_prefix + ref.type_id;
                    const auto read_ordered = [&]() -> bool {
                        ordered_read = true;
                        native_proof_complete = !character_root;
                        auto [at, inserted] = prefixes.try_emplace(prefix_key);
                        auto &prefix = at->second;
                        if (inserted) {
                            std::shared_ptr<const qcodex::asset_readers::ff25::native::fastfile::PackageGraph>
                                ordered_value;
                            diagnostics::Failure ordered_failure;
                            QCODEX_MEASURE_COUNT(Ff25::NameOrderedRequests, 1);
                            const bool ordered = request.open(ref.source_path,
                                {.mode = ff::zone::Scope::Mode::through_exact,
                                    .type_hash = locator.type,
                                    .isolate_failures = true},
                                false,
                                ordered_value,
                                ordered_failure,
                                {},
                                locator.region,
                                &reads,
                                &prefix.inputs);
                            if (ordered) {
                                prefix.graph = std::move(ordered_value);
                            } else {
                                const auto failure = ordered_failure;
                                if (failure.kind == diagnostics::FailureKind::cancelled ||
                                    (!catalog_detail::deterministic_name_error(failure.code) &&
                                        failure.code != "invalid_input" && failure.code != "dependency_unresolved")) {
                                    prefixes.erase(at);
                                    operation_failure = failure;
                                    return false;
                                }
                                prefix.error = asset::DataDiagnostic{failure.code, failure.message};
                            }
                        }
                        observed.insert(observed.end(), prefix.inputs.begin(), prefix.inputs.end());
                        if (prefix.error) {
                            operation_failure = diagnostics::Failure{prefix.error->code, prefix.error->message};
                            return false;
                        }
                        graph = prefix.graph;
                        return true;
                    };
                    if (force_ordered) {
                        if (!read_ordered()) {
                            return false;
                        }
                    }
                    if (graph) {
                        const ff::zone::Record *record;
                        diagnostics::Failure record_failure;
                        if (!graph->zones()[0].session->record(locator.ordinal, record, record_failure) ||
                            (!record->terminal_extent_failure && (record->diagnostic || !record->header))) {
                            graph.reset();
                        }
                    }
                    if (!graph) {
                        for (const auto &[key, prefix] : prefixes) {
                            if (!key.starts_with(source_prefix) || !prefix.graph) {
                                continue;
                            }
                            const ff::zone::Record *record = nullptr;
                            diagnostics::Failure failure;
                            if (prefix.graph->zones()[0].session->record(locator.ordinal, record, failure) &&
                                !record->diagnostic && record->header && record->name_key &&
                                record->type_hash == locator.type &&
                                ref.native_key == std::format("0x{:016x}", *record->name_key) &&
                                record->kind == expected_kind) {
                                graph = prefix.graph;
                                ordered_read = true;
                                QCODEX_MEASURE_COUNT(Ff25::NamePrefixRecordsReused, 1);
                                break;
                            }
                        }
                        if (!graph) {
                            std::shared_ptr<const qcodex::asset_readers::ff25::native::fastfile::PackageGraph>
                                isolated_value;
                            diagnostics::Failure isolated_failure;
                            QCODEX_MEASURE_COUNT(Ff25::NameIsolatedRequests, 1);
                            const bool isolated = request.open(ref.source_path,
                                {.mode = ff::zone::Scope::Mode::isolated,
                                    .type_hash = locator.type,
                                    .ordinal = static_cast<std::size_t>(locator.ordinal),
                                    .isolate_failures = true},
                                false,
                                isolated_value,
                                isolated_failure,
                                {},
                                locator.region,
                                &reads,
                                &observed);
                            if (isolated) {
                                graph = std::move(isolated_value);
                            } else {
                                const auto &error = isolated_failure;
                                if (error.kind == diagnostics::FailureKind::cancelled ||
                                    (error.code != "input_missing" && error.code != "unsupported_reference_state")) {
                                    operation_failure = error;
                                    return false;
                                }
                                if (!read_ordered()) {
                                    return false;
                                }
                            }
                        }
                    }
                    native_proof_complete = std::ranges::all_of(graph->zones(), [](const auto &zone) {
                        return zone.source.lease && !zone.source.components.empty();
                    });
                    for (const auto &zone : graph->zones()) {
                        if (zone.source.lease) {
                            auto source = zone.source;
                            source.lease = graph->source_lease();
                            observed.push_back(std::move(source));
                        }
                    }
                    const auto &primary = graph->zones()[0];
                    if (primary.source.input_sha256 != ref.source_revision ||
                        primary.source.reader_revision != ref.reader_revision) {
                        operation_failure = diagnostics::Failure{"source_changed",
                            qcodex::localization::message(
                                "message.display-names.name_read_source_does_not_match_the_catalog_reference")};
                        return false;
                    }
                    const ff::zone::Record *selected_record;
                    if (!primary.session->record(locator.ordinal, selected_record, operation_failure)) {
                        operation_failure = diagnostics::Failure{"source_changed",
                            qcodex::localization::message("message.display-names.name_record_ordinal_changed")};
                        return false;
                    }
                    const auto &record = *selected_record;
                    if (record.diagnostic) {
                        operation_failure = diagnostics::Failure{record.diagnostic->code, record.diagnostic->message};
                        return false;
                    }
                    if (!record.header || !record.name_key || record.type_hash != locator.type ||
                        ref.native_key != std::format("0x{:016x}", *record.name_key) || record.kind != expected_kind) {
                        operation_failure = diagnostics::Failure{"source_changed",
                            qcodex::localization::message("message.display-names.name_record_identity_changed")};
                        return false;
                    }
                    if (character_root) {
                        if (!characters::internal_name(
                                *graph, locator.ordinal, names.internal_name, operation_failure)) {
                            return false;
                        }
                        internal_verified = true;
                    }
                    std::vector<std::uint64_t> keys;
                    if (record.kind == 211 || record.kind == 61) {
                        std::vector<std::uint64_t> values_input_value;
                        if (!characters::name_keys(
                                *graph, locator.ordinal, values_input_value, operation_failure, stop)) {
                            return false;
                        }
                        auto values = std::move(values_input_value);
                        keys = std::move(values);
                    } else {
                        qcodex::asset_readers::ff25::native::fastfile::ByteSpan wire_input_value;
                        if (!graph->bytes(*record.header, wire_input_value, operation_failure)) {
                            return false;
                        }
                        auto wire = std::move(wire_input_value);
                        std::uint64_t key;
                        if (!weapons::name_key(wire, key, operation_failure)) {
                            return false;
                        }

                        keys.push_back(key);
                    }
                    if (!character_root) {
                        names.internal_name = ref.native_key.value_or(ref.asset_id);

                        std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> resolved_name_view;
                        if (!graph->resolve(*record.header, 8, resolved_name_view, operation_failure)) {
                            return false;
                        }
                        auto name_view = std::move(resolved_name_view);
                        if (const auto view = name_view) {
                            qcodex::asset_readers::ff25::native::fastfile::ByteSpan bytes_input_value;
                            if (!graph->bytes(*view, bytes_input_value, operation_failure)) {
                                return false;
                            }
                            auto bytes = std::move(bytes_input_value);
                            if (bytes.size() > 1 && bytes.size() <= 8192 && bytes.back() == 0 &&
                                std::ranges::find(bytes.first(bytes.size() - 1), 0) == bytes.end() - 1) {
                                std::string value(bytes.begin(), bytes.end() - 1);
                                if (std::wstring validated_value;
                                    !io::decode_utf8(value, validated_value, operation_failure)) {
                                    return false;
                                }
                                if ((name_exchange::asset_hash(value) & ff::zone::name_mask) ==
                                    (*record.name_key & ff::zone::name_mask)) {
                                    names.internal_name = std::move(value);
                                }
                            }
                        }

                        internal_verified = true;
                    }
                    resolving_labels = true;
                    qcodex::asset_readers::ff25::roster_names::Tables labels_input_value;
                    if (!roster_names::read(installation,
                            ref,
                            references,
                            packages,
                            keys,
                            cache,
                            labels_input_value,
                            operation_failure,
                            stop,
                            &languages,
                            &label_lookups)) {
                        return false;
                    }
                    auto labels = std::move(labels_input_value);
                    resolving_labels = false;
                    for (const auto &source : labels.sources) {
                        {
                            if (!retain(source)) {
                                return false;
                            }
                        };
                    }
                    out.lookups.insert(out.lookups.end(), labels.lookups.begin(), labels.lookups.end());
                    for (const auto &zone : graph->zones()) {
                        auto source = zone.source;
                        source.lease = graph->source_lease();
                        {
                            if (!retain(std::move(source))) {
                                return false;
                            }
                        };
                    }
                    if (record.kind == 211 || record.kind == 61) {
                        if (!characters::display_names(
                                *graph, labels, locator.ordinal, names, operation_failure, stop)) {
                            return false;
                        }
                        if (!names.chinese && !names.chinese_error) {
                            names.chinese_error = asset::DataDiagnostic{"operator_name_not_declared",
                                qcodex::localization::message(
                                    "message.display-names.character_has_no_uniquely_declared_name_skin")};
                        }
                        if (!names.english && !names.english_error) {
                            names.english_error = asset::DataDiagnostic{"operator_name_not_declared",
                                qcodex::localization::message(
                                    "message.display-names.character_has_no_uniquely_declared_name_skin")};
                        }
                    } else {
                        names = labels.lookup(keys.front(), names.internal_name);
                    }
                    return true;
                };
                bool decoded_name = decode_name(false);
                // operator 的孤立记录可同时满足 224/232B 两种布局；有序前缀须由同来源的
                // 其他完整记录约束并重放，不能按尝试顺序任选其中一种。
                if (!decoded_name && !prepared && !ordered_read && !resolving_labels &&
                    (operation_failure.code == "input_missing" ||
                        operation_failure.code == "unsupported_reference_state" ||
                        operation_failure.code == "dependency_index_incomplete" ||
                        (expected_kind == 211 && operation_failure.code == "unsupported_layout"))) {
                    operation_failure = {};
                    decoded_name = decode_name(true);
                }
                if (!decoded_name) {
                    const auto error = operation_failure;
                    read_error = asset::DataDiagnostic{error.code, error.message};
                    const auto root = std::ranges::find_if(observed, [&](const auto &input) {
                        return io::path_key(input.path) == io::path_key(ref.source_path) &&
                            input.input_sha256 == ref.source_revision && input.reader_revision == ref.reader_revision;
                    });
                    if (!catalog_detail::deterministic_name_error(error.code)) {
                        if (error.kind == diagnostics::FailureKind::cancelled) {
                            return false;
                        }
                        // 原生失败由实际文件和依赖成员关系决定。未能解析的提供方也
                        // 必须保留物理输入及租约；没有内容摘要不代表输入未被固定。
                        // 本地化查询、临时 IO 和来源变化不作为可复用限制。
                        reusable_failure = !resolving_labels && native_proof_complete && root != observed.end() &&
                            (error.code == "invalid_input" || error.code == "dependency_unresolved");
                    } else if (root == observed.end()) {
                        native::fastfile::SourceInput input;
                        if (!packages.inputs().open(
                                installation, ref.source_path, input, operation_failure, stop, {}, locator.region)) {
                            return false;
                        }
                        if (input.receipt.input_sha256 != ref.source_revision ||
                            input.receipt.reader_revision != ref.reader_revision) {
                            operation_failure = diagnostics::Failure{"source_changed",
                                qcodex::localization::message(
                                    "message.display-names.name_source_changed_before_the_unsupported_result_was_published")};
                            return false;
                        }
                        {
                            if (!retain(std::move(input.receipt))) {
                                return false;
                            }
                        };
                    }
                    if (!internal_verified) {
                        names.internal_name = entry.display_names ? entry.display_names->internal_name : entry.name;
                    }
                    names.chinese_error = names.english_error = asset::DataDiagnostic{error.code, error.message};
                    assets::log_asset_failure(diagnostics::Severity::warning, "FF25.DisplayNames", error, ref, [&] {
                        auto context = std::format(
                            "display-name read kind={} native_type=0x{:08x} native_ordinal={} ordered={} encoding={}",
                            expected_kind,
                            locator.type,
                            locator.ordinal,
                            ordered_read,
                            installation.text_encoding);
                        if (locator.region) {
                            context += std::format(
                                " region_offset={} region_size={}", locator.region->offset, locator.region->size);
                        }
                        std::set<std::filesystem::path> recorded_inputs;
                        for (const auto &input : observed) {
                            for (const auto &component : input.components) {
                                if (!recorded_inputs.insert(io::path_key(component.path)).second) {
                                    continue;
                                }
                                context += std::format(" input={} size={} revision={}",
                                    diagnostics::path_text(component.path),
                                    component.size,
                                    component.revision.value_or(""));
                            }
                        }
                        return context;
                    }());
                }
                for (auto &source : observed) {
                    {
                        if (!retain(std::move(source))) {
                            return false;
                        }
                    };
                }
                if (names.internal_name.empty()) {
                    names.internal_name = ref.native_key.value_or(ref.asset_id);
                }
                out.entries.push_back(
                    {ref, std::move(names), std::move(read_error), reusable_failure, internal_verified});
                if (progress) {
                    progress({"display_names_read", ref.source_path, out.entries.size(), targets.size()});
                }
            }
            std::set<const asset::ISourceLease *> verified;
            for (const auto &source : out.sources) {
                if (verified.insert(source.lease.get()).second && !source.lease->verify(operation_failure)) {
                    return false;
                }
            }
            operation_output = std::move(out);
            return true;
        }
    } // namespace
    std::unique_ptr<asset::ISourceDisplayNamesReader> open_composition_names(const source::SourceContext &installation,
        const ff::PackageLoader &packages,
        const std::shared_ptr<cache::ICache> &cache,
        std::shared_ptr<const ff::PackageGraph> prepared) {
        return std::make_unique<CompositionNames>(installation, packages, cache, std::move(prepared));
    }
    bool composition_display_names(const source::SourceContext &installation,
        std::span<const asset::DisplayNameTarget> targets,
        const catalog::IReferences &references,
        const ff::PackageLoader &packages,
        const std::shared_ptr<cache::ICache> &cache,
        asset::SourceDisplayNames &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        return open_composition_names(installation, packages, cache)
            ->read(targets, operation_output, operation_failure, stop, &references);
    }
} // namespace qcodex::asset_readers::ff25
