#include <qcodex/localization/message.hpp>
#include "materials.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <format>
#include <algorithm>

namespace qcodex::asset_readers::ff25::native {
    bool MaterialReader::bind_image_references(
        const std::function<bool(View, std::optional<asset::AssetRef> &, diagnostics::Failure &)> &lookup,
        std::vector<asset::AssetRef> &dependencies,
        diagnostics::Failure &failure) {
        for (const auto &[view, index] : images) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            std::optional<asset::AssetRef> reference;
            diagnostics::Failure unavailable;
            if (!lookup(view, reference, unavailable)) {
                if (unavailable.kind == diagnostics::FailureKind::cancelled || unavailable.code == "source_changed") {
                    failure = std::move(unavailable);
                    return false;
                }
                continue;
            }
            if (reference) {
                result.images[index].source_asset_id = reference->asset_id;
                if (std::ranges::find(dependencies, *reference) == dependencies.end()) {
                    dependencies.push_back(std::move(*reference));
                }
            }
        }
        return true;
    }

    bool MaterialReader::references(const asset::AssetRef &root,
        std::uint64_t ordinal_base,
        std::string part,
        bool model_slots,
        asset::ReferenceDiscovery &operation_output,
        diagnostics::Failure &operation_failure) const {
        asset::ReferenceDiscovery result;
        result.reader = "ff25-material-references-2";
        result.part = std::move(part);
        result.coverage = qcodex::localization::message(
            "message.material-references.model_material_slots_and_material_image_slots_read_for_the_loaded_lod_other");
        const auto prefix = root.asset_id + ":" + root.source_revision + ":" + result.part;
        result.nodes.push_back({root.asset_id, "", "", "", {}, {root.ordinal}});
        std::map<std::uint32_t, std::string> material_ids, image_ids;
        std::size_t occurrence_count = 0;
        const auto collect = [&](const auto &entries,
                                 std::uint32_t kind,
                                 std::string_view type,
                                 auto &ids,
                                 diagnostics::Failure &operation_failure) -> bool {
            for (const auto &[view, index] : entries) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto key = kind == 10 ? this->result.materials.at(index).logical_key
                                            : this->result.images.at(index).description.logical_key;
                asset::DiscoveredReferenceNode node{std::format("{}:{}:{}:{}", prefix, kind, index, key),
                    key,
                    kind == 10 ? "material" : "image",
                    std::string(type),
                    qcodex::localization::message(
                        "message.material-references.offline_references_read_target_occurrence_is_not_uniquely_located_in_the_current_input"),
                    {}};
                if (!graph.asset_reference(view, node.asset, operation_failure)) {
                    return false;
                }
                if (node.asset) {
                    node.diagnostic.reset();
                }
                for (const auto &record : graph.zones().front().session->records()) {
                    if (!node.asset && record.kind == kind && record.header == view) {
                        if (++occurrence_count > 100'000) {
                            operation_failure = diagnostics::Failure{"resource_limit",
                                qcodex::localization::message(
                                    "message.material-references.reference_occurrence_lookup_exceeds_original_limit")};
                            return false;
                        }
                        node.ordinals.push_back(ordinal_base + record.ordinal);
                    }
                }
                if (root.type_id == type && std::ranges::find(node.ordinals, root.ordinal) != node.ordinals.end()) {
                    ids.emplace(index, root.asset_id);
                } else {
                    ids.emplace(index, node.id);
                    result.nodes.push_back(std::move(node));
                }
            }
            return true;
        };
        if (!collect(this->materials, 10, "native:25:d2e4d060", material_ids, operation_failure)) {
            return false;
        }

        if (!collect(this->images, 14, "native:25:b35135fa", image_ids, operation_failure)) {
            return false;
        }

        const auto missing =
            [&](const std::string &from, std::string field, const std::optional<asset::DataDiagnostic> &diagnostic) {
            const auto id = prefix + ":missing:" + from + ":" + field;
            result.nodes.push_back({id,
                "Unresolved reference",
                "unresolved",
                "",
                diagnostic ? diagnostic->message
                           : qcodex::localization::message("message.material-references.empty_reference"),
                {}});
            result.edges.push_back({from, id, std::move(field), "reference"});
        };
        if (model_slots) {
            for (std::size_t i = 0; i < this->result.model_slots.size(); ++i) {
                const auto &binding = this->result.model_slots[i];
                if (binding.diagnostic && binding.diagnostic->code == "unselected_lod") {
                    continue;
                }
                const auto field = std::format("material_slots[{}]", i);
                if (binding.material && material_ids.contains(*binding.material)) {
                    result.edges.push_back({root.asset_id, material_ids.at(*binding.material), field, "reference"});
                } else {
                    missing(root.asset_id, field, binding.diagnostic);
                }
            }
        }
        for (std::size_t i = 0; i < this->result.materials.size(); ++i) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto &from = material_ids.at(static_cast<std::uint32_t>(i));
            for (const auto &binding : this->result.materials[i].texture_slots) {
                const auto field = std::format("image_slots[{}]", binding.index);
                if (binding.image && image_ids.contains(*binding.image)) {
                    result.edges.push_back({from, image_ids.at(*binding.image), field, "reference"});
                } else {
                    missing(from, field, binding.diagnostic);
                }
            }
        }
        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native
