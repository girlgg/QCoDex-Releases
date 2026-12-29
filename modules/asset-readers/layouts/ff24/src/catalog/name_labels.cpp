#include <qcodex/localization/message.hpp>
// Frozen iw24/names/projection.rs: preserve native labels; no bone dictionary.
#include "name_labels.hpp"
#include "../name_rules.hpp"
#include <charconv>

namespace qcodex::asset_readers::ff24::catalog_detail {
    namespace {
        struct Labels {
            std::vector<names::IDictionary::LookupKey> keys;
            std::vector<std::optional<std::string> *> targets;
            std::vector<asset::LabelBaseline> baseline;
            void add(std::string_view text, std::optional<std::string> &value, asset::LabelTarget target) {
                baseline.push_back({target, {}, value});
                if (value) {
                    return;
                }
                if (text.starts_with("0x")) {
                    text.remove_prefix(2);
                }
                if (text.empty() || text.size() > 16) {
                    return;
                }
                std::uint64_t key = 0;
                const auto parsed = std::from_chars(text.data(), text.data() + text.size(), key, 16);
                if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size()) {
                    return;
                }
                baseline.back().key = key & name_rules::mask;
                keys.push_back({"native:24:asset", *baseline.back().key});
                targets.push_back(&value);
            }
            void appearance(asset::AppearanceData &value) {
                for (std::uint32_t n = 0; n < value.materials.size(); ++n) {
                    auto &m = value.materials[n];
                    add(m.logical_key, m.name, {asset::LabelKind::material, n});
                }
                for (std::uint32_t n = 0; n < value.images.size(); ++n) {
                    auto &i = value.images[n];
                    add(i.description.logical_key, i.description.name, {asset::LabelKind::image, n});
                }
            }
            bool publish(asset::SourceReceipt &source,
                const names::IDictionary &dictionary,
                diagnostics::Failure &operation_failure,
                std::stop_token stop) {
                source.label_domain = "native:24:asset";
                source.label_baseline = std::move(baseline);
                qcodex::names::Snapshot snapshot;
                if (!dictionary.lookup(keys, snapshot, operation_failure, stop)) {
                    return false;
                }
                source.name_dictionary = static_cast<const names::SnapshotState &>(snapshot);
                if (snapshot.names.size() != targets.size()) {
                    operation_failure = diagnostics::Failure{"name_dictionary_failed",
                        qcodex::localization::message(
                            "message.name-labels.iw_ff24_name_snapshot_count_differs_from_the_request")};
                    return false;
                }
                if (!snapshot.ready || snapshot.error) {
                    return true;
                }
                for (std::size_t n = 0; n < targets.size(); ++n) {
                    if (snapshot.names[n] && !snapshot.names[n]->name.empty()) {
                        *targets[n] = snapshot.names[n]->name;
                    }
                }

                return true;
            }
        };
    } // namespace
    bool name_labels(asset::SourceAnimation &source,
        const names::IDictionary &dictionary,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        Labels labels;
        labels.add(source.data.logical_key, source.data.name, {asset::LabelKind::root});
        return labels.publish(source, dictionary, failure, stop);
    }
    bool name_labels(asset::SourceScene &source,
        const names::IDictionary &dictionary,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        Labels labels;
        if (source.appearance) {
            labels.appearance(*source.appearance);
        }
        return labels.publish(source, dictionary, operation_failure, stop);
    }
    bool name_labels(asset::SourceModel &source,
        const names::IDictionary &dictionary,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        Labels labels;
        labels.add(source.model.logical_key, source.model.name, {asset::LabelKind::root});
        if (source.appearance) {
            labels.appearance(*source.appearance);
        }
        return labels.publish(source, dictionary, operation_failure, stop);
    }
    bool name_labels(asset::SourceImage &source,
        const names::IDictionary &dictionary,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        Labels labels;
        labels.add(source.image.logical_key, source.image.name, {asset::LabelKind::root});
        return labels.publish(source, dictionary, operation_failure, stop);
    }
    bool name_labels(asset::SourceMaterial &source,
        const names::IDictionary &dictionary,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        Labels labels;
        labels.appearance(source.appearance);
        return labels.publish(source, dictionary, operation_failure, stop);
    }
} // namespace qcodex::asset_readers::ff24::catalog_detail
