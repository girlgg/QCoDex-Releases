#include <qcodex/localization/message.hpp>
#include "domains.hpp"
#include "record.hpp"
#include "source_types.hpp"
#include "../native/native_export.hpp"
#include "../native/fastfile/zone/tables.hpp"
#include <algorithm>
#include <format>
#include <set>

namespace qcodex::asset_readers::ff25::catalog_detail {
    std::vector<asset::DomainDeclaration> domain_declarations() {
        using C = asset::DomainClass;
        using D = asset::DomainDeclaration;
        constexpr auto contract = "modules/asset-readers/layouts/ff25/src/catalog/domains.cpp";
        std::vector<D> result = {
            {"map",
                {"native:25:02dbd7a1"},
                {C::wired, C::unsupported, C::raw_only},
                contract,
                qcodex::localization::message(
                    "message.domains.approximate_scene_preview_missing_partitions_and_unverified_channels_retain_diagnostics_only_native_serialized")},
            {"composite_model", {"native:25:f2af5147"}, {C::wired, C::unsupported, C::raw_only}, contract, {}},
            {"model", {"native:25:ddc67364"}, {C::wired, C::wired, C::wired}, contract, {}},
            {"material",
                {"native:25:d2e4d060"},
                {C::wired, C::wired, C::wired},
                contract,
                qcodex::localization::message(
                    "message.domains.the_material_writer_uses_original_slots_and_images_unverified_states_retain_diagnostics")},
            {"image", {"native:25:b35135fa"}, {C::wired, C::wired, C::wired}, contract, {}},
            {"animation",
                {"native:25:622d3ebe"},
                {C::wired, C::wired, C::raw_only},
                contract,
                qcodex::localization::message(
                    "message.domains.fbx_gltf_require_explicit_complete_skeleton_binding_references_provide_only_the_root_node")},
            {"audio",
                {"native:25:91df41b0"},
                {C::wired, C::wired, C::raw_only},
                contract,
                qcodex::localization::message(
                    "message.domains.wav_flac_use_source_pcm_references_provide_only_the_root_node")},
            {"assembly",
                {"native:25:bd087a40",
                    "native:25:fbd4eefd",
                    "native:25:8b3aa710",
                    "native:25:6f332041",
                    "native:25:93438d7c",
                    "native:25:a5cb7c68",
                    "native:25:90ef0ef9"},
                {C::raw_only, C::unsupported, C::raw_only},
                contract,
                qcodex::localization::message("ui.DataPreview.title")}};
        std::set<std::string> claimed;
        for (const auto &domain : result) {
            claimed.insert(domain.type_ids.begin(), domain.type_ids.end());
        }
        D data{"data",
            {"native:25:35ad7ff9",
                "native:25:8bb5fcda",
                "native:25:17ff50d1",
                "native:25:2a8801fa",
                "native:25:fc868746",
                "native:25:60e3b3c5"},
            {C::wired, C::raw_only, C::raw_only},
            contract,
            qcodex::localization::message("ui.DataPreview.title")};
        claimed.insert(data.type_ids.begin(), data.type_ids.end());
        D map{"map-data",
            {},
            {C::unsupported, C::unsupported, C::raw_only},
            contract,
            qcodex::localization::message(
                "message.domains.auxiliary_map_records_have_no_scene_preview_or_format_conversion_native_extraction_may")};
        D vfx{"vfx",
            {},
            {C::unsupported, C::unsupported, C::raw_only},
            contract,
            qcodex::localization::message(
                "message.domains.emission_timing_runtime_semantics_are_unverified_effect_preview_is_unavailable_native_extraction_may")};
        D bounded{"p0-bounded",
            {},
            {C::raw_only, C::wired, C::raw_only},
            contract,
            qcodex::localization::message(
                "message.domains.bodies_of_verified_size_support_bounded_inspection_and_complete_raw_byte_export_unknown")};
        D rest{"longtail",
            {},
            {C::raw_only, C::raw_only, C::raw_only},
            contract,
            qcodex::localization::message(
                "message.domains.preview_is_limited_to_8192_bytes_only_verified_materialized_ranges_can_be_extracted")};
        D rejected{"native-rejected",
            {},
            {C::raw_only, C::unsupported, C::raw_only},
            contract,
            qcodex::localization::message(
                "message.domains.the_native_loader_rejects_body_reads_export_is_unsupported")};
        struct Entry {
            std::uint32_t hash, kind;
            std::string_view name, domain;
            std::uint32_t size;
            bool preview;
        };
        constexpr Entry entries[] = {
#include "record_types.inc"
        };
        for (const auto &entry : entries) {
            auto type = std::format("native:25:{:08x}", entry.hash);
            if (!claimed.insert(type).second) {
                continue;
            }
            // These six rejected pool identities are independent of preview bindings.
            const bool native_rejected = native::fastfile::zone::rejects_top_level(entry.kind);
            auto *domain = native_rejected                                 ? &rejected
                : (entry.name == "mapinfo" || entry.domain == "owned:map") ? &map
                : entry.domain == "owned:vfx"                              ? &vfx
                : entry.size                                               ? &bounded
                                                                           : &rest;
            if (domain != &rejected && domain->capability.preview == C::unsupported &&
                (data_record_type(entry.hash) || bounded_record_data_type(entry.hash) ||
                    observed_record_type(entry.hash))) {
                domain = &data;
            }
            domain->type_ids.push_back(std::move(type));
        }
        for (auto *domain : {&data, &map, &vfx, &bounded, &rest, &rejected}) {
            if (!domain->type_ids.empty()) {
                result.push_back(std::move(*domain));
            }
        }
        // A public type name alone grants no content capability. Keep every
        // declared type owned even when it has no record/content binding yet.
        D declared_only{"declared-only",
            {},
            {C::unsupported, C::unsupported, C::unsupported},
            contract,
            qcodex::localization::message("message.domains.declared_type_has_no_content_binding")};
        for (const auto &entry : source_types) {
            auto type = std::format("native:25:{:08x}", entry.hash);
            if (claimed.insert(type).second) {
                declared_only.type_ids.push_back(std::move(type));
            }
        }
        if (!declared_only.type_ids.empty()) {
            result.push_back(std::move(declared_only));
        }
        // Original extraction is registered independently from content conversion.
        for (auto &domain : result) {
            for (const auto &entry : entries) {
                if (native::native_export_type(entry.hash) &&
                    std::ranges::find(domain.type_ids, std::format("native:25:{:08x}", entry.hash)) !=
                        domain.type_ids.end()) {
                    domain.capability.export_data = C::wired;
                    break;
                }
            }
        }
        return result;
    }
}
