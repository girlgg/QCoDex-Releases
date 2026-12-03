#include <qcodex/materials/declaration_values.hpp>
#include <qcodex/localization/message.hpp>
// Validate source declarations and frame/color interfaces here; mesh provenance is checked when producing material
// vertex inputs.
#include "material_geometry.hpp"
#include <algorithm>
#include <cmath>
#include <set>
#include <string>

namespace qcodex::asset_readers::ff25::native {
    namespace {
        diagnostics::Failure config(localization::Text detail) {
            return diagnostics::Failure{"material_config_invalid", "native_geometry: " + detail};
        }
        bool one_of(std::string_view value, std::initializer_list<std::string_view> choices) {
            return std::find(choices.begin(), choices.end(), value) != choices.end();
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
    } // namespace
    bool validate_material_geometry_plan(const materials::Declaration &schema,
        const materials::Declaration &contract,
        MaterialError &operation_failure) {

        std::string geometry;
        if (diagnostics::Failure geometry_failure;
            !materials::declarations::optional(contract, "geometry", std::string{}, geometry, geometry_failure)) {
            operation_failure = geometry_failure;
            return false;
        }
        std::string uv;
        if (diagnostics::Failure uv_failure;
            !materials::declarations::optional(contract, "uv_source", std::string{}, uv, uv_failure)) {
            operation_failure = uv_failure;
            return false;
        }
        std::string scope;
        if (diagnostics::Failure scope_failure;
            !materials::declarations::optional(contract, "color_scope", std::string{}, scope, scope_failure)) {
            operation_failure = scope_failure;
            return false;
        }
        if (!geometry.empty() &&
            !one_of(geometry,
                {"primary",
                    "decoded_primary",
                    "inspected_primary",
                    "parsed_primary",
                    "ordinary_da2f_mayhem",
                    "ordinary_eye",
                    "ordinary_visibility_primary",
                    "ordinary_layered",
                    "primary_or_ordinary_layered",
                    "spline_reference_primary",
                    "inspected_layered",
                    "inspected_multiple",
                    "packed_primary",
                    "packed_scope_optical",
                    "packed_layered",
                    "packed_multiple",
                    "packed_card",
                    "world_packed",
                    "world_primary",
                    "world_layered"})) {
            operation_failure =
                config(qcodex::localization::message("message.material-geometry.unknown_native_geometry_producer"));
            return false;
        }
        materials::Declaration colours = "white";
        if (geometry == "ordinary_da2f_mayhem" || geometry == "spline_reference_primary") {
            std::uint32_t channels;
            diagnostics::Failure channels_failure;
            if (!materials::declarations::optional(
                    schema, "material_vertex_channels", 0u, channels, channels_failure)) {
                operation_failure = channels_failure;
                return false;
            }
            if (channels != 1u) {
                operation_failure = config(geometry == "spline_reference_primary"
                        ? "Own spline reference producer requires one declared float4 vertex channel"
                        : "The own da2f MAYHEM producer requires one declared float4 vertex channel");
                return false;
            }
        }
        if (geometry == "ordinary_eye") {
            std::uint32_t channels;
            diagnostics::Failure channels_failure;
            if (!materials::declarations::optional(
                    schema, "material_vertex_channels", 0u, channels, channels_failure)) {
                operation_failure = channels_failure;
                return false;
            }
            if (channels != 4) {
                operation_failure = config("Fresh ordinary eye producer requires four declared float4 vertex channels");
                return false;
            }
        }
        if (contract.contains("colors")) {
            const materials::Declaration *colors_field;
            if (diagnostics::Failure colors_field_failure;
                !materials::declarations::field(contract, "colors", colors_field, colors_field_failure)) {
                operation_failure = colors_field_failure;
                return false;
            }
            colours = (*colors_field);
        }
        bool condition_read_3 = static_cast<bool>(colours.is_string());
        if (condition_read_3) {
            std::string read_2;
            if (diagnostics::Failure read_2_failure;
                !materials::declarations::scalar(colours, read_2, read_2_failure)) {
                operation_failure = read_2_failure;
                return false;
            }
            condition_read_3 = static_cast<bool>(!one_of(std::move(read_2),
                {"white",
                    "native_default",
                    "native_alpha",
                    "argb",
                    "layer_weights",
                    "model_layer_weights",
                    "coverage_alpha",
                    "coverage_layer_weights",
                    "opaque_rgb"}));
        }
        if (condition_read_3) {
            operation_failure =
                config(qcodex::localization::message("message.material-geometry.unknown_native_colour_producer"));
            return false;
        }

        bool unit_pre_coverage;
        if (diagnostics::Failure field_failure; !materials::declarations::optional(
                contract, "source_absent_pre_coverage", false, unit_pre_coverage, field_failure)) {
            operation_failure = field_failure;
            return false;
        }
        if (unit_pre_coverage &&
            (geometry != "inspected_primary" || !colours.is_string() || colours.get_string() != "argb")) {
            operation_failure = config(
                "Own unit pre coverage requires inspected primary geometry and authenticated ARGB provenance");
            return false;
        }

        bool read_4;
        if (!has(contract, "instance_producer", read_4, operation_failure)) {
            return false;
        }
        bool condition_read_8 = static_cast<bool>(read_4);
        if (condition_read_8) {
            const materials::Declaration *instance_producer_field;
            if (diagnostics::Failure instance_producer_field_failure; !materials::declarations::field(
                    contract, "instance_producer", instance_producer_field, instance_producer_field_failure)) {
                operation_failure = instance_producer_field_failure;
                return false;
            }
            bool condition_read_7 = static_cast<bool>(!serialization::equal_values(
                (*instance_producer_field), materials::Declaration("authored_pose_basis")));
            if (!condition_read_7) {
                unsigned int read_6;
                if (diagnostics::Failure read_6_failure; !materials::declarations::optional(
                        schema, "material_instance_channels", 0u, read_6, read_6_failure)) {
                    operation_failure = read_6_failure;
                    return false;
                }
                condition_read_7 = static_cast<bool>(std::move(read_6) != 4);
            }
            condition_read_8 = static_cast<bool>(condition_read_7);
        }
        if (condition_read_8) {
            operation_failure = config("Authored pose-basis producer requires four declared float4 instance channels");
            return false;
        }

        bool condition_read_19 = static_cast<bool>(scope == "constant_consumed_weights");
        if (condition_read_19) {
            bool condition_read_11 = static_cast<bool>(geometry == "parsed_primary");
            if (!condition_read_11) {
                bool read_9;
                if (!has(contract, "curve", read_9, operation_failure)) {
                    return false;
                }
                bool condition_read_10 = static_cast<bool>(read_9);
                if (condition_read_10) {
                    condition_read_10 = static_cast<bool>(geometry == "inspected_primary");
                }
                condition_read_11 = static_cast<bool>(condition_read_10);
            }
            bool condition_read_18 = static_cast<bool>(!(condition_read_11));
            if (!condition_read_18) {
                bool condition_read_17 =
                    static_cast<bool>(!serialization::equal_values(colours, materials::Declaration("argb")));
                if (!condition_read_17) {
                    bool read_12;
                    if (!has(contract, "color_components", read_12, operation_failure)) {
                        return false;
                    }
                    bool condition_read_16 = static_cast<bool>(read_12);
                    if (!condition_read_16) {
                        bool read_13;
                        if (!has(contract, "layer_outputs", read_13, operation_failure)) {
                            return false;
                        }
                        bool condition_read_15 = static_cast<bool>(!read_13);
                        if (condition_read_15) {
                            bool read_14;
                            if (!has(contract, "curve", read_14, operation_failure)) {
                                return false;
                            }
                            condition_read_15 = static_cast<bool>(!read_14);
                        }
                        condition_read_16 = static_cast<bool>(condition_read_15);
                    }
                    condition_read_17 = static_cast<bool>(condition_read_16);
                }
                condition_read_18 = static_cast<bool>(condition_read_17);
            }
            condition_read_19 = static_cast<bool>(condition_read_18);
        }
        if (condition_read_19) {
            operation_failure = config(qcodex::localization::message(
                "message.material-geometry.constant_colour_weights_require_original_parsed_argb_consumers"));
            return false;
        }

        bool condition_read_23 = static_cast<bool>(scope == "replicated_coverage_scalar");
        if (condition_read_23) {
            bool condition_read_22 = static_cast<bool>(geometry != "decoded_primary");
            if (!condition_read_22) {
                bool condition_read_21 =
                    static_cast<bool>((!serialization::equal_values(colours, materials::Declaration("white")) &&
                        !serialization::equal_values(colours, materials::Declaration("native_alpha"))));
                if (!condition_read_21) {
                    bool read_20;
                    if (!has(contract, "color_components", read_20, operation_failure)) {
                        return false;
                    }
                    condition_read_21 = static_cast<bool>(read_20);
                }
                condition_read_22 = static_cast<bool>(condition_read_21);
            }
            condition_read_23 = static_cast<bool>(condition_read_22);
        }
        if (condition_read_23) {
            operation_failure = config(qcodex::localization::message(
                "message.material-geometry.replicated_coverage_needs_decoded_primary_scalar_inputs"));
            return false;
        }

        if (!scope.empty() && !one_of(scope, {"constant_consumed_weights", "replicated_coverage_scalar"})) {
            operation_failure =
                config(qcodex::localization::message("message.material-geometry.unknown_native_colour_scope"));
            return false;
        }
        std::string read_24;
        if (diagnostics::Failure read_24_failure;
            !materials::declarations::optional(contract, "coverage_uv", std::string{}, read_24, read_24_failure)) {
            operation_failure = read_24_failure;
            return false;
        }
        bool condition_read_26 = static_cast<bool>(std::move(read_24) == "post_vertex");
        if (condition_read_26) {
            std::string read_25;
            if (diagnostics::Failure read_25_failure;
                !materials::declarations::optional(contract, "uv_transform", std::string{}, read_25, read_25_failure)) {
                operation_failure = read_25_failure;
                return false;
            }
            condition_read_26 = static_cast<bool>(std::move(read_25) != "reference");
        }
        if (condition_read_26) {
            operation_failure = config(qcodex::localization::message(
                "message.material-geometry.post_vertex_coverage_needs_the_reference_uv_arithmetic_interface"));
            return false;
        }
        const bool multiple = one_of(geometry, {"inspected_multiple", "packed_multiple"});
        bool read_28;
        if (!has(contract, "multiple_uv_channels", read_28, operation_failure)) {
            return false;
        }
        if (read_28) {
            const materials::Declaration *multiple_uv_channels_field;
            if (diagnostics::Failure multiple_uv_channels_field_failure; !materials::declarations::field(
                    contract, "multiple_uv_channels", multiple_uv_channels_field, multiple_uv_channels_field_failure)) {
                operation_failure = multiple_uv_channels_field_failure;
                return false;
            }
            std::uint32_t count;
            if (diagnostics::Failure count_failure;
                !materials::declarations::scalar((*multiple_uv_channels_field), count, count_failure)) {
                operation_failure = count_failure;
                return false;
            }
            if (count < 1 || count > 2 || !multiple) {
                operation_failure = config(qcodex::localization::message(
                    "message.material-geometry.ordinal_model_inputs_do_not_fit_the_declared_source_interface"));
                return false;
            }
        }

        if (uv == "model_ordinal" && !multiple) {
            operation_failure = config(qcodex::localization::message(
                "message.material-geometry.ordinal_model_inputs_do_not_fit_the_declared_source_interface"));
            return false;
        }
        if (uv == "primary_secondary" &&
            !one_of(geometry,
                {"inspected_layered", "packed_layered", "ordinary_layered", "primary_or_ordinary_layered"})) {
            operation_failure = config(qcodex::localization::message(
                "message.material-geometry.primary_secondary_uv_selection_requires_the_layered_source_interface"));
            return false;
        }
        const bool world = one_of(geometry, {"world_packed", "world_primary", "world_layered"});
        std::set<std::string> channels;
        for (const auto &channel : table_rows(contract, "world_weight_channels")) {
            std::string value;
            if (diagnostics::Failure value_failure; !materials::declarations::scalar(channel, value, value_failure)) {
                operation_failure = value_failure;
                return false;
            }
            if (!one_of(value, {"r", "g", "b", "a"})) {
                operation_failure =
                    config(qcodex::localization::message("message.material-geometry.unknown_world_colour_channel"));
                return false;
            }
            if (!channels.insert(value).second) {
                operation_failure = config(
                    qcodex::localization::message("message.material-geometry.world_weight_channel_is_declared_twice"));
                return false;
            }
        }
        bool read_29;
        if (!has(contract, "world_pose", read_29, operation_failure)) {
            return false;
        }
        bool condition_read_30 = static_cast<bool>(read_29);
        if (condition_read_30) {
            condition_read_30 = static_cast<bool>(!world);
        }
        bool condition_read_31 = static_cast<bool>(condition_read_30);
        if (!condition_read_31) {
            condition_read_31 = static_cast<bool>((uv == "world_ordinal" && geometry != "world_layered") ||
                (!channels.empty() && geometry != "world_layered"));
        }
        if (condition_read_31) {
            operation_failure = config(qcodex::localization::message(
                "message.material-geometry.world_source_operations_do_not_fit_the_declared_geometry_interface"));
            return false;
        }

        bool read_32;
        if (!has(contract, "world_pose", read_32, operation_failure)) {
            return false;
        }
        bool condition_read_34 = static_cast<bool>(read_32);
        if (condition_read_34) {
            const materials::Declaration *world_pose_field;
            if (diagnostics::Failure world_pose_field_failure;
                !materials::declarations::field(contract, "world_pose", world_pose_field, world_pose_field_failure)) {
                operation_failure = world_pose_field_failure;
                return false;
            }
            condition_read_34 = static_cast<bool>(
                !serialization::equal_values((*world_pose_field), materials::Declaration("standalone_identity")));
        }
        if (condition_read_34) {
            operation_failure =
                config(qcodex::localization::message("message.material-geometry.unknown_world_pose_producer"));
            return false;
        }

        bool read_35;
        if (!has(contract, "packed_card", read_35, operation_failure)) {
            return false;
        }
        const bool card = read_35;
        bool condition_read_41 = static_cast<bool>((geometry == "packed_card") != card);
        if (!condition_read_41) {
            bool condition_read_37 = static_cast<bool>(card);
            if (condition_read_37) {
                bool read_36;
                if (!has(contract, "color_components", read_36, operation_failure)) {
                    return false;
                }
                condition_read_37 = static_cast<bool>(read_36);
            }
            bool condition_read_40 = static_cast<bool>(condition_read_37);
            if (!condition_read_40) {
                bool condition_read_39 = static_cast<bool>(card);
                if (condition_read_39) {
                    unsigned int read_38;
                    if (diagnostics::Failure read_38_failure; !materials::declarations::optional(
                            schema, "material_vertex_channels", 0u, read_38, read_38_failure)) {
                        operation_failure = read_38_failure;
                        return false;
                    }
                    condition_read_39 = static_cast<bool>(std::move(read_38) != 3);
                }
                condition_read_40 = static_cast<bool>(condition_read_39);
            }
            condition_read_41 = static_cast<bool>(condition_read_40);
        }
        if (condition_read_41) {
            operation_failure = config(qcodex::localization::message(
                "message.material-geometry.packed_card_input_does_not_fit_the_shader_vertex_interface"));
            return false;
        }

        const bool inspected = one_of(geometry,
            {"inspected_primary",
                "inspected_layered",
                "inspected_multiple",
                "packed_primary",
                "packed_scope_optical",
                "packed_layered",
                "packed_multiple",
                "spline_reference_primary"});
        if (geometry == "packed_scope_optical") {
            std::uint32_t channels;
            if (diagnostics::Failure channels_failure; !materials::declarations::optional(
                    schema, "material_vertex_channels", 0u, channels, channels_failure)) {
                operation_failure = channels_failure;
                return false;
            }
            if (channels != 2) {
                operation_failure = config("packed_scope_optical requires two native material vertex channels");
                return false;
            }
        }
        bool read_42;
        if (diagnostics::Failure read_42_failure;
            !materials::declarations::optional(contract, "source_frame", false, read_42, read_42_failure)) {
            operation_failure = read_42_failure;
            return false;
        }
        bool condition_read_43 = static_cast<bool>(std::move(read_42));
        if (condition_read_43) {
            condition_read_43 = static_cast<bool>(!inspected);
        }
        if (condition_read_43) {
            operation_failure = config(qcodex::localization::message(
                "message.material-geometry.native_frame_provenance_requires_inspected_model_geometry"));
            return false;
        }

        if (colours.is_object()) {
            bool condition_read_48 = static_cast<bool>(colours.size() != 1);
            if (!condition_read_48) {
                bool condition_read_47 = static_cast<bool>(!colours.contains("constant"));
                if (!condition_read_47) {
                    const materials::Declaration *constant_field;
                    diagnostics::Failure constant_field_failure;
                    if (!materials::declarations::field(colours, "constant", constant_field, constant_field_failure)) {
                        operation_failure = constant_field_failure;
                        return false;
                    }
                    bool condition_read_46 = static_cast<bool>(!(*constant_field).is_array());
                    if (!condition_read_46) {
                        const materials::Declaration *constant_field;
                        if (diagnostics::Failure constant_field_failure; !materials::declarations::field(
                                colours, "constant", constant_field, constant_field_failure)) {
                            operation_failure = constant_field_failure;
                            return false;
                        }
                        condition_read_46 = static_cast<bool>((*constant_field).size() != 4);
                    }
                    condition_read_47 = static_cast<bool>(condition_read_46);
                }
                condition_read_48 = static_cast<bool>(condition_read_47);
            }
            if (condition_read_48) {
                operation_failure = config(
                    qcodex::localization::message("message.material-geometry.invalid_literal_shader_vertex_colour"));
                return false;
            }

            const materials::Declaration *read_51;
            if (diagnostics::Failure read_51_failure;
                !materials::declarations::field(colours, "constant", read_51, read_51_failure)) {
                operation_failure = read_51_failure;
                return false;
            }
            for (const auto &value : read_51->get_array()) {
                bool condition_read_50 = static_cast<bool>(!value.is_number());
                if (!condition_read_50) {
                    float read_49;
                    if (diagnostics::Failure read_49_failure;
                        !materials::declarations::scalar(value, read_49, read_49_failure)) {
                        operation_failure = read_49_failure;
                        return false;
                    }
                    condition_read_50 = static_cast<bool>(!std::isfinite(read_49));
                }
                if (condition_read_50) {
                    operation_failure = config(qcodex::localization::message(
                        "message.material-geometry.literal_shader_vertex_colour_contains_nonfinite_values"));
                    return false;
                }
            }

        } else if (!colours.is_string()) {
            operation_failure =
                config(qcodex::localization::message("message.material-geometry.invalid_native_colour_producer"));
            return false;
        }
        bool read_61;
        if (!has(contract, "color_components", read_61, operation_failure)) {
            return false;
        }
        if (read_61) {
            const materials::Declaration *color_components_field;
            if (diagnostics::Failure color_components_field_failure; !materials::declarations::field(
                    contract, "color_components", color_components_field, color_components_field_failure)) {
                operation_failure = color_components_field_failure;
                return false;
            }
            const auto &components = (*color_components_field);
            if (!components.is_array() || components.size() != 4) {
                operation_failure = config(qcodex::localization::message(
                    "message.material-geometry.invalid_shader_colour_component_projection"));
                return false;
            }
            for (const auto &component : components.get_array()) {
                if (!component.is_object() || component.size() != 1) {
                    operation_failure = config(qcodex::localization::message(
                        "message.material-geometry.invalid_shader_colour_component_projection"));
                    return false;
                }
                if (component.contains("lane")) {
                    const materials::Declaration *lane_field;
                    if (diagnostics::Failure lane_field_failure;
                        !materials::declarations::field(component, "lane", lane_field, lane_field_failure)) {
                        operation_failure = lane_field_failure;
                        return false;
                    }
                    const auto &lane = (*lane_field);
                    bool condition_read_57 = static_cast<bool>(!(lane.is_int64() || lane.is_uint64()));
                    if (!condition_read_57) {
                        std::int64_t read_54;
                        if (diagnostics::Failure read_54_failure;
                            !materials::declarations::scalar(lane, read_54, read_54_failure)) {
                            operation_failure = read_54_failure;
                            return false;
                        }
                        bool condition_read_56 = static_cast<bool>(read_54 < 0);
                        if (!condition_read_56) {
                            std::uint64_t read_55;
                            if (diagnostics::Failure read_55_failure;
                                !materials::declarations::scalar(lane, read_55, read_55_failure)) {
                                operation_failure = read_55_failure;
                                return false;
                            }
                            condition_read_56 = static_cast<bool>(read_55 >= 4);
                        }
                        condition_read_57 = static_cast<bool>(condition_read_56);
                    }
                    if (condition_read_57) {
                        operation_failure = config(qcodex::localization::message(
                            "message.material-geometry.invalid_shader_colour_component_lane"));
                        return false;
                    }

                } else if (component.contains("literal")) {
                    const materials::Declaration *literal_field;
                    if (diagnostics::Failure literal_field_failure;
                        !materials::declarations::field(component, "literal", literal_field, literal_field_failure)) {
                        operation_failure = literal_field_failure;
                        return false;
                    }
                    const auto &value = (*literal_field);
                    bool condition_read_60 = static_cast<bool>(!value.is_number());
                    if (!condition_read_60) {
                        float read_59;
                        if (diagnostics::Failure read_59_failure;
                            !materials::declarations::scalar(value, read_59, read_59_failure)) {
                            operation_failure = read_59_failure;
                            return false;
                        }
                        condition_read_60 = static_cast<bool>(!std::isfinite(read_59));
                    }
                    if (condition_read_60) {
                        operation_failure = config(qcodex::localization::message(
                            "message.material-geometry.invalid_shader_colour_component_literal"));
                        return false;
                    }

                } else {
                    operation_failure = config(qcodex::localization::message(
                        "message.material-geometry.unknown_shader_colour_component_projection"));
                    return false;
                }
            }
        }

        if (serialization::equal_values(colours, materials::Declaration("native_default")) &&
            geometry != "inspected_primary") {
            operation_failure = config(qcodex::localization::message(
                "message.material-geometry.native_default_colour_requires_inspected_primary_descriptors"));
            return false;
        }
        if ((serialization::equal_values(colours, materials::Declaration("coverage_alpha")) ||
                serialization::equal_values(colours, materials::Declaration("coverage_layer_weights"))) &&
            !inspected) {
            operation_failure = config(qcodex::localization::message(
                "message.material-geometry.native_coverage_alpha_requires_a_sourceparsed_model_colour_producer"));
            return false;
        }

        return true;
    }
} // namespace qcodex::asset_readers::ff25::native
