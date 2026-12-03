#include <qcodex/materials/declaration_values.hpp>
#include <qcodex/localization/message.hpp>
// Readable output controls do not supply scene producers.
#include "material_outputs.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <format>

namespace qcodex::asset_readers::ff25::native {
    namespace {
        diagnostics::Failure config(localization::Text detail) {
            return diagnostics::Failure{"material_config_invalid", "native_output: " + detail};
        }
        MaterialInputError unsupported(localization::Text detail) {
            return MaterialInputError(MaterialFailure::unsupported_output_scope, "native_input", std::move(detail));
        }
        const materials::Declaration::array_t &table_rows(const materials::Declaration &j, const char *key) {
            return materials::declarations::items(j, key);
        }

        bool has(const materials::Declaration &j,
            const char *key,
            bool &operation_output,
            MaterialError &operation_failure) {
            bool condition_read_2 = static_cast<bool>(j.contains(key));
            if (condition_read_2) {
                const materials::Declaration *read_1;
                if (diagnostics::Failure read_1_failure;
                    !materials::declarations::field(j, key, read_1, read_1_failure)) {
                    operation_failure = read_1_failure;
                    return false;
                }
                condition_read_2 = static_cast<bool>(!(*read_1).is_null());
            }
            operation_output = std::move(condition_read_2);
            return true;
        }
        bool scope(
            std::string_view value, std::uint32_t layer, bool &operation_output, MaterialError &operation_failure) {
            if (value == "layers") {
                operation_output = bool(true);
                return true;
            }
            if (value == "base") {
                operation_output = !layer;
                return true;
            }
            if (value == "later_layers") {
                operation_output = layer > 0;
                return true;
            }
            operation_failure =
                config(qcodex::localization::message("message.material-operands.unknown_operation_scope"));
            return false;
        }
        bool unavailable(const materials::Declaration &j,
            const char *key,
            bool &operation_output,
            MaterialError &operation_failure,
            bool absent = false) {
            bool read_1;
            if (!has(j, key, read_1, operation_failure)) {
                return false;
            }
            if (!read_1) {
                operation_output = absent;
                return true;
            }

            const materials::Declaration *read_2;
            if (diagnostics::Failure read_2_failure; !materials::declarations::field(j, key, read_2, read_2_failure)) {
                operation_failure = read_2_failure;
                return false;
            }
            operation_output = serialization::equal_values((*read_2), materials::Declaration(false));
            return true;
        }
        bool height(const materials::Declaration &j,
            std::uint32_t layer,
            bool &operation_output,
            MaterialError &operation_failure) {
            std::string mode;
            if (diagnostics::Failure mode_failure;
                !materials::declarations::optional(j, "height", std::string{"none"}, mode, mode_failure)) {
                operation_failure = mode_failure;
                return false;
            }
            if (mode == "layers") {
                operation_output = bool(true);
                return true;
            }
            if (mode == "base") {
                operation_output = !layer;
                return true;
            }
            if (mode == "none") {
                operation_output = bool(false);
                return true;
            }
            operation_failure = config(qcodex::localization::message("message.material-outputs.unknown_height_output"));
            return false;
        }
        bool supplied(std::string_view name,
            bool active,
            std::uint32_t f,
            bool &operation_output,
            MaterialError &operation_failure) {

            if (name == "active") {
                operation_output = active;
                return true;
            }
            if (name == "color_sample") {
                operation_output = f & (1u << 7);
                return true;
            }
            if (name == "normal_sample") {
                operation_output = f & (1u << 8);
                return true;
            }
            if (name == "sampled_thickness") {
                operation_output = f & (1u << 14);
                return true;
            }
            if (name == "rgb_diffusion") {
                operation_output = (f & ((1u << 16) | (1u << 24))) == ((1u << 16) | (1u << 24));
                return true;
            }
            if (name == "side_mix") {
                operation_output = f & (1u << 17);
                return true;
            }
            if (name == "weight_mask") {
                operation_output = f & (1u << 10);
                return true;
            }
            if (name == "ready_response") {
                operation_output = f & (1u << 13);
                return true;
            }
            operation_failure =
                config(qcodex::localization::message("message.material-outputs.unknown_required_layer_operation"));
            return false;
        }
    } // namespace
    bool validate_material_output_plan(const materials::Declaration &schema,
        const materials::Declaration &contract,
        MaterialError &operation_failure) {

        bool read_2;
        if (!has(contract, "layer_capacity", read_2, operation_failure)) {
            return false;
        }
        if (read_2) {
            const materials::Declaration *layer_capacity_field;
            if (diagnostics::Failure layer_capacity_field_failure; !materials::declarations::field(
                    contract, "layer_capacity", layer_capacity_field, layer_capacity_field_failure)) {
                operation_failure = layer_capacity_field_failure;
                return false;
            }
            std::uint32_t capacity;
            if (diagnostics::Failure capacity_failure;
                !materials::declarations::scalar((*layer_capacity_field), capacity, capacity_failure)) {
                operation_failure = capacity_failure;
                return false;
            }
            if (capacity < 1 || capacity > 4) {
                operation_failure = config(
                    qcodex::localization::message("message.material-outputs.invalid_compiled_layer_input_capacity"));
                return false;
            }
        }

        bool read_3;
        if (!has(contract, "coverage_colour", read_3, operation_failure)) {
            return false;
        }
        bool condition_read_5 = static_cast<bool>(read_3);
        if (condition_read_5) {
            std::string read_4;
            if (diagnostics::Failure read_4_failure;
                !materials::declarations::optional(contract, "geometry", std::string{}, read_4, read_4_failure)) {
                operation_failure = read_4_failure;
                return false;
            }
            condition_read_5 = static_cast<bool>(std::move(read_4) != "world_layered");
        }
        if (condition_read_5) {
            operation_failure = config(qcodex::localization::message(
                "message.material-outputs.world_coverage_colour_requires_ordinal_source_inputs"));
            return false;
        }

        bool read_7;
        if (!has(contract, "local_lobes", read_7, operation_failure)) {
            return false;
        }
        if (read_7) {
            const materials::Declaration *local_lobes_field;
            if (diagnostics::Failure local_lobes_field_failure; !materials::declarations::field(
                    contract, "local_lobes", local_lobes_field, local_lobes_field_failure)) {
                operation_failure = local_lobes_field_failure;
                return false;
            }
            const auto &lobes = (*local_lobes_field);
            if (lobes.size() != 2) {
                operation_failure = config(qcodex::localization::message(
                    "message.material-outputs.invalid_independent_local_output_capacities"));
                return false;
            }
            std::uint32_t a;
            if (diagnostics::Failure a_failure; !materials::declarations::scalar(lobes[0], a, a_failure)) {
                operation_failure = a_failure;
                return false;
            }
            std::uint32_t b;
            if (diagnostics::Failure b_failure; !materials::declarations::scalar(lobes[1], b, b_failure)) {
                operation_failure = b_failure;
                return false;
            }
            if (!a || !b || std::uint64_t(a) + b > UINT32_MAX) {
                operation_failure = config(qcodex::localization::message(
                    "message.material-outputs.invalid_independent_local_output_capacities"));
                return false;
            }
        }

        bool read_24;
        if (!has(contract, "layer_outputs", read_24, operation_failure)) {
            return false;
        }
        if (read_24) {
            const materials::Declaration *layer_outputs_field;
            if (diagnostics::Failure layer_outputs_field_failure; !materials::declarations::field(
                    contract, "layer_outputs", layer_outputs_field, layer_outputs_field_failure)) {
                operation_failure = layer_outputs_field_failure;
                return false;
            }
            const auto &output = (*layer_outputs_field);
            bool read_9;
            if (!has(output, "weight_scale_param", read_9, operation_failure)) {
                return false;
            }
            std::string read_10;
            if (diagnostics::Failure read_10_failure; !materials::declarations::optional(
                    output, "weight_input", std::string{"authored"}, read_10, read_10_failure)) {
                operation_failure = read_10_failure;
                return false;
            }
            const bool scale = read_9, authored = std::move(read_10) == "authored";
            if (scale) {
                const materials::Declaration *weight_scale_param_field;
                if (diagnostics::Failure weight_scale_param_field_failure; !materials::declarations::field(
                        output, "weight_scale_param", weight_scale_param_field, weight_scale_param_field_failure)) {
                    operation_failure = weight_scale_param_field_failure;
                    return false;
                }
                std::string name;
                if (diagnostics::Failure name_failure;
                    !materials::declarations::scalar((*weight_scale_param_field), name, name_failure)) {
                    operation_failure = name_failure;
                    return false;
                }
                const auto &fields = materials::declarations::items(schema, "param");
                auto field = fields.end();
                for (auto at = fields.begin(); at != fields.end(); ++at) {
                    const materials::Declaration *name_field;
                    if (diagnostics::Failure name_field_failure;
                        !materials::declarations::field((*at), "name", name_field, name_field_failure)) {
                        operation_failure = name_field_failure;
                        return false;
                    }
                    if (name_field->is_string() && name_field->get_string() == name) {
                        field = at;
                        break;
                    }
                }
                if (field == fields.end()) {
                    operation_failure = config(qcodex::localization::message(
                        "message.material-outputs.weight_scale_is_absent_from_shader_interface"));
                    return false;
                }
                const materials::Declaration *type_field;
                if (diagnostics::Failure type_field_failure;
                    !materials::declarations::field((*field), "type", type_field, type_field_failure)) {
                    operation_failure = type_field_failure;
                    return false;
                }
                MaterialParameterShape type_input_value;
                if (!material_parameter_shape((*type_field), name, type_input_value, operation_failure)) {
                    return false;
                }
                auto type = std::move(type_input_value);
                const materials::Declaration *default_field;
                if (diagnostics::Failure default_field_failure;
                    !materials::declarations::field((*field), "default", default_field, default_field_failure)) {
                    operation_failure = default_field_failure;
                    return false;
                }
                const auto &value = (*default_field);
                const auto number = value.is_array() && value.size() == 1 ? value[0] : value;
                bool condition_read_18 = static_cast<bool>(type.scalar != ParameterScalar::f32);
                if (!condition_read_18) {
                    bool condition_read_17 = static_cast<bool>(type.lanes != 1);
                    if (!condition_read_17) {
                        bool condition_read_16 = static_cast<bool>(!number.is_number());
                        if (!condition_read_16) {
                            float read_15;
                            if (diagnostics::Failure read_15_failure;
                                !materials::declarations::scalar(number, read_15, read_15_failure)) {
                                operation_failure = read_15_failure;
                                return false;
                            }
                            condition_read_16 = static_cast<bool>(!std::isfinite(read_15));
                        }
                        condition_read_17 = static_cast<bool>(condition_read_16);
                    }
                    condition_read_18 = static_cast<bool>(condition_read_17);
                }
                if (condition_read_18) {
                    operation_failure = config(qcodex::localization::message(
                        "message.material-outputs.material_weight_scale_requires_a_finite_scalar_shader_input"));
                    return false;
                }
            }
            bool read_19;
            if (diagnostics::Failure read_19_failure;
                !materials::declarations::optional(output, "weight_scale_required", false, read_19, read_19_failure)) {
                operation_failure = read_19_failure;
                return false;
            }
            bool condition_read_23 = static_cast<bool>(std::move(read_19));
            if (condition_read_23) {
                bool condition_read_22 = static_cast<bool>(!scale);
                if (!condition_read_22) {
                    bool condition_read_21 = static_cast<bool>(!authored);
                    if (!condition_read_21) {
                        std::string read_20;
                        if (diagnostics::Failure read_20_failure; !materials::declarations::optional(
                                output, "weights", std::string{"all"}, read_20, read_20_failure)) {
                            operation_failure = read_20_failure;
                            return false;
                        }
                        condition_read_21 = static_cast<bool>(std::move(read_20) == "none");
                    }
                    condition_read_22 = static_cast<bool>(condition_read_21);
                }
                condition_read_23 = static_cast<bool>(condition_read_22);
            }
            if (condition_read_23) {
                operation_failure = config(qcodex::localization::message(
                    "message.material-outputs.required_draw_scale_needs_a_declared_weighted_output_producer"));
                return false;
            }
        }

        bool read_30;
        if (!has(contract, "weight_consumers", read_30, operation_failure)) {
            return false;
        }
        bool condition_read_33 = static_cast<bool>(read_30);
        if (condition_read_33) {
            const materials::Declaration *weight_consumers_field;
            if (diagnostics::Failure weight_consumers_field_failure; !materials::declarations::field(
                    contract, "weight_consumers", weight_consumers_field, weight_consumers_field_failure)) {
                operation_failure = weight_consumers_field_failure;
                return false;
            }
            std::string read_32;
            if (diagnostics::Failure read_32_failure; !materials::declarations::optional(
                    (*weight_consumers_field), "later", std::string{"unconsumed"}, read_32, read_32_failure)) {
                operation_failure = read_32_failure;
                return false;
            }
            condition_read_33 = static_cast<bool>(std::move(read_32) == "local_surface");
        }
        if (condition_read_33) {
            bool read_25;
            if (!has(contract, "surface_consumers", read_25, operation_failure)) {
                return false;
            }
            if (!read_25) {
                operation_failure = config(qcodex::localization::message(
                    "message.material-outputs.local_surface_weight_requires_shared_surface_consumer_plan"));
                return false;
            }

            bool read_26;
            if (!has(contract, "layer_outputs", read_26, operation_failure)) {
                return false;
            }
            bool condition_read_29 = static_cast<bool>(!read_26);
            if (!condition_read_29) {
                const materials::Declaration *layer_outputs_field;
                if (diagnostics::Failure layer_outputs_field_failure; !materials::declarations::field(
                        contract, "layer_outputs", layer_outputs_field, layer_outputs_field_failure)) {
                    operation_failure = layer_outputs_field_failure;
                    return false;
                }
                std::string read_28;
                if (diagnostics::Failure read_28_failure; !materials::declarations::optional(
                        (*layer_outputs_field), "weights", std::string{"all"}, read_28, read_28_failure)) {
                    operation_failure = read_28_failure;
                    return false;
                }
                condition_read_29 = static_cast<bool>(std::move(read_28) == "none");
            }
            if (condition_read_29) {
                operation_failure = config(qcodex::localization::message(
                    "message.material-outputs.weight_entry_scope_requires_a_declared_weight_output"));
                return false;
            }
        }

        return true;
    }
    bool validate_material_lobes(const MaterialDemand &demand, MaterialError &operation_failure) {

        bool read_1;
        if (!has(demand.contract(), "local_lobes", read_1, operation_failure)) {
            return false;
        }
        if (!read_1) {
            return true;
        }

        const materials::Declaration *local_lobes_field;
        if (diagnostics::Failure local_lobes_field_failure; !materials::declarations::field(
                demand.contract(), "local_lobes", local_lobes_field, local_lobes_field_failure)) {
            operation_failure = local_lobes_field_failure;
            return false;
        }
        const auto &lobes = (*local_lobes_field);
        std::uint32_t a;
        if (diagnostics::Failure a_failure; !materials::declarations::scalar(lobes[0], a, a_failure)) {
            operation_failure = a_failure;
            return false;
        }
        std::uint32_t b;
        if (diagnostics::Failure b_failure; !materials::declarations::scalar(lobes[1], b, b_failure)) {
            operation_failure = b_failure;
            return false;
        }
        bool condition_read_4 = static_cast<bool>(std::uint64_t(a) + b != demand.layer_count());
        if (!condition_read_4) {
            MaterialSurfaceControls read_3_input_value;
            if (!demand.surface_controls(read_3_input_value, operation_failure)) {
                return false;
            }
            auto read_3 = std::move(read_3_input_value);
            condition_read_4 = static_cast<bool>(std::move(read_3).layer_partition != a);
        }
        if (condition_read_4) {
            operation_failure = unsupported(qcodex::localization::message(
                "message.material-outputs.native_layer_partition_exceeds_independent_local_output_capacities"));
            return false;
        }

        return true;
    }
    bool validate_material_layer_extent(const MaterialDemand &demand, MaterialError &operation_failure) {

        const auto &contract = demand.contract();
        bool read_5;
        if (!has(contract, "layer_capacity", read_5, operation_failure)) {
            return false;
        }
        if (read_5) {
            const materials::Declaration *layer_capacity_field;
            if (diagnostics::Failure layer_capacity_field_failure; !materials::declarations::field(
                    contract, "layer_capacity", layer_capacity_field, layer_capacity_field_failure)) {
                operation_failure = layer_capacity_field_failure;
                return false;
            }
            std::uint32_t capacity;
            if (diagnostics::Failure capacity_failure;
                !materials::declarations::scalar((*layer_capacity_field), capacity, capacity_failure)) {
                operation_failure = capacity_failure;
                return false;
            }
            if (demand.layer_count() > capacity) {
                bool has_count_param;
                if (!has(contract, "layer_count_param", has_count_param, operation_failure)) {
                    return false;
                }
                const bool has_other_count_params = !table_rows(contract, "layer_count_params").empty();
                bool allows_inactive_tail = !has_count_param && !has_other_count_params && demand.guarded_layers();
                if (has_count_param && !has_other_count_params) {
                    diagnostics::Failure tail_failure;
                    if (!materials::declarations::optional(
                            contract, "inactive_layers_after_capacity", false, allows_inactive_tail, tail_failure)) {
                        operation_failure = tail_failure;
                        return false;
                    }
                }
                if (!allows_inactive_tail) {
                    operation_failure = unsupported(qcodex::localization::message(
                        "message.material-outputs.active_native_layer_extent_exceeds_compiled_input_capacity"));
                    return false;
                }

                // 仅明确声明支持的程序可保留更多原生记录，每个超出着色容量的层仍须核验关闭。
                for (auto layer = capacity; layer < demand.layer_count(); ++layer) {
                    bool active;
                    if (!demand.layer_active(layer, active, operation_failure)) {
                        return false;
                    }

                    if (active) {
                        operation_failure = unsupported(qcodex::localization::message(
                            "message.material-outputs.active_native_layer_extent_exceeds_compiled_input_capacity"));
                        return false;
                    }
                }
            }
        }

        bool read_7;
        if (!has(contract, "transport", read_7, operation_failure)) {
            return false;
        }
        bool condition_read_12 = static_cast<bool>(read_7);
        if (condition_read_12) {
            const materials::Declaration *transport_field;
            if (diagnostics::Failure transport_field_failure;
                !materials::declarations::field(contract, "transport", transport_field, transport_field_failure)) {
                operation_failure = transport_field_failure;
                return false;
            }
            const materials::Declaration *mfp_field;
            if (diagnostics::Failure mfp_field_failure;
                !materials::declarations::field((*transport_field), "mfp", mfp_field, mfp_field_failure)) {
                operation_failure = mfp_field_failure;
                return false;
            }
            bool condition_read_11 = static_cast<bool>(
                serialization::equal_values((*mfp_field), materials::Declaration("unavailable_ready_back_lobe")));
            if (condition_read_11) {
                bool read_10;
                if (!demand.transport_ready_possible(read_10, operation_failure)) {
                    return false;
                }

                condition_read_11 = static_cast<bool>(std::move(read_10));
            }
            condition_read_12 = static_cast<bool>(condition_read_11);
        }
        if (condition_read_12) {
            const std::vector<MaterialDemand::Transport> *read_6_input_value;
            if (!demand.transport_plan(read_6_input_value, operation_failure)) {
                return false;
            }
            auto read_6 = std::move(read_6_input_value);
            if (std::ranges::any_of((*std::move(read_6)), [](const auto &layer) {
                return layer.mfp;
            })) {
                operation_failure = unsupported(qcodex::localization::message(
                    "message.material-outputs.ready_transport_needs_an_unavailable_extra_mfp_light_shape_output"));
                return false;
            }
        }

        bool read_13;
        if (!has(contract, "side_consumers", read_13, operation_failure)) {
            return false;
        }
        bool condition_read_18 = static_cast<bool>(read_13);
        if (condition_read_18) {
            const materials::Declaration *side_consumers_field;
            if (diagnostics::Failure side_consumers_field_failure; !materials::declarations::field(
                    contract, "side_consumers", side_consumers_field, side_consumers_field_failure)) {
                operation_failure = side_consumers_field_failure;
                return false;
            }
            bool read_15;
            if (diagnostics::Failure read_15_failure; !materials::declarations::optional(
                    (*side_consumers_field), "required", false, read_15, read_15_failure)) {
                operation_failure = read_15_failure;
                return false;
            }
            bool condition_read_17 = static_cast<bool>(std::move(read_15));
            if (condition_read_17) {
                bool read_16;
                if (!demand.side_output_possible(read_16, operation_failure)) {
                    return false;
                }

                condition_read_17 = static_cast<bool>(!std::move(read_16));
            }
            condition_read_18 = static_cast<bool>(condition_read_17);
        }
        if (condition_read_18) {
            operation_failure = unsupported(qcodex::localization::message(
                "message.material-outputs.shader_output_requires_a_current_side_response_consumer"));
            return false;
        }

        return true;
    }
    bool validate_material_surface_fade(
        const MaterialPacket &packet, const MaterialDemand &demand, MaterialError &operation_failure) {

        const auto &contract = demand.contract();
        std::string read_2;
        if (diagnostics::Failure read_2_failure;
            !materials::declarations::optional(contract, "surface_fade", std::string{}, read_2, read_2_failure)) {
            operation_failure = read_2_failure;
            return false;
        }
        if (std::move(read_2) == "neutral_unit") {
            fastfile::ByteSpan bytes_input_value;
            if (!packet.file_constant(21, bytes_input_value, operation_failure)) {
                return false;
            }
            auto bytes = std::move(bytes_input_value);
            std::array<float, 4> values{};
            for (std::size_t n = 0; n < 4; ++n) {
                std::uint32_t read_1;
                if (diagnostics::Failure read_1_failure; !fastfile::u32(bytes, n * 4, read_1, read_1_failure)) {
                    operation_failure = read_1_failure;
                    return false;
                }
                values[n] = std::bit_cast<float>(read_1);
            }
            const float distance = values[0] * values[1];
            if (!std::isfinite(distance) || std::ranges::any_of(values, [](float value) {
                return !std::isfinite(value);
            })) {
                operation_failure = MaterialInputError(MaterialFailure::invalid_operand,
                    "neutral_surface_fade_is_unit",
                    qcodex::localization::message(
                        "message.material-outputs.native_surface_fade_has_nonfinite_arithmetic_operands"));
                return false;
            }
            if (!(distance >= 1 && values[2] >= 0 && values[3] >= 1)) {
                operation_failure = unsupported(qcodex::localization::message(
                    "message.material-outputs.shader_output_needs_unimplemented_native_surface_fading"));
                return false;
            }
        }
        bool read_3;
        if (!unavailable(contract, "coverage_vertex_fade", read_3, operation_failure)) {
            return false;
        }
        bool condition_read_5 = static_cast<bool>(read_3);
        if (condition_read_5) {
            MaterialSurfaceControls read_4_input_value;
            if (!demand.surface_controls(read_4_input_value, operation_failure)) {
                return false;
            }
            auto read_4 = std::move(read_4_input_value);
            condition_read_5 = static_cast<bool>(std::move(read_4).coverage_vertex_fade);
        }
        if (condition_read_5) {
            operation_failure = unsupported(qcodex::localization::message(
                "message.material-outputs.coverage_vertex_input_requires_an_unavailable_scene_fade_producer"));
            return false;
        }

        return true;
    }
    bool collect_unimplemented_material_outputs(const MaterialDemand &demand,
        bool base_channels_cut,
        std::vector<material::SupportIssue> &output,
        MaterialError &failure) {
        std::vector<material::SupportIssue> issues;
        const auto &contract = demand.contract();
        if (!contract.contains("layer_outputs") && !base_channels_cut) {
            output = std::move(issues);
            return true;
        }
        const materials::Declaration empty = materials::Declaration::object_t{};
        const auto &producer = contract.contains("layer_outputs") ? contract.at("layer_outputs") : empty;
        std::string output_scope;
        if (diagnostics::Failure field_failure; !materials::declarations::optional(
                producer, "scope", std::string{base_channels_cut ? "base" : "layers"}, output_scope, field_failure)) {
            failure = field_failure;
            return false;
        }
        for (std::uint32_t layer = 0; layer < demand.layer_count(); ++layer) {
            bool active = false;
            if (!demand.layer_active(layer, active, failure)) {
                return false;
            }
            if (!active) {
                continue;
            }
            bool consumed = false;
            if (!scope(output_scope, layer, consumed, failure)) {
                return false;
            }
            if (!consumed) {
                issues.push_back({material::IssueSeverity::warning,
                    "algorithm",
                    "native_layer_not_consumed",
                    "layer_mix",
                    std::format("Enabled native layer {} is outside the selected local output scope", layer)});
                continue;
            }
            std::array<std::uint32_t, 4> controls;
            if (!demand.control_words(layer, controls, failure)) {
                return false;
            }
            const auto flags = controls[0];
            const auto execution = controls[1];
            const auto gap = [&](bool enabled, const char *behavior, std::string_view explanation) {
                if (!enabled) {
                    return;
                }
                // surface_local_channels/local contains only the verified base C/S/G/GA
                // and emission leaves. It has no side or native instance-output producer.
                const bool explicitly_omitted = producer.contains(behavior) && producer.at(behavior).is_string() &&
                    producer.at(behavior).get_string() == "unconsumed";
                if (base_channels_cut || explicitly_omitted) {
                    issues.push_back({material::IssueSeverity::warning,
                        "algorithm",
                        "native_behavior_not_consumed",
                        behavior,
                        std::format("Native layer {}: {}", layer, explanation)});
                }
            };
            // Bit meanings are shared with validate_material_layer_outputs below;
            // inactive branches do not create missing-behavior issues.
            bool mfp_nonzero = false;
            if (!demand.mean_free_path_nonzero(layer, mfp_nonzero, failure)) {
                return false;
            }
            gap(mfp_nonzero,
                "mean_free_path",
                "mean-free-path input is enabled but the local output does not consume it");
            gap((flags & ((1u << 17) | (1u << 18))) != 0,
                "side_response",
                "side response is enabled but the local output does not consume it");
            gap((execution & (1u << 17)) != 0,
                "execution_presence",
                "execution-presence response is enabled but the local output does not consume it");
            const bool side_output_omitted = base_channels_cut ||
                (producer.contains("side_response") && producer.at("side_response").is_string() &&
                    producer.at("side_response").get_string() == "unconsumed");
            if (!side_output_omitted) {
                gap((flags & (1u << 17)) != 0,
                    "side_mix",
                    "side mixing is enabled but the local output does not consume it");
                gap((flags & (1u << 18)) != 0,
                    "side_extra",
                    "additional side response is enabled but the local output does not consume it");
            }
            gap((flags & (1u << 15)) != 0,
                "side_film",
                "side-film response is enabled but the local output does not consume it");
            gap((execution & ((1u << 24) | (1u << 25) | (1u << 26))) != 0,
                "instance_overrides",
                "native instance overrides are enabled but the local output does not consume them");
        }
        output = std::move(issues);
        return true;
    }

    bool validate_material_layer_outputs(
        const MaterialPacket &, const MaterialDemand &demand, MaterialError &operation_failure) {

        const auto &contract = demand.contract();
        bool read_1;
        if (!has(contract, "layer_outputs", read_1, operation_failure)) {
            return false;
        }
        if (!read_1) {
            return true;
        }

        const materials::Declaration *layer_outputs_field;
        if (diagnostics::Failure layer_outputs_field_failure; !materials::declarations::field(
                contract, "layer_outputs", layer_outputs_field, layer_outputs_field_failure)) {
            operation_failure = layer_outputs_field_failure;
            return false;
        }
        const auto &output = (*layer_outputs_field);
        bool runtime_weight = false;
        bool read_3;
        if (!has(contract, "weight_consumers", read_3, operation_failure)) {
            return false;
        }
        std::string read_4;
        if (diagnostics::Failure read_4_failure; !materials::declarations::optional(
                output, "weight_input", std::string{"authored"}, read_4, read_4_failure)) {
            operation_failure = read_4_failure;
            return false;
        }
        const bool weights = read_3, scale_input = std::move(read_4) == "authored";
        if (weights) {
            for (std::uint32_t layer = 0; layer < demand.layer_count(); ++layer) {
                std::optional<MaterialDemand::Weight> weight_input_value;
                if (!demand.weight_controls(layer, weight_input_value, operation_failure)) {
                    return false;
                }
                auto weight = std::move(weight_input_value);
                if (!weight) {
                    continue;
                }
                bool condition_read_7 = static_cast<bool>(weight->instance_scale);
                if (condition_read_7) {
                    const materials::Declaration *weight_consumers_field;
                    if (diagnostics::Failure weight_consumers_field_failure; !materials::declarations::field(
                            contract, "weight_consumers", weight_consumers_field, weight_consumers_field_failure)) {
                        operation_failure = weight_consumers_field_failure;
                        return false;
                    }
                    std::string read_6;
                    if (diagnostics::Failure read_6_failure; !materials::declarations::optional(
                            (*weight_consumers_field), "operation", std::string{"multiply"}, read_6, read_6_failure)) {
                        operation_failure = read_6_failure;
                        return false;
                    }
                    condition_read_7 = static_cast<bool>(std::move(read_6) == "unavailable");
                }
                if (condition_read_7) {
                    operation_failure = MaterialInputError(MaterialFailure::unsupported_output_scope,
                        "initial_weight",
                        qcodex::localization::message(
                            "message.material-outputs.initial_weight_requires_an_unavailable_scene_arithmetic_operation"));
                    return false;
                }

                const bool scale = scale_input && weight->instance_scale;
                runtime_weight = runtime_weight || scale;
                bool condition_read_9 = static_cast<bool>(weight->mask);
                if (condition_read_9) {
                    bool read_8;
                    if (diagnostics::Failure read_8_failure;
                        !materials::declarations::optional(output, "weight_mask", false, read_8, read_8_failure)) {
                        operation_failure = read_8_failure;
                        return false;
                    }
                    condition_read_9 = static_cast<bool>(!std::move(read_8));
                }
                bool condition_read_21 = static_cast<bool>(condition_read_9);
                if (!condition_read_21) {
                    bool condition_read_11 = static_cast<bool>(weight->height);
                    if (condition_read_11) {
                        bool read_10;
                        if (!height(output, layer, read_10, operation_failure)) {
                            return false;
                        }
                        condition_read_11 = static_cast<bool>(!read_10);
                    }
                    bool condition_read_20 = static_cast<bool>(condition_read_11);
                    if (!condition_read_20) {
                        bool condition_read_13 = static_cast<bool>(weight->thresholded_mask);
                        if (condition_read_13) {
                            bool read_12;
                            if (!unavailable(output, "thresholded_weight_mask", read_12, operation_failure)) {
                                return false;
                            }
                            condition_read_13 = static_cast<bool>(read_12);
                        }
                        bool condition_read_19 = static_cast<bool>(condition_read_13);
                        if (!condition_read_19) {
                            bool condition_read_15 = static_cast<bool>(weight->view);
                            if (condition_read_15) {
                                bool read_14;
                                if (diagnostics::Failure read_14_failure; !materials::declarations::optional(
                                        output, "view_weight", false, read_14, read_14_failure)) {
                                    operation_failure = read_14_failure;
                                    return false;
                                }
                                condition_read_15 = static_cast<bool>(!std::move(read_14));
                            }
                            bool condition_read_18 = static_cast<bool>(condition_read_15);
                            if (!condition_read_18) {
                                bool condition_read_17 = static_cast<bool>(scale);
                                if (condition_read_17) {
                                    bool read_16;
                                    if (!has(output, "weight_scale_param", read_16, operation_failure)) {
                                        return false;
                                    }
                                    condition_read_17 = static_cast<bool>(!read_16);
                                }
                                condition_read_18 = static_cast<bool>(condition_read_17);
                            }
                            condition_read_19 = static_cast<bool>(condition_read_18);
                        }
                        condition_read_20 = static_cast<bool>(condition_read_19);
                    }
                    condition_read_21 = static_cast<bool>(condition_read_20);
                }
                if (condition_read_21) {
                    operation_failure = unsupported(qcodex::localization::message(
                        "message.material-outputs.weight_output_requires_an_unavailable_arithmetic_producer"));
                    return false;
                }
            }
        }
        std::string output_scope;
        if (diagnostics::Failure output_scope_failure; !materials::declarations::optional(
                output, "scope", std::string{"layers"}, output_scope, output_scope_failure)) {
            operation_failure = output_scope_failure;
            return false;
        }
        bool read_22;
        if (diagnostics::Failure read_22_failure;
            !materials::declarations::optional(output, "base_required", false, read_22, read_22_failure)) {
            operation_failure = read_22_failure;
            return false;
        }
        const bool base_required = std::move(read_22);
        const auto &require = table_rows(output, "require");
        bool condition_read_25 = static_cast<bool>(base_required);
        if (condition_read_25) {
            bool read_23;
            if (!scope(output_scope, 0, read_23, operation_failure)) {
                return false;
            }
            bool condition_read_24 = static_cast<bool>(read_23);
            if (condition_read_24) {
                condition_read_24 = static_cast<bool>(!demand.layer_count());
            }
            condition_read_25 = static_cast<bool>(condition_read_24);
        }
        if (condition_read_25) {
            operation_failure = unsupported(qcodex::localization::message(
                "message.material-outputs.shader_output_requires_an_authored_base_layer"));
            return false;
        }

        for (std::uint32_t layer = 0; layer < demand.layer_count(); ++layer) {
            bool read_26;
            if (!scope(output_scope, layer, read_26, operation_failure)) {
                return false;
            }
            if (!read_26) {
                continue;
            }

            bool condition_read_28 = static_cast<bool>(demand.guarded_layers());
            if (condition_read_28) {
                bool read_27;
                if (!demand.layer_active(layer, read_27, operation_failure)) {
                    return false;
                }

                condition_read_28 = static_cast<bool>(!std::move(read_27));
            }
            if (condition_read_28) {
                if (!layer && base_required) {
                    operation_failure = unsupported(qcodex::localization::message(
                        "message.material-outputs.shader_output_requires_an_active_base_layer"));
                    return false;
                }
                if (require.empty()) {
                    continue;
                }
            }

            std::array<std::uint32_t, 4> words_input_value;
            if (!demand.control_words(layer, words_input_value, operation_failure)) {
                return false;
            }
            auto words = std::move(words_input_value);
            const auto f = words[0];
            const auto e = words[1];
            bool read_29;
            if (!demand.layer_active(layer, read_29, operation_failure)) {
                return false;
            }

            const bool active = std::move(read_29);
            const auto flag = [&](std::uint32_t bit) {
                return bool(f & (1u << bit));
            };
            for (const auto &need : require) {
                std::string read_31;
                if (diagnostics::Failure read_31_failure;
                    !materials::declarations::scalar(need, read_31, read_31_failure)) {
                    operation_failure = read_31_failure;
                    return false;
                }
                bool read_32;
                if (!supplied(std::move(read_31), active, f, read_32, operation_failure)) {
                    return false;
                }
                if (!read_32) {
                    std::string read_30;
                    if (diagnostics::Failure read_30_failure;
                        !materials::declarations::scalar(need, read_30, read_30_failure)) {
                        operation_failure = read_30_failure;
                        return false;
                    }
                    operation_failure = MaterialInputError(MaterialFailure::interface_mismatch,
                        "layer_operation_interface",
                        qcodex::localization::message(
                            "message.material-outputs.shader_layer_requires_an_enabled_operation",
                            {std::move(read_30)}));
                    return false;
                }
            }
            if (!active && require.empty() && !base_required) {
                continue;
            }
            if (!layer && base_required && !active) {
                operation_failure = unsupported(qcodex::localization::message(
                    "message.material-outputs.shader_output_requires_an_active_base_layer"));
                return false;
            }
            if (!active) {
                continue;
            }
            const auto blend = f & 3;
            bool condition_read_37 = static_cast<bool>(layer);
            if (condition_read_37) {
                bool condition_read_36 = static_cast<bool>(flag(9));
                if (condition_read_36) {
                    bool condition_read_35 = static_cast<bool>(blend <= 1);
                    if (condition_read_35) {
                        bool read_34;
                        if (!has(output, "later_emission", read_34, operation_failure)) {
                            return false;
                        }
                        condition_read_35 = static_cast<bool>(read_34);
                    }
                    condition_read_36 = static_cast<bool>(condition_read_35);
                }
                condition_read_37 = static_cast<bool>(condition_read_36);
            }
            if (condition_read_37) {
                const materials::Declaration *later_emission_field;
                if (diagnostics::Failure later_emission_field_failure; !materials::declarations::field(
                        output, "later_emission", later_emission_field, later_emission_field_failure)) {
                    operation_failure = later_emission_field_failure;
                    return false;
                }
                const auto &operations = (*later_emission_field);
                const char *operation = blend == 0 ? "interpolate" : "modulate";
                if (std::ranges::none_of(operations.get_array(), [&](const auto &value) {
                    return value.is_string() && value.get_string() == operation;
                })) {
                    operation_failure = unsupported(qcodex::localization::message(
                        "message.material-outputs.material_layer_needs_an_unimplemented_emission_recurrence"));
                    return false;
                }
            }

            std::string mode;
            if (diagnostics::Failure mode_failure;
                !materials::declarations::optional(output, "weights", std::string{"all"}, mode, mode_failure)) {
                operation_failure = mode_failure;
                return false;
            }
            const bool weighted = !weights && (mode == "all" || (mode == "layers" && layer));
            runtime_weight = runtime_weight || (weighted && scale_input && flag(28));
            bool condition_read_41 = static_cast<bool>(weighted);
            if (condition_read_41) {
                bool condition_read_40 = static_cast<bool>(scale_input);
                if (condition_read_40) {
                    bool condition_read_39 = static_cast<bool>(flag(28));
                    if (condition_read_39) {
                        bool read_38;
                        if (!has(output, "weight_scale_param", read_38, operation_failure)) {
                            return false;
                        }
                        condition_read_39 = static_cast<bool>(!read_38);
                    }
                    condition_read_40 = static_cast<bool>(condition_read_39);
                }
                condition_read_41 = static_cast<bool>(condition_read_40);
            }
            bool condition_read_45 = static_cast<bool>(condition_read_41);
            if (!condition_read_45) {
                bool condition_read_44 = static_cast<bool>(weighted);
                if (condition_read_44) {
                    bool condition_read_43 = static_cast<bool>((e & (1u << 9)));
                    if (condition_read_43) {
                        bool read_42;
                        if (diagnostics::Failure read_42_failure; !materials::declarations::optional(
                                output, "view_weight", false, read_42, read_42_failure)) {
                            operation_failure = read_42_failure;
                            return false;
                        }
                        condition_read_43 = static_cast<bool>(!std::move(read_42));
                    }
                    condition_read_44 = static_cast<bool>(condition_read_43);
                }
                condition_read_45 = static_cast<bool>(condition_read_44);
            }
            if (condition_read_45) {
                operation_failure = unsupported(qcodex::localization::message(
                    "message.material-outputs.material_layer_requires_an_unavailable_scene_or_instance_producer"));
                return false;
            }

            bool condition_read_48 = static_cast<bool>(weighted);
            if (condition_read_48) {
                bool read_46;
                if (!unavailable(output, "region_weight", read_46, operation_failure)) {
                    return false;
                }
                bool condition_read_47 = static_cast<bool>(read_46);
                if (condition_read_47) {
                    condition_read_47 = static_cast<bool>((e & 1));
                }
                condition_read_48 = static_cast<bool>(condition_read_47);
            }
            if (condition_read_48) {
                operation_failure = unsupported(qcodex::localization::message(
                    "message.material-outputs.layer_weight_requires_an_unavailable_region_producer"));
                return false;
            }

            bool condition_read_52 = static_cast<bool>(flag(13));
            if (condition_read_52) {
                bool read_51;
                if (!has(output, "ready_layer", read_51, operation_failure)) {
                    return false;
                }
                condition_read_52 = static_cast<bool>(read_51);
            }
            if (condition_read_52) {
                const materials::Declaration *ready_layer_field;
                if (diagnostics::Failure ready_layer_field_failure; !materials::declarations::field(
                        output, "ready_layer", ready_layer_field, ready_layer_field_failure)) {
                    operation_failure = ready_layer_field_failure;
                    return false;
                }
                if (!serialization::equal_values((*ready_layer_field), materials::Declaration("partition_base"))) {
                    operation_failure =
                        config(qcodex::localization::message("message.material-outputs.unknown_ready_layer_selection"));
                    return false;
                }

                std::optional<std::uint32_t> read_50_input_value;
                if (!demand.partition_layer(read_50_input_value, operation_failure)) {
                    return false;
                }
                auto read_50 = std::move(read_50_input_value);
                if (std::move(read_50) != layer) {
                    operation_failure = unsupported(qcodex::localization::message(
                        "message.material-outputs.ready_output_is_implemented_only_at_selected_partition_base"));
                    return false;
                }
            }

            bool condition_read_58 = static_cast<bool>(weighted);
            if (condition_read_58) {
                bool read_53;
                if (!height(output, layer, read_53, operation_failure)) {
                    return false;
                }
                bool condition_read_57 = static_cast<bool>(read_53);
                if (condition_read_57) {
                    bool condition_read_56 = static_cast<bool>(flag(11));
                    if (condition_read_56) {
                        bool condition_read_55 = static_cast<bool>((e & (1u << 16)));
                        if (condition_read_55) {
                            bool read_54;
                            if (diagnostics::Failure read_54_failure; !materials::declarations::optional(
                                    output, "height_multiply", false, read_54, read_54_failure)) {
                                operation_failure = read_54_failure;
                                return false;
                            }
                            condition_read_55 = static_cast<bool>(!std::move(read_54));
                        }
                        condition_read_56 = static_cast<bool>(condition_read_55);
                    }
                    condition_read_57 = static_cast<bool>(condition_read_56);
                }
                condition_read_58 = static_cast<bool>(condition_read_57);
            }
            if (condition_read_58) {
                operation_failure = unsupported(qcodex::localization::message(
                    "message.material-outputs.height_weight_requires_an_unimplemented_sampled_multiplication_operation"));
                return false;
            }

            bool condition_read_61 = static_cast<bool>(flag(9));
            if (condition_read_61) {
                bool condition_read_60 = static_cast<bool>((!layer || blend <= 1));
                if (condition_read_60) {
                    bool read_59;
                    if (diagnostics::Failure read_59_failure;
                        !materials::declarations::optional(output, "emission", false, read_59, read_59_failure)) {
                        operation_failure = read_59_failure;
                        return false;
                    }
                    condition_read_60 = static_cast<bool>(!std::move(read_59));
                }
                condition_read_61 = static_cast<bool>(condition_read_60);
            }
            bool condition_read_94 = static_cast<bool>(condition_read_61);
            if (!condition_read_94) {
                bool condition_read_64 = static_cast<bool>(weighted);
                if (condition_read_64) {
                    bool condition_read_63 = static_cast<bool>(flag(10));
                    if (condition_read_63) {
                        bool read_62;
                        if (diagnostics::Failure read_62_failure; !materials::declarations::optional(
                                output, "weight_mask", false, read_62, read_62_failure)) {
                            operation_failure = read_62_failure;
                            return false;
                        }
                        condition_read_63 = static_cast<bool>(!std::move(read_62));
                    }
                    condition_read_64 = static_cast<bool>(condition_read_63);
                }
                bool condition_read_93 = static_cast<bool>(condition_read_64);
                if (!condition_read_93) {
                    bool condition_read_67 = static_cast<bool>(weighted);
                    if (condition_read_67) {
                        bool condition_read_66 = static_cast<bool>(flag(11));
                        if (condition_read_66) {
                            bool read_65;
                            if (!height(output, layer, read_65, operation_failure)) {
                                return false;
                            }
                            condition_read_66 = static_cast<bool>(!read_65);
                        }
                        condition_read_67 = static_cast<bool>(condition_read_66);
                    }
                    bool condition_read_92 = static_cast<bool>(condition_read_67);
                    if (!condition_read_92) {
                        bool condition_read_69 = static_cast<bool>(flag(16));
                        if (condition_read_69) {
                            bool read_68;
                            if (!unavailable(output, "mean_free_path", read_68, operation_failure, true)) {
                                return false;
                            }
                            condition_read_69 = static_cast<bool>(read_68);
                        }
                        bool condition_read_91 = static_cast<bool>(condition_read_69);
                        if (!condition_read_91) {
                            bool condition_read_71 = static_cast<bool>((flag(17) || flag(18)));
                            if (condition_read_71) {
                                bool read_70;
                                if (!unavailable(output, "side_response", read_70, operation_failure, true)) {
                                    return false;
                                }
                                condition_read_71 = static_cast<bool>(read_70);
                            }
                            bool condition_read_90 = static_cast<bool>(condition_read_71);
                            if (!condition_read_90) {
                                bool condition_read_73 = static_cast<bool>((e & (1u << 17)));
                                if (condition_read_73) {
                                    bool read_72;
                                    if (!unavailable(output, "execution_presence", read_72, operation_failure, true)) {
                                        return false;
                                    }
                                    condition_read_73 = static_cast<bool>(read_72);
                                }
                                bool condition_read_89 = static_cast<bool>(condition_read_73);
                                if (!condition_read_89) {
                                    bool condition_read_75 = static_cast<bool>(flag(17));
                                    if (condition_read_75) {
                                        bool read_74;
                                        if (!unavailable(output, "side_mix", read_74, operation_failure)) {
                                            return false;
                                        }
                                        condition_read_75 = static_cast<bool>(read_74);
                                    }
                                    bool condition_read_88 = static_cast<bool>(condition_read_75);
                                    if (!condition_read_88) {
                                        bool condition_read_77 = static_cast<bool>(flag(18));
                                        if (condition_read_77) {
                                            bool read_76;
                                            if (!unavailable(output, "side_extra", read_76, operation_failure)) {
                                                return false;
                                            }
                                            condition_read_77 = static_cast<bool>(read_76);
                                        }
                                        bool condition_read_87 = static_cast<bool>(condition_read_77);
                                        if (!condition_read_87) {
                                            bool condition_read_79 = static_cast<bool>(flag(15));
                                            if (condition_read_79) {
                                                bool read_78;
                                                if (!unavailable(output, "side_film", read_78, operation_failure)) {
                                                    return false;
                                                }
                                                condition_read_79 = static_cast<bool>(read_78);
                                            }
                                            bool condition_read_86 = static_cast<bool>(condition_read_79);
                                            if (!condition_read_86) {
                                                bool condition_read_81 =
                                                    static_cast<bool>((e & ((1u << 24) | (1u << 25) | (1u << 26))));
                                                if (condition_read_81) {
                                                    bool read_80;
                                                    if (!unavailable(
                                                            output, "instance_overrides", read_80, operation_failure)) {
                                                        return false;
                                                    }
                                                    condition_read_81 = static_cast<bool>(read_80);
                                                }
                                                bool condition_read_85 = static_cast<bool>(condition_read_81);
                                                if (!condition_read_85) {
                                                    bool condition_read_84 = static_cast<bool>(weighted);
                                                    if (condition_read_84) {
                                                        bool condition_read_83 = static_cast<bool>(flag(23));
                                                        if (condition_read_83) {
                                                            bool read_82;
                                                            if (!unavailable(output,
                                                                    "thresholded_weight_mask",
                                                                    read_82,
                                                                    operation_failure)) {
                                                                return false;
                                                            }
                                                            condition_read_83 = static_cast<bool>(read_82);
                                                        }
                                                        condition_read_84 = static_cast<bool>(condition_read_83);
                                                    }
                                                    condition_read_85 = static_cast<bool>(condition_read_84);
                                                }
                                                condition_read_86 = static_cast<bool>(condition_read_85);
                                            }
                                            condition_read_87 = static_cast<bool>(condition_read_86);
                                        }
                                        condition_read_88 = static_cast<bool>(condition_read_87);
                                    }
                                    condition_read_89 = static_cast<bool>(condition_read_88);
                                }
                                condition_read_90 = static_cast<bool>(condition_read_89);
                            }
                            condition_read_91 = static_cast<bool>(condition_read_90);
                        }
                        condition_read_92 = static_cast<bool>(condition_read_91);
                    }
                    condition_read_93 = static_cast<bool>(condition_read_92);
                }
                condition_read_94 = static_cast<bool>(condition_read_93);
            }
            if (condition_read_94) {
                operation_failure = unsupported(qcodex::localization::message(
                    "message.material-outputs.material_layer_needs_an_unimplemented_shader_output_operation"));
                return false;
            }

            bool read_95;
            if (!unavailable(output, "scene_uv", read_95, operation_failure)) {
                return false;
            }
            bool condition_read_96 = static_cast<bool>(read_95);
            if (condition_read_96) {
                condition_read_96 = static_cast<bool>((e & (1u << 27)));
            }
            if (condition_read_96) {
                operation_failure = unsupported(qcodex::localization::message(
                    "message.material-outputs.coordinate_output_needs_an_unavailable_scene_entity_matrix_producer"));
                return false;
            }

            bool read_98;
            if (!unavailable(output, "side_shape", read_98, operation_failure)) {
                return false;
            }
            if (read_98) {
                std::optional<float> read_97_input_value;
                if (!demand.side_shape(layer, read_97_input_value, operation_failure)) {
                    return false;
                }
                auto read_97 = std::move(read_97_input_value);
                if (const auto shape = std::move(read_97)) {
                    if (!std::isfinite(*shape)) {
                        operation_failure = MaterialInputError(MaterialFailure::invalid_operand,
                            "native_input",
                            qcodex::localization::message(
                                "message.material-outputs.consumed_native_side_shape_is_nonfinite"));
                        return false;
                    }
                    if (*shape != 0) {
                        operation_failure = unsupported(qcodex::localization::message(
                            "message.material-outputs.shader_output_does_not_implement_nonzero_side_shape"));
                        return false;
                    }
                }
            }

            std::string read_99;
            if (diagnostics::Failure read_99_failure; !materials::declarations::optional(
                    output, "color_transform", std::string{}, read_99, read_99_failure)) {
                operation_failure = read_99_failure;
                return false;
            }
            bool condition_read_100 = static_cast<bool>(std::move(read_99) == "multiply");
            if (condition_read_100) {
                condition_read_100 = static_cast<bool>((flag(29) || flag(31)));
            }
            bool condition_read_106 = static_cast<bool>(condition_read_100);
            if (!condition_read_106) {
                bool read_101;
                if (!unavailable(output, "tint_mask", read_101, operation_failure)) {
                    return false;
                }
                bool condition_read_102 = static_cast<bool>(read_101);
                if (condition_read_102) {
                    condition_read_102 = static_cast<bool>(flag(12));
                }
                bool condition_read_105 = static_cast<bool>(condition_read_102);
                if (!condition_read_105) {
                    bool read_103;
                    if (!unavailable(output, "smoothness_remap", read_103, operation_failure)) {
                        return false;
                    }
                    bool condition_read_104 = static_cast<bool>(read_103);
                    if (condition_read_104) {
                        condition_read_104 = static_cast<bool>(flag(30));
                    }
                    condition_read_105 = static_cast<bool>(condition_read_104);
                }
                condition_read_106 = static_cast<bool>(condition_read_105);
            }
            if (condition_read_106) {
                operation_failure = unsupported(qcodex::localization::message(
                    "message.material-outputs.material_layer_needs_an_unimplemented_colour_or_smoothness_operation"));
                return false;
            }
            bool read_107;
            if (!unavailable(output, "ready_response", read_107, operation_failure)) {
                return false;
            }
            bool condition_read_111 = static_cast<bool>(read_107);
            if (condition_read_111) {
                std::string read_108;
                if (diagnostics::Failure read_108_failure; !materials::declarations::optional(
                        output, "ready_scope", std::string{"layers"}, read_108, read_108_failure)) {
                    operation_failure = read_108_failure;
                    return false;
                }
                bool read_109;
                if (!scope(std::move(read_108), layer, read_109, operation_failure)) {
                    return false;
                }
                bool condition_read_110 = static_cast<bool>(read_109);
                if (condition_read_110) {
                    condition_read_110 = static_cast<bool>(flag(13));
                }
                condition_read_111 = static_cast<bool>(condition_read_110);
            }
            if (condition_read_111) {
                operation_failure = unsupported(qcodex::localization::message(
                    "message.material-outputs.material_layer_needs_an_unimplemented_ready_output_operation"));
                return false;
            }
        }
        bool read_112;
        if (diagnostics::Failure read_112_failure;
            !materials::declarations::optional(output, "weight_scale_required", false, read_112, read_112_failure)) {
            operation_failure = read_112_failure;
            return false;
        }
        bool condition_read_113 = static_cast<bool>(std::move(read_112));
        if (condition_read_113) {
            condition_read_113 = static_cast<bool>(!runtime_weight);
        }
        if (condition_read_113) {
            operation_failure = unsupported(qcodex::localization::message(
                "message.material-outputs.shader_output_requires_an_authored_draw_scale_consumer"));
            return false;
        }

        return true;
    }
    bool validate_material_auxiliary(
        const MaterialPacket &packet, const MaterialDemand &demand, MaterialError &operation_failure) {

        bool read_1;
        if (!unavailable(demand.contract(), "auxiliary_composition", read_1, operation_failure)) {
            return false;
        }
        bool condition_read_4 = static_cast<bool>(read_1);
        if (condition_read_4) {
            fastfile::ByteSpan read_2_input_value;
            if (!packet.scoped_constant(8, {}, read_2_input_value, operation_failure)) {
                return false;
            }
            auto read_2 = std::move(read_2_input_value);
            std::uint32_t read_3;
            if (diagnostics::Failure read_3_failure; !fastfile::u32(std::move(read_2), 8, read_3, read_3_failure)) {
                operation_failure = read_3_failure;
                return false;
            }
            condition_read_4 = static_cast<bool>(read_3 & (1u << 13));
        }
        if (condition_read_4) {
            operation_failure = unsupported(qcodex::localization::message(
                "message.material-outputs.shader_output_does_not_implement_native_auxiliary_mrt_composition"));
            return false;
        }

        return true;
    }
} // namespace qcodex::asset_readers::ff25::native
