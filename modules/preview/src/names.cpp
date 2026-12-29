#include <qcodex/localization/message.hpp>
#include "runtime.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <map>
#include <tuple>

namespace qcodex::preview {
    bool Service::refresh_names(const source::SourceContext &installation,
        const Source &input,
        std::shared_ptr<const NameView> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!verify_source(input, operation_failure)) {
            return false;
        }

        std::vector<std::tuple<asset::AssetRef, const asset::SourceReceipt *, std::optional<std::uint32_t>>> sources;
        std::map<std::pair<std::string, std::optional<std::uint32_t>>, std::size_t> positions;
        const auto add = [&](const auto &source) -> bool {
            std::optional<std::uint32_t> lod;
            if constexpr (requires { source->model.selected_lod; }) {
                lod = source->model.selected_lod;
            } else if constexpr (requires { source->selected_lod; }) {
                lod = source->selected_lod;
            }
            const auto [at, inserted] = positions.emplace(std::pair{source->asset.asset_id, lod}, sources.size());
            if (inserted) {
                sources.emplace_back(source->asset, source.get(), lod);
            } else if (std::get<0>(sources[at->second]) != source->asset) {
                operation_failure = diagnostics::Failure{"source_changed",
                    qcodex::localization::message(
                        "message.names.derived_name_inputs_include_different_source_revisions_of_the_same_asset")};
                return false;
            }
            return true;
        };
        if (!std::visit([&](const auto &source) -> bool {
            if constexpr (requires { source->asset; }) {
                if (!add(source)) {
                    return false;
                }
            } else if constexpr (requires { source->parts; }) {
                for (const auto &part : source->parts) {
                    if (!part.visit(add)) {
                        return false;
                    }
                }
            } else {
                for (const auto &object : source->sources) {
                    for (const auto &part : object.model->parts) {
                        if (!part.visit(add)) {
                            return false;
                        }
                    }
                }
            }
            return true;
        }, input)) {
            return false;
        }

        auto result = std::make_shared<NameView>();
        std::vector<names::IDictionary::LookupKey> keys;
        struct Target {
            std::size_t source, label;
        };
        std::vector<Target> targets;
        for (const auto &[ref, receipt, lod] : sources) {
            catalog::CatalogEntry entry;
            if (!core->validate(installation, ref, entry, operation_failure, stop)) {
                return false;
            }
            if (!receipt->lease->verify(operation_failure)) {
                return false;
            }

            SourceLabels labels{ref, entry.name, {}, lod};
            labels.display_names = entry.display_names;
            labels.labels.reserve(receipt->label_baseline.size());
            for (const auto &base : receipt->label_baseline) {
                if (base.key) {
                    keys.push_back({base.target.kind == asset::LabelKind::bone ? "bone"
                            : receipt->label_domain.empty()                    ? "asset"
                                                                               : receipt->label_domain,
                        *base.key});
                    targets.push_back({result->sources.size(), labels.labels.size()});
                }
                labels.labels.push_back({base.target, base.value});
            }
            result->sources.push_back(std::move(labels));
        }
        qcodex::names::Snapshot snapshot;
        if (!core->dictionary.lookup(keys, snapshot, operation_failure, stop)) {
            return false;
        }
        result->dictionary = static_cast<const names::SnapshotState &>(snapshot);
        if (snapshot.names.size() != keys.size()) {
            operation_failure = diagnostics::Failure{"name_dictionary_failed",
                qcodex::localization::message("message.names.dictionary_lookup_count_differs_from_preview_labels")};
            return false;
        }
        if (snapshot.ready && !snapshot.error) {
            for (std::size_t n = 0; n < keys.size(); ++n) {
                if (snapshot.names[n] && !snapshot.names[n]->name.empty()) {
                    result->sources[targets[n].source].labels[targets[n].label].value = snapshot.names[n]->name;
                }
            }
        }
        for (auto &labels : result->sources) {
            names::ResolvedName native;
            if (!core->catalog_service.asset_names(
                    installation, labels.asset.asset_id, native, operation_failure, stop)) {
                return false;
            }
            for (auto &label : labels.labels) {
                if (label.target.kind == asset::LabelKind::root) {
                    if (native.display_name) {
                        label.value = native.display_name;
                    }
                    if (label.value) {
                        labels.display_name = *label.value;
                    }
                }
            }
            if (native.display_name) {
                labels.display_name = *native.display_name;
            }
            catalog::CatalogEntry read_1;
            if (!core->validate(installation, labels.asset, read_1, operation_failure, stop)) {
                return false;
            }
            (void)std::move(read_1);
        }
        if (!verify_source(input, operation_failure)) {
            return false;
        }

        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        names::Snapshot latest;
        if (!core->dictionary.snapshot({}, latest, operation_failure, stop)) {
            return false;
        }
        if (latest.identity != result->dictionary.identity) {
            operation_failure = {"name_source_changed", "Dictionary changed while preparing preview labels"};
            return false;
        }
        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::preview
