#include <qcodex/measurement/scope.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include "name_labels.hpp"
#include <charconv>
#include "fastfile/asset_directory.hpp"
#include "../name_exchange_rules.hpp"
#include <map>
#include <set>
#include <array>
#include <format>

namespace qcodex::asset_readers::ff25::native {
    namespace {
        constexpr std::uint64_t mask = 0x7fffffffffffffff;
        struct Labels {
            std::vector<names::IDictionary::LookupKey> keys;
            std::vector<std::optional<std::string> *> targets;
            std::vector<asset::LabelBaseline> baseline;
            void add(std::string_view text,
                std::optional<std::string> &target,
                asset::LabelTarget location,
                bool replace = false) {
                baseline.push_back({location, {}, target});
                if (target && !replace) {
                    return;
                }
                if (text.starts_with("0x") || text.starts_with("0X")) {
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
                baseline.back().key = key & 0x7fffffffffffffff;
                keys.push_back({location.kind == asset::LabelKind::bone ? "bone" : "asset", *baseline.back().key});
                targets.push_back(&target);
            }
            void bone(std::string_view identifier, std::optional<std::string> &name, std::uint32_t index) {
                add(identifier, name, {asset::LabelKind::bone, index}, true);
            }
            void skeleton(asset::SkeletonData &value) {
                for (std::uint32_t n = 0; n < value.bones.size(); ++n) {
                    auto &joint = value.bones[n];
                    bone(joint.identifier, joint.name, n);
                }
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
            bool publish(asset::SourceReceipt &receipt,
                const names::IDictionary &dictionary,
                diagnostics::Failure &operation_failure,
                std::stop_token cancel) {
                QCODEX_MEASURE_SCOPE(Ff25::ResolveNameLabels);
                receipt.label_baseline = std::move(baseline);
                qcodex::names::Snapshot snapshot;
                if (!dictionary.lookup(keys, snapshot, operation_failure, cancel)) {
                    return false;
                }
                receipt.name_dictionary = static_cast<const names::SnapshotState &>(snapshot);
                if (snapshot.names.size() != targets.size()) {
                    operation_failure = diagnostics::Failure{"name_dictionary_failed",
                        qcodex::localization::message(
                            "message.name-labels.dictionary_snapshot_result_count_differs_from_its_request")};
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
    bool audio_name_languages(std::uint64_t key,
        const names::IDictionary &dictionary,
        std::vector<AudioNameLanguage> &output,
        names::SnapshotState &state,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        std::vector<names::IDictionary::LookupKey> keys{{"asset", key & mask}};
        names::Snapshot snapshot;
        if (!dictionary.lookup(keys, snapshot, failure, stop)) {
            return false;
        }
        if (snapshot.names.size() != keys.size()) {
            failure = {"name_dictionary_failed", "Audio name lookup count differs from its request"};
            return false;
        }
        state = static_cast<const names::SnapshotState &>(snapshot);
        if (!snapshot.ready && !snapshot.error) {
            output.clear();
            return true;
        }
        if (snapshot.error) {
            failure = {snapshot.error->code, snapshot.error->message};
            return false;
        }
        std::set<std::pair<std::string, std::string>> matches;
        for (std::size_t index = 0; index < snapshot.names.size(); ++index) {
            const auto &known = snapshot.names[index];
            if (!known || (name_exchange::asset_hash(known->name) & mask) != keys[index].key) {
                continue;
            }
            std::string candidate = known->name;
            if ((name_exchange::asset_hash(candidate) & mask) != (key & mask)) {
                continue;
            }
            const auto separator = candidate.find_last_of('.');
            if (separator == std::string::npos) {
                continue;
            }
            const auto language = candidate.substr(separator + 1);
            if (language != "english" &&
                std::ranges::find(name_exchange::audio_languages, language) == name_exchange::audio_languages.end()) {
                continue;
            }
            matches.emplace(candidate, language);
        }
        std::vector<AudioNameLanguage> result;
        for (const auto &[name, language] : matches) {
            result.push_back({name, language});
        }
        state = static_cast<const names::SnapshotState &>(snapshot);
        output = std::move(result);
        return true;
    }
    bool name_labels(asset::SourceModel &value,
        const names::IDictionary &dictionary,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        Labels labels;
        labels.add(value.model.logical_key, value.model.name, {asset::LabelKind::root});
        if (value.model.skeleton) {
            labels.skeleton(*value.model.skeleton);
        }
        if (value.appearance) {
            labels.appearance(*value.appearance);
        }
        return labels.publish(value, dictionary, operation_failure, cancel);
    }
    bool name_labels(asset::SourceScene &value,
        const names::IDictionary &dictionary,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        Labels labels;
        if (value.appearance) {
            labels.appearance(*value.appearance);
        }
        return labels.publish(value, dictionary, operation_failure, cancel);
    }
    bool name_labels(asset::SourceGeometryPreview &value,
        const names::IDictionary &dictionary,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        Labels labels;
        std::optional<std::string> name;
        for (const auto &label : value.label_baseline) {
            if (label.target.kind == asset::LabelKind::root) {
                name = label.value;
                break;
            }
        }
        labels.add(value.scene.logical_key.empty() ? value.asset.native_key.value_or("") : value.scene.logical_key,
            name,
            {asset::LabelKind::root});
        if (value.skeleton) {
            labels.skeleton(*value.skeleton);
        }
        if (value.appearance) {
            labels.appearance(*value.appearance);
        }
        return labels.publish(value, dictionary, operation_failure, cancel);
    }
    bool name_labels(asset::SourceAnimation &value,
        const names::IDictionary &dictionary,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        Labels labels;
        labels.add(value.data.logical_key, value.data.name, {asset::LabelKind::root});
        auto &curves = value.data.animation.curves;
        for (std::uint32_t n = 0; n < curves.size(); ++n) {
            auto &bone = curves[n].bone;
            if (bone.identifier) {
                labels.bone(*bone.identifier, bone.name, n);
            }
        }
        return labels.publish(value, dictionary, operation_failure, cancel);
    }
    bool name_labels(asset::SourceSkeleton &value,
        const names::IDictionary &dictionary,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        Labels labels;
        labels.skeleton(value.skeleton);
        return labels.publish(value, dictionary, operation_failure, cancel);
    }
    bool name_labels(asset::SourceMaterial &value,
        const names::IDictionary &dictionary,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        Labels labels;
        labels.appearance(value.appearance);
        return labels.publish(value, dictionary, operation_failure, cancel);
    }
    bool name_labels(asset::SourceImage &value,
        const names::IDictionary &dictionary,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        Labels labels;
        labels.add(value.image.logical_key, value.image.name, {asset::LabelKind::root});
        return labels.publish(value, dictionary, operation_failure, cancel);
    }
} // namespace qcodex::asset_readers::ff25::native
