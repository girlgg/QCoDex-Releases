#include "feature_layouts.hpp"
#include "fastfile/zone/zone.hpp"
#include "fastfile/zone/tables.hpp"
#include <qcodex/serialization/values.hpp>
#include <glaze/json/generic.hpp>
#include <algorithm>
#include <bit>
#include <format>
#include <ranges>
#include <set>
#include <span>

namespace qcodex::asset_readers::ff25::native {
    namespace {
        using Value = glz::generic_sorted_u64;
        using fastfile::zone::WireLayout;
        constexpr auto code = "invalid_ff25_feature_layout";
        constexpr auto filename = "ff25-feature-settings.toml";
        constexpr std::pair<std::string_view, WireLayout> selectors[] = {{"mayhem_root128", WireLayout::mayhem_root128},
            {"terrain", WireLayout::terrain},
            {"terrain_root1016", WireLayout::terrain_root1016},
            {"terrain_surface128", WireLayout::terrain_surface128},
            {"vhm_data", WireLayout::vhm_data},
            {"water_system", WireLayout::water_system},
            {"water_root256", WireLayout::water_root256},
            {"water_root264", WireLayout::water_root264},
            {"water_vis_root528", WireLayout::water_vis_root528},
            {"ai_impact_table", WireLayout::ai_impact_table},
            {"metabone_selectors", WireLayout::metabone_selectors},
            {"weather_root168", WireLayout::weather_root168},
            {"weather_root", WireLayout::weather_root},
            {"weather_state440", WireLayout::weather_state440},
            {"weather_state", WireLayout::weather_state},
            {"weather_state440_mp", WireLayout::weather_state440_mp},
            {"weatherlayer_root1448", WireLayout::weatherlayer_root1448},
            {"environment_tail", WireLayout::environment_tail},
            {"volumetric_heightmap", WireLayout::volumetric_heightmap},
            {"timelapse_root64", WireLayout::timelapse_root64},
            {"timelapse_sky", WireLayout::timelapse_sky},
            {"timelapse_tables_reordered", WireLayout::timelapse_tables_reordered},
            {"com_map_body520", WireLayout::com_map_body520},
            {"light_auxiliary88", WireLayout::light_auxiliary88},
            {"ai_spline_raw16", WireLayout::ai_spline_raw16},
            {"tacgraph_rows176", WireLayout::tacgraph_rows176},
            {"world_rootbeb0", WireLayout::world_rootbeb0},
            {"world_rootc538", WireLayout::world_rootc538},
            {"world_draw", WireLayout::world_draw},
            {"world_compact_root", WireLayout::world_compact_root},
            {"world_cluster", WireLayout::world_cluster},
            {"world_transient", WireLayout::world_transient},
            {"world_transient_shape80", WireLayout::world_transient_shape80},
            {"world_transient_cells112", WireLayout::world_transient_cells112},
            {"world_transient_cell_rows96", WireLayout::world_transient_cell_rows96},
            {"world_transient_descriptors3872", WireLayout::world_transient_descriptors3872},
            {"world_transient_table112", WireLayout::world_transient_table112},
            {"fx_transient", WireLayout::fx_transient},
            {"map_entity_water_rows932", WireLayout::map_entity_water_rows932},
            {"map_entities_root2424", WireLayout::map_entities_root2424},
            {"map_entity_byte_payload", WireLayout::map_entity_byte_payload},
            {"map_entity_decal112", WireLayout::map_entity_decal112},
            {"map_entity_zone_root288", WireLayout::map_entity_zone_root288},
            {"material_sfx_table", WireLayout::material_sfx_table},
            {"movie", WireLayout::movie},
            {"gesture_root520", WireLayout::gesture_root520},
            {"conversation_rows", WireLayout::conversation_rows},
            {"vector_field_payload_offsets", WireLayout::vector_field_payload_offsets},
            {"model_packed48", WireLayout::model_packed48},
            {"model_bounds_descriptor", WireLayout::model_bounds_descriptor},
            {"blueprint_attachment_arrays", WireLayout::blueprint_attachment_arrays},
            {"blueprint_root560", WireLayout::blueprint_root560},
            {"blueprint_root536", WireLayout::blueprint_root536},
            {"attachment_blueprint", WireLayout::attachment_blueprint},
            {"particle_tag74_body128", WireLayout::particle_tag74_body128},
            {"particle_tag76_body112", WireLayout::particle_tag76_body112},
            {"particle_byte_buffers", WireLayout::particle_byte_buffers},
            {"particle_tagged_group48", WireLayout::particle_tagged_group48},
            {"scriptable_root224", WireLayout::scriptable_root224},
            {"scriptable_root", WireLayout::scriptable_root},
            {"scriptable_hud192", WireLayout::scriptable_hud192},
            {"scriptable_material_pairs", WireLayout::scriptable_material_pairs},
            {"scriptable_event91_body32", WireLayout::scriptable_event91_body32},
            {"scriptable_extra_event", WireLayout::scriptable_extra_event},
            {"weapon_tunables_root21864", WireLayout::weapon_tunables_root21864},
            {"weapon_tunables_root20384", WireLayout::weapon_tunables_root20384},
            {"weapon_tunables", WireLayout::weapon_tunables},
            {"weapon_compact_tunables", WireLayout::weapon_compact_tunables},
            {"weapon_inline_metadata", WireLayout::weapon_inline_metadata},
            {"weapon_root5776", WireLayout::weapon_root5776},
            {"weapon_compact_metadata", WireLayout::weapon_compact_metadata},
            {"weapon_expanded_metadata", WireLayout::weapon_expanded_metadata},
            {"compact_attachment", WireLayout::compact_attachment},
            {"attachment_root1784", WireLayout::attachment_root1784},
            {"attachment_root1776", WireLayout::attachment_root1776},
            {"attachment_inline_scalars", WireLayout::attachment_inline_scalars},
            {"game_mode_root384", WireLayout::game_mode_root384},
            {"game_mode_root392", WireLayout::game_mode_root392},
            {"shockwave_tail", WireLayout::shockwave_tail},
            {"deployable_weapon_config", WireLayout::deployable_weapon_config},
            {"weapon_wearable_tail", WireLayout::weapon_wearable_tail},
            {"nameplate_root768", WireLayout::nameplate_root768},
            {"nameplate_expanded", WireLayout::nameplate_expanded},
            {"nameplate", WireLayout::nameplate},
            {"fire_reactive_package", WireLayout::fire_reactive_package},
            {"ai_interaction_root176", WireLayout::ai_interaction_root176},
            {"moving_platform_root296", WireLayout::moving_platform_root296},
            {"moving_platform", WireLayout::moving_platform},
            {"sound_project_settings", WireLayout::sound_project_settings},
            {"sound_project_compact", WireLayout::sound_project_compact},
            {"gobo_root48", WireLayout::gobo_root48},
            {"vm_composite", WireLayout::vm_composite},
            {"vm_composite_counts118", WireLayout::vm_composite_counts118},
            {"sight_shape", WireLayout::sight_shape},
            {"sight_shape_row168", WireLayout::sight_shape_row168},
            {"chatter_event_buffer", WireLayout::chatter_event_buffer},
            {"behavior_constants", WireLayout::behavior_constants},
            {"behavior_compact_body", WireLayout::behavior_compact_body},
            {"vehicle_root13712", WireLayout::vehicle_root13712},
            {"vehicle_root13768", WireLayout::vehicle_root13768},
            {"gametype_root1040", WireLayout::gametype_root1040},
            {"nameplate_root1120", WireLayout::nameplate_root1120},
            {"suit_animation_row1224", WireLayout::suit_animation_row1224},
            {"suit_root10016", WireLayout::suit_root10016},
            {"vehicle_components", WireLayout::vehicle_components},
            {"vehicle_compact_body", WireLayout::vehicle_compact_body},
            {"suit_fields", WireLayout::suit_fields},
            {"suit_compact_fields", WireLayout::suit_compact_fields},
            {"operator_tail", WireLayout::operator_tail},
            {"operator_skin_root216", WireLayout::operator_skin_root216},
            {"objective_root360", WireLayout::objective_root360},
            {"perk", WireLayout::perk},
            {"perk_root232", WireLayout::perk_root232},
            {"character_root240", WireLayout::character_root240},
            {"camo_root1296", WireLayout::camo_root1296},
            {"xanim_tree", WireLayout::xanim_tree},
            {"hyperpose_features", WireLayout::hyperpose_features},
            {"sound_breath_state_root40", WireLayout::sound_breath_state_root40},
            {"xanim_graph", WireLayout::xanim_graph},
            {"xanim_state_tail24", WireLayout::xanim_state_tail24},
            {"xanim_event_expanded_mp", WireLayout::xanim_event_expanded_mp},
            {"xanim_transition_count28", WireLayout::xanim_transition_count28},
            {"streaming_metadata", WireLayout::streaming_metadata},
            {"soundbank_root72", WireLayout::soundbank_root72},
            {"soundbank_properties", WireLayout::soundbank_properties},
            {"soundbank_envelope_properties", WireLayout::soundbank_envelope_properties},
            {"sound_hdr_envelope_root32", WireLayout::sound_hdr_envelope_root32},
            {"modifier_root216", WireLayout::modifier_root216},
            {"modifier_tables", WireLayout::modifier_tables},
            {"sound_tag_registry_compact", WireLayout::sound_tag_registry_compact},
            {"sound_tag_manager", WireLayout::sound_tag_manager},
            {"sound_master_preset", WireLayout::sound_master_preset},
            {"ambient_element", WireLayout::ambient_element},
            {"threat_type72", WireLayout::threat_type72},
            {"threat_type", WireLayout::threat_type},
            {"spawn_influencer_root16", WireLayout::spawn_influencer_root16},
            {"vehicle_tunables_root728", WireLayout::vehicle_tunables_root728},
            {"camera_root1472", WireLayout::camera_root1472},
            {"camera_root1280", WireLayout::camera_root1280},
            {"camera_compact_tail", WireLayout::camera_compact_tail},
            {"camera", WireLayout::camera},
            {"mapinfo_root264", WireLayout::mapinfo_root264},
            {"mapinfo_root256", WireLayout::mapinfo_root256},
            {"compass_root1232", WireLayout::compass_root1232},
            {"compass", WireLayout::compass},
            {"xanimset_parameters", WireLayout::xanimset_parameters},
            {"cinematic_motion_root1400", WireLayout::cinematic_motion_root1400},
            {"cinematic_motion_root1336", WireLayout::cinematic_motion_root1336},
            {"cinematic_motion", WireLayout::cinematic_motion},
            {"cinematic_motion_compact", WireLayout::cinematic_motion_compact},
            {"codcaster_data", WireLayout::codcaster_data},
            {"footstep_sound_groups", WireLayout::footstep_sound_groups},
            {"footstep_decal_root6680", WireLayout::footstep_decal_root6680},
            {"foliage_vfx_table", WireLayout::foliage_vfx_table},
            {"foliage_impact_table", WireLayout::foliage_impact_table},
            {"animation_package_data", WireLayout::animation_package_data},
            {"animation_package_data1662", WireLayout::animation_package_data1662},
            {"impact_table_rows", WireLayout::impact_table_rows},
            {"sfx_body890", WireLayout::sfx_body890},
            {"sound_full_occlusion_pairs", WireLayout::sound_full_occlusion_pairs},
            {"sfx_body880", WireLayout::sfx_body880},
            {"sfx_data", WireLayout::sfx_data},
            {"vfx_package_body", WireLayout::vfx_package_body},
            {"postfx_bundle", WireLayout::postfx_bundle},
            {"postfx_nvt_image", WireLayout::postfx_nvt_image},
            {"postfx_root179f8", WireLayout::postfx_root179f8},
            {"postfx_root17a18", WireLayout::postfx_root17a18}};

        const Value *member(const Value &object, std::string_view key) {
            return object.is_object() && object.contains(key) ? &object.at(key) : nullptr;
        }

        template<class Integer> bool number(const Value &object, std::string_view key, Integer &output) {
            const auto *value = member(object, key);
            return value && serialization::read_integer_value(*value, output);
        }

        bool flag(const Value &object, std::string_view key, bool &output) {
            const auto *value = member(object, key);
            if (!value) {
                return true;
            }
            if (!value->is_boolean()) {
                return false;
            }
            output = value->get_boolean();
            return true;
        }

        /// @brief 汇入分卷声明，各结构名和根种类在有效布局中只能定义一次。
        bool read_layout_sections(const std::filesystem::path &config,
            const std::filesystem::path &executable_directory,
            Value &document,
            std::string &text,
            diagnostics::Failure &failure) {
            const auto *sections = member(document, "sections");
            if (!sections) {
                return true;
            }
            if (!sections->is_array() || sections->get_array().empty()) {
                failure = {code, "FF25 layout sections must be a list of filenames"};
                return false;
            }
            std::set<std::string_view> names;
            for (const auto &entry : sections->get_array()) {
                const std::string_view name = entry.is_string() ? std::string_view(entry.get_string()) : "";
                if (!name.starts_with("ff25-") || !name.ends_with(".toml") || name.size() <= 10 || name == filename ||
                    !std::ranges::all_of(name.substr(5, name.size() - 10),
                        [](char c) {
                    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
                }) ||
                    !names.insert(name).second) {
                    failure = {code, std::format("Invalid or repeated FF25 layout section {}", name)};
                    return false;
                }
                Value section;
                std::string section_text;
                if (!iw_fastfile::read_layout_document(
                        config, executable_directory, name, section_text, section, failure)) {
                    return false;
                }
                unsigned version;
                if (!number(section, "schema_version", version) || version != 1) {
                    failure = {code, std::format("Invalid FF25 layout section schema in {}", name)};
                    return false;
                }
                for (auto &[group, definitions] : section.get_object()) {
                    if (group == "schema_version") {
                        continue;
                    }
                    const auto *destination = member(document, group);
                    if ((group != "root" && group != "struct") || !definitions.is_object() || !destination ||
                        !destination->is_object()) {
                        failure = {code, std::format("Invalid FF25 layout group {} in {}", group, name)};
                        return false;
                    }
                    auto &target = document.at(group).get_object();
                    for (auto &[key, definition] : definitions.get_object()) {
                        if (!target.emplace(key, std::move(definition)).second) {
                            failure = {code, std::format("Duplicate FF25 {} {} in {}", group, key, name)};
                            return false;
                        }
                    }
                }
                text.append(std::format("\n{} {}\n", name, section_text.size()));
                text.append(section_text);
            }
            return true;
        }

        bool read_condition(const Value &declaration, const FeatureRecord &record, FeatureField::Condition &output) {
            const auto *select = member(declaration, "field");
            const auto *values = member(declaration, "values");
            const auto source = select && select->is_string() ? record.wire.fields.find(select->get_string())
                                                              : record.wire.fields.end();
            if (source == record.wire.fields.end() || source->second.padding ||
                !std::has_single_bit(source->second.width) || source->second.width > 8 || !values ||
                !values->is_array() || values->get_array().empty() || !flag(declaration, "invert", output.invert)) {
                return false;
            }
            output.offset = source->second.offset;
            output.width = source->second.width;
            const auto size_mask = output.width == 8 ? UINT64_MAX : (std::uint64_t{1} << (8 * output.width)) - 1;
            output.mask = size_mask;
            if (member(declaration, "mask") &&
                (!number(declaration, "mask", output.mask) || !output.mask || (output.mask & ~size_mask))) {
                return false;
            }
            for (const auto &entry : values->get_array()) {
                std::uint64_t value;
                if (!serialization::read_integer_value(entry, value) || (value & ~output.mask) ||
                    std::ranges::find(output.values, value) != output.values.end()) {
                    return false;
                }
                output.values.push_back(value);
            }
            return true;
        }

        bool read_count_expression(const Value &rule, const FeatureRecord &owner, FeatureField &field) {
            field.sum_count_terms = member(rule, "count_sum") != nullptr;
            const auto &terms = rule.at(field.sum_count_terms ? "count_sum" : "count_terms");
            if ((!field.extent_after_reference && !field.extent_before_reference && !field.deferred_count) ||
                field.wrap_byte_extent || !terms.is_array() || terms.get_array().empty() ||
                terms.get_array().size() > 8 || (field.sum_count_terms && member(rule, "count_terms")) ||
                member(rule, "count") || member(rule, "count_width") || member(rule, "fixed_count") ||
                member(rule, "count_add") || member(rule, "count_when")) {
                return false;
            }
            if (!flag(rule, "wrap_count_product", field.wrap_count_product) ||
                !flag(rule, "count_requires_slot", field.count_requires_slot) ||
                (field.count_requires_slot && !field.deferred_count && !field.extent_before_reference) ||
                (field.wrap_count_product && !member(rule, "count_product_width"))) {
                return false;
            }
            if (member(rule, "count_product_width")) {
                std::size_t width;
                if (!number(rule, "count_product_width", width) || !std::has_single_bit(width) || width > 8) {
                    return false;
                }
                field.count_limit = width == 8 ? UINT64_MAX : (std::uint64_t{1} << (width * 8)) - 1;
            } else if (!field.sum_count_terms && terms.get_array().size() != 1) {
                return false;
            }
            if (field.signed_count &&
                (!field.wrap_count_product || field.count_limit != UINT32_MAX || field.extent_after_reference)) {
                return false;
            }
            if (const auto *divisor = member(rule, "count_divisor")) {
                if (divisor->is_object()) {
                    auto &value = field.conditional_divisor.emplace();
                    const auto *when = member(*divisor, "when");
                    if (!flag(*divisor, "parent", value.parent) || (value.parent && !owner.count_parent) || !when ||
                        !read_condition(*when, value.parent ? *owner.count_parent : owner, value.condition) ||
                        !number(*divisor, "value", value.divisor) || !value.divisor) {
                        return false;
                    }
                } else if (!number(rule, "count_divisor", field.count_divisor) || !field.count_divisor) {
                    return false;
                }
            }
            if (member(rule, "count_post_scale") &&
                (!number(rule, "count_post_scale", field.count_post_scale) || !field.count_post_scale)) {
                return false;
            }
            if (member(rule, "count_post_bias") && !number(rule, "count_post_bias", field.count_post_bias)) {
                return false;
            }
            if (member(rule, "count_bias") &&
                (!field.wrap_count_product || !number(rule, "count_bias", field.count_bias))) {
                return false;
            }
            for (const auto &term : terms.get_array()) {
                if (!field.count_expression.empty()) {
                    field.count_expression += field.sum_count_terms ? " + " : " × ";
                }
                std::uint64_t literal;
                if (qcodex::serialization::read_integer_value(term, literal)) {
                    field.count_terms.push_back({.literal = literal});
                    field.count_expression += std::to_string(literal);
                    continue;
                }
                if (const auto *range = member(term, "difference")) {
                    if (!field.wrap_count_product || !range->is_array() || range->get_array().size() != 2) {
                        return false;
                    }
                    const auto find = [&](const Value &name) {
                        return name.is_string() ? owner.wire.fields.find(name.get_string()) : owner.wire.fields.end();
                    };
                    const auto first = find(range->get_array()[0]);
                    const auto last = find(range->get_array()[1]);
                    if (first == owner.wire.fields.end() || last == owner.wire.fields.end() || first->second.padding ||
                        last->second.padding || first->second.width != last->second.width ||
                        !std::has_single_bit(first->second.width) || first->second.width > sizeof(std::uint64_t)) {
                        return false;
                    }
                    const auto width = first->second.width;
                    const auto max = width == 8 ? UINT64_MAX : (std::uint64_t{1} << (8 * width)) - 1;
                    if (max != field.count_limit) {
                        return false;
                    }
                    field.count_terms.push_back(
                        {.offset = first->second.offset, .width = width, .range_end = last->second.offset});
                    field.count_expression += std::format("({} - {})", last->first, first->first);
                    continue;
                }
                const auto *reference = member(term, "parent");
                const auto *local = member(term, "field");
                const auto *name = reference ? reference : local ? local : &term;
                const auto *record = reference ? owner.count_parent : &owner;
                if (!record || !name->is_string() || (reference && local)) {
                    return false;
                }
                const auto scalar = record->wire.fields.find(name->get_string());
                if (scalar == record->wire.fields.end() || scalar->second.padding ||
                    !std::has_single_bit(scalar->second.width) || scalar->second.width > 8) {
                    return false;
                }
                FeatureField::CountTerm operand{scalar->second.offset, scalar->second.width, reference != nullptr};
                if ((member(term, "scale") && (!number(term, "scale", operand.scale) || !operand.scale)) ||
                    (member(term, "add") && !number(term, "add", operand.add)) ||
                    (member(term, "mask") && (!number(term, "mask", operand.mask) || !operand.mask))) {
                    return false;
                }
                field.count_terms.push_back(operand);
                auto expression = reference ? "parent." + scalar->first : scalar->first;
                if (operand.scale != 1) {
                    expression = std::format("({} × {})", expression, operand.scale);
                }
                if (operand.add) {
                    expression = std::format("({} + {})", expression, operand.add);
                }
                if (operand.mask != UINT64_MAX) {
                    expression = std::format("({} & 0x{:x})", expression, operand.mask);
                }
                field.count_expression += expression;
            }
            if (field.count_bias) {
                field.count_expression = std::format("({} + {})", field.count_expression, field.count_bias);
            }
            if (field.count_divisor != 1) {
                field.count_expression = std::format("floor({} / {})", field.count_expression, field.count_divisor);
            }
            if (field.conditional_divisor) {
                const auto &value = *field.conditional_divisor;
                const auto &when = rule.at("count_divisor").at("when");
                field.count_expression = std::format("floor({} / ({} if {}{} matches the condition, otherwise 1))",
                    field.count_expression,
                    value.divisor,
                    value.parent ? "parent." : "",
                    when.at("field").get_string());
            }
            if (field.count_post_scale != 1) {
                field.count_expression = std::format("{} × {}", field.count_expression, field.count_post_scale);
            }
            if (field.count_post_bias) {
                field.count_expression = std::format("({} + {})", field.count_expression, field.count_post_bias);
            }
            return true;
        }

        bool read_field(const Value &declaration,
            const FeatureLayouts &layouts,
            std::string_view record_name,
            std::string_view name,
            const iw_fastfile::RecordLayoutReader &reader,
            FeatureRecord &record,
            FeatureField &output,
            diagnostics::Failure &failure) {
            const auto *action = member(declaration, "action");
            const auto bad = [&]() {
                failure = {code, std::format("Invalid FF25 feature child {}.{}", record_name, name)};
                return false;
            };
            if (!action || !action->is_string() || !number(declaration, "rva", output.rva)) {
                return bad();
            }
            const auto inline_buffer_element = [&]() {
                const auto *metadata = member(declaration, "buffer_inline_element");
                if (!metadata) {
                    return true;
                }
                const auto found =
                    metadata->is_string() ? layouts.records.find(metadata->get_string()) : layouts.records.end();
                if ((!output.buffer_element && output.action != FeatureAction::buffer) ||
                    found == layouts.records.end() || found->second.root || !found->second.wire.read_order.empty()) {
                    return false;
                }
                output.buffer_inline_element = &found->second;
                return true;
            };
            output.name = name;
            output.offset = record.wire.at(name);
            const auto verb = action->get_string();
            if (member(declaration, "stream")) {
                std::uint32_t stream;
                if ((verb != "array" && verb != "name_pool_register") || !number(declaration, "stream", stream) ||
                    stream >= 16) {
                    return bad();
                }
                output.stream = stream;
            }
            const auto *nested = member(declaration, "record");
            const auto read_diagnostic = [&](const Value &rule) {
                const auto *message = member(rule, "message");
                if (!message || !message->is_string() || !message->get_string().starts_with("message.")) {
                    return false;
                }
                output.unsupported_message = message->get_string();
                if (const auto *category = member(rule, "failure_code")) {
                    if (!category->is_string() ||
                        (category->get_string() != "invalid_input" &&
                            category->get_string() != "unimplemented-reader" &&
                            category->get_string() != "semantic_unknown")) {
                        return false;
                    }
                    output.unsupported_code = category->get_string();
                }
                return true;
            };
            if (const auto *when = member(declaration, "when");
                when && !read_condition(*when, record, output.condition.emplace())) {
                return bad();
            }
            if (verb == "asset") {
                output.action = FeatureAction::asset;
                if (!number(declaration, "kind", output.kind) ||
                    std::ranges::find(fastfile::zone::native_types, output.kind, &fastfile::zone::NativeType::kind) ==
                        std::end(fastfile::zone::native_types)) {
                    return bad();
                }
                return true;
            }
            if (verb == "asset_variant") {
                const auto *selector = member(declaration, "selector");
                const auto source = selector && selector->is_string() ? record.wire.fields.find(selector->get_string())
                                                                      : record.wire.fields.end();
                const auto *alternatives = member(declaration, "alternatives");
                if (source == record.wire.fields.end() || source->second.padding ||
                    !std::has_single_bit(source->second.width) || source->second.width > 8 || !alternatives ||
                    !alternatives->is_array() || alternatives->get_array().empty()) {
                    return bad();
                }
                output.action = FeatureAction::asset;
                output.selector_offset = source->second.offset;
                output.selector_width = source->second.width;
                for (const auto &alternative : alternatives->get_array()) {
                    std::uint64_t value;
                    FeatureField::AssetVariant branch;
                    if (!number(alternative, "value", value) ||
                        (output.selector_width < 8 && value >> (8 * output.selector_width)) ||
                        !number(alternative, "kind", branch.kind) || !number(alternative, "rva", branch.rva) ||
                        std::ranges::find(fastfile::zone::native_types,
                            branch.kind,
                            &fastfile::zone::NativeType::kind) == std::end(fastfile::zone::native_types) ||
                        !output.asset_variants.try_emplace(value, branch).second) {
                        return bad();
                    }
                }
                return true;
            }
            if (verb == "cstring") {
                output.action = FeatureAction::cstring;
                return true;
            }
            if (verb == "unsupported") {
                if (!output.condition || !read_diagnostic(declaration)) {
                    return bad();
                }
                if (const auto *diagnostic = member(declaration, "diagnostic_field")) {
                    const auto slot = diagnostic->is_string() ? record.wire.fields.find(diagnostic->get_string())
                                                              : record.wire.fields.end();
                    if (slot == record.wire.fields.end() || slot->second.padding) {
                        return bad();
                    }
                    output.unsupported_offset = slot->second.offset;
                }
                output.action = FeatureAction::unsupported;
                return true;
            }
            if (verb == "script_string") {
                output.action = FeatureAction::script_string;
                return (record.wire.fields.at(std::string(name)).width == 4 &&
                           flag(declaration, "retain_source", output.retain_script_source) &&
                           flag(declaration, "retain_source_location", output.retain_script_location)) ||
                    bad();
            }
            if (verb == "script_string_physical") {
                output.action = FeatureAction::script_string_physical;
                return (!member(declaration, "diagnostic_offset") ||
                           (number(declaration, "diagnostic_offset", output.transport_diagnostic_offset.emplace()) &&
                               *output.transport_diagnostic_offset < record.wire.size)) ||
                    bad();
            }
            if (verb == "name_pool_register") {
                output.action = FeatureAction::name_pool_register;
                auto &registration = output.name_registration.emplace();
                registration.record_size = record.wire.fields.at(output.name).width;
                if (!output.stream || !number(declaration, "key_size", registration.key_size) ||
                    registration.key_size > iw_fastfile::RecordLayoutReader::max_size ||
                    !number(declaration, "key_offset", registration.key_offset) ||
                    registration.key_offset > registration.key_size ||
                    registration.key_size - registration.key_offset < sizeof(std::uint64_t) ||
                    !number(declaration, "skip_mask", registration.skip_mask)) {
                    return bad();
                }
                return true;
            }
            if (verb == "name_pool_lookup") {
                output.action = FeatureAction::name_pool_lookup;
                return record.wire.fields.at(output.name).width == sizeof(std::uint64_t) || bad();
            }
            if (verb == "tagged_data" || verb == "tagged_properties") {
                output.action = verb == "tagged_data" ? FeatureAction::tagged_data : FeatureAction::tagged_properties;
                return (nested && nested->is_string() && nested->get_string() == "DataArray") || bad();
            }
            if (verb == "buffer") {
                output.action = FeatureAction::buffer;
                return (nested && nested->is_string() && nested->get_string() == "GpuBufferDescriptor" &&
                           flag(declaration, "require_serialized_extent", output.require_buffer_extent) &&
                           inline_buffer_element()) ||
                    bad();
            }
            if (verb == "stream_buffer") {
                const auto *flags = member(declaration, "flags");
                const auto selector = flags && flags->is_string() ? record.wire.fields.find(flags->get_string())
                                                                  : record.wire.fields.end();
                if (selector == record.wire.fields.end() || selector->second.padding || selector->second.width != 4 ||
                    !number(declaration, "inline_mask", output.inline_mask) || !output.inline_mask) {
                    return bad();
                }
                if (!reader.array_count(record_name, name, 4, record.wire, failure)) {
                    return false;
                }
                output.action = FeatureAction::stream_buffer;
                output.count_offset = record.wire.count_at(name);
                output.flags_offset = selector->second.offset;
                return true;
            }
            if (verb == "embedded" || verb == "reference_record") {
                output.action = verb == "embedded" ? FeatureAction::embedded : FeatureAction::reference_record;
                const auto *target = verb == "embedded" ? nested : member(declaration, "target");
                const auto found =
                    target && target->is_string() ? layouts.records.find(target->get_string()) : layouts.records.end();
                if (found == layouts.records.end() || found->second.root ||
                    (output.action == FeatureAction::reference_record &&
                        record.wire.fields.at(output.name).width != 8)) {
                    return bad();
                }
                output.element = &found->second;
                if (!flag(declaration, "keep_count_scope", output.keep_count_scope) ||
                    (output.keep_count_scope && (output.action != FeatureAction::embedded || !record.count_parent))) {
                    return bad();
                }
                return true;
            }
            if (verb == "inline_array") {
                const auto found =
                    nested && nested->is_string() ? layouts.records.find(nested->get_string()) : layouts.records.end();
                std::size_t count;
                if (found == layouts.records.end() || found->second.root ||
                    !number(declaration, "fixed_count", count) || !count ||
                    !flag(declaration, "owner_asset_slots", output.owner_asset_slots) ||
                    count > iw_fastfile::RecordLayoutReader::max_size / found->second.wire.size) {
                    return bad();
                }
                output.action = FeatureAction::inline_array;
                output.stride = found->second.wire.size;
                output.element = &found->second;
                output.fixed_count = count;
                return true;
            }
            if (verb == "wire_reference") {
                const auto *selector = member(declaration, "selector");
                const auto *parent_selector = member(declaration, "selector_from_parent");
                if (parent_selector && (selector || !record.count_parent)) {
                    return bad();
                }
                output.selector_from_parent = parent_selector != nullptr;
                const auto &scope = parent_selector ? *record.count_parent : record;
                if (parent_selector) {
                    selector = parent_selector;
                }
                const auto field = selector && selector->is_string() ? scope.wire.fields.find(selector->get_string())
                                                                     : scope.wire.fields.end();
                const auto *variants = member(declaration, "alternatives");
                if ((selector &&
                        (field == scope.wire.fields.end() || field->second.padding ||
                            !std::has_single_bit(field->second.width) || field->second.width > 8)) ||
                    !variants || !variants->is_array() || variants->get_array().empty() ||
                    !flag(declaration, "probe_slot", output.probe_reference_slot) ||
                    !flag(declaration, "visit_empty", output.visit_empty_reference) ||
                    (!selector && variants->get_array().size() != 1)) {
                    return bad();
                }
                output.action = FeatureAction::wire_reference;
                if (selector) {
                    output.selector_offset = field->second.offset;
                    output.selector_width = field->second.width;
                }
                if (const auto *unknown = member(declaration, "unknown")) {
                    auto &rule = output.unknown_reference.emplace();
                    const auto *except = member(*unknown, "except");
                    if (!output.probe_reference_slot || !selector || !number(*unknown, "through", rule.through) ||
                        (output.selector_width < 8 && rule.through >> (8 * output.selector_width)) ||
                        (member(*unknown, "rva") && !number(*unknown, "rva", rule.rva)) ||
                        !flag(*unknown, "at_selector_field", rule.at_selector_field) ||
                        !flag(*unknown, "format_selector_hex", rule.format_selector_hex) ||
                        !read_diagnostic(*unknown) || (except && !except->is_array())) {
                        return bad();
                    }
                    if (except) {
                        for (const auto &item : except->get_array()) {
                            std::uint64_t value;
                            if (!serialization::read_integer_value(item, value) || value > rule.through ||
                                std::ranges::find(rule.except, value) != rule.except.end()) {
                                return bad();
                            }
                            rule.except.push_back(value);
                        }
                    }
                }
                const auto read_target = [&](const Value &value, const FeatureRecord *&target) {
                    const auto *name = member(value, "record");
                    if (!name) {
                        target = nullptr;
                        return true;
                    }
                    const auto found =
                        name->is_string() ? layouts.records.find(name->get_string()) : layouts.records.end();
                    if (found == layouts.records.end() || found->second.root) {
                        return false;
                    }
                    target = &found->second;
                    return true;
                };
                const auto wire_selector = [](const Value *value) {
                    return value && value->is_string()
                        ? std::ranges::find(
                              selectors, value->get_string(), &std::pair<std::string_view, WireLayout>::first)
                        : std::end(selectors);
                };
                for (const auto &alternative : variants->get_array()) {
                    const auto *values = member(alternative, "values");
                    FeatureField::WireReference branch;
                    if ((values &&
                            (!selector || member(alternative, "value") || !values->is_array() ||
                                values->get_array().empty())) ||
                        (!selector && member(alternative, "value")) || !number(alternative, "rva", branch.rva) ||
                        !flag(alternative, "gated", branch.gated) ||
                        !flag(alternative, "select_after_binding", branch.select_after_binding) ||
                        (member(alternative, "absent_changelist") &&
                            (!selector || !number(alternative, "absent_changelist", branch.absent_changelist) ||
                                !branch.absent_changelist)) ||
                        !flag(alternative, "extent_before_reference", branch.extent_before_reference) ||
                        (member(alternative, "probe_slot_rva") &&
                            (!number(alternative, "probe_slot_rva", branch.probe_slot_rva) ||
                                !branch.probe_slot_rva)) ||
                        !read_target(alternative, branch.record)) {
                        return bad();
                    }
                    if (const auto *bound = member(alternative, "bound_variant")) {
                        const auto wire = wire_selector(member(*bound, "wire"));
                        const FeatureRecord *target;
                        if (branch.gated || branch.select_after_binding || !branch.record ||
                            wire == std::end(selectors) || !read_target(*bound, target) || !target ||
                            target->wire.size == branch.record->wire.size) {
                            return bad();
                        }
                        branch.bound_variant.emplace(wire->second, target);
                    }
                    if (const auto *choices = member(alternative, "choices")) {
                        if (!choices->is_array() || choices->get_array().empty()) {
                            return bad();
                        }
                        for (const auto &choice : choices->get_array()) {
                            const auto found = wire_selector(member(choice, "wire"));
                            FeatureField::WireReference::Choice selected{};
                            const bool by_build = member(choice, "changelist") != nullptr;
                            if ((by_build &&
                                    (member(choice, "wire") || member(choice, "also") ||
                                        !number(choice, "changelist", selected.changelist) || !selected.changelist)) ||
                                (!by_build && found == std::end(selectors)) || !read_target(choice, selected.record) ||
                                (branch.select_after_binding && !selected.record) ||
                                (member(choice, "root_kind") &&
                                    !number(choice, "root_kind", selected.root_kind.emplace())) ||
                                (member(choice, "rva") &&
                                    (branch.select_after_binding || !number(choice, "rva", selected.rva.emplace())))) {
                                return bad();
                            }
                            if (!by_build) {
                                selected.wires.push_back(found->second);
                            }
                            if (const auto *additional = member(choice, "also")) {
                                if (!additional->is_array() || additional->get_array().empty()) {
                                    return bad();
                                }
                                for (const auto &item : additional->get_array()) {
                                    const auto wire = wire_selector(&item);
                                    if (wire == std::end(selectors) ||
                                        std::ranges::find(selected.wires, wire->second) != selected.wires.end()) {
                                        return bad();
                                    }
                                    selected.wires.push_back(wire->second);
                                }
                            }
                            branch.choices.push_back(selected);
                        }
                    }
                    if ((!branch.record && branch.choices.empty()) ||
                        (branch.select_after_binding && (!branch.gated || !branch.record))) {
                        return bad();
                    }
                    const auto insert = [&](std::uint64_t value) {
                        return (!output.selector_width || output.selector_width == 8 ||
                                   value >> (8 * output.selector_width) == 0) &&
                            output.wire_references.try_emplace(value, branch).second;
                    };
                    if (values) {
                        for (const auto &item : values->get_array()) {
                            std::uint64_t value;
                            if (!serialization::read_integer_value(item, value) || !insert(value)) {
                                return bad();
                            }
                        }
                    } else {
                        std::uint64_t value = 0;
                        if ((selector && !number(alternative, "value", value)) || !insert(value)) {
                            return bad();
                        }
                    }
                }
                return true;
            }
            if (verb == "variant" || verb == "reference_variant") {
                const auto *selector = member(declaration, "selector");
                const auto source = selector && selector->is_string() ? record.wire.fields.find(selector->get_string())
                                                                      : record.wire.fields.end();
                const auto *variants = member(declaration, "alternatives");
                if (source == record.wire.fields.end() || source->second.padding ||
                    !std::has_single_bit(source->second.width) || source->second.width > 8 || !variants ||
                    !variants->is_array() || variants->get_array().empty()) {
                    return bad();
                }
                output.action = verb == "variant" ? FeatureAction::variant : FeatureAction::reference_record;
                output.gated = true;
                if (verb == "reference_variant" && !flag(declaration, "gated", output.gated)) {
                    return bad();
                }
                output.selector_offset = source->second.offset;
                output.selector_width = source->second.width;
                output.selector_mask =
                    output.selector_width == 8 ? UINT64_MAX : (std::uint64_t{1} << (8 * output.selector_width)) - 1;
                if (const auto *mask = member(declaration, "selector_mask"); mask &&
                    (!serialization::read_integer_value(*mask, output.selector_mask) || !output.selector_mask ||
                        (output.selector_width < 8 && output.selector_mask >> (8 * output.selector_width)))) {
                    return bad();
                }
                output.variant_width = record.wire.fields.at(std::string(name)).width;
                if (output.action == FeatureAction::reference_record && output.variant_width != 8) {
                    return bad();
                }
                for (const auto &branch : variants->get_array()) {
                    const auto *nested = member(branch, "record");
                    const auto found = nested && nested->is_string() ? layouts.records.find(nested->get_string())
                                                                     : layouts.records.end();
                    std::uint64_t value;
                    if (found == layouts.records.end() || found->second.root ||
                        (output.action == FeatureAction::variant && found->second.wire.size > output.variant_width) ||
                        !number(branch, "value", value) || (value & ~output.selector_mask) ||
                        !output.variants.try_emplace(value, &found->second).second) {
                        return bad();
                    }
                }
                return true;
            }
            if (verb == "repeat_assets") {
                output.action = FeatureAction::repeat_assets;
                return number(declaration, "when_equal", output.repeat_value) || bad();
            }
            if (verb != "array" || !number(declaration, "alignment", output.alignment) || output.alignment > 4096 ||
                !flag(declaration, "gated", output.gated) || !flag(declaration, "signed_count", output.signed_count) ||
                !flag(declaration, "deferred_count", output.deferred_count) ||
                !flag(declaration, "eager_count", output.eager_count) ||
                !flag(declaration, "wrap_byte_extent", output.wrap_byte_extent) ||
                !flag(declaration, "extent_after_reference", output.extent_after_reference) ||
                !flag(declaration, "extent_before_reference", output.extent_before_reference) ||
                !flag(declaration, "defer_extent_check", output.defer_extent_check) ||
                (output.defer_extent_check && (!output.extent_before_reference || output.alignment != 1)) ||
                (output.eager_count && output.deferred_count) ||
                (!std::has_single_bit(output.alignment) && !(output.deferred_count && output.alignment == 0))) {
                return bad();
            }
            output.action = FeatureAction::array;
            if (member(declaration, "row_rva") &&
                (!output.extent_after_reference || !number(declaration, "row_rva", output.row_rva) ||
                    !output.row_rva)) {
                return bad();
            }
            if (!flag(declaration, "sign_extend_count", output.sign_extend_count) ||
                (output.sign_extend_count &&
                    (!output.signed_count || (!output.deferred_count && !output.eager_count) ||
                        output.extent_before_reference || member(declaration, "count_terms"))) ||
                (output.eager_count && output.signed_count && !output.extent_before_reference &&
                    !output.sign_extend_count)) {
                return bad();
            }
            if (const auto *bound = member(declaration, "count_from")) {
                const auto *array_name = member(*bound, "array");
                const auto *field_name = member(*bound, "field");
                const auto *array =
                    array_name && array_name->is_string() ? record.child(array_name->get_string()) : nullptr;
                std::size_t row;
                if (!output.extent_after_reference || !output.gated || output.signed_count || output.eager_count ||
                    !array || array->action != FeatureAction::array || !array->fixed_count || !array->element ||
                    !field_name || !field_name->is_string() || !number(*bound, "row", row) ||
                    row >= *array->fixed_count || row >= SIZE_MAX / array->stride || member(declaration, "count") ||
                    member(declaration, "count_width") || member(declaration, "fixed_count") ||
                    member(declaration, "count_terms") || member(declaration, "count_sum") ||
                    member(declaration, "count_from_image") || member(declaration, "count_bias") ||
                    member(declaration, "count_divisor") || member(declaration, "count_product_width")) {
                    return bad();
                }
                const auto &fields = array->element->wire.fields;
                const auto selected = fields.find(field_name->get_string());
                if (selected == fields.end() || selected->second.padding ||
                    !std::has_single_bit(selected->second.width) || selected->second.width > sizeof(std::uint64_t)) {
                    return bad();
                }
                output.bound_count = FeatureField::BoundCount{
                    array->offset, row * array->stride + selected->second.offset, selected->second.width};
                output.count_expression = std::format("bound {}[{}].{}", array->name, row, selected->first);
            } else if (const auto *image = member(declaration, "count_from_image")) {
                const auto *slot = member(*image, "slot");
                const auto *member_name = member(*image, "field");
                const auto *asset = slot && slot->is_string() ? record.child(slot->get_string()) : nullptr;
                if (!output.extent_after_reference || output.eager_count || output.signed_count || !asset ||
                    asset->action != FeatureAction::asset || asset->kind != 14 || asset->condition || !member_name ||
                    !member_name->is_string() || member_name->get_string().empty() || member(declaration, "count") ||
                    member(declaration, "count_width") || member(declaration, "fixed_count") ||
                    member(declaration, "count_terms") || member(declaration, "count_sum") ||
                    member(declaration, "count_bias") || member(declaration, "count_divisor") ||
                    member(declaration, "count_product_width")) {
                    return bad();
                }
                output.image_count = FeatureField::ImageCount{asset->offset, member_name->get_string()};
                output.count_expression = std::format("bound {}.{}", asset->name, output.image_count->field);
            } else if (member(declaration, "count_terms") || member(declaration, "count_sum")) {
                if (!read_count_expression(declaration, record, output)) {
                    return bad();
                }
            } else if (member(declaration, "count_product_width") || member(declaration, "count_divisor") ||
                member(declaration, "wrap_count_product") || member(declaration, "count_requires_slot") ||
                member(declaration, "count_bias") || member(declaration, "count_post_scale") ||
                member(declaration, "count_post_bias")) {
                return bad();
            } else if (member(declaration, "fixed_count")) {
                std::size_t count;
                if (!number(declaration, "fixed_count", count) || member(declaration, "count_width") ||
                    member(declaration, "count") || output.signed_count) {
                    return bad();
                }
                output.fixed_count = count;
            } else {
                if (!number(declaration, "count_width", output.count_width) ||
                    !std::has_single_bit(output.count_width) || output.count_width > 8 ||
                    ((output.deferred_count || output.sign_extend_count) && output.signed_count &&
                        output.count_width != 4 && (output.count_width != 2 || !output.sign_extend_count))) {
                    return bad();
                }
                if (!reader.array_count(record_name, name, output.count_width, record.wire, failure)) {
                    return false;
                }
                output.count_offset = record.wire.count_at(name);
            }
            if (member(declaration, "signed_count_add") &&
                (!output.signed_count || output.count_width != 4 || output.eager_count ||
                    output.extent_before_reference || output.extent_after_reference ||
                    (output.deferred_count && !output.sign_extend_count) ||
                    !number(declaration, "signed_count_add", output.signed_count_add))) {
                return bad();
            }
            if (member(declaration, "count_mask") &&
                (output.count_width != 8 || output.signed_count || output.eager_count || output.deferred_count ||
                    output.extent_before_reference || output.extent_after_reference || output.wrap_byte_extent ||
                    !number(declaration, "count_mask", output.count_mask))) {
                return bad();
            }
            if (const auto *element = member(declaration, "element")) {
                if (member(declaration, "stride") || !element->is_string()) {
                    return bad();
                }
                const auto found = layouts.records.find(element->get_string());
                if (element->get_string() == "GpuBufferDescriptor") {
                    output.buffer_element = true;
                    output.stride = layouts.buffer.wire.size;
                } else if (found == layouts.records.end() || found->second.root) {
                    return bad();
                } else {
                    output.element = &found->second;
                    output.stride = found->second.wire.size;
                }
            } else if (!number(declaration, "stride", output.stride) || !output.stride ||
                output.stride > iw_fastfile::RecordLayoutReader::max_size) {
                return bad();
            }
            if (!flag(declaration, "value_rows", output.value_rows) ||
                (output.value_rows &&
                    ((!output.deferred_count && !output.eager_count && !output.extent_after_reference &&
                         !output.extent_before_reference) ||
                        !output.element))) {
                return bad();
            }
            if (!flag(declaration, "recurse", output.recurse) ||
                (output.recurse &&
                    (!output.deferred_count || output.gated || output.fixed_count != 1 || !output.element ||
                        output.value_rows))) {
                return bad();
            }
            if (!flag(declaration, "recursive_rows", output.recursive_rows) ||
                (output.recursive_rows &&
                    (!output.element || !output.element->recursion_rva || output.recurse || output.value_rows ||
                        member(declaration, "wire_element") || member(declaration, "alternative_element")))) {
                return bad();
            }
            if (!flag(declaration, "keep_count_scope", output.keep_count_scope) ||
                (output.keep_count_scope && (!record.count_parent || !output.element || output.value_rows))) {
                return bad();
            }
            if (!inline_buffer_element()) {
                return bad();
            }
            if (output.wrap_byte_extent &&
                (output.count_width != 8 || output.buffer_element || output.gated || output.deferred_count ||
                    output.signed_count ||
                    (!output.extent_after_reference && (output.element || output.eager_count)))) {
                return bad();
            }
            if (output.extent_after_reference &&
                (output.alignment != 1 || output.deferred_count ||
                    (output.eager_count && (!output.count_width || output.signed_count)) ||
                    (output.signed_count && output.count_width != 4))) {
                return bad();
            }
            if (const auto *message = member(declaration, "signed_count_message")) {
                if ((!output.extent_after_reference && !output.extent_before_reference) || !output.signed_count ||
                    !message->is_string() || !message->get_string().starts_with("message.")) {
                    return bad();
                }
                output.signed_count_message = message->get_string();
            }
            if (const auto *message = member(declaration, "count_overflow_message")) {
                if (!output.extent_before_reference || output.count_width != 8 || output.eager_count ||
                    !message->is_string() || !message->get_string().starts_with("message.")) {
                    return bad();
                }
                output.count_overflow_message = message->get_string();
            }
            if (output.extent_before_reference &&
                (output.deferred_count || output.wrap_byte_extent || output.extent_after_reference)) {
                return bad();
            }
            if (const auto *additional = member(declaration, "count_add")) {
                const auto term = additional->is_string() ? record.wire.fields.find(additional->get_string())
                                                          : record.wire.fields.end();
                if (!output.extent_before_reference || !output.eager_count || output.fixed_count ||
                    output.count_width > 4 || term == record.wire.fields.end() || term->second.padding ||
                    term->second.width != output.count_width) {
                    return bad();
                }
                output.count_add = term->second.offset;
                output.count_expression = std::format("{} + {}", declaration.at("count").get_string(), term->first);
            }
            if (const auto *condition = member(declaration, "count_when")) {
                if ((!output.eager_count && !output.deferred_count) || output.fixed_count || output.count_add ||
                    !read_condition(*condition, record, output.count_condition.emplace())) {
                    return bad();
                }
                output.count_expression = std::format("{} if {} {} declared values, otherwise 0",
                    declaration.at("count").get_string(),
                    condition->at("field").get_string(),
                    output.count_condition->invert ? "differs from" : "matches");
            }
            if (const auto *compare = member(declaration, "count_when_different")) {
                const auto other =
                    compare->is_string() ? record.wire.fields.find(compare->get_string()) : record.wire.fields.end();
                if (!output.extent_before_reference || !output.eager_count || output.signed_count || output.count_add ||
                    output.count_condition || !output.count_width || other == record.wire.fields.end() ||
                    other->second.padding || other->second.width != output.count_width ||
                    other->second.offset == output.count_offset) {
                    return bad();
                }
                output.count_when_different = other->second.offset;
                output.count_expression = std::format(
                    "{} if different from {}, otherwise 0", declaration.at("count").get_string(), other->first);
            }
            if (const auto *alternative = member(declaration, "alternative_element")) {
                const auto *name = member(*alternative, "record");
                const auto found =
                    name && name->is_string() ? layouts.records.find(name->get_string()) : layouts.records.end();
                const auto *when = member(*alternative, "when");
                auto &branch = output.alternative_element.emplace();
                if ((!output.element && !output.extent_after_reference) || found == layouts.records.end() ||
                    found->second.root ||
                    (found->second.wire.size != output.stride && !output.extent_after_reference &&
                        !output.extent_before_reference) ||
                    !when || !read_condition(*when, record, branch.when)) {
                    return bad();
                }
                branch.record = &found->second;
            }
            if (const auto *alternative = member(declaration, "wire_element")) {
                const auto *name = member(*alternative, "record");
                const auto found =
                    name && name->is_string() ? layouts.records.find(name->get_string()) : layouts.records.end();
                const auto *wire = member(*alternative, "wire");
                const auto choice = wire && wire->is_string()
                    ? std::ranges::find(selectors, wire->get_string(), &std::pair<std::string_view, WireLayout>::first)
                    : std::end(selectors);
                const auto *preferred = member(*alternative, "preferred_wire");
                const auto preferred_choice = preferred && preferred->is_string()
                    ? std::ranges::find(
                          selectors, preferred->get_string(), &std::pair<std::string_view, WireLayout>::first)
                    : std::end(selectors);
                bool before_binding = false, use_bound_extent = false, require_slot = false, probe_zero_count = false;
                if (!output.element || found == layouts.records.end() || found->second.root ||
                    choice == std::end(selectors) || (!output.deferred_count && !output.extent_before_reference) ||
                    output.alternative_element || output.recurse ||
                    !flag(*alternative, "before_binding", before_binding) ||
                    !flag(*alternative, "use_bound_extent", use_bound_extent) ||
                    !flag(*alternative, "require_slot", require_slot) ||
                    !flag(*alternative, "probe_zero_count", probe_zero_count) ||
                    (preferred && preferred_choice == std::end(selectors)) ||
                    (output.extent_before_reference && !before_binding) ||
                    ((preferred || require_slot) && !output.extent_before_reference) ||
                    (probe_zero_count &&
                        (!output.deferred_count || before_binding || use_bound_extent || output.fixed_count)) ||
                    (use_bound_extent &&
                        (before_binding || output.gated || output.fixed_count != 1 || output.value_rows ||
                            output.stride == found->second.wire.size)) ||
                    (output.deferred_count && !output.fixed_count &&
                        (before_binding ? (output.count_width != 4 || !output.signed_count || output.sign_extend_count)
                                        : (output.count_width == 0 || output.sign_extend_count)))) {
                    return bad();
                }
                output.wire_element = FeatureField::WireElement{choice->second,
                    &found->second,
                    before_binding,
                    use_bound_extent,
                    require_slot,
                    probe_zero_count,
                    preferred ? std::optional{preferred_choice->second} : std::nullopt};
            }
            return true;
        }

        bool read_record_wire_choice(const Value &rule,
            const Value &structures,
            const FeatureLayouts &layouts,
            const FeatureRecord &record,
            FeatureRecord::WireChoice &output) {
            const auto selector = [](const Value *value) {
                return value && value->is_string()
                    ? std::ranges::find(selectors, value->get_string(), &std::pair<std::string_view, WireLayout>::first)
                    : std::end(selectors);
            };
            const auto wire = selector(member(rule, "wire"));
            const auto *preferred = member(rule, "preferred_wire");
            const auto preferred_wire = selector(preferred);
            const auto *alternate = member(rule, "alternate_wire");
            const auto alternate_wire = selector(alternate);
            const auto *name = member(rule, "record");
            const auto target =
                name && name->is_string() ? layouts.records.find(name->get_string()) : layouts.records.end();
            const auto *groups = member(rule, "when_any");
            const auto *differences = member(rule, "when_different");
            const auto *positive = member(rule, "when_positive");
            const auto *pool = member(rule, "name_pool_evidence");
            if (wire == std::end(selectors) || (preferred && preferred_wire == std::end(selectors)) ||
                (alternate && (alternate_wire == std::end(selectors) || alternate_wire == wire)) ||
                target == layouts.records.end() || target->second.root || record.root ||
                target->second.count_parent != record.count_parent || target->second.wire.size != record.wire.size ||
                member(structures.at(target->first), "wire_choice") ||
                (!groups && !differences && !positive && !pool) ||
                (pool && (groups || differences || positive || preferred || alternate)) ||
                (groups && (!groups->is_array() || groups->get_array().empty())) ||
                (differences && (!differences->is_array() || differences->get_array().empty())) ||
                (positive && (!positive->is_array() || positive->get_array().empty())) ||
                !number(rule, "rva", output.rva)) {
                return false;
            }
            output.wire = wire->second;
            output.record = &target->second;
            if (preferred) {
                output.preferred_wire = preferred_wire->second;
            }
            if (alternate) {
                output.alternate_wire = alternate_wire->second;
            }
            const auto find = [&](const Value *name) -> const iw_fastfile::RecordLayout::Field * {
                const auto field =
                    name && name->is_string() ? record.wire.fields.find(name->get_string()) : record.wire.fields.end();
                if (field == record.wire.fields.end() || field->second.padding ||
                    !std::has_single_bit(field->second.width) || field->second.width > 8) {
                    return nullptr;
                }
                return &field->second;
            };
            if (pool) {
                const auto *earlier = find(member(*pool, "earlier_slot"));
                const auto *fallback = find(member(*pool, "fallback_slot"));
                const auto *candidate = find(member(*pool, "candidate_slot"));
                const auto *pool_name = member(*pool, "pool_record");
                const auto record = pool_name && pool_name->is_string() ? layouts.records.find(pool_name->get_string())
                                                                        : layouts.records.end();
                std::uint32_t fallback_rva;
                if (!earlier || earlier->width != 8 || !fallback || fallback->width != 8 || !candidate ||
                    candidate->width != 8 || earlier == fallback || earlier == candidate || candidate == fallback ||
                    record == layouts.records.end() || record->second.root ||
                    !number(*pool, "fallback_rva", fallback_rva)) {
                    return false;
                }
                output.name_pool_evidence = FeatureRecord::WireChoice::NamePoolEvidence{
                    earlier->offset, fallback->offset, candidate->offset, &record->second, fallback_rva};
            }
            if (groups) {
                for (const auto &group : groups->get_array()) {
                    if (!group.is_array() || group.get_array().empty()) {
                        return false;
                    }
                    auto &fields = output.any_present.emplace_back();
                    for (const auto &name : group.get_array()) {
                        const auto *field = find(&name);
                        if (!field) {
                            return false;
                        }
                        fields.emplace_back(field->offset, field->width);
                    }
                }
            }
            if (differences) {
                for (const auto &condition : differences->get_array()) {
                    const auto *slot = find(member(condition, "slot"));
                    const auto *first = find(member(condition, "first"));
                    const auto *second = find(member(condition, "second"));
                    auto second_rva = output.rva;
                    if (!slot || slot->width != 8 || !first || !second || first->width != second->width ||
                        first->offset == second->offset ||
                        (member(condition, "second_rva") && !number(condition, "second_rva", second_rva))) {
                        return false;
                    }
                    output.any_different.push_back(
                        {slot->offset, first->offset, second->offset, first->width, second_rva});
                }
            }
            if (positive) {
                for (const auto &condition : positive->get_array()) {
                    const auto *slot = find(member(condition, "slot"));
                    const auto *field = find(member(condition, "value"));
                    if (!slot || slot->width != 8 || !field) {
                        return false;
                    }
                    output.any_positive.push_back({slot->offset, field->offset, field->width});
                }
            }
            return true;
        }

        bool read_repeated_assets(const Value &declaration,
            std::string_view owner,
            const FeatureRecord &record,
            FeatureField &field,
            diagnostics::Failure &failure) {
            const auto *scope = member(declaration, "scope");
            const auto *assets = member(declaration, "assets");
            const auto child = scope && scope->is_string()
                ? std::ranges::find(record.fields, scope->get_string(), &FeatureField::name)
                : record.fields.end();
            if (child != record.fields.end() && child->action == FeatureAction::embedded && assets &&
                assets->is_array() && !assets->get_array().empty()) {
                field.element = child->element;
                field.repeated_offset = child->offset;
                for (const auto &asset : assets->get_array()) {
                    const auto &fields = child->element->fields;
                    const auto item = asset.is_string()
                        ? std::ranges::find(fields, asset.get_string(), &FeatureField::name)
                        : fields.end();
                    if (item == fields.end() || item->action != FeatureAction::asset) {
                        break;
                    }
                    field.repeated_assets.push_back(&*item);
                }
                if (field.repeated_assets.size() == assets->get_array().size()) {
                    return true;
                }
            }
            failure = {code, std::format("Invalid FF25 repeat_assets in {}.{}", owner, field.name)};
            return false;
        }

        bool wire_alternatives(
            const Value &variants, const auto &record, std::vector<FeatureRoot::Alternative> &output) {
            if (!variants.is_array() || variants.get_array().empty()) {
                return false;
            }
            for (const auto &variant : variants.get_array()) {
                const auto select = [&](const Value *value, std::vector<WireLayout> &wires) {
                    const auto found = value && value->is_string()
                        ? std::ranges::find(
                              selectors, value->get_string(), &std::pair<std::string_view, WireLayout>::first)
                        : std::end(selectors);
                    if (found == std::end(selectors) || std::ranges::find(wires, found->second) != wires.end()) {
                        return false;
                    }
                    wires.push_back(found->second);
                    return true;
                };
                const auto *layout = record(&variant);
                std::vector<WireLayout> wires;
                const auto *also = member(variant, "also");
                if (!layout || !select(member(variant, "wire"), wires) ||
                    (also &&
                        (!also->is_array() || also->get_array().empty() ||
                            !std::ranges::all_of(also->get_array(),
                                [&](const Value &value) {
                    return select(&value, wires);
                }))) ||
                    std::ranges::any_of(output, [&](const auto &existing) {
                    return std::ranges::is_permutation(existing.wires, wires);
                })) {
                    return false;
                }
                output.push_back({std::move(wires), layout});
            }
            return true;
        }

        /// @brief 装配配装实际消费的行字段和引用槽，并拒绝无法投影的布局。
        bool weapon_projection(const FeatureRecord &record, WeaponProjection &weapon) {
            const auto sized = [](const FeatureRecord &layout, std::string_view name, std::size_t width) {
                const auto field = layout.wire.fields.find(name);
                return field != layout.wire.fields.end() && field->second.width == width && !field->second.padding;
            };
            const auto typed_slot = [](const FeatureField *field, std::uint32_t kind) {
                return field && field->action == FeatureAction::asset && field->kind == kind && !field->condition;
            };
            const auto array =
                [&](const FeatureField *field, std::size_t base, std::uint32_t kind, WeaponReferenceArray &out) {
                const auto *entry = field && field->element ? field->element->child("asset_00") : nullptr;
                if (!field || field->action != FeatureAction::array || field->count_width != 4 ||
                    !typed_slot(entry, kind)) {
                    return false;
                }
                out = {base + field->offset, base + field->count_offset, field->stride, entry->offset, entry->kind};
                return true;
            };
            const auto *name = record.child("internal_name");
            const auto *blueprints = record.child("blueprints");
            const auto count_mask = record.constants.find("composition_attachment_count_mask");
            if (!sized(record, "composition_label", 8) || !name || name->action != FeatureAction::cstring ||
                !blueprints || count_mask == record.constants.end() || count_mask->second > UINT32_MAX) {
                return false;
            }
            weapon.label = record.wire.at("composition_label");
            weapon.internal_name = name->offset;
            weapon.attachment_count_mask = static_cast<std::uint32_t>(count_mask->second);

            if (const auto *groups = record.child("attachment_groups")) {
                const auto *fixed = record.child("fixed_attachments");
                const auto *fixed_entry = fixed && fixed->element ? fixed->element->child("asset_00") : nullptr;
                if (groups->action != FeatureAction::inline_array || !groups->element || !groups->fixed_count ||
                    !fixed || fixed->action != FeatureAction::inline_array ||
                    fixed->fixed_count != groups->fixed_count || !typed_slot(fixed_entry, 56)) {
                    return false;
                }
                const auto *alternatives = groups->element->child("rows_00");
                for (std::size_t index = 0; index < *groups->fixed_count; ++index) {
                    WeaponProjection::AttachmentGroup value;
                    if (!array(alternatives, groups->offset + index * groups->stride, 56, value.alternatives)) {
                        return false;
                    }
                    value.fixed = fixed->offset + index * fixed->stride + fixed_entry->offset;
                    weapon.attachment_groups.push_back(value);
                }
            } else {
                std::size_t index = 0;
                for (const auto &field : record.fields) {
                    if (!field.name.starts_with("attachment_group_")) {
                        continue;
                    }
                    const auto *fixed = record.child(std::format("fixed_attachment_{:02}", index++));
                    WeaponProjection::AttachmentGroup value;
                    if (!typed_slot(fixed, 56) || !array(&field, 0, 56, value.alternatives)) {
                        return false;
                    }
                    value.fixed = fixed->offset;
                    weapon.attachment_groups.push_back(value);
                }
            }
            if (weapon.attachment_groups.empty()) {
                return false;
            }

            if (blueprints->action == FeatureAction::embedded) {
                if (!blueprints->element ||
                    !array(blueprints->element->child("rows_00"), blueprints->offset, 157, weapon.blueprints)) {
                    return false;
                }
            } else if (!array(blueprints, 0, 157, weapon.blueprints)) {
                return false;
            }

            weapon.metadata = record.child("metadata");
            const auto *models = &record;
            if (weapon.metadata) {
                models = weapon.metadata->element;
                if (weapon.metadata->action != FeatureAction::array || weapon.metadata->fixed_count != 1 || !models) {
                    return false;
                }
                if ((models->wire.fields.contains("model_type") || models->wire.fields.contains("model_flags")) &&
                    (!sized(*models, "model_type", 1) || !sized(*models, "model_flags", 1))) {
                    return false;
                }
            }
            for (std::size_t index = 0; index < models->wire.fields.size(); ++index) {
                const auto field = std::format("model_candidate_{}", index);
                if (!models->wire.fields.contains(field)) {
                    break;
                }
                if (!sized(*models, field, 8)) {
                    return false;
                }
                weapon.model_candidates.push_back(models->wire.at(field));
            }
            if (weapon.model_candidates.empty()) {
                return false;
            }
            if (const auto found = record.constants.find("viewmodel_slot"); found != record.constants.end()) {
                if (found->second >= weapon.model_candidates.size() || found->second == 0) {
                    return false;
                }
                weapon.viewmodel_slot = static_cast<std::size_t>(found->second);
            }
            weapon.hand_animations = {record.child("left_hand_animations"), record.child("right_hand_animations")};
            return (!weapon.hand_animations[0] && !weapon.hand_animations[1]) ||
                std::ranges::all_of(weapon.hand_animations, [&](const auto *field) {
                return typed_slot(field, 87);
            });
        }

        bool root_records(const Value &document, FeatureLayouts &output, diagnostics::Failure &failure) {
            const auto *roots = member(document, "root");
            if (!roots || !roots->is_object() || roots->get_object().size() != std::size(feature_layout_kinds)) {
                failure = {code, "FF25 feature settings do not list the expected root kinds"};
                return false;
            }
            const auto record = [&](const Value *entry) -> const FeatureRecord * {
                const auto *name = entry ? member(*entry, "record") : nullptr;
                const auto found =
                    name && name->is_string() ? output.records.find(name->get_string()) : output.records.end();
                return found != output.records.end() && found->second.root ? &found->second : nullptr;
            };
            for (const auto kind : feature_layout_kinds) {
                const auto *definition = member(*roots, std::to_string(kind));
                auto &root = output.roots.try_emplace(kind).first->second;
                root.fallback = record(definition);
                if (!root.fallback || !flag(*definition, "bounded_prefix", root.bounded_prefix)) {
                    failure = {code, std::format("Invalid FF25 feature root for kind {}", kind)};
                    return false;
                }
                if (const auto *variants = member(*definition, "alternatives");
                    variants && (root.bounded_prefix || !wire_alternatives(*variants, record, root.alternatives))) {
                    failure = {code, std::format("Invalid FF25 feature variant for kind {}", kind)};
                    return false;
                }
                if (const auto *build = member(*definition, "build")) {
                    const auto add_build = [&](const Value &entry) {
                        const auto *selected = record(&entry);
                        std::uint32_t changelist;
                        if (!selected || !number(entry, "changelist", changelist) || !changelist ||
                            std::ranges::any_of(root.alternatives, [&](const auto &variant) {
                            return variant.changelist == changelist;
                        })) {
                            return false;
                        }
                        root.alternatives.insert(
                            root.alternatives.begin(), FeatureRoot::Alternative{{}, selected, changelist});
                        return true;
                    };
                    if (build->is_array()
                            ? build->get_array().empty() || !std::ranges::all_of(build->get_array(), add_build)
                            : !add_build(*build)) {
                        failure = {code, std::format("Invalid FF25 build layout for kind {}", kind)};
                        return false;
                    }
                }
                if (const auto *choice = member(*definition, "pool_choice")) {
                    const auto *candidate = record(choice);
                    const auto *base_name = member(*choice, "base");
                    const auto base = base_name && base_name->is_string() ? output.records.find(base_name->get_string())
                                                                          : output.records.end();
                    const auto *prefix_name = member(*choice, "prefix");
                    const auto *groups_name = member(*choice, "groups");
                    const auto *wire_name = member(*choice, "tie_break");
                    const auto selector = wire_name && wire_name->is_string()
                        ? std::ranges::find(
                              selectors, wire_name->get_string(), &std::pair<std::string_view, WireLayout>::first)
                        : std::end(selectors);
                    std::uint32_t rva;
                    if (!candidate || base == output.records.end() || root.bounded_prefix || !prefix_name ||
                        !prefix_name->is_string() || !groups_name || !groups_name->is_string() ||
                        selector == std::end(selectors) || !number(*choice, "rva", rva) ||
                        base->second.wire.size != candidate->wire.size ||
                        base->second.wire.child_stream != candidate->wire.child_stream ||
                        !std::ranges::any_of(root.alternatives, [&](const auto &variant) {
                        return variant.record == &base->second;
                    })) {
                        failure = {code, std::format("Invalid FF25 source-pool choice for kind {}", kind)};
                        return false;
                    }
                    const auto *prefix = base->second.child(prefix_name->get_string());
                    const auto *other_prefix = candidate->child(prefix_name->get_string());
                    const auto *base_groups = base->second.child(groups_name->get_string());
                    const auto *candidate_groups = candidate->child(groups_name->get_string());
                    const auto provides_rows = [](const FeatureField *groups) {
                        if (!groups || groups->action != FeatureAction::embedded || groups->condition) {
                            return false;
                        }
                        const auto *rows = groups->element->child("rows");
                        return rows && rows->action == FeatureAction::array && rows->count_width == 1 && rows->element;
                    };
                    if (!prefix || !other_prefix || prefix != &base->second.fields.front() ||
                        other_prefix != &candidate->fields.front() || prefix->action != FeatureAction::embedded ||
                        other_prefix->action != FeatureAction::embedded || prefix->condition ||
                        other_prefix->condition || prefix->offset != other_prefix->offset ||
                        prefix->element != other_prefix->element || !provides_rows(base_groups) ||
                        !provides_rows(candidate_groups)) {
                        failure = {code, std::format("Invalid FF25 source-pool inputs for kind {}", kind)};
                        return false;
                    }
                    root.pool_choice = FeatureRoot::PoolChoice{
                        &base->second, candidate, prefix, base_groups, candidate_groups, selector->second, rva};
                }
                if (const auto *choice = member(*definition, "slot_choice")) {
                    const auto *candidate = record(choice);
                    const auto *base_name = member(*choice, "base");
                    const auto base = base_name && base_name->is_string() ? output.records.find(base_name->get_string())
                                                                          : output.records.end();
                    const auto *fields = member(*choice, "fields");
                    const auto *wire_name = member(*choice, "wire");
                    const auto wire = wire_name && wire_name->is_string()
                        ? std::ranges::find(
                              selectors, wire_name->get_string(), &std::pair<std::string_view, WireLayout>::first)
                        : std::end(selectors);
                    std::uint32_t rva;
                    const auto invalid = [&]() {
                        failure = {code, std::format("Invalid FF25 source-slot choice for kind {}", kind)};
                        return false;
                    };
                    if (!candidate || base == output.records.end() || &base->second == candidate ||
                        root.bounded_prefix || root.pool_choice || !fields || !fields->is_array() ||
                        fields->get_array().empty() || wire == std::end(selectors) || !number(*choice, "rva", rva) ||
                        base->second.wire.size != candidate->wire.size ||
                        base->second.wire.child_stream != candidate->wire.child_stream ||
                        (root.fallback != &base->second &&
                            !std::ranges::any_of(root.alternatives, [&](const auto &variant) {
                        return variant.record == &base->second;
                    }))) {
                        return invalid();
                    }
                    FeatureRoot::SlotChoice slot_choice{&base->second, candidate, {}, wire->second, rva};
                    for (const auto &name : fields->get_array()) {
                        if (!name.is_string()) {
                            return invalid();
                        }
                        const auto &layout = base->second.wire;
                        const auto field = layout.fields.find(name.get_string());
                        if (field == layout.fields.end() || !std::has_single_bit(field->second.width) ||
                            field->second.width > sizeof(std::uint64_t) ||
                            std::ranges::find(slot_choice.slots,
                                field->second.offset,
                                &std::pair<std::size_t, std::size_t>::first) != slot_choice.slots.end()) {
                            return invalid();
                        }
                        slot_choice.slots.emplace_back(field->second.offset, field->second.width);
                    }
                    root.slot_choice = std::move(slot_choice);
                }
                const bool named = kind < 15 || kind > 25;
                const auto compatible_identity = [named](const FeatureRecord *record) {
                    return record->wire.fields.contains("registered_asset_key") == named;
                };
                if (!compatible_identity(root.fallback) ||
                    !std::ranges::all_of(root.alternatives,
                        [&](const auto &variant) {
                    return compatible_identity(variant.record);
                }) ||
                    (root.pool_choice && !compatible_identity(root.pool_choice->candidate)) ||
                    (root.slot_choice && !compatible_identity(root.slot_choice->candidate))) {
                    failure = {code, std::format("Invalid FF25 source identity declaration for kind {}", kind)};
                    return false;
                }
                if (kind == 55 || kind == 239) {
                    const auto *value = root.fallback->child("value");
                    if (!root.alternatives.empty() || root.slot_choice || root.pool_choice || root.bounded_prefix ||
                        !value || value->action != FeatureAction::cstring || root.fallback->fields.size() != 1) {
                        failure = {code, std::format("Invalid FF25 localized string declaration for kind {}", kind)};
                        return false;
                    }
                }
            }
            return true;
        }

        bool data_records(const Value &document, FeatureDataLayouts &output, diagnostics::Failure &failure) {
            const auto *structures = member(document, "data_record");
            const auto *data = member(document, "data");
            const auto *branches = data ? member(*data, "branch") : nullptr;
            if (!structures || !data || !branches || !branches->is_array() || branches->get_array().empty() ||
                !number(*data, "nested_array_tag", output.nested_array_tag)) {
                failure = {code, "Missing FF25 feature data layouts or variants"};
                return false;
            }
            const auto invalid = [&]() {
                failure = {code, "Invalid FF25 feature data branch"};
                return false;
            };
            using Child = FeatureDataLayouts::Child;
            constexpr std::pair<std::string_view, Child> children[] = {{"string", Child::string},
                {"array", Child::array},
                {"object", Child::object},
                {"string_wrapper", Child::string_wrapper},
                {"string_wrapper_extended", Child::string_wrapper_extended}};
            for (const auto &entry : branches->get_array()) {
                std::uint8_t tag_code;
                const auto *target = member(entry, "child");
                const auto child = target && target->is_string()
                    ? std::ranges::find(children, target->get_string(), &std::pair<std::string_view, Child>::first)
                    : std::end(children);
                bool gated = true;
                if (!number(entry, "tag", tag_code) || !flag(entry, "gated", gated) || child == std::end(children) ||
                    !output.branches.try_emplace(tag_code, FeatureDataLayouts::Branch{child->second, gated}).second) {
                    return invalid();
                }
            }
            const iw_fastfile::RecordLayoutReader reader{*structures, filename, code};
            if (!reader.record("DataArray", false, feature_data_array_children, {}, output.array, failure) ||
                !reader.record("DataEntry", false, feature_data_entry_children, {{"tag", 1}}, output.entry, failure) ||
                !reader.record("DataValue", false, {}, {{"tag", 1}, {"payload", 8}}, output.value, failure) ||
                !reader.record("DataEntryList", false, {}, {{"entries", 8}}, output.entry_list, failure) ||
                !reader.record(
                    "DataObject", false, feature_data_object_children, {{"tag", 1}}, output.object, failure) ||
                !reader.record("DataPointer", false, {}, {{"record", 8}}, output.pointer, failure) ||
                !reader.record("DataString", false, {}, {{"text", 8}}, output.string, failure) ||
                !reader.record("DataStringWrapper", false, {}, {{"record", 8}}, output.string_wrapper, failure) ||
                !reader.record(
                    "DataStringWrapperExtended", false, {}, {{"record", 8}}, output.string_wrapper_extended, failure) ||
                !reader.record("DataWord", false, {}, {}, output.word, failure) ||
                !reader.record("DataIndex", false, {}, {}, output.index, failure)) {
                return false;
            }
            for (const auto field : feature_data_array_children) {
                if (!reader.array_count("DataArray", field, 4, output.array, failure)) {
                    return false;
                }
            }
            for (const auto field : {"values", "array_10", "array_00"}) {
                if (!reader.array_count("DataEntry", field, 4, output.entry, failure)) {
                    return false;
                }
            }
            return reader.array_count("DataEntryList", "entries", 4, output.entry_list, failure) &&
                reader.array_count("DataObject", "arrays", 4, output.object, failure) &&
                reader.array_count("DataObject", "lists", 4, output.object, failure);
        }

        bool buffer_record(const Value &document, FeatureBufferLayout &output, diagnostics::Failure &failure) {
            const auto *buffer = member(document, "buffer");
            const auto *modes = buffer ? member(*buffer, "inline_modes") : nullptr;
            const auto invalid = [&]() {
                failure = {code, "Invalid FF25 GPU buffer branch"};
                return false;
            };
            if (!buffer || !number(*buffer, "mode_mask", output.mode_mask) ||
                !number(*buffer, "texture_mode", output.texture_mode) ||
                !number(*buffer, "inline_extent_mask", output.extent_mask) ||
                !number(*buffer, "inline_extent_shift", output.extent_shift) || output.extent_shift >= 32 ||
                !number(*buffer, "external_mask", output.external_mask) ||
                !number(*buffer, "external_stream", output.external_stream) || output.external_stream >= 16 ||
                !number(*buffer, "byte_source_below", output.byte_source_below) || !modes || !modes->is_array() ||
                modes->get_array().empty()) {
                return invalid();
            }
            for (const auto &mode : modes->get_array()) {
                std::uint32_t value;
                if (!serialization::read_integer_value(mode, value) || (value & output.mode_mask) != value ||
                    std::ranges::find(output.inline_modes, value) != output.inline_modes.end()) {
                    return invalid();
                }
                output.inline_modes.push_back(value);
            }
            if (std::ranges::find(output.inline_modes, output.texture_mode) == output.inline_modes.end()) {
                return invalid();
            }
            const auto *records = member(document, "shared_record");
            if (!records || !records->is_object()) {
                return invalid();
            }
            const iw_fastfile::RecordLayoutReader reader{*records, filename, code};
            return reader.record("GpuBufferDescriptor",
                false,
                feature_buffer_children,
                {{"flags", 4}, {"serialized_size", 4}, {"active", 4}, {"stream_key", 8}},
                output.wire,
                failure);
        }
    }

    const FeatureField *FeatureRecord::child(std::string_view name) const {
        const auto found = std::ranges::find(fields, name, &FeatureField::name);
        return found == fields.end() ? nullptr : &*found;
    }

    std::optional<fastfile::zone::WireLayout> feature_wire_layout(std::string_view name) {
        const auto found =
            std::ranges::find(selectors, name, &std::pair<std::string_view, fastfile::zone::WireLayout>::first);
        return found == std::end(selectors) ? std::nullopt : std::optional{found->second};
    }

    const FeatureRecord *FeatureLayouts::root_for_extent(
        std::uint32_t kind, std::size_t size, bool selected_body_variant) const {
        const auto found = roots.find(kind);
        if (found == roots.end()) {
            return nullptr;
        }
        const auto &root = found->second;
        if (selected_body_variant) {
            const auto *candidate = root.pool_choice ? root.pool_choice->candidate
                : root.slot_choice                   ? root.slot_choice->candidate
                                                     : nullptr;
            return candidate && candidate->wire.size == size ? candidate : nullptr;
        }
        const auto *selected = root.fallback->wire.size == size ? root.fallback : nullptr;
        for (const auto &variant : root.alternatives) {
            if (variant.record->wire.size != size) {
                continue;
            }
            if (selected && selected != variant.record) {
                return nullptr;
            }
            selected = variant.record;
        }
        return selected;
    }

    const FeatureField *FeatureLayouts::water_scene_grid(std::size_t root_size) const {
        const auto *root = root_for_extent(142, root_size);
        if (!root || !root->constants.at("scene_grid")) {
            return nullptr;
        }
        return root->child("grid");
    }

    const FeatureRecord *FeatureLayouts::root_for_source(
        std::uint32_t kind, std::size_t size, std::uint32_t changelist) const {
        const auto &root = roots.at(kind);
        const auto *selected = root.fallback->wire.size == size ? root.fallback : nullptr;
        for (const auto &variant : root.alternatives) {
            if (variant.changelist) {
                if (variant.changelist == changelist) {
                    return variant.record->wire.size == size ? variant.record : nullptr;
                }
            } else if (variant.record->wire.size == size) {
                selected = variant.record;
            }
        }
        return selected;
    }

    bool read_feature_layouts(const std::filesystem::path &config,
        const std::filesystem::path &executable_directory,
        std::string &text,
        FeatureLayouts &output,
        diagnostics::Failure &failure) {
        Value document;
        if (!iw_fastfile::read_layout_document(config, executable_directory, filename, text, document, failure)) {
            return false;
        }
        if (!read_layout_sections(config, executable_directory, document, text, failure)) {
            return false;
        }
        unsigned version;
        const auto *structures = member(document, "struct");
        if (!structures || !structures->is_object() || !number(document, "schema_version", version) || version != 1) {
            failure = {code, "Missing FF25 feature settings schema"};
            return false;
        }
        if (!data_records(document, output.data, failure) || !buffer_record(document, output.buffer, failure)) {
            return false;
        }
        auto all_records = *structures;
        for (const auto group : {"data_record", "shared_record"}) {
            for (const auto &[key, value] : document.at(group).get_object()) {
                if (!all_records.get_object().emplace(key, value).second) {
                    failure = {code, std::format("Duplicate FF25 feature structure {}", key)};
                    return false;
                }
            }
        }
        const iw_fastfile::RecordLayoutReader reader{all_records, filename, code};
        std::map<std::string, std::vector<std::string_view>, std::less<>> children;
        for (const auto &[name, definition] : structures->get_object()) {
            const auto *fields = member(definition, "fields");
            if (!fields || !fields->is_object()) {
                failure = {code, std::format("Missing FF25 feature fields for {}", name)};
                return false;
            }
            auto &steps = children.try_emplace(name).first->second;
            auto &record = output.records.try_emplace(name).first->second;
            record.root = member(definition, "child_stream") != nullptr;
            if (member(definition, "recursion_rva") &&
                (record.root || !number(definition, "recursion_rva", record.recursion_rva.emplace()))) {
                failure = {code, std::format("Invalid FF25 recursion declaration for {}", name)};
                return false;
            }
            if (member(definition, "root_read_rva") &&
                (!record.root || !number(definition, "root_read_rva", record.root_read_rva))) {
                failure = {code, std::format("Invalid FF25 root read RVA for {}", name)};
                return false;
            }
            if (const auto *transport = member(definition, "transport_script_words")) {
                auto &words = record.transport_script_words.emplace();
                if (!number(*transport, "count", words.count) || !words.count || words.count > 256 ||
                    !number(*transport, "rva", words.rva)) {
                    failure = {code, std::format("Invalid FF25 transport script words for {}", name)};
                    return false;
                }
            }
            if (const auto *constants = member(definition, "constants")) {
                if (!constants->is_object()) {
                    failure = {code, std::format("Invalid FF25 constants for {}", name)};
                    return false;
                }
                for (const auto &[key, raw] : constants->get_object()) {
                    auto &value = record.constants.try_emplace(key).first->second;
                    if (!qcodex::serialization::read_integer_value(raw, value)) {
                        failure = {code, std::format("Invalid FF25 constant {}.{}", name, key)};
                        return false;
                    }
                }
            }
            std::vector<iw_fastfile::RecordLayoutReader::Width> widths;
            if (record.root && member(*fields, "registered_asset_key")) {
                widths.emplace_back("registered_asset_key", 8);
            }
            for (const auto &[field, spec] : fields->get_object()) {
                if (const auto *action = member(spec, "action")) {
                    steps.push_back(field);
                    const auto verb = action->is_string() ? action->get_string() : std::string{};
                    if (verb == "script_string" || verb == "script_string_physical") {
                        widths.emplace_back(field, 4);
                    } else if (verb == "repeat_assets") {
                        widths.emplace_back(field, 1);
                    } else if (verb == "variant" || verb == "name_pool_register" || verb == "unsupported") {
                        std::size_t size;
                        if (!number(spec, "width", size)) {
                            failure = {code, std::format("Invalid FF25 child extent {}.{}", name, field)};
                            return false;
                        }
                        widths.emplace_back(field, size);
                    } else if (verb == "embedded" || verb == "buffer" || verb == "tagged_data" ||
                        verb == "tagged_properties" || verb == "inline_array") {
                        const auto *nested = member(spec, "record");
                        const auto *child =
                            nested && nested->is_string() ? member(all_records, nested->get_string()) : nullptr;
                        std::size_t size, count = 1;
                        if (!child || !number(*child, "size", size) || !size ||
                            (verb == "inline_array" && !number(spec, "fixed_count", count)) || !count ||
                            count > iw_fastfile::RecordLayoutReader::max_size / size) {
                            failure = {code, std::format("Invalid embedded FF25 feature record {}.{}", name, field)};
                            return false;
                        }
                        widths.emplace_back(field, size * count);
                    }
                }
            }
            if (!reader.record(name, record.root, steps, widths, record.wire, failure)) {
                return false;
            }
        }
        for (auto &[name, record] : output.records) {
            if (const auto *parent = member(structures->at(name), "count_parent")) {
                const auto found =
                    parent->is_string() ? output.records.find(parent->get_string()) : output.records.end();
                if (record.root || found == output.records.end() || &found->second == &record) {
                    failure = {code, std::format("Invalid FF25 parent record for {}", name)};
                    return false;
                }
                record.count_parent = &found->second;
            }
            const auto &steps = children.at(name);
            const auto &fields = structures->at(name).at("fields");
            for (const auto step : record.wire.read_order) {
                const auto field = steps[step];
                if (!read_field(
                        fields.at(field), output, name, field, reader, record, record.fields.emplace_back(), failure)) {
                    return false;
                }
            }
        }
        for (auto &[name, record] : output.records) {
            if (const auto *choice = member(structures->at(name), "wire_choice"); choice &&
                !read_record_wire_choice(*choice, *structures, output, record, record.wire_choice.emplace())) {
                failure = {code, std::format("Invalid FF25 source choice for {}", name)};
                return false;
            }
            for (auto &field : record.fields) {
                if (field.action == FeatureAction::repeat_assets &&
                    !read_repeated_assets(
                        structures->at(name).at("fields").at(field.name), name, record, field, failure)) {
                    return false;
                }
            }
            if (const auto *request = member(structures->at(name), "source_request")) {
                const auto field_index = [&](std::string_view key) {
                    const auto *name = member(*request, key);
                    return name && name->is_string()
                        ? std::ranges::find(record.fields, name->get_string(), &FeatureField::name)
                        : record.fields.end();
                };
                const auto last = field_index("last");
                const auto before = field_index("guard_before");
                const auto *when = member(*request, "stop_when");
                auto &range = record.source_request.emplace();
                if (!record.root || last == record.fields.end() || before == record.fields.end() || before > last ||
                    !when || !number(*request, "guard_rva", range.guard_rva) ||
                    !read_condition(*when, record, range.stop_when)) {
                    failure = {code, std::format("Invalid FF25 source-request bounds for {}", name)};
                    return false;
                }
                range.last = static_cast<std::size_t>(last - record.fields.begin());
                range.guard_before = static_cast<std::size_t>(before - record.fields.begin());
            }
        }
        std::map<const FeatureRecord *, unsigned> depths;
        const auto height = [&](const auto &self, const FeatureRecord &record, unsigned ancestors) -> unsigned {
            if (ancestors >= 64) {
                return 0;
            }
            const auto [entry, inserted] = depths.try_emplace(&record, 0);
            if (!inserted) {
                return entry->second;
            }
            unsigned depth = 1;
            if (record.wire_choice) {
                const auto target = self(self, *record.wire_choice->record, ancestors + 1);
                if (!target || target >= 64) {
                    return 0;
                }
                depth = target + 1;
            }
            for (const auto &field : record.fields) {
                const auto visit = [&](const FeatureRecord *element) {
                    if (!element) {
                        return true;
                    }
                    const auto *scope = field.keep_count_scope ? record.count_parent : &record;
                    if (element->count_parent && element->count_parent != scope) {
                        return false;
                    }
                    const auto child = self(self, *element, ancestors + 1);
                    if (!child || child >= 64) {
                        return false;
                    }
                    depth = (std::max)(depth, child + 1);
                    return true;
                };
                if ((!field.recurse && !field.recursive_rows && !visit(field.element)) ||
                    (field.alternative_element && !visit(field.alternative_element->record)) ||
                    (field.wire_element && !visit(field.wire_element->record))) {
                    return 0;
                }
                for (const auto &[selector, variant] : field.variants) {
                    if (!visit(variant)) {
                        return 0;
                    }
                }
                for (const auto &[selector, branch] : field.wire_references) {
                    if (!visit(branch.record) || (branch.bound_variant && !visit(branch.bound_variant->second)) ||
                        !std::ranges::all_of(branch.choices, [&](const auto &choice) {
                        return visit(choice.record);
                    })) {
                        return 0;
                    }
                }
            }
            return entry->second = depth;
        };
        for (const auto &[name, record] : output.records) {
            if (!height(height, record, 0)) {
                failure = {
                    code, std::format("FF25 feature record {} has a recursive or excessive element chain", name)};
                return false;
            }
        }
        std::map<const FeatureRecord *, bool> value_records;
        const auto value_record = [&](const auto &self, const FeatureRecord &layout) -> bool {
            const auto [entry, inserted] = value_records.try_emplace(&layout, false);
            if (!inserted) {
                return entry->second;
            }
            return entry->second = !layout.transport_script_words && !layout.wire_choice &&
                std::ranges::all_of(layout.fields, [&](const auto &field) {
                return (field.action == FeatureAction::inline_array || field.action == FeatureAction::embedded) &&
                    !field.condition && field.element && self(self, *field.element);
            });
        };
        for (const auto &[name, layout] : output.records) {
            for (const auto &field : layout.fields) {
                if (field.owner_asset_slots &&
                    (field.element->fields.empty() || !std::ranges::all_of(field.element->fields, [](const auto &slot) {
                    return slot.action == FeatureAction::asset && !slot.condition && slot.asset_variants.empty();
                }))) {
                    failure = {code,
                        std::format(
                            "FF25 owner slots {}.{} require unconditional inline asset slots", name, field.name)};
                    return false;
                }
                if (field.value_rows &&
                    (!value_record(value_record, *field.element) ||
                        (field.wire_element && !value_record(value_record, *field.wire_element->record)))) {
                    failure = {
                        code, std::format("FF25 value rows {}.{} contain a native read action", name, field.name)};
                    return false;
                }
            }
        }
        const auto images = output.records.find("WeaponImageGroup");
        if (images == output.records.end() || images->second.root) {
            failure = {code, "FF25 weapon and reticle inputs require the shared WeaponImageGroup record"};
            return false;
        }
        const auto payload_groups = output.records.find("NativePayloadGroups");
        if (payload_groups == output.records.end() || payload_groups->second.root) {
            failure = {code, "FF25 weapon, character and world inputs require NativePayloadGroups"};
            return false;
        }
        const auto record = [&](std::string_view name) -> const FeatureRecord * {
            const auto item = output.records.find(name);
            return item == output.records.end() ? nullptr : &item->second;
        };
        const auto sized = [](const FeatureRecord &value, std::string_view name, std::size_t width) {
            const auto field = value.wire.fields.find(name);
            return field != value.wire.fields.end() && !field->second.padding && field->second.width == width;
        };
        const auto image_slot = [](const FeatureRecord *value) {
            const auto *slot = value ? value->child("image") : nullptr;
            return slot && slot->action == FeatureAction::asset && slot->kind == 14;
        };
        const auto *grade = record("GradingClut");
        const auto *fog = record("FogSpline");
        if (!image_slot(grade) || !image_slot(fog) || !sized(*grade, "color_encoding", 1) ||
            !sized(*grade, "resolution", 4) || !sized(*fog, "start_distance", 4) ||
            !sized(*fog, "weighted_divisor_parameter", 4) || !sized(*fog, "range", 4)) {
            failure = {code, "FF25 scene color grade and fog require their declared image and scalar fields"};
            return false;
        }
        const auto *notify = record("AnimationNotify");
        if (!notify || notify->root) {
            failure = {code, "FF25 Mayhem and XCam require their shared animation notify layout"};
            return false;
        }
        const auto *weather = record("WeatherTile");
        const auto *tiles = record("WeatherTileVariants");
        const auto *variant = record("SparseWeatherVariant");
        const auto *legacy = record("SparseWeatherVariantLegacy");
        const auto *buffer = record("StreamBufferDescriptor");
        const auto *stream = buffer ? buffer->child("buffer") : nullptr;
        const auto *descriptor = weather ? weather->child("descriptor") : nullptr;
        const auto *variants = tiles ? tiles->child("variants") : nullptr;
        if (!stream || stream->action != FeatureAction::stream_buffer || !weather || !weather->root ||
            !sized(*weather, "registry_slot", 2) || !tiles || !sized(*tiles, "base_tile_slot", 2) || !descriptor ||
            descriptor->action != FeatureAction::embedded || descriptor->element != tiles || !variants ||
            variants->action != FeatureAction::array || variants->count_width != 2 || !variant ||
            variants->element != variant || !legacy) {
            failure = {code, "FF25 weather and stream buffer consumers lack their declared records"};
            return false;
        }
        for (const auto *type : {variant, legacy}) {
            for (const auto name : {"index_image", "lookup_image"}) {
                const auto *slot = type->child(name);
                if (!slot || slot->action != FeatureAction::asset || slot->kind != 14) {
                    failure = {code, std::format("FF25 sparse weather variant requires typed image slot {}", name)};
                    return false;
                }
            }
        }
        if (!std::ranges::all_of(sparse_weather_scale_fields, [&](const auto name) {
            return sized(*variant, name, 4);
        })) {
            failure = {code, "FF25 sparse weather variant requires its six coordinate scales"};
            return false;
        }
        if (!root_records(document, output, failure)) {
            return false;
        }
        const auto *decal = output.roots.at(125).fallback;
        if (!sized(*decal, "projection_flags", 4) ||
            !std::ranges::all_of(
                std::array{"allowed_projection_mask", "disabled_projection_mask"}, [&](const auto name) {
            const auto found = decal->constants.find(name);
            return found != decal->constants.end() && found->second <= UINT32_MAX;
        })) {
            failure = {code, "FF25 decal material requires declared projection flags"};
            return false;
        }
        const auto valid_attachment = [&](const FeatureRecord &record) {
            const auto valid_model = [&](std::string_view name) {
                return sized(record, name, 8);
            };
            return std::ranges::all_of(attachment_model_fields, valid_model) && sized(record, "default_override", 8) &&
                sized(record, "mount_tag", 8) && sized(record, "secondary_mount_tag", 8) &&
                (!record.wire.fields.contains("selection_flags") || sized(record, "selection_flags", 1)) &&
                (!record.wire.fields.contains("dual_wield") || sized(record, "dual_wield", 1));
        };
        const auto &attachment = output.roots.at(56);
        if (!valid_attachment(*attachment.fallback) ||
            !std::ranges::all_of(attachment.alternatives, [&](const auto &variant) {
            return valid_attachment(*variant.record);
        })) {
            failure = {code, "FF25 Attachment layouts lack their declared composition fields"};
            return false;
        }
        const auto weapon = [&](const FeatureRecord &record) {
            const auto [entry, inserted] = output.weapons.try_emplace(record.wire.size);
            if (!inserted || !weapon_projection(record, entry->second)) {
                failure = {code, std::format("Invalid FF25 Weapon projection for {}-byte root", record.wire.size)};
                return false;
            }
            return true;
        };
        const auto &weapon_root = output.roots.at(57);
        if (!weapon(*weapon_root.fallback) || !std::ranges::all_of(weapon_root.alternatives, [&](const auto &variant) {
            return weapon(*variant.record);
        })) {
            return false;
        }
        const auto &blueprint = output.roots.at(157);
        const auto valid_blueprint = [&](const FeatureRecord &record) {
            const auto valid_slots = [&](std::string_view name, std::uint32_t kind) {
                const auto *field = record.child(name);
                if (!field || field->action != FeatureAction::inline_array || !field->element || !field->fixed_count ||
                    !field->owner_asset_slots) {
                    return false;
                }
                const auto *asset = field->element->child("asset_00");
                return asset && asset->action == FeatureAction::asset && asset->kind == kind;
            };
            const auto *guard = record.child("extra_guard");
            const auto *extra = record.child("extra_attachments");
            const auto *second = record.child("second_extra_attachments");
            const auto valid_extra = [](const FeatureField *field) {
                return field && field->action == FeatureAction::array && field->count_width == 4;
            };
            return sized(record, "model", 8) && valid_slots("attachments", 56) && valid_slots("overrides", 158) &&
                guard && guard->action == FeatureAction::asset && guard->kind == 113 && valid_extra(extra) &&
                (!second || valid_extra(second));
        };
        if (!valid_blueprint(*blueprint.fallback) ||
            !std::ranges::all_of(blueprint.alternatives, [&](const auto &variant) {
            return valid_blueprint(*variant.record);
        })) {
            failure = {code, "FF25 WeaponBlueprint requires compatible model, slot and guard fields"};
            return false;
        }
        const auto fixed_record = [](const FeatureField *field) {
            return field && field->action == FeatureAction::array && field->fixed_count == 1 && field->element;
        };
        const auto counted_rows = [](const FeatureField *field, std::size_t width) {
            return field && field->action == FeatureAction::array && field->element && field->count_width == width &&
                !field->signed_count;
        };
        const auto file_name = [&](const FeatureField *field, bool requires_key) {
            return counted_rows(field, 4) && field->element->child("text") &&
                field->element->child("text")->action == FeatureAction::cstring && sized(*field->element, "text", 8) &&
                (!requires_key || sized(*field->element, "key", 8));
        };
        const auto mapped_name = [&](const FeatureField *field, bool may_be_indexed) {
            if (!counted_rows(field, 4)) {
                return false;
            }
            const auto &row = *field->element;
            const auto *name = row.child("name_or_key");
            const bool indexed = may_be_indexed && sized(row, "type", 2);
            const auto width = indexed ? 2u : 4u;
            const auto absent = row.constants.find("absent_file");
            return sized(row, "type", width) && sized(row, "file_index", indexed ? 4u : 2u) && name &&
                name->action == FeatureAction::cstring && sized(row, "name_or_key", 8) && name->condition &&
                name->condition->width == width && name->condition->offset == row.wire.at("type") &&
                absent != row.constants.end() && absent->second <= (indexed ? UINT32_MAX : UINT16_MAX);
        };
        const auto pose_pair = [&](const FeatureRecord &pair, const FeatureRecord &pose) {
            const auto *lengths = pair.child("lengths");
            const auto *frames = pair.child("frames");
            if (!lengths || !frames || pair.fields.size() != 2 || lengths != &pair.fields.front() ||
                lengths->action != FeatureAction::array || frames->action != FeatureAction::array || !frames->element ||
                lengths->element || lengths->stride < sizeof(std::uint16_t) || pair.count_parent != &pose ||
                !sized(pose, "frame_count", 4)) {
                return false;
            }
            for (const auto *field : {lengths, frames}) {
                if (field->count_terms.size() != 1 || field->sum_count_terms || field->wrap_count_product ||
                    field->count_bias || field->count_divisor != 1 || field->count_post_bias ||
                    field->count_post_scale != 1) {
                    return false;
                }
                const auto &count = field->count_terms.front();
                if (!count.parent || count.literal || count.range_end || count.width != 4 ||
                    count.offset != pose.wire.at("frame_count")) {
                    return false;
                }
            }
            const auto *data = frames->element->child("data");
            return data && data->action == FeatureAction::array && data->fixed_count == 1 && !data->element &&
                data->gated && sized(*frames->element, "data", 8);
        };
        const auto streaming_directory = [&](const FeatureRecord &layout) {
            const auto source = layout.constants.find("source_name_directory");
            const auto *pose = layout.child("pose");
            if (source == layout.constants.end() || source->second > 1 ||
                !layout.constants.contains("first_extra_name") || !pose || pose->action != FeatureAction::embedded ||
                !file_name(layout.child("file_rows"), true) ||
                !file_name(layout.child("extra_names"), source->second != 0) ||
                !mapped_name(layout.child("string_fields"), false) || !mapped_name(layout.child("asset_rows"), true)) {
                return false;
            }
            const auto extra_position = std::ranges::find(layout.fields, "extra_names", &FeatureField::name);
            if (std::ranges::find(layout.fields, "file_rows", &FeatureField::name) > extra_position) {
                return false;
            }
            return std::ranges::all_of(pose->element->fields, [&](const auto &field) {
                return field.action != FeatureAction::embedded || pose_pair(*field.element, *pose->element);
            });
        };
        const auto streaming_descriptor = [&](const FeatureRecord &layout) {
            const auto *plain = layout.child("assets");
            const auto *typed = layout.child("typed_assets");
            if (!plain || plain->action != FeatureAction::array || !plain->element ||
                plain->element->fields.size() != 1 || plain->element->fields.front().action != FeatureAction::asset ||
                !counted_rows(typed, 4) || !sized(*typed->element, "type", 4)) {
                return false;
            }
            const auto *slots = typed->element->child("assets");
            if (!counted_rows(slots, 4) || !sized(*slots->element, "asset", 8)) {
                return false;
            }
            const auto rva = slots->element->constants.find("reader_rva");
            return rva != slots->element->constants.end() && rva->second <= UINT32_MAX;
        };
        const auto &streaming = output.roots.at(76);
        const auto valid_streaming = [&](const FeatureRecord &streaming_root) {
            const auto *directory = streaming_root.child("directory");
            const auto *synthetic = streaming_root.child("synthetic");
            return !streaming_root.source_request && fixed_record(directory) && directory->wire_element &&
                directory->wire_element->use_bound_extent && streaming_directory(*directory->element) &&
                streaming_directory(*directory->wire_element->record) && fixed_record(synthetic) &&
                file_name(synthetic->element->child("names"), true) &&
                std::ranges::all_of(streaming_root.fields, [&](const auto &field) {
                return field.action != FeatureAction::embedded || streaming_descriptor(*field.element);
            });
        };
        if (!valid_streaming(*streaming.fallback) ||
            !std::ranges::all_of(streaming.alternatives, [&](const auto &variant) {
            return variant.changelist && variant.record->wire.size == streaming.fallback->wire.size &&
                valid_streaming(*variant.record);
        })) {
            failure = {code, "FF25 StreamingInfo requires compatible source, resource and name records"};
            return false;
        }
        const auto &mode = *output.roots.at(376).fallback;
        const auto *modules_field = mode.child("modules");
        const auto *frontend_field = mode.child("frontend");
        const auto *module_slot = counted_rows(modules_field, 8) ? modules_field->element->child("module") : nullptr;
        if (!module_slot || module_slot->action != FeatureAction::asset || module_slot->kind != 378 ||
            !frontend_field || frontend_field->action != FeatureAction::asset || frontend_field->kind != 378 ||
            !output.roots.at(376).alternatives.empty()) {
            failure = {code, "FF25 GameModeInit requires compatible module counts and source references"};
            return false;
        }
        const auto sound_bank = [&](const FeatureRecord &layout) {
            const auto *aliases = layout.child("aliases");
            if (!counted_rows(aliases, 4) || !sized(*aliases->element, "key", 8)) {
                return false;
            }
            const auto *variants = aliases->element->child("variants");
            const auto *sample = counted_rows(variants, 2) ? variants->element->child("sample") : nullptr;
            return sample && sample->action == FeatureAction::asset && sample->asset_variants.empty() &&
                sized(*variants->element, "sample", 8);
        };
        const auto &bank = output.roots.at(27);
        if (!sound_bank(*bank.fallback) || !std::ranges::all_of(bank.alternatives, [&](const auto &alternative) {
            return alternative.record->wire.size != bank.fallback->wire.size && sound_bank(*alternative.record);
        })) {
            failure = {code, "FF25 SoundBankTransient requires compatible alias and sample records"};
            return false;
        }
        for (const auto [kind, expected] : std::initializer_list<std::pair<std::uint32_t, const FeatureRecord *>>{
                 {44, grade}, {45, fog}, {259, weather}}) {
            const auto &root = output.roots.at(kind);
            if (root.fallback != expected || !root.alternatives.empty()) {
                failure = {code, std::format("FF25 kind {} requires its scene record without alternatives", kind)};
                return false;
            }
        }
        const auto image_columns = [&](const FeatureRecord *rows, std::size_t count) {
            if (!rows) {
                return false;
            }
            for (std::size_t slot = 0; slot < count; ++slot) {
                if (!sized(*rows, std::format("image_{}", slot), 2)) {
                    return false;
                }
            }
            return true;
        };
        const auto &terrain_root = output.roots.at(117);
        const auto validate_terrain = [&](const FeatureRecord &terrain) {
            const auto *chunks = terrain.child("chunks");
            const auto *descriptors = terrain.child("descriptors");
            const auto *images = terrain.child("images");
            const auto embedded = [](const FeatureField *field) {
                return field && field->action == FeatureAction::embedded && field->element;
            };
            if (!embedded(chunks) || !embedded(descriptors) || !counted_rows(images, 4) ||
                images->element->fields.size() != 1 || images->element->fields.front().action != FeatureAction::asset ||
                images->element->fields.front().kind != 14) {
                failure = {code, "FF25 terrain requires chunks, descriptors and image references"};
                return false;
            }
            if (!sized(terrain, "avt_enabled", 1) || !terrain.constants.contains("avt_enabled_value") ||
                !terrain.constants.contains("missing_image_index")) {
                failure = {code, "FF25 terrain requires its configured expanded root for AVT"};
                return false;
            }
            const auto &geometry = *chunks->element;
            if (geometry.wire.fields.contains("terrain_levels")) {
                const auto coverage_table = [&](const char *name, std::size_t stride) {
                    const auto *field = geometry.child(name);
                    return field && field->action == FeatureAction::array && field->stride == stride &&
                        field->count_width == 4 && !field->signed_count;
                };
                const bool has_mask = geometry.child("field_88") || geometry.child("field_98") ||
                    geometry.wire.fields.contains("coverage_depth") ||
                    geometry.wire.fields.contains("coverage_columns");
                if (has_mask == geometry.constants.contains("cutout_asset") || !sized(geometry, "terrain_levels", 4) ||
                    !sized(geometry, "terrain_center_x", 4) || !sized(geometry, "terrain_center_y", 4) ||
                    !sized(geometry, "terrain_half_x", 4) || !sized(geometry, "terrain_half_y", 4) ||
                    (has_mask &&
                        (!sized(geometry, "coverage_columns", 4) || !sized(geometry, "coverage_depth", 4) ||
                            !coverage_table("field_88", 2) || !coverage_table("field_98", 1)))) {
                    failure = {code, "FF25 terrain lacks its fixed LOD domain or coverage tables"};
                    return false;
                }
            }
            const auto *index_table = geometry.child("high_lod_indices");
            const auto *mesh_table = geometry.child("meshes");
            const auto *decal_table = geometry.child("materials");
            const auto *definition_table = descriptors->element->child("groups");
            const auto *region_table = descriptors->element->child("buffers");
            const auto *surfaces = geometry.child("surfaces");
            const auto *point_owner = terrain.child("point_table");
            const auto *points = embedded(point_owner) ? point_owner->element->child("points") : nullptr;
            if (!index_table || index_table->action != FeatureAction::array || index_table->count_width != 4 ||
                index_table->stride < 2 || !sized(geometry, "patch_count", 4) ||
                !sized(geometry, "vertices_per_patch", 4) || !sized(geometry, "avt_layer_count", 4) ||
                !counted_rows(mesh_table, 4) || !counted_rows(decal_table, 4) || !counted_rows(definition_table, 4) ||
                !counted_rows(region_table, 2) || !counted_rows(surfaces, 4) || !counted_rows(points, 4) ||
                !sized(*points->element, "x", 4) || !sized(*points->element, "y", 4)) {
                failure = {code, "FF25 terrain lacks its topology or decal tables"};
                return false;
            }
            const auto valid_surface = [&](const FeatureRecord &surface) {
                const auto *descriptor = surface.child("descriptor");
                const auto *layers = surface.child("layers");
                if (!embedded(descriptor) || !counted_rows(layers, 4)) {
                    return false;
                }
                const auto *mask = descriptor->element->child("buffer");
                const auto *indices = descriptor->element->child("indices");
                const auto &layer = *layers->element;
                if (&layer != record("TerrainClutterLayer")) {
                    const auto *generator = layer.child("generator");
                    if (!embedded(generator) || generator->offset != 0 ||
                        generator->element != record("TerrainClutterLayer") || !sized(layer, "local_rotation", 16) ||
                        !sized(layer, "local_translation", 12) || !sized(layer, "local_scale", 4)) {
                        return false;
                    }
                }
                return mask && mask->action == FeatureAction::buffer && indices &&
                    indices->action == FeatureAction::array && indices->count_width == 4 && indices->stride >= 2 &&
                    sized(surface, "rotation_x", 4) && sized(surface, "rotation_y", 4) &&
                    sized(surface, "rotation_z", 4) && sized(surface, "rotation_w", 4);
            };
            if (!valid_surface(*surfaces->element) ||
                (surfaces->wire_element && !valid_surface(*surfaces->wire_element->record))) {
                failure = {code, "FF25 terrain surface lacks its Clutter input fields"};
                return false;
            }
            const auto *layer = mesh_table->element->child("image_indices");
            const auto *region = region_table->element->child("buffer");
            if (!layer || layer->action != FeatureAction::array || layer->fixed_count != 1 ||
                !image_columns(layer->element, 9) || !image_columns(decal_table->element, 6) ||
                !image_columns(definition_table->element, 6) || !embedded(region) || region->element != buffer) {
                failure = {code, "FF25 terrain lacks its terrain image or decal payload fields"};
                return false;
            }
            return true;
        };
        if (!terrain_root.fallback || !validate_terrain(*terrain_root.fallback)) {
            return false;
        }
        for (const auto &variant : terrain_root.alternatives) {
            if (!validate_terrain(*variant.record)) {
                return false;
            }
        }
        const auto *cutout = record("VirtualCutoutMap");
        if (!cutout || !sized(*cutout, "page_side", 4) || !sized(*cutout, "columns", 4) ||
            !sized(*cutout, "page_count", 4) || !cutout->child("array_20") || !cutout->child("array_30") ||
            cutout->child("array_20")->stride != 2 || cutout->child("array_30")->stride != 4) {
            failure = {code, "FF25 terrain cutout page table or bit storage is invalid"};
            return false;
        }
        const auto *region = record("TerrainDecalRegion");
        const auto *planar = record("TerrainDecalPlanar");
        const auto *paged = record("TerrainDecalPaged");
        if (!region || !planar || !paged || !sized(*paged, "page", 4) ||
            !paged->constants.contains("page_index_mask") || !paged->constants.contains("page_level_shift") ||
            paged->constants.at("page_level_shift") >= 32) {
            failure = {code, "FF25 terrain requires both decal payload variants"};
            return false;
        }
        for (const auto prefix : {"planar", "paged"}) {
            if (!sized(*region, std::format("{}_presence", prefix), 8)) {
                failure = {code, "FF25 terrain decal payload lacks its presence field"};
                return false;
            }
            for (std::size_t range = 0; range < 3; ++range) {
                if (!sized(*region, std::format("{}_count_{}", prefix, range), 4)) {
                    failure = {code, "FF25 terrain decal payload lacks its range counts"};
                    return false;
                }
            }
        }
        for (const auto name : {"half_axis_u_x", "half_axis_u_y", "half_axis_v_x", "half_axis_v_y"}) {
            if (!sized(*planar, name, 2)) {
                failure = {code, "FF25 terrain planar decals lack their encoded axes"};
                return false;
            }
        }
        for (const auto *placement : {planar, paged}) {
            const auto &constants = placement->constants;
            if (!sized(*placement, "center_x", 4) || !sized(*placement, "center_y", 4) ||
                !sized(*placement, "selector", 2) || !sized(*placement, "saturation", 1) ||
                !sized(*placement, "tint", 4) || !constants.contains("definition_mask") ||
                !constants.contains("blend_mask") || !constants.contains("blend_shift") ||
                constants.at("blend_shift") >= 16 || !constants.contains("flip_u_mask") ||
                !constants.contains("flip_v_mask")) {
                failure = {code, "FF25 terrain decals lack their instance fields"};
                return false;
            }
        }
        const auto valid_height_root = [&](const FeatureRecord &height) {
            const auto *banks = height.child("banks");
            if (!counted_rows(banks, 4)) {
                return false;
            }
            for (const auto name : {"midpoint_x",
                     "midpoint_y",
                     "midpoint_z",
                     "half_size_x",
                     "half_size_y",
                     "half_size_z",
                     "height_bias",
                     "height_scale"}) {
                if (!sized(height, name, 4)) {
                    return false;
                }
            }
            const auto &bank = *banks->element;
            const auto *nodes = bank.child("nodes");
            if (!counted_rows(nodes, 4) || !sized(bank, "selector", 1) || !sized(bank, "mode", 1) ||
                !sized(bank, "levels", 1) || !sized(bank, "extent_x", 4) || !sized(bank, "extent_y", 4) ||
                !bank.constants.contains("unconditional_selector") || !bank.constants.contains("height_mode") ||
                !bank.constants.contains("maximum_levels") || !bank.constants.at("maximum_levels") ||
                bank.constants.at("maximum_levels") > 15) {
                return false;
            }
            const auto *page = nodes->element->child("page");
            return page && page->action == FeatureAction::array && page->buffer_element && page->fixed_count == 1 &&
                page->buffer_inline_element == record("VhmHeightTextureMetadata");
        };
        const auto &height_roots = output.roots.at(118);
        if (!valid_height_root(*height_roots.fallback) ||
            !std::ranges::all_of(height_roots.alternatives, [&](const auto &choice) {
            return valid_height_root(*choice.record);
        })) {
            failure = {code, "FF25 VHM lacks its height bank or node binding fields"};
            return false;
        }
        const auto *metadata = record("VhmHeightTextureMetadata");
        if (!metadata || !sized(*metadata, "upload_size", 4) || !sized(*metadata, "reserved", 4) ||
            !sized(*metadata, "width", 2) || !sized(*metadata, "height", 2)) {
            failure = {code, "FF25 VHM lacks its height texture metadata"};
            return false;
        }
        for (const auto name : {"field_08", "field_09", "field_0a", "field_0b"}) {
            if (!sized(*metadata, name, 1) || !metadata->constants.contains(name)) {
                failure = {code, "FF25 VHM lacks its verified texture format fields"};
                return false;
            }
        }
        for (const auto name : {"coarse_flags",
                 "coarse_width_a",
                 "coarse_width_b",
                 "fine_flags",
                 "fine_width",
                 "reserved",
                 "fine_pitch_alignment",
                 "coarse_upload_alignment"}) {
            if (!metadata->constants.contains(name)) {
                failure = {code, "FF25 VHM lacks its height texture footprint rules"};
                return false;
            }
        }
        for (const auto name : {"fine_pitch_alignment", "coarse_upload_alignment"}) {
            const auto alignment = metadata->constants.at(name);
            if (!std::has_single_bit(alignment) || alignment > 4096) {
                failure = {code, "FF25 VHM height texture alignment is invalid"};
                return false;
            }
        }
        const auto &virtual_texture = *output.roots.at(119).fallback;
        const auto *sets = virtual_texture.child("sets");
        const auto *pairs = counted_rows(sets, 4) ? sets->element->child("pairs") : nullptr;
        const auto *layer = record("VirtualTextureLayer");
        if (!sized(virtual_texture, "center_xy", 8) || !sized(virtual_texture, "half_extent_xy", 8) ||
            !counted_rows(pairs, 4) || !sized(*sets->element, "selector_a", 1) ||
            !sized(*sets->element, "selector_b", 1) || !layer) {
            failure = {code, "FF25 vtmdata lacks its configured set and pair records"};
            return false;
        }
        for (const auto name : {"page_a", "page_b"}) {
            const auto *page = pairs->element->child(name);
            if (!page || page->action != FeatureAction::array || !page->buffer_element || page->fixed_count != 1 ||
                page->buffer_inline_element != layer) {
                failure = {code, "FF25 vtmdata lacks its configured page binding"};
                return false;
            }
        }
        for (const auto name : {"storage_size", "byte_offset"}) {
            if (!sized(*layer, name, 4)) {
                failure = {code, "FF25 vtmdata lacks its texture storage range"};
                return false;
            }
        }
        for (const auto name : {"width", "height", "depth"}) {
            if (!sized(*layer, name, 2)) {
                failure = {code, "FF25 vtmdata lacks its texture dimensions"};
                return false;
            }
        }
        if (!sized(*layer, "mip_flags", 1) || !sized(*layer, "format", 1) ||
            !layer->constants.contains("missing_offset") || !layer->constants.contains("verified_depth") ||
            !layer->constants.contains("mip_mask") || !layer->constants.contains("verified_mips")) {
            failure = {code, "FF25 vtmdata lacks its verified texture format fields"};
            return false;
        }
        const auto valid_water_visibility = [](const FeatureRecord &visibility) {
            for (const auto name : {"moving_normal_map",
                     "projected_foam_mask",
                     "surface_color",
                     "local_foam_detail",
                     "local_foam_direction",
                     "thin_film_mask"}) {
                const auto *image = visibility.child(name);
                if (!image || image->action != FeatureAction::asset || image->kind != 14) {
                    return false;
                }
            }
            return true;
        };
        const auto &visibility = output.roots.at(153);
        if (!valid_water_visibility(*visibility.fallback) ||
            !std::ranges::all_of(visibility.alternatives, [&](const auto &choice) {
            return valid_water_visibility(*choice.record);
        })) {
            failure = {code, "FF25 WaterVis lacks its declared image bindings"};
            return false;
        }
        const auto valid_water_scene_grid = [&](const FeatureRecord &root) {
            const auto mode = root.constants.find("scene_grid");
            if (mode == root.constants.end() || mode->second > 1) {
                return false;
            }
            if (!mode->second) {
                return true;
            }
            const auto *embedded_grid = root.child("grid");
            if (!embedded_grid || embedded_grid->action != FeatureAction::embedded || !embedded_grid->element) {
                return false;
            }
            const auto &grid = *embedded_grid->element;
            for (const auto name : {"origin_x",
                     "origin_y",
                     "tile_size",
                     "flow_velocity",
                     "texture_size",
                     "grid_width",
                     "grid_height",
                     "provider_count",
                     "grid_tile_count"}) {
                if (!sized(grid, name, 4)) {
                    return false;
                }
            }
            const auto *providers = grid.child("providers");
            const auto *tiles = grid.child("grid_tile_records");
            const auto *shaders = grid.child("grid_tile_shader_records");
            const auto *cells = grid.child("grid_record_indices");
            const auto *shore = grid.child("shore_segments");
            const auto *shared = grid.child("shared_images");
            const auto *optical = grid.child("optical_images");
            if (!counted_rows(providers, 4) || !counted_rows(tiles, 4) || !counted_rows(shaders, 4) ||
                !counted_rows(shore, 4) || !counted_rows(shared, 4) || !counted_rows(optical, 4) || !cells ||
                !cells->element || !cells->signed_count || cells->count_terms.empty() ||
                !sized(*cells->element, "index", 4) || !grid.constants.contains("empty_cell")) {
                return false;
            }
            const auto *shared_image = shared->element->child("image");
            const auto *provider_images = providers->element->child("images");
            const auto *optical_image = optical->element->child("image");
            if (!shared_image || shared_image->kind != 14 || !counted_rows(provider_images, 4) ||
                provider_images->element != shared->element || optical_image != shared_image) {
                return false;
            }
            for (const auto name : {"x_a", "y_a", "x_b", "y_b"}) {
                if (!sized(*shore->element, name, 4)) {
                    return false;
                }
            }
            for (const auto name : {"provider",
                     "mask_selector",
                     "height_selector",
                     "flow_selector",
                     "depth_selector",
                     "thin_film_depth_selector"}) {
                if (!sized(*tiles->element, name, 2)) {
                    return false;
                }
            }
            for (const auto name :
                {"default_selector", "shared_selector_mask", "image_index_mask", "black_optical_selector"}) {
                const auto value = tiles->element->constants.find(name);
                if (value == tiles->element->constants.end() || value->second > UINT16_MAX) {
                    return false;
                }
            }
            const auto *common = shaders->element->child("common");
            if ((common && (common->action != FeatureAction::embedded || !common->element)) ||
                (shaders->element->wire.fields.contains("alternate_flow") &&
                    !sized(*shaders->element, "alternate_flow", 4))) {
                return false;
            }
            const auto &shader = common ? *common->element : *shaders->element;
            for (const auto name : {"origin_x",
                     "origin_y",
                     "height_scale",
                     "height_bias",
                     "depth_scale",
                     "depth_bias",
                     "thin_film_depth_scale",
                     "thin_film_depth_bias",
                     "mask_layer",
                     "height_layer",
                     "flow_layer",
                     "depth_layer",
                     "thin_film_depth_layer",
                     "shore_first",
                     "shore_count"}) {
                if (!sized(shader, name, 4)) {
                    return false;
                }
            }
            const auto lanes = [&](const FeatureField *table, std::string_view name, std::size_t width) {
                return table && table->action == FeatureAction::inline_array && table->fixed_count == 8 &&
                    table->element && sized(*table->element, name, width);
            };
            return lanes(tiles->element->child("optical_selectors"), "selector", 2) &&
                lanes(shader.child("optical_profiles"), "profile", 4) &&
                lanes(shader.child("optical_layers"), "layer", 4) &&
                shader.constants.contains("missing_optical_profile") &&
                shader.constants.contains("optical_profile_index_mask");
        };
        const auto &water = output.roots.at(142);
        if (!valid_water_scene_grid(*water.fallback) ||
            !std::ranges::all_of(water.alternatives, [&](const auto &choice) {
            return valid_water_scene_grid(*choice.record);
        })) {
            failure = {code, "FF25 landscape water grid lacks its explicitly supported layout"};
            return false;
        }
        const auto valid_character = [](const FeatureRecord &character) {
            for (const auto name : {"head_script", "body_script", "auxiliary_script"}) {
                const auto *field = character.child(name);
                if (!field || field->action != FeatureAction::script_string || !field->retain_script_source) {
                    return false;
                }
            }
            const auto *auxiliary = character.child("auxiliary_alias");
            return auxiliary && auxiliary->action == FeatureAction::asset && auxiliary->kind == 62;
        };
        const auto &character = output.roots.at(61);
        if (!valid_character(*character.fallback) ||
            !std::ranges::all_of(character.alternatives, [&](const auto &choice) {
            return valid_character(*choice.record);
        })) {
            failure = {code, "FF25 character requires the complete script sources and auxiliary alias"};
            return false;
        }
        const auto valid_operator = [&](const FeatureRecord &record) {
            const auto *skins = record.child("skins");
            const auto *slot = skins && skins->element ? skins->element->child("skin") : nullptr;
            const auto *codename = record.child("codename");
            const auto *gender = record.child("gender");
            return sized(record, "current_skin_key", 8) && sized(record, "default_skin_key", 8) && codename &&
                codename->action == FeatureAction::cstring && gender && gender->action == FeatureAction::cstring &&
                skins && skins->action == FeatureAction::array && skins->count_width == 8 && slot &&
                slot->action == FeatureAction::asset && slot->kind == 212 && slot->asset_variants.empty();
        };
        const auto valid_skin = [&](const FeatureRecord &record) {
            constexpr std::string_view fields[] = {
                "label_key", "head", "head_frontend", "body", "body_frontend", "viewhands", "viewlegs"};
            return std::ranges::all_of(fields, [&](std::string_view name) {
                return sized(record, name, 8);
            });
        };
        const auto &operators = output.roots.at(211);
        const auto &skins = output.roots.at(212);
        if (!valid_operator(*operators.fallback) || !valid_skin(*skins.fallback) ||
            !std::ranges::all_of(operators.alternatives,
                [&](const auto &choice) {
            return valid_operator(*choice.record);
        }) ||
            !std::ranges::all_of(skins.alternatives, [&](const auto &choice) {
            return valid_skin(*choice.record);
        })) {
            failure = {code, "FF25 operator and skin require their original keys, labels and typed selections"};
            return false;
        }
        const auto &module = *output.roots.at(378).fallback;
        const auto *module_names = module.child("names");
        const auto *module_text =
            module_names && module_names->element ? module_names->element->child("text") : nullptr;
        if (!sized(module, "opaque_prefix_word", 4) || !sized(module, "opaque_suffix", 8) || !module_names ||
            module_names->action != FeatureAction::array || module_names->count_width != 4 || !module_text ||
            module_text->action != FeatureAction::cstring || !output.roots.at(378).alternatives.empty()) {
            failure = {code, "FF25 FastFileModule requires its comparison words and native name array"};
            return false;
        }
        const auto valid_light = [](const FeatureRecord &record) {
            for (const auto name : {"array_d0", "array_d8"}) {
                const auto *array = record.child(name);
                if (!array || array->action != FeatureAction::array || !array->count_width) {
                    return false;
                }
            }
            const auto *name = record.child("name");
            return name && name->action == FeatureAction::cstring;
        };
        const auto &light = output.roots.at(146);
        if (!valid_light(*light.fallback) || !std::ranges::all_of(light.alternatives, [&](const auto &choice) {
            return valid_light(*choice.record);
        })) {
            failure = {code, "FF25 light state requires its counted arrays and string slot"};
            return false;
        }
        const auto valid_weather = [&](const FeatureRecord &record) {
            const auto *groups = record.child("curve_groups");
            if (!record.constants.contains("author_enabled_value") || !record.constants.contains("legacy_surface") ||
                !sized(record, "author_enabled", 1) || !sized(record, "base_wetness", 4) ||
                !sized(record, "base_puddles", 4) || !sized(record, "mode", 1) || !sized(record, "query_scale", 4) ||
                !groups || groups->action != FeatureAction::embedded || groups->element != &payload_groups->second) {
                return false;
            }
            if (record.constants.at("legacy_surface")) {
                const auto *optics = record.child("surface_optics");
                constexpr std::string_view optical_fields[] = {"colour_r",
                    "colour_g",
                    "colour_b",
                    "transmittance_r",
                    "transmittance_g",
                    "transmittance_b",
                    "thickness"};
                return sized(record, "lower_layer_amount", 4) && sized(record, "classified_layer_amount", 4) &&
                    sized(record, "height_mask_amount", 4) && sized(record, "optical_mode", 1) &&
                    sized(record, "rain_scale", 4) && optics && optics->action == FeatureAction::embedded &&
                    std::ranges::all_of(optical_fields,
                        [&](const auto name) {
                    return sized(*optics->element, name, 4);
                }) &&
                    (!record.constants.contains("legacy_rain_curve") ||
                        (sized(record, "rain_mask", 1) && record.constants.contains("supported_rain_mask")));
            }
            return sized(record, "selection_mask", 4);
        };
        const auto &weather_config_root = output.roots.at(256);
        if (!valid_weather(*weather_config_root.fallback) ||
            !std::ranges::all_of(weather_config_root.alternatives, [&](const auto &choice) {
            return valid_weather(*choice.record);
        })) {
            failure = {code, "FF25 weather requires its surface parameters"};
            return false;
        }
        const auto valid_state = [&](const FeatureRecord &record) {
            const auto *prefix = record.child("prefix");
            const auto *scripts =
                prefix && prefix->action == FeatureAction::embedded ? prefix->element->child("script_rows") : nullptr;
            const auto *tail = record.child("tail_rows");
            const auto *params = tail && tail->element ? tail->element->child("parameters") : nullptr;
            const auto *descriptor = record.child("weather_descriptor");
            const auto *weather = descriptor && descriptor->action == FeatureAction::embedded
                ? descriptor->element->child("weather")
                : nullptr;
            const auto *weather_slot = weather && weather->element ? weather->element->child("weather") : nullptr;
            return record.constants.contains("clock_available") && record.constants.contains("compact_mp") && scripts &&
                sized(record, "curve_use_constant", 1) && record.constants.contains("legacy_rain_gate_bias") &&
                (!record.constants.at("compact_mp") || sized(record, "drying_rate", 4)) && weather &&
                weather->count_width == 2 && weather_slot && weather_slot->action == FeatureAction::asset &&
                weather_slot->kind == 256 && sized(*descriptor->element, "primary_index", 2) &&
                descriptor->element->constants.contains("empty_primary_index") &&
                record.constants.at("legacy_rain_gate_bias") <= descriptor->element->wire.size - 2 -
                    (std::max)(descriptor->element->wire.at("primary_index"), weather->count_offset) &&
                scripts->count_width == 4 && scripts->element && sized(*scripts->element, "script", 4) &&
                sized(*scripts->element, "start_phase", 4) && sized(*scripts->element, "end_phase", 4) && tail &&
                tail->count_width == 4 && tail->element && sized(*tail->element, "key", 8) && params &&
                params->count_width == 1 && params->element && sized(*params->element, "key", 8) &&
                sized(*params->element, "phase_bits", 8) &&
                (!record.constants.at("clock_available") ||
                    (sized(record, "minutes", 4) && sized(record, "end_policy", 1)));
        };
        const auto &state = output.roots.at(257);
        if (!state.pool_choice || !valid_state(*state.fallback) || !valid_state(*state.pool_choice->candidate) ||
            !std::ranges::all_of(state.alternatives, [&](const auto &choice) {
            return valid_state(*choice.record);
        })) {
            failure = {code, "FF25 weather state requires source-pool selection and declared clock fields"};
            return false;
        }
        const auto &weather_map = output.roots.at(258);
        const auto valid_map = [&](const FeatureRecord &record) {
            return record.constants.contains("author_enabled_value") && sized(record, "author_enabled", 1);
        };
        if (!valid_map(*weather_map.fallback) ||
            !std::ranges::all_of(weather_map.alternatives, [&](const auto &choice) {
            return valid_map(*choice.record);
        })) {
            failure = {code, "FF25 weather map requires its author selection byte"};
            return false;
        }
        const auto valid_layer = [&](const FeatureRecord &layout) {
            const auto *common = layout.child("common");
            const auto *groups = layout.child("groups");
            const auto image_fields = [](const FeatureRecord &record) {
                for (const auto name : {"colour_reflectance", "normal_surface", "coverage", "emission"}) {
                    const auto *image = record.child(name);
                    if (!image || image->action != FeatureAction::asset || image->kind != 14) {
                        return false;
                    }
                }
                return true;
            };
            if (!common || common->action != FeatureAction::embedded || !groups ||
                groups->action != FeatureAction::inline_array || groups->fixed_count != 8 ||
                !layout.constants.contains("surface_supported") || !image_fields(*common->element) ||
                !image_fields(*groups->element)) {
                return false;
            }
            if (!layout.constants.at("surface_supported")) {
                return true;
            }
            const auto *categories = layout.child("categories");
            if (!categories || categories->action != FeatureAction::inline_array || categories->fixed_count != 10 ||
                !layout.constants.contains("author_enabled") || !layout.constants.contains("channel_flag_mask") ||
                !layout.constants.contains("classified_group") ||
                layout.constants.at("classified_group") >= *groups->fixed_count) {
                return false;
            }
            const auto &primary = *common->element;
            const auto &group = *groups->element;
            const auto &category = *categories->element;
            constexpr std::string_view common_flags[] = {
                "colour_flags", "coverage_target", "author_1", "author_2", "author_3", "author_4"};
            constexpr std::string_view common_scalars[] = {"emission_scale", "coverage_minimum", "coverage_maximum"};
            constexpr std::string_view group_flags[] = {
                "colour_flags", "coverage_target", "override_flags", "override_mask"};
            constexpr std::string_view group_scalars[] = {
                "emission_scale", "uv_size", "transition_width", "smoothness", "exponent"};
            constexpr std::string_view category_flags[] = {
                "use_category", "slope_enabled", "smoothness_enabled", "invert_smoothness"};
            constexpr std::string_view category_scalars[] = {
                "smoothness", "exponent", "slope_minimum", "slope_maximum", "smoothness_minimum", "smoothness_maximum"};
            const auto fields_valid =
                [&](const FeatureRecord &record, std::span<const std::string_view> names, std::size_t width) {
                return std::ranges::all_of(names, [&](const auto name) {
                    return sized(record, name, width);
                });
            };
            return fields_valid(primary, common_flags, 1) && fields_valid(primary, common_scalars, 4) &&
                fields_valid(group, group_flags, 1) && fields_valid(group, group_scalars, 4) &&
                fields_valid(category, category_flags, 1) && fields_valid(category, category_scalars, 4) &&
                (!group.wire.fields.contains("smoothness_enabled") || sized(group, "smoothness_enabled", 1)) &&
                (!category.wire.fields.contains("occlusion_enabled") || sized(category, "occlusion_enabled", 1));
        };
        const auto &weather_layer_root = output.roots.at(372);
        if (!valid_layer(*weather_layer_root.fallback) ||
            !std::ranges::all_of(weather_layer_root.alternatives, [&](const auto &choice) {
            return valid_layer(*choice.record);
        })) {
            failure = {code, "FF25 weather layer requires its declared image, surface and category fields"};
            return false;
        }
        const auto valid_sky = [&](const FeatureRecord &record) {
            const auto count = record.wire.fields.find("sample_count");
            if (count == record.wire.fields.end() || count->second.width != 4) {
                return false;
            }
            const auto table = [&](std::string_view name) -> const FeatureRecord * {
                const auto *field = record.child(name);
                return field && field->action == FeatureAction::array && field->element && field->eager_count &&
                        field->count_width == 4 && field->count_offset == count->second.offset
                    ? field->element
                    : nullptr;
            };
            for (const auto name : {"image_table_0", "image_table_1"}) {
                const auto *rows = table(name);
                const auto *image = rows ? rows->child("image") : nullptr;
                if (!image || image->action != FeatureAction::asset || image->kind != 14) {
                    return false;
                }
            }
            const auto *samples = table("sample_records");
            return samples && std::ranges::all_of(sky_sample_lanes, [&](const auto field) {
                return sized(*samples, field, 4);
            });
        };
        const auto &time_lapse = output.roots.at(161);
        if (!time_lapse.slot_choice || !valid_sky(*time_lapse.slot_choice->candidate) ||
            !valid_sky(*time_lapse.fallback) || !std::ranges::all_of(time_lapse.alternatives, [&](const auto &choice) {
            return valid_sky(*choice.record);
        })) {
            failure = {code, "FF25 sky sequence requires its declared image and sample tables"};
            return false;
        }
        const auto valid_cloud = [&](const FeatureRecord &cloud) {
            constexpr std::string_view names[] = {"noise_0",
                "noise_1",
                "linear_noise_x",
                "linear_noise_y",
                "linear_noise_z",
                "minimum_x",
                "minimum_y",
                "minimum_z",
                "extent_x",
                "extent_y",
                "extent_z",
                "velocity_x",
                "velocity_y",
                "velocity_z",
                "color_r",
                "color_g",
                "color_b",
                "rotation",
                "translation_scale",
                "time_scale",
                "density_clamp",
                "density_mode",
                "noise_legacy",
                "noise_linear",
                "noise_blend",
                "density_0",
                "strength",
                "density_2",
                "occlusion_scale",
                "phase_anisotropy"};
            constexpr std::string_view images[] = {"type_map", "profiles", "distance_field", "noise_volume"};
            return sized(cloud, "tiled", 1) &&
                std::ranges::all_of(names,
                    [&](const auto name) {
                return sized(cloud, name, 4);
            }) &&
                std::ranges::all_of(images, [&](const auto name) {
                const auto *image = cloud.child(name);
                return image && image->action == FeatureAction::asset && image->kind == 14;
            });
        };
        const auto &cloud_root = output.roots.at(140);
        if (!valid_cloud(*cloud_root.fallback) ||
            !std::ranges::all_of(cloud_root.alternatives, [&](const auto &choice) {
            return valid_cloud(*choice.record);
        })) {
            failure = {code, "FF25 volumetric cloud requires its declared bounds, inputs and density parameters"};
            return false;
        }
        const auto valid_indoor = [&](const FeatureRecord &tile) {
            const auto *levels = tile.child("levels");
            const auto *buffer = tile.child("nodes");
            return levels && levels->action == FeatureAction::inline_array && levels->fixed_count &&
                *levels->fixed_count && sized(*levels->element, "offset", 4) && buffer &&
                buffer->action == FeatureAction::buffer && sized(tile, "min_z", 4) && sized(tile, "max_z", 4) &&
                sized(tile, "node_count", 4) && sized(tile, "damage_count", 4) && sized(tile, "last_level", 1) &&
                tile.constants.contains("resident_active") && tile.constants.contains("stream_disabled_mask") &&
                tile.constants.contains("unsupported_flags") && tile.constants.contains("stream_alignment") &&
                tile.constants.at("stream_alignment") <= 4096 &&
                std::has_single_bit(tile.constants.at("stream_alignment"));
        };
        const auto &indoor_root = output.roots.at(302);
        const auto *indoor_node = record("IndoorExclusionPackedNode");
        const auto *indoor_damage = record("IndoorExclusionDamageRow");
        const auto *indoor_metadata = record("IndoorExclusionMetadata");
        constexpr std::string_view node_constants[] = {
            "tag_mask", "value_shift", "height_bits", "empty_tag", "height_tag", "branch_tag", "damage_tag"};
        constexpr std::string_view metadata_fields[] = {
            "node_offset", "node_stride", "node_count", "damage_offset", "damage_stride", "damage_count"};
        if (!valid_indoor(*indoor_root.fallback) ||
            !std::ranges::all_of(indoor_root.alternatives,
                [&](const auto &choice) {
            return valid_indoor(*choice.record);
        }) ||
            !indoor_node || !sized(*indoor_node, "tagged_node", 4) ||
            !std::ranges::all_of(node_constants,
                [&](const auto name) {
            return indoor_node->constants.contains(name);
        }) ||
            indoor_node->constants.at("value_shift") >= 32 || indoor_node->constants.at("height_bits") >= 32 ||
            !indoor_damage || !sized(*indoor_damage, "intact_height", 4) || !indoor_metadata ||
            !std::ranges::all_of(metadata_fields, [&](const auto name) {
            return sized(*indoor_metadata, name, 4);
        })) {
            failure = {code, "FF25 indoor exclusion requires tile, level, node and stream metadata fields"};
            return false;
        }
        const auto *world_shell = record("WorldShell");
        if (!world_shell || !world_shell->root || !sized(*world_shell, "world", 8)) {
            failure = {code, "FF25 World requires its wrapper and body slot"};
            return false;
        }
        const auto has_asset = [](const FeatureRecord *layout, std::string_view name, std::uint32_t kind) {
            const auto *field = layout ? layout->child(name) : nullptr;
            return field && field->action == FeatureAction::asset && field->kind == kind;
        };
        const auto valid_collision = [&](const FeatureRecord &collision_root) {
            const auto *collision_env = collision_root.child("collision_objects");
            const auto *collision_row = collision_env ? collision_env->element : nullptr;
            const auto *collision_groups = collision_row ? collision_row->child("groups") : nullptr;
            const auto *collision_planes =
                collision_groups && collision_groups->element ? collision_groups->element->child("planes") : nullptr;
            const auto *depth_field = collision_root.child("weather_depth_grid");
            const auto *depth_grid = depth_field ? depth_field->element : nullptr;
            const auto *depth_cells = depth_grid ? depth_grid->child("cells") : nullptr;
            const auto *depth_entries =
                depth_cells && depth_cells->element ? depth_cells->element->child("entries") : nullptr;
            if ((!sized(collision_root, "environment_count", 2) && !sized(collision_root, "environment_count", 1)) ||
                !sized(collision_root, "alternate_environment_count", 1) ||
                !sized(collision_root, "alternate_selector_limit", 1) ||
                !has_asset(&collision_root, "map_entities", 37) || !collision_env ||
                collision_env->action != FeatureAction::array || !collision_env->sum_count_terms ||
                collision_env->count_terms.size() != 2 ||
                collision_env->count_terms[0].offset != collision_root.wire.at("environment_count") ||
                !sized(collision_root, "environment_count", collision_env->count_terms[0].width) ||
                collision_env->count_terms[1].offset != collision_root.wire.at("alternate_environment_count") ||
                collision_env->count_terms[1].width != 1 || !collision_row ||
                !sized(*collision_row, "light_selector", 2) || !sized(*collision_row, "sun_angle_degrees", 4) ||
                !has_asset(collision_row, "time_lapse_sky", 161) || !has_asset(collision_row, "material_0", 10) ||
                !has_asset(collision_row, "material_1", 10) || !collision_groups ||
                !sized(*collision_row, "group_count", 2) || collision_groups->count_width != 2 ||
                collision_groups->count_offset != collision_row->wire.at("group_count") || !collision_planes ||
                !collision_planes->element || collision_planes->count_width != 4 ||
                !std::ranges::all_of(
                    std::array{"minimum_x", "minimum_y", "minimum_z", "maximum_x", "maximum_y", "maximum_z"},
                    [&](const auto field) {
                return sized(*collision_row, field, 4);
            }) ||
                !std::ranges::all_of(std::array{"x", "y", "z", "w"},
                    [&](const auto field) {
                return sized(*collision_planes->element, field, 4);
            }) ||
                !depth_field || depth_field->action != FeatureAction::array || depth_field->fixed_count != 1 ||
                !depth_cells || depth_cells->action != FeatureAction::inline_array ||
                !depth_grid->constants.contains("grid_width") || !depth_grid->constants.contains("tile_extent") ||
                !depth_grid->constants.contains("origin_distance") || !depth_grid->constants.at("tile_extent") ||
                !depth_entries || depth_entries->count_width != 4 || !has_asset(depth_entries->element, "tile", 302)) {
                failure = {code, "FF25 collision map requires its environment tables and weather depth grid"};
                return false;
            }
            const auto grid_width = depth_grid->constants.at("grid_width");
            if (!grid_width || grid_width > *depth_cells->fixed_count ||
                grid_width * grid_width != *depth_cells->fixed_count) {
                failure = {code, "FF25 collision map weather depth grid dimensions differ from the declared rows"};
                return false;
            }
            return true;
        };
        const auto &collision = output.roots.at(28);
        if (!valid_collision(*collision.fallback) ||
            !std::ranges::all_of(collision.alternatives, [&](const auto &choice) {
            return valid_collision(*choice.record);
        })) {
            return false;
        }
        const auto valid_water_profile = [&](const FeatureRecord &layout) {
            constexpr std::string_view fields[] = {"surface_red",
                "surface_green",
                "surface_blue",
                "surface_alpha",
                "base_smoothness",
                "scattering_phase",
                "scatter_red",
                "scatter_green",
                "scatter_blue",
                "absorption_red",
                "absorption_green",
                "absorption_blue",
                "film_scale",
                "film_bias",
                "wave_response",
                "smoothness_depth_0",
                "smoothness_depth_1",
                "smoothness_depth_2",
                "smoothness_depth_3",
                "normal_world_frequency",
                "normal_uv_x",
                "normal_uv_y",
                "normal_velocity_scale",
                "normal_velocity_bias",
                "normal_speed_multiplier",
                "normal_cell_frequency",
                "normal_cell_uv_scale",
                "normal_flow_mip_floor",
                "foam_depth_scale",
                "foam_depth_bias",
                "foam_vertex_scale",
                "foam_vertex_bias",
                "foam_vertex_detail_scale",
                "foam_vertex_detail_bias",
                "foam_texture_scale",
                "foam_texture_bias",
                "foam_red",
                "foam_green",
                "foam_blue",
                "foam_alpha",
                "foam_vertex_width",
                "foam_color_row",
                "foam_detail_coverage",
                "foam_edge_width",
                "foam_edge_power",
                "foam_coordinate_offset_scale",
                "foam_direction_strength",
                "foam_mask_frequency",
                "foam_direction_frequency",
                "foam_phase_variation_frequency",
                "foam_tile_flow_mix",
                "foam_phase_speed",
                "foam_phase_period",
                "foam_phase_frequency",
                "foam_mask_scale",
                "foam_mask_bias",
                "foam_drive_scale",
                "foam_drive_bias",
                "foam_uv_x",
                "foam_uv_y",
                "film_world_frequency",
                "foam_coverage_remap_width",
                "foam_projected_world_frequency",
                "surface_flags",
                "wave_count"};
            constexpr std::string_view masks[] = {"surface_texture_mask",
                "projected_foam_mask",
                "vertex_foam_mask",
                "foam_motion_mask",
                "foam_detail_mask",
                "foam_coverage_mask"};
            const auto *waves = layout.child("waves");
            const auto *layers = layout.child("surface_layers");
            return waves && waves->action == FeatureAction::inline_array && layers &&
                layers->action == FeatureAction::inline_array && layers->fixed_count == 4 &&
                sized(*layers->element, "selector", 4) && sized(*layers->element, "alpha_scale", 4) &&
                sized(*layers->element, "alpha_bias", 4) &&
                std::ranges::all_of(std::array{"wave_number",
                                        "amplitude",
                                        "angular_speed",
                                        "horizontal_strength",
                                        "direction_x",
                                        "direction_y",
                                        "phase"},
                    [&](const auto field) {
                return sized(*waves->element, field, 4);
            }) &&
                std::ranges::all_of(fields,
                    [&](const auto field) {
                return sized(layout, field, 4);
            }) &&
                std::ranges::all_of(masks,
                    [&](const auto name) {
                const auto mask = layout.constants.find(name);
                return mask != layout.constants.end() && mask->second && mask->second <= UINT32_MAX;
            }) &&
                layout.constants.contains("current_profile");
        };
        const auto *base_entities = record("MapEntities2376");
        const auto *current_entities = record("MapEntities2424");
        const auto &entity_root = output.roots.at(37);
        if (!base_entities || !current_entities || base_entities->wire.size == current_entities->wire.size ||
            entity_root.fallback != base_entities || entity_root.alternatives.size() != 2 ||
            !entity_root.alternatives.front().changelist ||
            entity_root.alternatives.back().record != current_entities) {
            failure = {code, "FF25 MapEnts requires a build override and two distinct default extents"};
            return false;
        }
        for (const auto *map : {base_entities, current_entities, entity_root.alternatives.front().record}) {
            const auto *visibility_refs = map->child("water_visibility");
            const auto *selectors = map->child("water_selectors");
            const auto *profiles = map->child("water_profiles");
            if (!sized(*map, "local_wind_count", 4) || !map->constants.contains("current_map") || !visibility_refs ||
                !has_asset(visibility_refs->element, "config", 153) || !selectors || !selectors->element ||
                !sized(*selectors->element, "selector", 4) || !profiles || profiles->count_width != 4 ||
                !profiles->element || selectors->count_width != 4 ||
                selectors->count_offset != profiles->count_offset || !valid_water_profile(*profiles->element) ||
                (profiles->wire_element &&
                    (profiles->wire_element->record->wire.size == profiles->element->wire.size ||
                        !valid_water_profile(*profiles->wire_element->record)))) {
                failure = {code, "FF25 MapEnts water profile requires consistent group slots and typed rows"};
                return false;
            }
        }
        const auto &water_visibility_root = output.roots.at(153);
        const auto has_normal_gates = [&](const FeatureRecord &layout) {
            return sized(layout, "moving_normal_gate_d8", 1) && sized(layout, "moving_normal_gate_e5", 1);
        };
        if (!has_normal_gates(*water_visibility_root.fallback) ||
            !std::ranges::all_of(water_visibility_root.alternatives, [&](const auto &variant) {
            return has_normal_gates(*variant.record);
        })) {
            failure = {code, "FF25 WaterVis requires the declared moving normal selectors"};
            return false;
        }
        const auto *spawn_root = output.roots.at(39).fallback->child("spawn_table");
        const auto *spawn_rows = spawn_root && spawn_root->action == FeatureAction::embedded
            ? spawn_root->element->child("spawns")
            : nullptr;
        if (!spawn_rows || spawn_rows->action != FeatureAction::array || spawn_rows->count_width != 2) {
            failure = {code, "FF25 MapSpawnPoints requires the declared spawn table count"};
            return false;
        }
        const auto *map_light = record("MapLightRecord");
        const auto *map_light_selectable = record("MapLightRecordSelectable");
        const auto *light_legacy = record("ComMapAuthoredLightLegacy");
        const auto *light_current = record("ComMapAuthoredLightCurrent");
        const auto *light_id = record("ComMapLightId");
        const auto *com_map_body = output.roots.at(29).fallback->child("body");
        const auto valid_map_light = [&](const FeatureRecord *layout) {
            constexpr std::string_view names[] = {"intensity",
                "color_r",
                "color_g",
                "color_b",
                "direction_x",
                "direction_y",
                "direction_z",
                "position_x",
                "position_y",
                "position_z",
                "radius",
                "segment_width",
                "segment_x",
                "segment_y",
                "segment_z",
                "outer_cosine",
                "inner_cosine",
                "fade_fraction",
                "segment_shape",
                "far_start",
                "far_length",
                "near_start",
                "near_length",
                "field_e0",
                "water_sun_scale",
                "field_e8",
                "field_ec",
                "flags"};
            const auto *planes = layout ? layout->child("collision_planes") : nullptr;
            const auto *auxiliary = layout ? layout->child("auxiliary") : nullptr;
            return planes && planes->action == FeatureAction::array && auxiliary &&
                auxiliary->action == FeatureAction::array && auxiliary->fixed_count == 1 && auxiliary->element &&
                auxiliary->value_rows && layout->constants.contains("prefix_slots_bytes") &&
                layout->constants.at("prefix_slots_bytes") <= layout->wire.size &&
                layout->constants.contains("water_sun_mode_shift") &&
                layout->constants.at("water_sun_mode_shift") < 32 &&
                layout->constants.contains("water_sun_mode_mask") &&
                layout->constants.contains("water_sun_unit_mode") && std::ranges::all_of(names, [&](const auto name) {
                return sized(*layout, name, 4);
            });
        };
        const auto valid_authored = [&](const FeatureRecord *layout) {
            return layout && sized(*layout, "profile", 2) && sized(*layout, "type", 1) && sized(*layout, "shape", 1) &&
                sized(*layout, "global_fade", 1) && sized(*layout, "author_enable", 1) &&
                layout->constants.contains("null_type") && layout->constants.at("null_type") <= UINT8_MAX &&
                layout->constants.contains("null_profile") && layout->constants.at("null_profile") <= UINT16_MAX &&
                layout->constants.contains("author_enable_mask") &&
                layout->constants.at("author_enable_mask") <= UINT8_MAX;
        };
        if (!valid_map_light(map_light) || !valid_map_light(map_light_selectable) ||
            !map_light_selectable->child("auxiliary")->wire_element || !valid_authored(light_legacy) ||
            !valid_authored(light_current) || !sized(*light_current, "local_gate_0", 1) ||
            !sized(*light_current, "local_gate_1", 1) || !light_current->constants.contains("runtime_exclude_mask") ||
            !light_current->constants.contains("runtime_local_gate_mask") || !light_id || !sized(*light_id, "id", 2) ||
            !com_map_body || com_map_body->action != FeatureAction::array || com_map_body->fixed_count != 1 ||
            !com_map_body->wire_element || !com_map_body->wire_element->before_binding ||
            com_map_body->element->wire.size == com_map_body->wire_element->record->wire.size) {
            failure = {code, "FF25 ComMap and World require their declared native light rows and authored fields"};
            return false;
        }
        std::vector<const FeatureRecord *> map_bodies{com_map_body->element, com_map_body->wire_element->record};
        for (const auto &variant : output.roots.at(29).alternatives) {
            const auto *field = variant.record->child("body");
            if (!variant.changelist || !field || field->action != FeatureAction::array || field->fixed_count != 1 ||
                !field->element || field->wire_element) {
                failure = {code, "FF25 ComMap build requires one fixed body layout"};
                return false;
            }
            map_bodies.push_back(field->element);
        }
        for (const auto *body : map_bodies) {
            const auto *primary = body->child("light_records_0");
            const auto *secondary = body->child("light_records_1");
            const auto *ids = body->child("light_record_ids");
            const auto counted = [&](const FeatureField *field) {
                return field && field->action == FeatureAction::array && field->count_width == 4 &&
                    sized(*body, "light_record_count", 4) && field->count_offset == body->wire.at("light_record_count");
            };
            if (!counted(primary) || !counted(secondary) || !counted(ids) || ids->element != light_id ||
                (primary->element != map_light && primary->element != map_light_selectable) ||
                primary->element != secondary->element || !body->constants.contains("select_authored_layout") ||
                light_legacy->wire.size != primary->stride ||
                (body->constants.at("select_authored_layout") && light_current->wire.size != primary->stride)) {
                failure = {code, "FF25 ComMap requires coherent authored light, reference and ID table ranges"};
                return false;
            }
        }
        const auto valid_probes = [&](const FeatureRecord &layout, bool expanded) {
            const auto *addresses = layout.child("addresses");
            const auto *instances = layout.child("instances");
            const auto *images = layout.child("images");
            const auto *routes = layout.child("routes");
            const auto *sh = layout.child("sh_rows");
            const auto *pairs = routes && routes->element ? routes->element->child("pairs") : nullptr;
            const auto counted = [](const FeatureField *field, std::size_t width) {
                return field && field->action == FeatureAction::array && field->element && field->count_width == width;
            };
            return counted(addresses, 4) && sized(*addresses->element, "address", 4) &&
                sized(*addresses->element, "flags", 2) && addresses->element->constants.contains("partition_shift") &&
                addresses->element->constants.at("partition_shift") < 32 &&
                addresses->element->constants.contains("relighting_mask") &&
                addresses->element->constants.contains("relighting_value") && counted(instances, 4) &&
                sized(*instances->element, "probe_index", 4) && counted(images, 4) &&
                has_asset(images->element, "image", 14) && sized(layout, "images_per_state", 4) && counted(routes, 4) &&
                counted(pairs, 2) && sized(*pairs->element, "partition", 2) &&
                sized(*pairs->element, "descriptor", 2) && sh && sh->action == FeatureAction::array &&
                sh->count_terms.size() == 2 && !sh->count_terms[0].literal && !sh->count_terms[0].parent &&
                !sh->count_terms[0].range_end && sh->count_terms[0].width == 4 && sh->count_terms[1].literal &&
                *sh->count_terms[1].literal > 0 && *sh->count_terms[1].literal <= 1024 &&
                (!expanded ||
                    (sized(layout, "sh_states", 1) && layout.constants.contains("sh_state_mask") &&
                        layout.constants.at("sh_state_mask") <= UINT8_MAX));
        };
        const auto valid_weather_volume = [&](const FeatureRecord &layout) {
            return std::ranges::all_of(std::initializer_list<std::pair<const char *, int>>{{"header_word", 4},
                                           {"auxiliary_amount", 4},
                                           {"base_wetness", 4},
                                           {"puddle_amount", 4},
                                           {"classified_layer_amount", 4},
                                           {"lower_layer_amount", 4},
                                           {"edge_reciprocal_width", 4},
                                           {"channel_mask", 4},
                                           {"image_index_first", 4},
                                           {"image_index_second", 4},
                                           {"source_word_34", 4},
                                           {"first_projection_extent", 8},
                                           {"first_projection_scale", 8},
                                           {"first_projection_offset", 8},
                                           {"first_projection_border", 12},
                                           {"second_projection_extent", 8},
                                           {"second_projection_scale", 8},
                                           {"second_projection_offset", 8},
                                           {"second_projection_border", 16},
                                           {"rain_projection_extent", 8},
                                           {"rain_projection_scale", 8},
                                           {"rain_projection_offset", 8},
                                           {"rain_projection_border", 4}},
                [&](const auto &field) {
                return sized(layout, field.first, field.second);
            });
        };
        const auto valid_weather_rows = [&](const FeatureRecord &row) {
            const auto *descriptors = row.child("rows_28");
            const auto *bounds = row.child("rows_30");
            if (!descriptors || descriptors->count_width != 2 || !bounds || !bounds->element ||
                !sized(*bounds->element, "center", 12) || !sized(*bounds->element, "axes", 36) ||
                !sized(*bounds->element, "half_extent", 12) || !has_asset(&row, "weather_state", 257) ||
                !has_asset(&row, "weather_volume", 256) || !has_asset(&row, "cloud_0", 140) ||
                !has_asset(&row, "cloud_1", 140) || !row.constants.contains("nearest_puddle_page") ||
                !row.constants.contains("spatial_puddle_page") || !row.constants.contains("absent_image_index") ||
                row.constants.at("absent_image_index") > UINT16_MAX || !row.constants.contains("absent_rain_group") ||
                row.constants.at("absent_rain_group") > UINT16_MAX ||
                (descriptors->element && !valid_weather_volume(*descriptors->element))) {
                return false;
            }
            for (const auto name : {"rows_30", "rows_38", "rows_40", "rows_48", "rows_50", "rows_80"}) {
                const auto *field = row.child(name);
                if (!field || field->action != FeatureAction::array || field->count_width != descriptors->count_width ||
                    field->count_offset != descriptors->count_offset) {
                    return false;
                }
            }
            for (const auto name : {"rows_60", "rows_70"}) {
                const auto *images = row.child(name);
                if (!images || images->action != FeatureAction::array || images->count_width != 4 ||
                    !has_asset(images->element, "image", 14)) {
                    return false;
                }
            }
            if (!row.constants.at("nearest_puddle_page")) {
                return true;
            }
            const auto *groups = row.child("rows_88");
            return descriptors->element && groups && groups->count_width == 2 &&
                has_asset(groups->element, "image", 14) && sized(*groups->element, "weather", 8) &&
                sized(*groups->element, "initial_amount", 4) && sized(*groups->element, "initial_phase", 4) &&
                has_asset(row.child("rows_48")->element, "weather_volume", 256) && row.child("rows_50")->stride >= 2 &&
                row.child("rows_80")->stride >= 2;
        };
        const auto valid_world_weather = [&](const FeatureField *weather) {
            if (!weather || weather->action != FeatureAction::embedded) {
                return false;
            }
            const auto *nested = weather->element->child("core");
            if (nested && nested->action != FeatureAction::embedded) {
                return false;
            }
            const auto *core = nested ? nested->element : weather->element;
            const auto *rows = core->child("weather_rows");
            const auto *sparse = core->child("sparse");
            const auto *tiles =
                sparse && sparse->action == FeatureAction::embedded ? sparse->element->child("tiles") : nullptr;
            const auto *variants = tiles && tiles->element ? tiles->element->child("variants") : nullptr;
            if (!rows || rows->action != FeatureAction::array || !rows->element || rows->count_width != 4 ||
                !valid_weather_rows(*rows->element) || !has_asset(core, "weather_map", 258) ||
                !sized(*core, "global_wind_active", 1) || !sized(*core, "sparse_active", 1) ||
                !core->constants.contains("global_wind_scene") || !tiles || tiles->action != FeatureAction::array ||
                tiles->count_width != 2 || !sized(*sparse->element, "grid_selector", 2) || !variants ||
                variants->action != FeatureAction::array || variants->count_width != 2 ||
                !sized(*tiles->element, "base_tile_slot", 2) || !has_asset(variants->element, "index_image", 14) ||
                !has_asset(variants->element, "lookup_image", 14)) {
                return false;
            }
            const auto &variant = *variants->element;
            return !variant.wire.fields.contains("scale_0") ||
                std::ranges::all_of(std::views::iota(0, 6), [&](int index) {
                return sized(variant, std::format("scale_{}", index), 4);
            });
        };
        const auto valid_environment_presets = [&](const FeatureRecord &world) {
            const auto *owner = world.child("world_tail");
            if (!owner || owner->action != FeatureAction::array || owner->fixed_count != 1 || !owner->element) {
                return false;
            }
            const auto &tail = *owner->element;
            const auto *rows = tail.child("preset_rows");
            if (!rows || rows->count_width != 4 || !rows->element || !sized(*rows->element, "cloud_gain", 4) ||
                !sized(tail, "mode_8_routes", 80) || !sized(tail, "mode_8_count", 4) ||
                !sized(tail, "preset_flags", 2) || !sized(tail, "grid_minimum", 12) ||
                !sized(tail, "grid_maximum", 12) || !sized(tail, "grid_origin", 12) || !sized(tail, "grid_step", 12) ||
                !tail.constants.contains("grid_start") || !tail.constants.contains("cloud_mode_enabled")) {
                return false;
            }
            for (const auto name : {"grid_x", "grid_y", "grid_z"}) {
                const auto extent = tail.constants.find(name);
                if (extent == tail.constants.end() || !extent->second || extent->second > UINT16_MAX) {
                    return false;
                }
            }
            for (const auto name : {"preset_regions_0", "preset_regions_1", "preset_regions_2", "preset_regions_3"}) {
                const auto *table = tail.child(name);
                if (!table || table->count_width != 2 || !table->element || !sized(*table->element, "flags", 8) ||
                    !sized(*table->element, "weight", 4) || !sized(*table->element, "preset_index", 2)) {
                    return false;
                }
            }
            const auto *cells = tail.child("spatial_cells");
            const auto *indices = tail.child("spatial_indices");
            const auto *shapes = tail.child("spatial_shapes");
            const auto *auxiliaries = tail.child("spatial_auxiliaries");
            if (!cells || cells->count_width != 2 || !cells->element || !indices || indices->count_width != 4 ||
                indices->stride != 2 || !shapes || shapes->count_width != 4 || !shapes->element || !auxiliaries ||
                auxiliaries->count_width != 4 || !auxiliaries->element) {
                return false;
            }
            const auto extent = tail.constants.at("grid_x") * tail.constants.at("grid_y") *
                tail.constants.at("grid_z") * indices->stride;
            const auto grid = tail.constants.at("grid_start");
            if (grid > tail.wire.size || extent > tail.wire.size - grid) {
                return false;
            }
            const auto &shape = *shapes->element;
            const auto &auxiliary = *auxiliaries->element;
            return sized(*cells->element, "first_index", 4) && sized(*cells->element, "shape_count", 2) &&
                sized(*cells->element, "region_count", 2) &&
                std::ranges::all_of(std::initializer_list<std::pair<const char *, int>>{{"planes", 96},
                                        {"plane_scales", 24},
                                        {"sphere_center", 12},
                                        {"direction", 12},
                                        {"squared_radius", 4},
                                        {"distance_scale", 4},
                                        {"distance_offset", 4},
                                        {"direction_scale", 4},
                                        {"direction_offset", 4},
                                        {"kind", 1},
                                        {"auxiliary_range", 4}},
                    [&](const auto &field) {
                return sized(shape, field.first, field.second);
            }) &&
                sized(auxiliary, "axes", 36) && sized(auxiliary, "center", 12) && sized(auxiliary, "half_extent", 12) &&
                sized(auxiliary, "negative_scale", 12) && sized(auxiliary, "positive_scale", 12);
        };
        const auto valid_weather_depth = [&](const FeatureRecord &world) {
            const auto *table = world.child("image_rows");
            const auto selector = world.wire.fields.contains("weather_depth_selector");
            const auto minimum = world.wire.fields.contains("weather_depth_minimum");
            const auto maximum = world.wire.fields.contains("weather_depth_maximum");
            return table && table->count_width == 4 && has_asset(table->element, "image", 14) &&
                sized(*table->element, "center", 12) && sized(*table->element, "half_extent", 12) &&
                ((selector && sized(world, "weather_depth_selector", 1) && sized(world, "weather_depth_minimum", 4) &&
                     sized(world, "weather_depth_maximum", 4)) ||
                    (!selector && !minimum && !maximum));
        };
        const auto valid_view_regions = [&](const FeatureRecord &world) {
            const auto *bounds = world.child("fallback_probe_root_bounds");
            if (!world.constants.at("expanded")) {
                return bounds == nullptr;
            }
            const auto *regions = world.child("environment_rows");
            return bounds && bounds->action == FeatureAction::inline_array && sized(*bounds->element, "minimum", 12) &&
                sized(*bounds->element, "maximum", 12) && regions && regions->action == FeatureAction::array &&
                regions->count_width == 4 && regions->signed_count && regions->element &&
                sized(*regions->element, "center", 12) && sized(*regions->element, "half_extent", 12) &&
                sized(world, "fallback_probe_layered_destination", 4) &&
                sized(world, "fallback_probe_first_on_miss", 1);
        };
        const auto valid_draw_inputs = [&](const FeatureRecord &inputs) {
            const auto counted = [&](std::string_view name) -> const FeatureField * {
                const auto *field = inputs.child(name);
                return field && field->action == FeatureAction::array && field->count_width == 4 ? field : nullptr;
            };
            const auto *surfaces = counted("surfaces");
            const auto *bounds = counted("surface_bounds");
            const auto *partitions = counted("surface_partitions");
            const auto *draw = counted("surface_draw");
            const auto *materials = counted("materials");
            const auto *streams = counted("stream_buffers");
            const auto *stream_layout = streams ? streams->element : nullptr;
            const auto *stream = stream_layout ? stream_layout->child("stream_buffer") : nullptr;
            if (!surfaces || !surfaces->element || !bounds || !bounds->element || !partitions ||
                partitions->stride < 2 || partitions->count_offset != surfaces->count_offset ||
                bounds->count_offset != surfaces->count_offset || !draw || !draw->element || !materials ||
                !has_asset(materials->element, "material", 10) || !stream ||
                stream->action != FeatureAction::embedded || !stream->element->child("buffer") ||
                stream->element->child("buffer")->action != FeatureAction::stream_buffer ||
                !sized(*stream_layout, "vertex_bytes", 4) || !sized(*stream_layout, "lookup_count", 4) ||
                !inputs.constants.contains("partition_source") ||
                inputs.constants.at("partition_source") > UINT16_MAX ||
                !stream_layout->constants.contains("blob_alignment") ||
                !std::has_single_bit(stream_layout->constants.at("blob_alignment")) ||
                stream_layout->constants.at("blob_alignment") > iw_fastfile::RecordLayoutReader::max_size ||
                !stream_layout->constants.contains("lookup_stride") ||
                stream_layout->constants.at("lookup_stride") < 2 ||
                stream_layout->constants.at("lookup_stride") > iw_fastfile::RecordLayoutReader::max_size ||
                !sized(*bounds->element, "center", 12) || !sized(*bounds->element, "half_extent", 12)) {
                return false;
            }
            for (const auto &[name, width] : {std::pair{"lookup_base", 4},
                     {"meshlet_base", 4},
                     {"draw_index", 4},
                     {"material_index", 4},
                     {"face_count", 2},
                     {"meshlet_count", 2},
                     {"vertex_count", 2},
                     {"index_source", 2},
                     {"packed_base", 4}}) {
                if (!sized(*surfaces->element, name, width)) {
                    return false;
                }
            }
            for (const auto name : {"position_scale",
                     "vertex_source",
                     "lightmap_layer",
                     "vertex_layers",
                     "vertex_count",
                     "packed_bytes",
                     "positions",
                     "qtangents",
                     "lightmap_coordinates",
                     "colors",
                     "uv",
                     "packed_offset",
                     "displacement"}) {
                if (!sized(*draw->element, name, 4)) {
                    return false;
                }
            }
            const auto &packing = draw->element->constants;
            return sized(*draw->element, "position_origin", 12) && sized(*draw->element, "layer_frames", 12) &&
                packing.contains("position_axis_bits") && packing.at("position_axis_bits") > 0 &&
                packing.at("position_axis_bits") <= 64 / 3;
        };
        const auto valid_pose = [&](const FeatureRecord *pose) {
            return pose && sized(*pose, "position", 12) && sized(*pose, "orientation", 8) &&
                (sized(*pose, "scale", 2) || sized(*pose, "scale", 4)) && pose->constants.contains("position_scale") &&
                pose->constants.at("position_scale") > 0 && pose->constants.at("position_scale") <= UINT32_MAX &&
                pose->constants.contains("orientation_scale") && pose->constants.at("orientation_scale") > 0 &&
                pose->constants.at("orientation_scale") <= UINT32_MAX;
        };
        const auto valid_static_draw = [&](const FeatureRecord &draw) {
            const auto counted = [&](std::string_view name) -> const FeatureField * {
                const auto *field = draw.child(name);
                return field && field->action == FeatureAction::array && field->count_width == 4 ? field : nullptr;
            };
            const auto *models = counted("static_models");
            const auto *collections = counted("static_collections");
            const auto *selectors = counted("baked_selectors");
            const auto *poses = counted("instance_poses");
            if (!models || !has_asset(models->element, "model", 8) || !sized(*models->element, "flags", 1) ||
                !models->element->constants.contains("spline_mask") ||
                models->element->constants.at("spline_mask") > UINT8_MAX || !collections || !collections->element ||
                !sized(*collections->element, "first", 4) || !sized(*collections->element, "count", 2) ||
                !sized(*collections->element, "kind", 2) || !sized(*collections->element, "model_index", 2) ||
                !sized(*collections->element, "placement_data_index", 4) || !selectors || !selectors->element ||
                !sized(*selectors->element, "word", 4) || !selectors->element->constants.contains("partition_shift") ||
                selectors->element->constants.at("partition_shift") >= 32 ||
                !selectors->element->constants.contains("sample_mask") ||
                selectors->element->constants.at("sample_mask") > UINT32_MAX || !poses ||
                poses->count_offset != selectors->count_offset || !valid_pose(poses->element) ||
                !sized(*poses->element, "placement_flags", 2)) {
                return false;
            }
            for (const auto kind : {"ordinary_kind",
                     "alternate_ordinary_kind",
                     "spline_kind",
                     "procedural_kind",
                     "clutter_kind",
                     "ambient_kind"}) {
                if (!draw.constants.contains(kind) || draw.constants.at(kind) > UINT16_MAX) {
                    return false;
                }
            }
            const auto *ambient = counted("ambient_collections");
            const auto *ambient_poses = counted("ambient_poses");
            const auto *clutter = counted("clutter_collections");
            const auto *procedural = counted("procedural_indices");
            const auto *curve = counted("procedural_rows");
            const auto *spline_indices = counted("spline_indices");
            const auto *spline = counted("spline_rows");
            const auto *bounds = counted("spline_bounds");
            const auto *globals = draw.child("spline_globals");
            if (!ambient || !ambient->element || !sized(*ambient->element, "first", 4) ||
                !sized(*ambient->element, "count", 4) || !ambient_poses || !valid_pose(ambient_poses->element) ||
                !clutter || !clutter->element || !sized(*clutter->element, "collection", 4) ||
                !sized(*clutter->element, "surface", 2) || !sized(*clutter->element, "layer", 2) || !procedural ||
                procedural->stride < 2 || !curve || !curve->element || !sized(*curve->element, "control_points", 48) ||
                !sized(*curve->element, "transverse_axis", 12) || !sized(*curve->element, "radius", 4) ||
                !sized(*curve->element, "coefficient", 4) || !spline_indices || spline_indices->stride < 4 || !spline ||
                !spline->element || !bounds || bounds->count_offset != spline->count_offset ||
                !counted("spline_segments") || !globals || globals->action != FeatureAction::array ||
                globals->fixed_count != 1 || !globals->element || !sized(draw, "clutter_pose_count", 4) ||
                !sized(draw, "ambient_pose_suffix", 4) || !sized(draw, "count_44", 4)) {
                return false;
            }
            for (const auto name : {"origin_word", "scale_word", "horizontal_word", "segment_word"}) {
                if (!sized(*spline->element, name, 4)) {
                    return false;
                }
            }
            const auto &rules = spline->element->constants;
            for (const auto key : {"segment_count_shift",
                     "segment_reserved_shift",
                     "scale_index_shift",
                     "horizontal_shift",
                     "vertical_shift"}) {
                if (!rules.contains(key) || rules.at(key) >= 32) {
                    return false;
                }
            }
            for (const auto key : {"segment_start_mask",
                     "segment_count_mask",
                     "fixed_angle_mask",
                     "origin_index_mask",
                     "horizontal_mask",
                     "vertical_mask",
                     "fixed_angle_index_mask"}) {
                if (!rules.contains(key) || rules.at(key) > UINT32_MAX) {
                    return false;
                }
            }
            const auto has_entries = [&](std::string_view name, std::uint64_t highest, std::size_t stride) {
                const auto &fields = globals->element->wire.fields;
                const auto field = fields.find(name);
                return field != fields.end() && !field->second.padding && highest < field->second.width / stride;
            };
            return has_entries("origin", rules.at("origin_index_mask"), sizeof(float)) &&
                has_entries("scale", UINT32_MAX >> rules.at("scale_index_shift"), sizeof(float)) &&
                has_entries("horizontal", rules.at("horizontal_mask"), sizeof(float)) &&
                has_entries("vertical", rules.at("vertical_mask"), sizeof(float)) &&
                has_entries("fixed_angles", rules.at("fixed_angle_index_mask"), 4 * sizeof(float)) &&
                sized(*globals->element, "coefficients", 216);
        };
        const auto *sources = member(document, "map_sources");
        const auto source_flags = [](const Value *table, MapSourceFlags &flags) {
            return table && number(*table, "plain_mask", flags.plain_mask) && flags.plain_mask &&
                number(*table, "techsets_mask", flags.techsets_mask) && flags.techsets_mask &&
                number(*table, "entities", flags.entities) && flags.entities && number(*table, "ai", flags.ai) &&
                flags.ai;
        };
        const auto *cod25_sources = sources ? member(*sources, "cod25") : nullptr;
        if (!sources || !source_flags(member(*sources, "default"), output.default_sources) ||
            !source_flags(cod25_sources, output.cod25_sources) ||
            !number(*cod25_sources, "changelist", output.cod25_source_changelist) || !output.cod25_source_changelist) {
            failure = {code, "FF25 map sources require verified name masks and subset request flags"};
            return false;
        }
        const auto *body_rule = member(document, "world_body");
        const auto *build = body_rule ? member(*body_rule, "build") : nullptr;
        const auto *build_name = build ? member(*build, "record") : nullptr;
        std::uint32_t build_id = 0;
        if (!build_name || !build_name->is_string() || !number(*build, "changelist", build_id) || !build_id) {
            failure = {code, "FF25 World requires a valid build selector"};
            return false;
        }
        const auto *build_body = record(build_name->get_string());
        for (const std::string_view name : std::array<std::string_view, 6>{
                 "WorldB370", "WorldBEB0", "WorldC528", "WorldC530", "WorldC538", build_name->get_string()}) {
            const auto *world = record(name);
            if (!world || world->root || !world->constants.contains("rva") || !world->constants.contains("expanded") ||
                !world->constants.contains("compact") || !world->constants.contains("current_mp") ||
                !world->constants.contains("has_material_slot")) {
                failure = {code, std::format("FF25 World requires layout {}", name)};
                return false;
            }
            const auto *world_name = world->child("name");
            const auto *first = world->child("arrays_68");
            const auto *draw_inputs = world->child("draw_inputs");
            const auto *draw = world->child("draw");
            const auto *lights = world->child("light_records");
            const auto *probes = world->child("reflection_probes");
            const auto *partitions = world->child("partitions");
            const auto *partition_rows =
                partitions && partitions->element ? partitions->element->child("rows") : nullptr;
            const auto *visibility = world->child("visibility_arrays");
            const auto *environment = world->child("environment");
            const auto *images_and_buffers =
                environment && environment->element ? environment->element->child("images_and_buffers") : nullptr;
            const auto *decals = world->child("decals");
            const auto *decal_materials = decals && decals->element ? decals->element->child("materials") : nullptr;
            const auto *decal_masks = decals && decals->element ? decals->element->child("masks") : nullptr;
            if (!world_name || world_name->action != FeatureAction::cstring || !first ||
                first->action != FeatureAction::embedded || !draw_inputs ||
                draw_inputs->action != FeatureAction::embedded || !valid_draw_inputs(*draw_inputs->element) || !draw ||
                draw->action != FeatureAction::embedded || !valid_static_draw(*draw->element) ||
                (world->constants.at("expanded") && draw->element != record("WorldDrawExpanded")) || !lights ||
                lights->action != FeatureAction::array || lights->count_width != 4 ||
                (lights->element != map_light && lights->element != map_light_selectable) || !probes ||
                probes->action != FeatureAction::embedded ||
                !valid_probes(*probes->element, world->constants.at("expanded") != 0) || !partition_rows ||
                partition_rows->action != FeatureAction::inline_array ||
                !has_asset(partition_rows->element, "partition", 42) || !has_asset(world, "water_system", 142) ||
                !has_asset(world, "water_base_image", 14) ||
                (world->constants.at("has_material_slot") && !has_asset(world, "water_material", 10)) ||
                (world->constants.at("expanded") &&
                    !std::ranges::all_of(world_light_range_fields,
                        [&](const auto field) {
                return sized(*world, field, 4);
            })) ||
                !visibility || visibility->action != FeatureAction::embedded || !environment ||
                environment->action != FeatureAction::array || environment->fixed_count != 1 || !images_and_buffers ||
                images_and_buffers->action != FeatureAction::embedded ||
                !valid_world_weather(world->child("weather")) || !valid_weather_depth(*world) ||
                !valid_environment_presets(*world) || !valid_view_regions(*world) || !decals ||
                decals->action != FeatureAction::embedded || !decal_materials ||
                decal_materials->action != FeatureAction::array || decal_materials->count_width != 4 ||
                !has_asset(decal_materials->element, "material", 10) || !decal_masks ||
                decal_masks->action != FeatureAction::array || decal_masks->count_width != 4 ||
                !has_asset(decal_masks->element, "mask", 126) ||
                (world != build_body && !output.world_bodies.try_emplace(world->wire.size, world).second)) {
                failure = {code, std::format("Invalid FF25 World fields for {}", name)};
                return false;
            }
        }
        const auto *spline_rule = member(document, "world_spline");
        const auto *expanded_draw = record("WorldDrawExpanded");
        if (!spline_rule || !expanded_draw || !valid_static_draw(*expanded_draw)) {
            failure = {code, "FF25 World requires its declared spline geometry layout"};
            return false;
        }
        const auto *segment = expanded_draw->child("spline_segments")->element;
        const auto *bounds = expanded_draw->child("spline_bounds")->element;
        const auto &placement = *expanded_draw->child("spline_rows")->element;
        if (!segment || !sized(*segment, "translation", 12) || !bounds || !sized(*bounds, "center", 12) ||
            !sized(*bounds, "half_extent", 12)) {
            failure = {code, "FF25 spline geometry requires its declared segment translation and bounds"};
            return false;
        }
        const auto placement_offset = [&](std::string_view name) {
            return static_cast<std::uint32_t>(placement.wire.at(name));
        };
        const auto &rules = placement.constants;
        auto &spline = output.spline;
        spline.placement_size = static_cast<std::uint32_t>(placement.wire.size);
        spline.bounds_size = static_cast<std::uint32_t>(bounds->wire.size);
        spline.segment_size = static_cast<std::uint32_t>(segment->wire.size);
        spline.bounds_center = static_cast<std::uint32_t>(bounds->wire.at("center"));
        spline.bounds_extent = static_cast<std::uint32_t>(bounds->wire.at("half_extent"));
        spline.segment_translation = static_cast<std::uint32_t>(segment->wire.at("translation"));
        spline.fixed_angles = {
            placement_offset("origin_word"), 0, static_cast<std::uint32_t>(rules.at("fixed_angle_mask"))};
        spline.segment_count = {placement_offset("segment_word"),
            static_cast<std::uint32_t>(rules.at("segment_count_shift")),
            static_cast<std::uint32_t>(rules.at("segment_count_mask"))};
        const auto bit_range = [](const Value &spec, SplineBits &field) {
            return number(spec, "shift", field.shift) && field.shift < 32 && number(spec, "mask", field.mask) &&
                field.mask && field.mask <= (UINT32_MAX >> field.shift);
        };
        const auto placement_bits = [&](std::string_view name, SplineBits &field) {
            const auto *spec = member(*spline_rule, name);
            const auto *anchor = spec ? member(*spec, "field") : nullptr;
            if (!anchor || !anchor->is_string() || !sized(placement, anchor->get_string(), 4) ||
                !bit_range(*spec, field)) {
                return false;
            }
            field.offset = placement_offset(anchor->get_string());
            return true;
        };
        const auto segment_bits = [&](const Value &spec, SplineBits &field) {
            return number(spec, "at", field.offset) && field.offset <= spline.segment_size &&
                4 <= spline.segment_size - field.offset && bit_range(spec, field);
        };
        const auto one_segment_field = [&](std::string_view name, SplineBits &field) {
            const auto *spec = member(*spline_rule, name);
            return spec && segment_bits(*spec, field);
        };
        const auto bit_array = [&](std::string_view name, auto &fields) {
            const auto *items = member(*spline_rule, name);
            if (!items || !items->is_array() || items->get_array().size() != fields.size()) {
                return false;
            }
            for (std::size_t i = 0; i < fields.size(); ++i) {
                if (!segment_bits(items->get_array()[i], fields[i])) {
                    return false;
                }
            }
            return true;
        };
        const auto words = [&](std::string_view name, auto &values) {
            const auto *items = member(*spline_rule, name);
            if (!items || !items->is_array() || items->get_array().size() != values.size()) {
                return false;
            }
            for (std::size_t i = 0; i < values.size(); ++i) {
                if (!serialization::read_integer_value(items->get_array()[i], values[i])) {
                    return false;
                }
            }
            return true;
        };
        if (!placement_bits("orientation", spline.orientation) || !placement_bits("axial_scale", spline.axial_scale) ||
            !placement_bits("axial_offset", spline.axial_offset) ||
            !one_segment_field("distance_start", spline.distance_start) ||
            !one_segment_field("distance_length", spline.distance_length) ||
            !one_segment_field("reference_first", spline.reference_first) ||
            !one_segment_field("reference_last", spline.reference_last) ||
            !one_segment_field("rotation_slot", spline.rotation_slot) || spline.rotation_slot.mask > 3 ||
            !bit_array("center", spline.center) || !bit_array("derivative", spline.derivative) ||
            !bit_array("twist", spline.twist) || !bit_array("rotation", spline.rotation) ||
            !words("reference_shifts", spline.reference_shifts) ||
            !words("rotation_divisors", spline.rotation_divisors) ||
            !number(*spline_rule, "reference_mask", spline.reference_mask) ||
            !number(*spline_rule, "reference_slot_mask", spline.reference_slot_mask) ||
            spline.reference_slot_mask > 3 || !number(*spline_rule, "reference_divisor", spline.reference_divisor) ||
            !spline.reference_divisor ||
            !std::ranges::all_of(spline.rotation_divisors,
                [](std::uint32_t divisor) {
            return divisor != 0;
        }) ||
            !std::ranges::all_of(spline.reference_shifts, [&](std::uint32_t shift) {
            return shift < 32 && spline.reference_mask <= (UINT32_MAX >> shift);
        })) {
            failure = {code, "FF25 spline packed fields differ from the declared segment and placement ranges"};
            return false;
        }
        const auto *variants_rule = body_rule ? member(*body_rule, "alternatives") : nullptr;
        const auto *world_field = world_shell->child("world");
        const auto body_record = [&](const Value *choice) -> const FeatureRecord * {
            const auto *name = choice ? member(*choice, "record") : nullptr;
            const auto *layout = name && name->is_string() ? record(name->get_string()) : nullptr;
            return layout && output.world_bodies.contains(layout->wire.size) &&
                    output.world_bodies.at(layout->wire.size) == layout
                ? layout
                : nullptr;
        };
        if (!world_field || world_field->action != FeatureAction::array || world_field->fixed_count != 1 ||
            !world_field->element || !output.world_bodies.contains(world_field->element->wire.size) ||
            output.world_bodies.at(world_field->element->wire.size) != world_field->element || !variants_rule ||
            !wire_alternatives(*variants_rule, body_record, output.world_body_alternatives)) {
            failure = {code, "FF25 World requires declared body selection and reference extent"};
            return false;
        }
        output.world_body_alternatives.insert(
            output.world_body_alternatives.begin(), FeatureRoot::Alternative{{}, build_body, build_id});
        const auto valid_partition_texture = [&](const FeatureRecord *texture) {
            if (!texture) {
                return false;
            }
            const auto *payload = texture->child("payload");
            return payload && payload->action == FeatureAction::array && payload->count_width == 4 &&
                sized(*texture, "format", 1) && sized(*texture, "mip_count", 1) && sized(*texture, "width", 2) &&
                sized(*texture, "height", 2) && sized(*texture, "depth", 2) && sized(*texture, "layers", 2) &&
                sized(*texture, "flags", 4) && sized(*texture, "byte_count", 4);
        };
        const auto valid_partition_baked = [&](const FeatureField *payload) {
            if (!payload || payload->action != FeatureAction::array || payload->fixed_count != 1 || !payload->element) {
                return false;
            }
            const auto &layout = *payload->element;
            const auto *locations = layout.child("rows_68");
            const auto *transforms = layout.child("rows_70");
            if (!sized(layout, "partition_index", 4) || !sized(layout, "row_count", 4) || !locations ||
                locations->action != FeatureAction::array || locations->count_width != 4 || !locations->element ||
                !transforms || transforms->action != FeatureAction::array || transforms->count_width != 4 ||
                !transforms->element) {
                return false;
            }
            for (const auto name : {"descriptor_a", "descriptor_b"}) {
                const auto *descriptor = layout.child(name);
                if (!descriptor || descriptor->action != FeatureAction::embedded ||
                    !valid_partition_texture(descriptor->element)) {
                    return false;
                }
            }
            const auto &location = *locations->element;
            for (const auto key : {"x_shift", "y_shift", "z_shift", "origin_reserved_shift", "span_reserved_shift"}) {
                if (!location.constants.contains(key) || location.constants.at(key) >= 32) {
                    return false;
                }
            }
            for (const auto key :
                {"x_origin_mask", "y_origin_mask", "z_origin_mask", "x_span_mask", "y_span_mask", "z_span_mask"}) {
                if (!location.constants.contains(key) || location.constants.at(key) > UINT16_MAX) {
                    return false;
                }
            }
            return sized(location, "origin", 4) && sized(location, "span", 4) &&
                sized(*transforms->element, "translation", 12) && sized(*transforms->element, "axes", 18) &&
                sized(*transforms->element, "motion", 2);
        };
        const auto valid_partition_atlas = [&](const FeatureField *field) {
            if (!field || field->action != FeatureAction::array || field->fixed_count != 1 || !field->element) {
                return false;
            }
            bool has_verified = false;
            for (const auto *atlas : {field->element, field->wire_element ? field->wire_element->record : nullptr}) {
                if (!atlas || !atlas->wire.fields.contains("first_world_layer")) {
                    continue;
                }
                const auto *groups = atlas->child("descriptor_sets");
                const auto *images = groups && groups->element ? groups->element->child("descriptors") : nullptr;
                if (!sized(*atlas, "first_world_layer", 4) || !sized(*atlas, "partition_index", 4) ||
                    !sized(*atlas, "layer_count", 4) || !groups || groups->action != FeatureAction::inline_array ||
                    !images || images->action != FeatureAction::inline_array || images->fixed_count != 3 ||
                    !valid_partition_texture(images->element)) {
                    return false;
                }
                has_verified = true;
            }
            return has_verified;
        };
        const auto valid_neural_grid = [&](const FeatureField *field) {
            if (!field || field->action != FeatureAction::array || field->fixed_count != 1 || !field->element) {
                return false;
            }
            const auto &grid = *field->element;
            const auto *rows = grid.child("buffers");
            const auto *body = rows && rows->element ? rows->element->child("body") : nullptr;
            const auto *state = body ? body->element : nullptr;
            if (!sized(grid, "authored_gate", 1) || !sized(grid, "authored_point", 12) || !rows ||
                rows->action != FeatureAction::array || rows->count_width != 4 || !body ||
                body->action != FeatureAction::array || body->fixed_count != 1 || !state || !state->wire_choice) {
                return false;
            }
            for (const auto *layout : {state, state->wire_choice->record}) {
                const auto *buffer = layout->child("buffer");
                const auto *variants = layout->child("row_buffers");
                const auto *masks = layout->child("index_rows");
                if (!buffer || buffer->action != FeatureAction::buffer || !buffer->buffer_inline_element || !variants ||
                    variants->action != FeatureAction::array || variants->count_width != 4 ||
                    !variants->buffer_element || variants->buffer_inline_element != buffer->buffer_inline_element ||
                    !masks || masks->action != FeatureAction::array || masks->count_width != 4 ||
                    !sized(*layout, "minimum", 12) || !sized(*layout, "maximum", 12) ||
                    !sized(*layout, "cells_per_axis", 12) || !sized(*layout, "cell_size", 4)) {
                    return false;
                }
                for (const auto name : {"flags", "byte_offset", "stride", "count"}) {
                    if (!sized(*buffer->buffer_inline_element, name, 4)) {
                        return false;
                    }
                }
            }
            return true;
        };
        const auto valid_partition = [&](const FeatureRecord &partition) {
            const auto *draw = partition.child("draw");
            const auto *probes = partition.child("probe_textures");
            const auto *decals = partition.child("decals");
            const auto *table = partition.child("table_80");
            if (!sized(partition, "partition_index", 4) ||
                (partition.wire.fields.contains("owner_world") && !sized(partition, "owner_world", 8)) || !draw ||
                draw->action != FeatureAction::embedded || !probes || probes->action != FeatureAction::array ||
                probes->fixed_count != 1 || !probes->element || !decals || decals->action != FeatureAction::array ||
                decals->fixed_count != 1 || !decals->element || !table || table->action != FeatureAction::embedded ||
                !valid_neural_grid(table->element->child("buffer_table")) ||
                !valid_partition_baked(table->element->child("payload")) ||
                !valid_partition_atlas(partition.child("descriptors"))) {
                return false;
            }
            for (const auto &[count, slot] : {std::pair{"vertex_bytes", "vertices"},
                     {"lookup_count", "lookup"},
                     {"table_count", "tables"},
                     {"packed_bytes", "packed"}}) {
                const auto *array = draw->element->child(slot);
                if (!array || array->action != FeatureAction::array || !sized(*draw->element, count, 4)) {
                    return false;
                }
            }
            const auto &draw_layout = *draw->element;
            const auto *meshlet = draw_layout.child("tables")->element;
            if (!meshlet || meshlet != record("WorldPartitionDrawTable") || draw_layout.child("lookup")->stride < 2 ||
                !sized(*meshlet, "face_word", 4) || !sized(*meshlet, "lookup_word", 4) ||
                !sized(*meshlet, "packed_offset", 4) || !sized(*meshlet, "packed_format", 4) ||
                !meshlet->constants.contains("count_shift") || meshlet->constants.at("count_shift") >= 32 ||
                !meshlet->constants.contains("count_bias") || meshlet->constants.at("count_bias") > UINT32_MAX ||
                !meshlet->constants.contains("first_mask") || meshlet->constants.at("first_mask") > UINT32_MAX ||
                !meshlet->constants.contains("direct_mode") || meshlet->constants.at("direct_mode") > 31) {
                return false;
            }
            const auto *instances = decals->element->child("instances");
            const auto *probe_images = probes->element->child("image_rows");
            const auto *probe_indices = probes->element->child("table_indices");
            const auto *probe_descriptors = probes->element->child("table_entries");
            const auto *probe = probe_descriptors ? probe_descriptors->element : nullptr;
            if (!probe) {
                return false;
            }
            for (const auto &[field, width] : {std::pair{"origin", 12u},
                     {"world_probe", 2u},
                     {"priority", 1u},
                     {"flags", 1u},
                     {"orientation", 16u},
                     {"center", 12u},
                     {"axes", 36u},
                     {"half_extent", 12u},
                     {"negative_fade_width", 12u},
                     {"positive_fade_width", 12u},
                     {"parallax_planes", 96u},
                     {"radiance", 16u},
                     {"relight_index", 2u},
                     {"linked_probes", 2u}}) {
                if (!sized(*probe, field, width)) {
                    return false;
                }
            }
            for (const auto rule : {"diagnostic_reject_mask",
                     "static_disable_mask",
                     "edge_fade_mask",
                     "bypass_parallax_mask",
                     "unbounded_irradiance_mask",
                     "runtime_selection_mask",
                     "null_relight_index"}) {
                if (!probe->constants.contains(rule)) {
                    return false;
                }
            }
            const auto *resident =
                probe_images && probe_images->element ? probe_images->element->child("resident") : nullptr;
            return instances && instances->action == FeatureAction::array && instances->count_width == 4 &&
                instances->element && sized(*instances->element, "packed", 4) &&
                sized(*instances->element, "flags", 4) && sized(*probes->element, "images_per_state", 4) &&
                probe_indices && probe_indices->action == FeatureAction::array && probe_indices->count_width == 2 &&
                probe_descriptors->action == FeatureAction::array && probe_descriptors->count_width == 2 &&
                probe_images && probe_images->action == FeatureAction::array && probe_images->count_width == 4 &&
                resident && resident->action == FeatureAction::array && resident->count_width == 4 &&
                resident->count_condition && resident->count_condition->width == 4 &&
                sized(*probe_images->element, "encoded_bytes", 4) && sized(*probe_images->element, "format", 1);
        };
        const auto &partition = output.roots.at(42);
        const auto grid_of = [](const FeatureRecord &layout) {
            return layout.child("table_80")->element->child("buffer_table")->element;
        };
        if (!valid_partition(*partition.fallback) ||
            !std::ranges::all_of(partition.alternatives, [&](const auto &variant) {
            return valid_partition(*variant.record) && grid_of(*variant.record) == grid_of(*partition.fallback);
        })) {
            failure = {code, "FF25 World partitions require declared draw, probe and decal sources"};
            return false;
        }
        const auto *color_grade = record("GradingClut");
        const auto *vision = record("VisionSet");
        const auto *vision_text = vision ? vision->child("bytes") : nullptr;
        if (!color_grade || !sized(*color_grade, "color_encoding", 1) || !sized(*color_grade, "resolution", 4) ||
            !has_asset(color_grade, "image", 14) || !color_grade->constants.contains("pq_encoding") ||
            !color_grade->constants.contains("pq_resolution") || color_grade->constants.at("pq_resolution") == 0 ||
            color_grade->constants.at("pq_resolution") > 256 || !color_grade->constants.contains("pq_voxel_bytes") ||
            color_grade->constants.at("pq_voxel_bytes") != 8 || !color_grade->constants.contains("pq_dxgi") ||
            !vision || !sized(*vision, "length", 4) || !vision_text || vision_text->stride != 1 ||
            vision_text->count_bias != 1 || !vision->constants.contains("maximum_scene_text_bytes") ||
            !has_asset(decal, "asset_10", 14) || !decal->constants.contains("projected_bc7") ||
            !decal->constants.contains("projected_rgba8")) {
            failure = {code, "FF25 World requires its configured color, vision and decal inputs"};
            return false;
        }
        const auto *sky_texture = record("WorldSkyTextureDescriptor");
        const auto stream_key = output.buffer.wire.fields.find("stream_key");
        if (!sky_texture || !sized(*sky_texture, "length", 4) || !sized(*sky_texture, "width", 2) ||
            !sized(*sky_texture, "height", 2) || !sized(*sky_texture, "extent", 2) ||
            !sized(*sky_texture, "flags", 1) || !sized(*sky_texture, "format", 1) ||
            !sized(*sky_texture, "stream_offset", 4) || stream_key == output.buffer.wire.fields.end() ||
            stream_key->second.width != 8) {
            failure = {code, "FF25 World sky texture descriptor lacks declared source fields"};
            return false;
        }
        const auto valid_sky_pair = [&](const FeatureRecord &record) {
            const auto *buffer_field = record.child("buffer");
            if (!buffer_field || buffer_field->action != FeatureAction::buffer ||
                buffer_field->buffer_inline_element != sky_texture) {
                return false;
            }
            constexpr std::pair<std::string_view, std::uint32_t> limits[] = {{"dimension", 2},
                {"dxgi", UINT32_MAX},
                {"format", UINT8_MAX},
                {"extent", UINT16_MAX},
                {"flags", UINT8_MAX},
                {"block_side", UINT16_MAX},
                {"block_bytes", UINT16_MAX}};
            for (const auto slot : {0, 1}) {
                for (const auto &[name, maximum] : limits) {
                    const auto parameter = record.constants.find(std::format("sky_{}_{}", slot, name));
                    if (parameter == record.constants.end() || parameter->second > maximum ||
                        (!parameter->second && (name == "extent" || name == "block_side" || name == "block_bytes"))) {
                        return false;
                    }
                }
            }
            return true;
        };
        const auto *sky_state = record("WorldEnvironmentImageBufferRow");
        if (!sky_state || !valid_sky_pair(*sky_state) || !sized(*sky_state, "selection_mask", 8) ||
            !std::ranges::all_of(std::array{"sky_coefficient_bias",
                                     "sky_coefficient_scale",
                                     "sky_basis_bias_0",
                                     "sky_basis_bias_1",
                                     "sky_boundary_coefficients_0",
                                     "sky_boundary_coefficients_1"},
                [&](std::string_view name) {
            return sized(*sky_state, name, 16);
        })) {
            failure = {code, "FF25 World sky state lacks declared reconstruction fields"};
            return false;
        }
        for (const auto name : {"WorldEnvironment", "WorldEnvironmentExpanded"}) {
            const auto *frame = record(name);
            const auto *images = frame ? frame->child("images_and_buffers") : nullptr;
            const auto *variants = frame ? frame->child("probe_variants") : nullptr;
            const auto *states = frame ? frame->child("buffers") : nullptr;
            if (!frame || !sized(*frame, "collision_limit", 4) || !sized(*frame, "lighting_limit", 4) || !images ||
                images->action != FeatureAction::embedded || !sized(*images->element, "inline_probe", 58) ||
                !variants || variants->count_width != 4 || !variants->element ||
                !sized(*variants->element, "probe_coefficients", 58) || !states || states->count_width != 4 ||
                !states->element || !sized(*states->element, "probe_coefficients", 58)) {
                failure = {code, std::format("FF25 World environment requires its original probe fields in {}", name)};
                return false;
            }
            const auto &sky = *images->element;
            const auto *sky_states = sky.child("buffers");
            if (!sky_states || sky_states->action != FeatureAction::array || sky_states->element != sky_state ||
                sky_states->count_width != 4 || !sized(sky, "sky_blocks_gate", 4) ||
                !std::ranges::all_of(std::array{"sky_minimum_xy",
                                         "sky_maximum_xy",
                                         "sky_depth_uv",
                                         "sky_cell_scale",
                                         "sky_indirection_scale",
                                         "sky_atlas_inv_extent",
                                         "sky_secondary_distance"},
                    [&](std::string_view name) {
                return sized(sky, name, 8);
            }) ||
                !std::ranges::all_of(std::array{"sky_column_height_ranges",
                                         "sky_basis_uv",
                                         "sky_height_uv",
                                         "sky_light_color_0",
                                         "sky_light_color_1",
                                         "sky_light_color_2",
                                         "sky_boundary_weight_0",
                                         "sky_boundary_weight_1",
                                         "sky_boundary_weight_2"},
                    [&](std::string_view name) {
                return sized(sky, name, 16);
            }) ||
                !std::ranges::all_of(
                    std::array{"image_000", "image_008", "image_010", "image_018", "image_180", "image_188"},
                    [&](std::string_view name) {
                const auto *field = sky.child(name);
                return field && field->action == FeatureAction::asset && field->kind == 14;
            })) {
                failure = {code, "FF25 World sky lacks declared geometry, state rows or image sources"};
                return false;
            }
            const auto &state_row = *states->element;
            if (state_row.wire.fields.contains("selection_mask")) {
                if (!sized(state_row, "selection_mask", 8) || !sized(state_row, "scale_exponent", 4) ||
                    !sized(state_row, "sky_texture_gate", 1) || !valid_sky_pair(state_row)) {
                    failure = {code, std::format("FF25 World environment has an invalid sky probe source in {}", name)};
                    return false;
                }
            }
        }
        const auto *group_rows = payload_groups->second.child("rows");
        const auto *channel = group_rows && group_rows->action == FeatureAction::array ? group_rows->element : nullptr;
        const auto *indices = channel ? channel->child("field_00") : nullptr;
        const auto *samples = channel ? channel->child("field_10") : nullptr;
        if (!sized(payload_groups->second, "byte_0a", 1) || !indices || !samples ||
            indices->action != FeatureAction::array || samples->action != FeatureAction::array || indices->stride < 4 ||
            indices->count_width != 1 || !channel->constants.contains("first_index_word") ||
            !channel->constants.contains("second_index_word") ||
            channel->constants.at("first_index_word") > indices->stride - 4 ||
            channel->constants.at("second_index_word") > indices->stride - 4) {
            failure = {code, "FF25 weather curve channels require verified index and sample coordinates"};
            return false;
        }
        const auto *pair = record("WeatherCurvePair");
        const auto *polynomial = record("WeatherCurvePolynomial");
        if (!pair || !polynomial || !sized(*pair, "phase", 4) || !sized(*pair, "value", 4) ||
            !sized(*polynomial, "phase", 4) || !sized(*polynomial, "value", 4) || !sized(*polynomial, "cubic", 4) ||
            !sized(*polynomial, "quadratic", 4) || !sized(*polynomial, "linear", 4) ||
            !sized(*polynomial, "constant", 4)) {
            failure = {code, "FF25 weather curve samples require their phase, value and polynomial fields"};
            return false;
        }
        const auto *clutter = record("TerrainClutterLayer");
        const auto *clutter_mask = record("ClutterMaskMetadata");
        if (!clutter || !clutter_mask || !clutter_mask->constants.contains("resource_flags")) {
            failure = {code, "FF25 Clutter requires the terrain layer and mask metadata records"};
            return false;
        }
        for (const auto name : {"first_tile", "first_point", "tile_grid_width", "tile_grid_height", "flags"}) {
            if (!sized(*clutter, name, 4)) {
                failure = {code, "FF25 Clutter layer lacks its generator coordinates"};
                return false;
            }
        }
        for (const auto name :
            {"tile_offset", "tile_stride", "tile_count", "mask_offset", "mask_stride", "mask_count"}) {
            if (!sized(*clutter_mask, name, 4)) {
                failure = {code, "FF25 Clutter mask lacks its array metadata"};
                return false;
            }
        }
        for (const auto word :
            {0u, 1u, 2u, 3u, 4u, 5u, 6u, 8u, 9u, 10u, 12u, 13u, 14u, 18u, 19u, 20u, 21u, 22u, 23u, 24u, 25u}) {
            if (!sized(*clutter, std::format("generator_word_{}", word), 4)) {
                failure = {code, "FF25 Clutter layer lacks a generator coefficient"};
                return false;
            }
        }
        return true;
    }
}
