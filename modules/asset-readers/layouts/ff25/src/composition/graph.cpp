#include <qcodex/localization/message.hpp>
// The independent inspection graph records composition without granting native draw or DObj authority.
#include "graph.hpp"
#include <qcodex/asset_readers/ff25/composition.hpp>
#include "../formats/ff25.hpp"
#include "../name_exchange_rules.hpp"
#include "../native/fastfile/package.hpp"
#include <qcodex/io/path.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <Windows.h>
#include <charconv>
#include <format>
#include <set>

namespace qcodex::asset_readers::ff25::graph {
    namespace {
        constexpr std::uint64_t mask = 0x7fffffffffffffff;
        constexpr std::array<GraphSlot, 6> skin_slots = {GraphSlot::head,
            GraphSlot::head_frontend,
            GraphSlot::body,
            GraphSlot::body_frontend,
            GraphSlot::viewhands,
            GraphSlot::viewlegs};
        bool whitespace(wchar_t c) {
            return c >= 9 && c <= 13 || c == 32 || c == 0x85 || c == 0xa0 || c == 0x1680 ||
                c >= 0x2000 && c <= 0x200a || c == 0x2028 || c == 0x2029 || c == 0x202f || c == 0x205f || c == 0x3000;
        }
        bool normalized_key(
            std::string_view key, std::string &operation_output, diagnostics::Failure &operation_failure) {
            std::string value;
            if (!trim(key, value, operation_failure)) {
                return false;
            }
            if (value.starts_with("0x")) {
                value.erase(0, 2);
            }
            for (auto &c : value) {
                if (c >= 'A' && c <= 'Z') {
                    c = char(c + 32);
                }
            }
            operation_output = std::move(value);
            return true;
        }
        std::string skin_field(GraphSlot slot) {
            switch (slot) {
            case GraphSlot::head:
                return "+0x30";
            case GraphSlot::head_frontend:
                return "+0x38";
            case GraphSlot::body:
                return "+0x40";
            case GraphSlot::body_frontend:
                return "+0x48";
            case GraphSlot::viewhands:
                return "+0x50";
            case GraphSlot::viewlegs:
                return "+0x58";
            default:
                return "+0x??";
            }
        }
        bool present(
            const std::optional<std::string> &value, bool &operation_output, diagnostics::Failure &operation_failure) {
            bool condition_read_2 = static_cast<bool>(value);
            if (condition_read_2) {
                std::string read_1;
                if (!trim(*value, read_1, operation_failure)) {
                    return false;
                }
                condition_read_2 = static_cast<bool>(!std::move(read_1).empty());
            }
            operation_output = std::move(condition_read_2);
            return true;
        }
        bool sister(std::string_view name,
            std::string_view family,
            std::optional<std::string> &operation_output,
            diagnostics::Failure &operation_failure) {
            std::string folded;
            if (!lower(name, folded, operation_failure)) {
                return false;
            }
            if (!folded.starts_with("rex_head_mp_")) {
                operation_output = std::optional<std::string>{};
                return true;
            }
            std::string_view tail(folded);
            tail.remove_prefix(12);
            if (tail.ends_with("_1_1_base")) {
                tail.remove_suffix(9);
            } else if (tail.ends_with("_1_1")) {
                tail.remove_suffix(4);
            } else {
                operation_output = std::optional<std::string>{};
                return true;
            }
            if (tail.empty()) {
                operation_output = std::optional<std::string>{};
                return true;
            }
            operation_output = std::string(family) + std::string(tail) + "_1_1";
            return true;
        }
        struct Tags {
            std::vector<std::uint64_t> all, roots;
        };
        void edges(std::vector<GraphEdge> &result,
            std::uint32_t from,
            std::uint32_t to,
            EdgeKind kind,
            std::span<const std::uint64_t> source,
            std::span<const std::uint64_t> target) {
            const std::set<std::uint64_t> targets(target.begin(), target.end());
            std::set<std::uint64_t> seen;
            for (const auto tag : source) {
                if (targets.contains(tag) && seen.insert(tag).second) {
                    result.push_back({from, to, kind, hex(tag)});
                }
            }
        }
    } // namespace
    bool trim(std::string_view value, std::string &operation_output, diagnostics::Failure &operation_failure) {
        std::wstring wide;
        if (!io::decode_utf8(value, wide, operation_failure)) {
            return false;
        }
        std::size_t first = 0, last = wide.size();
        while (first < last && whitespace(wide[first])) {
            ++first;
        }
        while (last > first && whitespace(wide[last - 1])) {
            --last;
        }
        std::string read_1;
        if (!io::encode_utf16(std::wstring_view(wide).substr(first, last - first), read_1, operation_failure)) {
            return false;
        }
        operation_output = std::move(read_1);
        return true;
    }
    bool lower(std::string_view value, std::string &operation_output, diagnostics::Failure &operation_failure) {
        if (value.empty()) {
            operation_output = std::string{};
            return true;
        }
        std::wstring wide;
        if (!io::decode_utf8(value, wide, operation_failure)) {
            return false;
        }
        const auto count = LCMapStringEx(LOCALE_NAME_INVARIANT,
            LCMAP_LOWERCASE,
            wide.data(),
            static_cast<int>(wide.size()),
            nullptr,
            0,
            nullptr,
            nullptr,
            0);
        if (count <= 0) {
            operation_failure = diagnostics::Failure{"invalid_arguments",
                qcodex::localization::message("message.graph.could_not_lowercase_composition_reference")};
            return false;
        }
        std::wstring result(static_cast<std::size_t>(count), L'\0');
        LCMapStringEx(LOCALE_NAME_INVARIANT,
            LCMAP_LOWERCASE,
            wide.data(),
            static_cast<int>(wide.size()),
            result.data(),
            count,
            nullptr,
            nullptr,
            0);
        std::string read_1;
        if (!io::encode_utf16(result, read_1, operation_failure)) {
            return false;
        }
        operation_output = std::move(read_1);
        return true;
    }
    std::string hex(std::uint64_t value) {
        return std::format("{:016x}", value);
    }
    std::optional<std::uint64_t> hash_literal(std::string_view text, bool prefix) {
        if (prefix && text.starts_with("0x")) {
            text.remove_prefix(2);
        }
        if (text.starts_with('+')) {
            text.remove_prefix(1);
        }
        if (text.empty()) {
            return {};
        }
        std::uint64_t value = 0;
        const auto result = std::from_chars(text.data(), text.data() + text.size(), value, 16);
        return result.ec == std::errc{} && result.ptr == text.data() + text.size() ? std::optional{value}
                                                                                   : std::nullopt;
    }
    bool Lookup::model(std::string_view name,
        std::optional<catalog::CatalogEntry> &operation_output,
        diagnostics::Failure &operation_failure) {
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        catalog::CatalogQuery query;
        query.type_ids = {"native:25:ddc67364"};
        const auto hash = name_exchange::asset_hash(name);
        const auto expected = hex(hash & mask);
        query.name_key = catalog::NameKeyFilter{"asset", expected, 63};
        query.limit = 2;
        catalog::CatalogPage page;
        if (!view.query(page, operation_failure, query)) {
            return false;
        }
        std::optional<catalog::CatalogEntry> match;
        for (const auto &entry : page.entries) {
            if (entry.ref.type_id == "native:25:ddc67364") {
                catalog::CatalogEntry found_value;
                if (diagnostics::Failure found_failure; !view.asset(entry.ref.asset_id, found_value, found_failure)) {
                    if (found_failure.kind == diagnostics::FailureKind::cancelled ||
                        found_failure.code == "source_changed") {
                        operation_failure = found_failure;
                        return false;
                    }
                    continue;
                }
                auto detail = std::move(found_value);
                if (detail.ref.native_key) {
                    std::string key;
                    if (!normalized_key(*detail.ref.native_key, key, operation_failure)) {
                        return false;
                    }
                    if (key == expected) {
                        if (match) {
                            operation_failure = {"ambiguous_reference",
                                "Model name key matches multiple catalog occurrences without a proven source selection"};
                            return false;
                        }
                        match = std::move(detail);
                    }
                }
            }
        }
        if (match) {
            assets[match->ref.asset_id] = match->ref;
        }
        operation_output = std::move(match);
        return true;
    }
    bool Lookup::attachment(std::string_view name,
        std::optional<catalog::CatalogEntry> &operation_output,
        diagnostics::Failure &operation_failure) {
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        catalog::CatalogQuery query;
        query.text = name;
        query.limit = 16;
        catalog::CatalogPage page;
        if (!view.query(page, operation_failure, query)) {
            return false;
        }
        for (const auto &entry : page.entries) {
            if (entry.name == name) {
                catalog::CatalogEntry found_value;
                if (diagnostics::Failure found_failure; !view.asset(entry.ref.asset_id, found_value, found_failure)) {
                    if (found_failure.kind == diagnostics::FailureKind::cancelled ||
                        found_failure.code == "source_changed") {
                        operation_failure = found_failure;
                        return false;
                    }
                    continue;
                }
                auto detail = std::move(found_value);
                assets[detail.ref.asset_id] = detail.ref;
                operation_output = std::optional{std::move(detail)};
                return true;
            }
        }
        operation_output = std::optional<catalog::CatalogEntry>{};
        return true;
    }
    bool Lookup::node(GraphSlot slot,
        std::string reference,
        std::string provenance,
        GraphNode &operation_output,
        diagnostics::Failure &operation_failure) {
        GraphNode result;
        result.slot = slot;
        result.reference = std::move(reference);
        result.provenance = std::move(provenance);
        std::string name;
        if (!trim(result.reference, name, operation_failure)) {
            return false;
        }

        std::optional<catalog::CatalogEntry> model_match;
        if (!model(name, model_match, operation_failure)) {
            return false;
        }
        if (const auto found = std::move(model_match)) {
            result.status = ComponentStatus::resolved;
            result.name = name;
            result.asset_id = found->ref.asset_id;
            result.logical_key = found->ref.native_key;
        } else {
            result.status = ComponentStatus::missing_definition;
            const auto read_2 = name_exchange::asset_hash(name);
            result.diagnostic = asset::DataDiagnostic{"asset_not_registered",
                qcodex::localization::message(
                    "message.graph.model_iw63_0x_is_not_registered_in_the_local_catalog_slot_preserved_without",
                    {name, hex(read_2 & mask)})};
        }

        operation_output = std::move(result);
        return true;
    }
    bool skins(const GraphRequest &request,
        Lookup &lookup,
        std::vector<SkinVariant> &operation_output,
        diagnostics::Failure &operation_failure) {
        bool read_1;
        if (!present(request.skin, read_1, operation_failure)) {
            return false;
        }
        if (!read_1) {
            operation_output = std::vector<SkinVariant>{};
            return true;
        }

        std::string name;
        if (!trim(*request.skin, name, operation_failure)) {
            return false;
        }
        std::string_view digits(name);
        if (digits.starts_with("0x")) {
            digits.remove_prefix(2);
        }
        const bool identity =
            !digits.empty() && digits.size() <= 16 && std::ranges::all_of(digits, [](unsigned char c) {
            return c >= '0' && c <= '9' || c >= 'a' && c <= 'f' || c >= 'A' && c <= 'F';
        });
        SkinVariant result;
        if (identity) {
            result.identity = name;
        } else {
            const auto read_2 = name_exchange::asset_hash(name);
            result.identity = hex(read_2 & mask);
        }
        if (!identity) {
            result.name = name;
        }
        for (const auto slot : skin_slots) {
            SkinComponentRef component;
            component.slot = slot;
            if (identity) {
                component.status = ComponentStatus::missing_definition;
                component.diagnostic = asset::DataDiagnostic{"operatorskin_body_not_decodable",
                    qcodex::localization::message(
                        "message.graph.this_composition_graph_branch_does_not_implement_operatorskin_212_body_reading_slot_preserved")};
            } else {
                std::optional<std::string> candidate;
                if (slot == GraphSlot::head) {
                    candidate = name;
                } else if (slot == GraphSlot::body) {
                    std::optional<std::string> read_3;
                    if (!sister(name, "rex_body_mp_", read_3, operation_failure)) {
                        return false;
                    }
                    candidate = std::move(read_3);
                } else if (slot == GraphSlot::viewhands) {
                    std::optional<std::string> read_4;
                    if (!sister(name, "rex_vm_arms_mp_", read_4, operation_failure)) {
                        return false;
                    }
                    candidate = std::move(read_4);
                }
                if (candidate) {
                    component.reference = *candidate;
                    std::optional<catalog::CatalogEntry> read_5;
                    if (!lookup.model(*candidate, read_5, operation_failure)) {
                        return false;
                    }
                    if (std::move(read_5)) {
                        component.name = *candidate;
                        component.status = ComponentStatus::resolved;
                    } else {
                        component.status = ComponentStatus::unresolved;
                        component.diagnostic = asset::DataDiagnostic{"derived_reference_unverified",
                            qcodex::localization::message(
                                "message.graph.naming_family_candidates_did_not_pass_exact_name_and_iw63_key_verification_in")};
                    }

                } else {
                    component.status = ComponentStatus::missing_definition;
                    component.diagnostic = asset::DataDiagnostic{"component_reference_unproven",
                        qcodex::localization::message(
                            "message.graph.the_slot_s_fe_consumer_or_viewlegs_naming_is_unverified_no_candidates_can")};
                }
            }
            result.components.push_back(std::move(component));
        }
        operation_output = std::vector<SkinVariant>{std::move(result)};
        return true;
    }
    namespace {
        class CompositionGraph final : public ICompositionGraph {
        public:
            explicit CompositionGraph(const catalog::Service &catalog) : catalog(catalog) {}
            source::FormatIdentity identity() const {
                return native::fastfile::source_description().identity;
            }
            bool supports(const source::FormatIdentity &value) const override {
                return value == identity();
            }
            bool compose(const source::SourceContext &installation,
                const GraphRequest &request,
                GraphSnapshot &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop) const override {
                if (!formats::validate_source_context(installation, operation_failure)) {
                    return false;
                }

                if (installation.identity != identity()) {
                    operation_failure = diagnostics::Failure{"unsupported_composition_build",
                        qcodex::localization::message(
                            "message.graph.this_build_has_no_implemented_composition_graph_rules")};
                    return false;
                }
                if (request.root.empty() || request.resource_id.empty()) {
                    operation_failure = diagnostics::Failure{"invalid_arguments",
                        qcodex::localization::message("message.graph.composition_request_requires_game_and_root")};
                    return false;
                }
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                catalog::ReadSession view;
                if (!this->catalog.read_session(installation, view, operation_failure, stop)) {
                    return false;
                }
                Lookup lookup{view, stop, {}};
                GraphSnapshot out;
                out.resource_id = request.resource_id;
                out.root = request.root;
                out.operator_ref = request.operator_ref;
                out.skin = request.skin;
                out.blueprint = blueprint_blocked();
                out.camo = camo_blocked();
                out.dual_wield = dual_wield_blocked();
                std::vector<GraphNode> imported;
                if (request.blueprint) {
                    BlueprintImport input_input_value;
                    if (!import_blueprint(*request.blueprint, input_input_value, operation_failure, stop)) {
                        return false;
                    }
                    auto input = std::move(input_input_value);
                    out.input_leases.push_back(input.lease);
                    BlueprintProven proven;
                    proven.imported = input.imported;
                    proven.provenance = input.provenance;
                    if (!input.imported) {
                        proven.diagnostics.push_back({"blueprint_no_importable_reference",
                            qcodex::localization::message(
                                "message.graph.blueprint_produced_no_importable_reference_entries",
                                {input.type, input.owner, input.entry_count})});
                    }
                    if (input.slot_unset) {
                        proven.diagnostics.push_back({"blueprint_slot_unset",
                            qcodex::localization::message(
                                "message.graph.attachmentblueprint_has_unconfigured_kind5_slots",
                                {input.owner, input.slot_unset})});
                    }
                    if (input.non_string_entries) {
                        proven.diagnostics.push_back({"blueprint_entry_non_string",
                            qcodex::localization::message(
                                "message.graph.attachmentblueprint_has_non_string_property_entries_registered_but_not_imported",
                                {input.owner, input.non_string_entries})});
                    }
                    out.diagnostics.insert(out.diagnostics.end(), proven.diagnostics.begin(), proven.diagnostics.end());
                    for (const auto &spec : input.nodes) {
                        GraphNode node;
                        if (!spec.attachment_owner) {
                            GraphNode read_1_input_value;
                            if (!lookup.node(GraphSlot::attachment,
                                    spec.reference,
                                    spec.provenance,
                                    read_1_input_value,
                                    operation_failure)) {
                                return false;
                            }
                            auto read_1 = std::move(read_1_input_value);
                            node = std::move(read_1);
                            if (node.status == ComponentStatus::missing_definition) {
                                node.diagnostic = asset::DataDiagnostic{"blueprint_model_not_locatable",
                                    qcodex::localization::message(
                                        "message.graph.blueprint_model_failed_exact_name_and_iw63_key_verification_in_the_catalog_slot")};
                            }
                        } else {
                            node.slot = GraphSlot::attachment;
                            node.reference = spec.reference;
                            node.provenance = spec.provenance;
                            node.status = ComponentStatus::missing_definition;
                            const auto name =
                                "attachment_global_stream_mp.ff_" + std::to_string(*spec.attachment_owner);
                            if (diagnostics::Failure read_attempt_2_failure; ![&]() -> bool {
                                std::optional<catalog::CatalogEntry> found;
                                if (!lookup.attachment(name, found, read_attempt_2_failure)) {
                                    return false;
                                }
                                if (found && found->ref.ordinal == *spec.attachment_owner) {
                                    node.status = ComponentStatus::resolved;
                                    node.name = found->name;
                                    node.asset_id = found->ref.asset_id;
                                }
                                return true;
                            }()) {
                                const auto &issue = read_attempt_2_failure;
                                if (issue.kind == diagnostics::FailureKind::cancelled ||
                                    issue.code == "source_changed") {
                                    operation_failure = issue;
                                    return false;
                                }
                            }
                            if (node.status != ComponentStatus::resolved) {
                                node.diagnostic = asset::DataDiagnostic{"blueprint_attachment_not_locatable",
                                    qcodex::localization::message(
                                        "message.graph.attachment_catalog_name_not_found_or_ordinal_differs_from_owner_slot_preserved")};
                            }
                        }
                        proven.resolved += node.status == ComponentStatus::resolved;
                        imported.push_back(std::move(node));
                    }
                    out.blueprint = std::move(proven);
                }
                std::vector<SkinVariant> read_2_input_value;
                if (!skins(request, lookup, read_2_input_value, operation_failure)) {
                    return false;
                }
                auto read_2 = std::move(read_2_input_value);
                out.skin_list = std::move(read_2);
                const auto add = [&](GraphNode node) {
                    node.id = static_cast<std::uint32_t>(out.nodes.size());
                    out.nodes.push_back(std::move(node));
                    return out.nodes.back().id;
                };
                bool read_4;
                if (!present(request.operator_ref, read_4, operation_failure)) {
                    return false;
                }

                bool condition_read_6 = static_cast<bool>(std::move(read_4));
                if (!condition_read_6) {
                    bool read_5;
                    if (!present(request.skin, read_5, operation_failure)) {
                        return false;
                    }

                    condition_read_6 = static_cast<bool>(std::move(read_5));
                }
                if (condition_read_6) {
                    if (!out.skin_list.empty()) {
                        const auto &skin = out.skin_list.front();
                        for (const auto &component : skin.components) {
                            GraphNode node;
                            node.slot = component.slot;
                            node.reference = component.reference;
                            node.name = component.name;
                            node.status = component.status;
                            node.diagnostic = component.diagnostic;
                            node.provenance = "operatorskin(" + skin.identity + ") " + skin_field(component.slot);
                            if (component.status == ComponentStatus::resolved && component.name) {
                                std::optional<catalog::CatalogEntry> read_3_input_value;
                                if (!lookup.model(*component.name, read_3_input_value, operation_failure)) {
                                    return false;
                                }
                                auto read_3 = std::move(read_3_input_value);
                                if (const auto found = std::move(read_3)) {
                                    node.asset_id = found->ref.asset_id;
                                    node.logical_key = found->ref.native_key;
                                } else {
                                    node.status = ComponentStatus::unresolved;
                                    node.name.reset();
                                    node.diagnostic = asset::DataDiagnostic{"asset_not_locatable",
                                        qcodex::localization::message(
                                            "message.graph.verified_model_could_not_be_rechecked_in_the_catalog_slot_preserved_without_substitution")};
                                }
                            }
                            add(std::move(node));
                        }
                    } else if (request.operator_ref) {
                        for (const auto slot : skin_slots) {
                            GraphNode node;
                            node.slot = slot;
                            node.status = ComponentStatus::missing_definition;
                            node.provenance = "operator(" + *request.operator_ref + ") +0x10/+0x30";
                            node.diagnostic = asset::DataDiagnostic{"operator_selection_not_decodable",
                                qcodex::localization::message(
                                    "message.graph.this_composition_graph_branch_does_not_implement_the_operator_211_skin_selection_chain")};
                            add(std::move(node));
                        }
                    }
                }
                std::optional<std::uint32_t> weapon;
                bool read_8;
                if (!present(request.weapon, read_8, operation_failure)) {
                    return false;
                }

                if (std::move(read_8)) {
                    GraphNode read_7_input_value;
                    if (!lookup.node(GraphSlot::weapon_right,
                            *request.weapon,
                            "CompositionRequest.weapon",
                            read_7_input_value,
                            operation_failure)) {
                        return false;
                    }
                    auto read_7 = std::move(read_7_input_value);
                    weapon = add(std::move(read_7));
                    if (request.dual_wield) {
                        GraphNode node;
                        node.slot = GraphSlot::weapon_left;
                        node.reference = *request.weapon;
                        node.status = ComponentStatus::unsupported;
                        node.provenance = "CompositionRequest.dual_wield";
                        node.diagnostic = asset::DataDiagnostic{"dual_wield_definition_missing",
                            qcodex::localization::message(
                                "message.graph.the_akimbo_configuration_asset_is_absent_locally_left_hand_separation_cannot_be_inferred")};
                        add(std::move(node));
                        out.diagnostics.push_back({"dual_wield_blocked",
                            qcodex::localization::message(
                                "message.graph.dual_wield_definition_data_blocked_no_hand_edge_generated")});
                    }
                }
                std::vector<std::uint32_t> attachments;
                for (auto &node : imported) {
                    const bool identity_only = node.provenance && node.provenance->starts_with("weaponblueprint(");
                    if (identity_only) {
                        node.diagnostic = asset::DataDiagnostic{"blueprint_attachment_identity_only",
                            qcodex::localization::message(
                                "message.graph.slot_157_registers_only_the_attachment_56_definition_identity_it_does_not_read")};
                    }
                    const auto id = add(std::move(node));
                    if (!identity_only) {
                        attachments.push_back(id);
                    }
                }
                for (std::size_t i = 0; i < request.attachments.size(); ++i) {
                    std::string read_10_input_value;
                    if (!trim(request.attachments[i], read_10_input_value, operation_failure)) {
                        return false;
                    }
                    auto read_10 = std::move(read_10_input_value);
                    if (!std::move(read_10).empty()) {
                        GraphNode read_9_input_value;
                        if (!lookup.node(GraphSlot::attachment,
                                request.attachments[i],
                                std::format("CompositionRequest.attachments[{}]", i),
                                read_9_input_value,
                                operation_failure)) {
                            return false;
                        }
                        auto read_9 = std::move(read_9_input_value);
                        attachments.push_back(add(std::move(read_9)));
                    }
                }
                bool read_11;
                if (!present(request.camo, read_11, operation_failure)) {
                    return false;
                }

                if (std::move(read_11)) {
                    GraphNode node;
                    node.slot = GraphSlot::camo;
                    node.reference = *request.camo;
                    node.status = ComponentStatus::missing_cdn;
                    node.provenance = "CompositionRequest.camo";
                    node.diagnostic = asset::DataDiagnostic{"camo_cdn_blocked",
                        *request.camo + ": " + out.camo.reason + "; recovery: " + out.camo.recovery};
                    add(std::move(node));
                }
                const auto resolved = [&](GraphSlot slot) -> std::optional<std::uint32_t> {
                    for (const auto &node : out.nodes) {
                        if (node.slot == slot && node.status == ComponentStatus::resolved && node.asset_id) {
                            return node.id;
                        }
                    }
                    return {};
                };
                const auto head = resolved(GraphSlot::head);
                const auto body = resolved(GraphSlot::body);
                const auto hands = resolved(GraphSlot::viewhands);
                std::vector<std::uint32_t> needed;
                for (const auto id : {head, body, hands, weapon}) {
                    if (id) {
                        needed.push_back(*id);
                    }
                }
                needed.insert(needed.end(), attachments.begin(), attachments.end());
                std::map<std::uint32_t, std::optional<Tags>> skeletons;
                for (const auto id : needed) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    if (skeletons.contains(id)) {
                        continue;
                    }
                    const auto &node = out.nodes[id];
                    std::optional<Tags> tags;
                    if (node.asset_id) {
                        if (diagnostics::Failure read_attempt_1_failure; ![&]() -> bool {
                            catalog::CatalogEntry read_1;
                            if (!view.asset(*node.asset_id, read_1, read_attempt_1_failure)) {
                                return false;
                            }
                            asset::SourceModel source;
                            if (!this->catalog.model(
                                    installation, std::move(read_1).ref, source, read_attempt_1_failure, {}, stop)) {
                                return false;
                            }
                            out.sources.push_back(source);
                            if (source.model.skeleton) {
                                tags = Tags{};
                                const auto &skeleton = *source.model.skeleton;
                                for (std::size_t n = 0; n < skeleton.bones.size(); ++n) {
                                    if (const auto tag = hash_literal(skeleton.bones[n].identifier, false)) {
                                        tags->all.push_back(*tag);
                                        if (n < skeleton.root_count) {
                                            tags->roots.push_back(*tag);
                                        }
                                    }
                                }
                            } else {
                                out.diagnostics.push_back({"skeleton_unavailable",
                                    qcodex::localization::message(
                                        "message.graph.asset_has_no_available_skeleton_related_merge_attachment_edges_are_not_created",
                                        {*node.asset_id})});
                            }
                            return true;
                        }()) {
                            const auto &e = read_attempt_1_failure;
                            if (e.kind == diagnostics::FailureKind::cancelled || e.code == "source_changed") {
                                operation_failure = e;
                                return false;
                            }
                            out.diagnostics.push_back({"skeleton_load_failed",
                                qcodex::localization::message(
                                    "message.graph.asset_skeleton_read_failed", {*node.asset_id, e.message})});
                        }
                    }
                    skeletons.emplace(id, std::move(tags));
                }
                const auto skel = [&](std::optional<std::uint32_t> id) -> const Tags * {
                    if (!id) {
                        return nullptr;
                    }
                    const auto found = skeletons.find(*id);
                    return found != skeletons.end() && found->second ? &*found->second : nullptr;
                };
                if (head && body) {
                    if (skel(head) && skel(body)) {
                        const auto before = out.edges.size();
                        edges(out.edges, *head, *body, EdgeKind::bone_remap, skel(head)->all, skel(body)->all);
                        if (before == out.edges.size()) {
                            out.diagnostics.push_back({"merge_no_shared_tag",
                                qcodex::localization::message(
                                    "message.graph.head_and_body_skeletons_have_no_matching_tag_hashes_boneremap_edges_are_not")});
                        }
                    } else {
                        out.diagnostics.push_back({"merge_skeleton_unavailable",
                            qcodex::localization::message(
                                "message.graph.head_or_body_skeleton_unreadable_no_merge_edge_created")});
                    }
                }
                if (weapon && hands && skel(weapon) && skel(hands)) {
                    const auto before = out.edges.size();
                    edges(out.edges, *weapon, *hands, EdgeKind::mount, skel(weapon)->roots, skel(hands)->all);
                    if (before == out.edges.size()) {
                        out.diagnostics.push_back({"mount_tag_not_found",
                            qcodex::localization::message(
                                "message.graph.weapon_vm_root_tag_is_absent_from_the_arms_skeleton_tag_set_no")});
                    }
                }
                for (const auto id : attachments) {
                    if (!skel(id)) {
                        continue;
                    }
                    const auto target = skel(weapon) ? weapon : skel(body) ? body : std::nullopt;
                    if (!target) {
                        out.diagnostics.push_back({"mount_target_unavailable",
                            qcodex::localization::message(
                                "message.graph.attachment_target_weapon_body_skeleton_unreadable_no_mount_edge_created")});
                        continue;
                    }
                    const auto before = out.edges.size();
                    edges(out.edges, id, *target, EdgeKind::mount, skel(id)->roots, skel(target)->all);
                    if (before == out.edges.size()) {
                        out.diagnostics.push_back({"mount_tag_not_found",
                            qcodex::localization::message(
                                "message.graph.attachment_root_tag_is_absent_from_the_target_skeleton_tag_set_attachment_is",
                                {out.nodes[id].name.value_or(out.nodes[id].reference)})});
                    }
                }
                out.counts.nodes = static_cast<std::uint32_t>(out.nodes.size());
                for (const auto &node : out.nodes) {
                    out.counts.resolved += node.status == ComponentStatus::resolved;
                    out.counts.missing_cdn += node.status == ComponentStatus::missing_cdn;
                    if (node.status == ComponentStatus::resolved && node.asset_id) {
                        const auto found = lookup.assets.find(*node.asset_id);
                        if (found != lookup.assets.end()) {
                            out.resolved_assets.push_back(found->second);
                        }
                    }
                }
                out.counts.unresolved = out.counts.nodes - out.counts.resolved - out.counts.missing_cdn;
                out.counts.edges = static_cast<std::uint32_t>(out.edges.size());
                out.counts.skin_variants = static_cast<std::uint32_t>(out.skin_list.size());
                if (!out.verify(operation_failure)) {
                    return false;
                }

                operation_output = std::move(out);
                return true;
            }

        private:
            const catalog::Service &catalog;
        };
    } // namespace
} // namespace qcodex::asset_readers::ff25::graph
namespace qcodex::asset_readers::ff25 {
    std::unique_ptr<composition::ICompositionGraph> make_composition_graph(const catalog::Service &catalog) {
        return std::make_unique<graph::CompositionGraph>(catalog);
    }
} // namespace qcodex::asset_readers::ff25
