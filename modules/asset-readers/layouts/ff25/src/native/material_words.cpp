#include <qcodex/materials/declaration_values.hpp>
#include <qcodex/localization/message.hpp>
#include "material_words.hpp"
#include "geometry.hpp"
#include "material_coordinates.hpp"
#include <algorithm>
#include <cmath>

namespace qcodex::asset_readers::ff25::native {
    namespace {
        diagnostics::Failure config(localization::Text detail) {
            return diagnostics::Failure{"material_config_invalid", "native_word_uv: " + detail};
        }
        MaterialInputError invalid(localization::Text detail) {
            return MaterialInputError(MaterialFailure::invalid_operand, "native_input", std::move(detail));
        }
        const materials::Declaration &table_object(const materials::Declaration &j, const char *key) {
            static const materials::Declaration empty = materials::Declaration::object_t{};
            return j.contains(key) ? j.at(key) : empty;
        }

        bool integer(const materials::Declaration &j,
            std::uint32_t &operation_output,
            MaterialError &operation_failure,
            std::uint64_t maximum = 0xffffffffu) {
            std::uint32_t value;
            if (diagnostics::Failure value_failure; !materials::declarations::scalar(j, value, value_failure)) {
                operation_failure = value_failure;
                return false;
            }
            if (value > maximum) {
                operation_failure =
                    config(localization::message("message.material-words.integer_outside_native_declaration_domain"));
                return false;
            }
            operation_output = value;
            return true;
        }

        std::optional<std::uint32_t> local_layer(std::uint8_t resource) {
            return resource >= 85 && resource < 129 ? std::optional{std::uint32_t(resource - 85) / 11} : std::nullopt;
        }
        bool source_layer(const materials::Declaration &input,
            std::optional<std::uint32_t> &operation_output,
            MaterialError &operation_failure) {
            if (input.contains("layer")) {
                const materials::Declaration *layer_field;
                if (diagnostics::Failure layer_field_failure;
                    !materials::declarations::field(input, "layer", layer_field, layer_field_failure)) {
                    operation_failure = layer_field_failure;
                    return false;
                }
                std::uint32_t read_2;
                if (diagnostics::Failure read_2_failure;
                    !materials::declarations::scalar((*layer_field), read_2, read_2_failure)) {
                    operation_failure = read_2_failure;
                    return false;
                }
                operation_output = read_2;
                return true;
            }
            const materials::Declaration *resource_field;
            if (diagnostics::Failure resource_field_failure;
                !materials::declarations::field(input, "resource", resource_field, resource_field_failure)) {
                operation_failure = resource_field_failure;
                return false;
            }
            std::uint8_t read_4;
            if (diagnostics::Failure read_4_failure;
                !materials::declarations::scalar((*resource_field), read_4, read_4_failure)) {
                operation_failure = read_4_failure;
                return false;
            }
            operation_output = local_layer(read_4);
            return true;
        }
        bool field(const materials::Declaration &schema,
            const std::string &name,
            const materials::Declaration *&operation_output,
            MaterialError &operation_failure) {

            const materials::Declaration *fields;
            if (diagnostics::Failure fields_failure;
                !materials::declarations::field(schema, "param", fields, fields_failure)) {
                operation_failure = fields_failure;
                return false;
            }
            for (const auto &item : fields->get_array()) {
                std::string candidate;
                if (diagnostics::Failure candidate_failure;
                    !materials::declarations::named(item, "name", candidate, candidate_failure)) {
                    operation_failure = candidate_failure;
                    return false;
                }
                if (candidate == name) {
                    operation_output = &item;
                    return true;
                }
            }
            operation_failure =
                config(localization::message("message.material-words.programme_destination_absent", {name}));
            return false;
        }

        bool expect(const materials::Declaration &schema,
            const std::string &name,
            ParameterScalar scalar,
            std::size_t lanes,
            MaterialError &operation_failure) {

            const materials::Declaration *read_1;
            if (!field(schema, name, read_1, operation_failure)) {
                return false;
            }
            const materials::Declaration *type_field;
            if (diagnostics::Failure type_field_failure;
                !materials::declarations::field((*read_1), "type", type_field, type_field_failure)) {
                operation_failure = type_field_failure;
                return false;
            }
            MaterialParameterShape type_input_value;
            if (!material_parameter_shape((*type_field), name, type_input_value, operation_failure)) {
                return false;
            }
            auto type = std::move(type_input_value);
            if (type.scalar != scalar || type.lanes != lanes) {
                operation_failure = config(
                    qcodex::localization::message("message.material-words.programme_scalar_or_width_differs", {name}));
                return false;
            }
            return true;
        }
        bool has(const materials::Declaration &input,
            const char *key,
            bool &operation_output,
            MaterialError &operation_failure) {
            bool condition_read_2 = static_cast<bool>(input.contains(key));
            if (condition_read_2) {
                const materials::Declaration *read_1;
                if (diagnostics::Failure read_1_failure;
                    !materials::declarations::field(input, key, read_1, read_1_failure)) {
                    operation_failure = read_1_failure;
                    return false;
                }
                condition_read_2 = static_cast<bool>(!(*read_1).is_null());
            }
            operation_output = std::move(condition_read_2);
            return true;
        }
        bool selected(const materials::Declaration &input,
            const MaterialDemand &demand,
            std::optional<materials::Declaration> &operation_output,
            MaterialError &operation_failure) {
            bool read_1;
            if (!has(input, "select_layer", read_1, operation_failure)) {
                return false;
            }
            if (!read_1) {
                operation_output = input;
                return true;
            }

            const materials::Declaration *select_layer_field;
            if (diagnostics::Failure select_layer_field_failure; !materials::declarations::field(
                    input, "select_layer", select_layer_field, select_layer_field_failure)) {
                operation_failure = select_layer_field_failure;
                return false;
            }
            if (!serialization::equal_values((*select_layer_field), materials::Declaration("partition_base"))) {
                operation_failure =
                    config(qcodex::localization::message("message.material-words.unknown_layer_selection"));
                return false;
            }

            std::optional<std::uint32_t> layer_input_value;
            if (!demand.partition_layer(layer_input_value, operation_failure)) {
                return false;
            }
            auto layer = std::move(layer_input_value);
            if (!layer) {
                operation_output = std::optional<materials::Declaration>{};
                return true;
            }
            auto result = input;
            const materials::Declaration *resource_field;
            if (diagnostics::Failure resource_field_failure;
                !materials::declarations::field(input, "resource", resource_field, resource_field_failure)) {
                operation_failure = resource_field_failure;
                return false;
            }
            std::uint8_t read_4;
            if (diagnostics::Failure read_4_failure;
                !materials::declarations::scalar((*resource_field), read_4, read_4_failure)) {
                operation_failure = read_4_failure;
                return false;
            }
            unsigned int read_5;
            if (diagnostics::Failure read_5_failure;
                !materials::declarations::optional(input, "layer", 0u, read_5, read_5_failure)) {
                operation_failure = read_5_failure;
                return false;
            }
            std::uint8_t read_6;
            if (!material_selected_resource(read_4, std::move(read_5), *layer, false, read_6, operation_failure)) {
                return false;
            }

            result["resource"] = std::uint64_t(read_6);
            result["layer"] = std::uint64_t(*layer);
            result.get_object().erase("select_layer");
            operation_output = std::move(result);
            return true;
        }
        bool any(const materials::Declaration &roles,
            std::uint32_t layer,
            const MaterialDemand &demand,
            bool local_uv,
            bool &operation_output,
            MaterialError &operation_failure) {
            for (const auto &role : roles.get_array()) {
                if (local_uv) {
                    std::string read_1;
                    if (diagnostics::Failure read_1_failure;
                        !materials::declarations::scalar(role, read_1, read_1_failure)) {
                        operation_failure = read_1_failure;
                        return false;
                    }
                    bool read_2;
                    if (!demand.local_uv_sampled(layer, std::move(read_1), read_2, operation_failure)) {
                        return false;
                    }

                    if (std::move(read_2)) {
                        operation_output = bool(true);
                        return true;
                    }

                } else {
                    std::string read_3;
                    if (diagnostics::Failure read_3_failure;
                        !materials::declarations::scalar(role, read_3, read_3_failure)) {
                        operation_failure = read_3_failure;
                        return false;
                    }
                    bool read_4;
                    if (!demand.texture_active(layer, std::move(read_3), read_4, operation_failure)) {
                        return false;
                    }

                    if (std::move(read_4)) {
                        operation_output = bool(true);
                        return true;
                    }
                }
            }
            operation_output = bool(false);
            return true;
        }
        bool word_active(const materials::Declaration &input,
            const MaterialDemand &demand,
            bool &operation_output,
            MaterialError &operation_failure) {
            const materials::Declaration *resource_field;
            if (diagnostics::Failure resource_field_failure;
                !materials::declarations::field(input, "resource", resource_field, resource_field_failure)) {
                operation_failure = resource_field_failure;
                return false;
            }
            std::uint8_t resource;
            if (diagnostics::Failure resource_failure;
                !materials::declarations::scalar((*resource_field), resource, resource_failure)) {
                operation_failure = resource_failure;
                return false;
            }
            std::optional<std::uint32_t> layer;
            if (!source_layer(input, layer, operation_failure)) {
                return false;
            }
            const auto &consumer = table_object(input, "consumer");
            if (serialization::equal_values(consumer, materials::Declaration("weight_height")) ||
                serialization::equal_values(consumer, materials::Declaration("surface_or_weight_height"))) {
                if (!layer) {
                    operation_failure = config(
                        qcodex::localization::message("message.material-words.weight_word_consumer_has_no_layer"));
                    return false;
                }
                bool read_2;
                if (!demand.weight_height(*layer, read_2, operation_failure)) {
                    return false;
                }

                bool condition_read_5 = static_cast<bool>(std::move(read_2));
                if (!condition_read_5) {
                    bool condition_read_4 = static_cast<bool>(
                        serialization::equal_values(consumer, materials::Declaration("surface_or_weight_height")));
                    if (condition_read_4) {
                        bool read_3;
                        if (!demand.layer_active(*layer, read_3, operation_failure)) {
                            return false;
                        }

                        condition_read_4 = static_cast<bool>(std::move(read_3));
                    }
                    condition_read_5 = static_cast<bool>(condition_read_4);
                }
                operation_output = std::move(condition_read_5);
                return true;
            }
            bool read_9;
            if (!has(input, "layer", read_9, operation_failure)) {
                return false;
            }
            if (read_9) {
                const materials::Declaration *layer_field;
                if (diagnostics::Failure layer_field_failure;
                    !materials::declarations::field(input, "layer", layer_field, layer_field_failure)) {
                    operation_failure = layer_field_failure;
                    return false;
                }
                std::uint32_t read_7;
                if (diagnostics::Failure read_7_failure;
                    !materials::declarations::scalar((*layer_field), read_7, read_7_failure)) {
                    operation_failure = read_7_failure;
                    return false;
                }
                bool read_8;
                if (!demand.layer_active(read_7, read_8, operation_failure)) {
                    return false;
                }

                if (!std::move(read_8)) {
                    operation_output = bool(false);
                    return true;
                }

            } else {
                bool read_10;
                if (!demand.word_active(resource, read_10, operation_failure)) {
                    return false;
                }

                if (!std::move(read_10)) {
                    operation_output = bool(false);
                    return true;
                }
            }

            bool read_11;
            if (!has(input, "consumer", read_11, operation_failure)) {
                return false;
            }
            if (!read_11) {
                operation_output = bool(true);
                return true;
            }

            if (!layer) {
                operation_failure =
                    config(qcodex::localization::message("message.material-words.local_word_consumer_has_no_layer"));
                return false;
            }
            bool emission_input_value;
            if (!demand.emission(*layer, emission_input_value, operation_failure)) {
                return false;
            }
            auto emission = emission_input_value;
            if (consumer.is_object()) {
                if (consumer.contains("samples")) {
                    const materials::Declaration *samples_field;
                    if (diagnostics::Failure samples_field_failure;
                        !materials::declarations::field(consumer, "samples", samples_field, samples_field_failure)) {
                        operation_failure = samples_field_failure;
                        return false;
                    }
                    bool read_13;
                    if (!any((*samples_field), *layer, demand, false, read_13, operation_failure)) {
                        return false;
                    }
                    operation_output = read_13;
                    return true;
                }
                if (consumer.contains("local_uv_samples")) {
                    const materials::Declaration *local_uv_samples_field;
                    if (diagnostics::Failure local_uv_samples_field_failure; !materials::declarations::field(
                            consumer, "local_uv_samples", local_uv_samples_field, local_uv_samples_field_failure)) {
                        operation_failure = local_uv_samples_field_failure;
                        return false;
                    }
                    bool read_15;
                    if (!any((*local_uv_samples_field), *layer, demand, true, read_15, operation_failure)) {
                        return false;
                    }
                    operation_output = read_15;
                    return true;
                }
                if (consumer.contains("file_uv_pass")) {
                    std::array<std::uint32_t, 4> read_16_input_value;
                    if (!demand.control_words(*layer, read_16_input_value, operation_failure)) {
                        return false;
                    }
                    auto read_16 = std::move(read_16_input_value);
                    bool condition_read_19 = static_cast<bool>(bool(std::move(read_16)[1] & (1u << 6)));
                    if (condition_read_19) {
                        const materials::Declaration *file_uv_pass_field;
                        if (diagnostics::Failure file_uv_pass_field_failure; !materials::declarations::field(
                                consumer, "file_uv_pass", file_uv_pass_field, file_uv_pass_field_failure)) {
                            operation_failure = file_uv_pass_field_failure;
                            return false;
                        }
                        bool read_18;
                        if (!any((*file_uv_pass_field), *layer, demand, true, read_18, operation_failure)) {
                            return false;
                        }
                        condition_read_19 = static_cast<bool>(read_18);
                    }
                    operation_output = std::move(condition_read_19);
                    return true;
                }
            }
            if (serialization::equal_values(consumer, materials::Declaration("emission"))) {
                operation_output = std::move(emission);
                return true;
            }
            if (serialization::equal_values(consumer, materials::Declaration("side_colour"))) {
                bool read_20;
                if (!demand.side_colour(*layer, read_20, operation_failure)) {
                    return false;
                }

                operation_output = std::move(read_20);
                return true;
            }
            if (serialization::equal_values(consumer, materials::Declaration("side_shape"))) {
                bool read_21;
                if (!demand.side_shape_consumed(*layer, read_21, operation_failure)) {
                    return false;
                }

                operation_output = std::move(read_21);
                return true;
            }
            if (serialization::equal_values(consumer, materials::Declaration("side_or_emission"))) {
                bool condition_read_23 = static_cast<bool>(emission);
                if (!condition_read_23) {
                    bool read_22;
                    if (!demand.side_colour(*layer, read_22, operation_failure)) {
                        return false;
                    }

                    condition_read_23 = static_cast<bool>(std::move(read_22));
                }
                operation_output = std::move(condition_read_23);
                return true;
            }
            if (serialization::equal_values(consumer, materials::Declaration("height_affine"))) {
                bool read_24;
                if (!demand.height_affine(*layer, read_24, operation_failure)) {
                    return false;
                }

                operation_output = std::move(read_24);
                return true;
            }
            operation_failure = config(qcodex::localization::message("message.material-words.unknown_word_consumer"));
            return false;
        }
        bool atlas_layer(const materials::Declaration &input,
            std::optional<std::uint32_t> &operation_output,
            MaterialError &operation_failure) {
            bool read_1;
            if (!has(input, "consumer", read_1, operation_failure)) {
                return false;
            }
            if (!read_1) {
                operation_output = std::optional<std::uint32_t>{};
                return true;
            }

            const materials::Declaration *consumer_field;
            if (diagnostics::Failure consumer_field_failure;
                !materials::declarations::field(input, "consumer", consumer_field, consumer_field_failure)) {
                operation_failure = consumer_field_failure;
                return false;
            }
            const auto &consumer = (*consumer_field);
            if (!consumer.is_object() || consumer.size() != 1 || !consumer.contains("atlas_phase")) {
                operation_failure =
                    config(qcodex::localization::message("message.material-words.unknown_half_consumer"));
                return false;
            }
            const materials::Declaration *atlas_phase_field;
            if (diagnostics::Failure atlas_phase_field_failure; !materials::declarations::field(
                    consumer, "atlas_phase", atlas_phase_field, atlas_phase_field_failure)) {
                operation_failure = atlas_phase_field_failure;
                return false;
            }
            std::uint32_t read_4;
            if (!integer((*atlas_phase_field), read_4, operation_failure)) {
                return false;
            }
            operation_output = read_4;
            return true;
        }
        bool uv_layer(
            const materials::Declaration &input, std::uint32_t &operation_output, MaterialError &operation_failure) {
            if (input.is_object()) {
                const materials::Declaration *layer_field;
                if (diagnostics::Failure layer_field_failure;
                    !materials::declarations::field(input, "layer", layer_field, layer_field_failure)) {
                    operation_failure = layer_field_failure;
                    return false;
                }
                std::uint32_t read_2;
                if (!integer((*layer_field), read_2, operation_failure)) {
                    return false;
                }
                operation_output = read_2;
                return true;
            }
            std::uint32_t read_3;
            if (!integer(input, read_3, operation_failure)) {
                return false;
            }
            operation_output = read_3;
            return true;
        }
        bool uv_lanes(const materials::Declaration &input,
            std::vector<std::uint32_t> &operation_output,
            MaterialError &operation_failure) {
            if (!input.is_object()) {
                operation_output = std::vector<std::uint32_t>{0, 1, 2, 3};
                return true;
            }
            std::vector<std::uint32_t> values;
            const materials::Declaration *lanes_field;
            if (diagnostics::Failure lanes_field_failure;
                !materials::declarations::field(input, "lanes", lanes_field, lanes_field_failure)) {
                operation_failure = lanes_field_failure;
                return false;
            }
            for (const auto &lane : lanes_field->get_array()) {
                std::uint32_t read_1;
                if (!integer(lane, read_1, operation_failure, 3)) {
                    return false;
                }
                values.push_back(read_1);
            }

            operation_output = std::move(values);
            return true;
        }
        bool scale_source(const materials::Declaration &input,
            MaterialUvScaleSource &operation_output,
            MaterialError &operation_failure) {
            std::string source = "unit_when_execution22";
            if (input.is_object()) {
                std::string read_1;
                if (diagnostics::Failure read_1_failure; !materials::declarations::optional(
                        input, "scale_source", std::string{"unit_when_execution22"}, read_1, read_1_failure)) {
                    operation_failure = read_1_failure;
                    return false;
                }
                source = std::move(read_1);
            }
            MaterialUvScaleSource read_2_input_value;
            if (!material_uv_scale_source(source, read_2_input_value, operation_failure)) {
                return false;
            }
            auto read_2 = std::move(read_2_input_value);
            operation_output = std::move(read_2);
            return true;
        }
        bool uv_value(const materials::Declaration &input,
            const MaterialPacket &packet,
            std::vector<float> &operation_output,
            MaterialError &operation_failure) {
            std::uint32_t layer;
            if (!uv_layer(input, layer, operation_failure)) {
                return false;
            }
            MaterialUvScaleSource source;
            if (!scale_source(input, source, operation_failure)) {
                return false;
            }
            std::vector<float> result;
            constexpr std::array operands = {MaterialUvOperand::scale_x,
                MaterialUvOperand::scale_y,
                MaterialUvOperand::offset_x,
                MaterialUvOperand::offset_y};

            std::vector<std::uint32_t> uv_component_lanes;
            if (!uv_lanes(input, uv_component_lanes, operation_failure)) {
                return false;
            }
            for (const auto lane : std::move(uv_component_lanes)) {
                float value = 0;
                float read_1_input_value;
                if (!material_uv_operand(
                        packet, layer, operands[lane], read_1_input_value, operation_failure, source)) {
                    return false;
                }
                auto read_1 = read_1_input_value;
                value = std::move(read_1);
                if (!std::isfinite(value)) {
                    operation_failure = invalid(
                        qcodex::localization::message("message.material-words.published_uv_component_is_nonfinite"));
                    return false;
                }
                result.push_back(value);
            }

            operation_output = std::move(result);
            return true;
        }
        bool uv_active(std::uint32_t layer,
            const MaterialDemand &demand,
            bool &operation_output,
            MaterialError &operation_failure) {

            bool condition_read_5 = static_cast<bool>(layer < demand.layer_count());
            if (condition_read_5) {
                bool read_1;
                if (!demand.uv_consumed(layer, read_1, operation_failure)) {
                    return false;
                }

                bool condition_read_4 = static_cast<bool>(std::move(read_1));
                if (condition_read_4) {
                    bool condition_read_3 = static_cast<bool>(!demand.guarded_layers());
                    if (!condition_read_3) {
                        bool read_2;
                        if (!demand.layer_active(layer, read_2, operation_failure)) {
                            return false;
                        }

                        condition_read_3 = static_cast<bool>(std::move(read_2));
                    }
                    condition_read_4 = static_cast<bool>(condition_read_3);
                }
                condition_read_5 = static_cast<bool>(condition_read_4);
            }
            operation_output = std::move(condition_read_5);
            return true;
        }
    } // namespace
    bool validate_material_word_plan(const materials::Declaration &schema,
        const materials::Declaration &contract,
        MaterialError &operation_failure) {

        for (const auto &[name, input] : table_object(contract, "words").get_object()) {
            const materials::Declaration *resource_field;
            if (diagnostics::Failure resource_field_failure;
                !materials::declarations::field(input, "resource", resource_field, resource_field_failure)) {
                operation_failure = resource_field_failure;
                return false;
            }
            std::uint32_t read_2;
            if (!integer((*resource_field), read_2, operation_failure, 255)) {
                return false;
            }
            const auto resource = static_cast<std::uint8_t>(read_2);
            std::optional<std::uint32_t> owner;
            if (!source_layer(input, owner, operation_failure)) {
                return false;
            }
            std::uint32_t count = 4;
            if (input.contains("lanes")) {
                const materials::Declaration *lanes_field;
                if (diagnostics::Failure lanes_field_failure;
                    !materials::declarations::field(input, "lanes", lanes_field, lanes_field_failure)) {
                    operation_failure = lanes_field_failure;
                    return false;
                }
                std::uint32_t read_4;
                if (!integer((*lanes_field), read_4, operation_failure, 4)) {
                    return false;
                }
                count = read_4;
            }
            if (!count) {
                operation_failure = config(qcodex::localization::message("message.material-words.empty_word_width"));
                return false;
            }
            if (!expect(schema, name, ParameterScalar::u32, count, operation_failure)) {
                return false;
            }

            bool read_11;
            if (!has(input, "layer", read_11, operation_failure)) {
                return false;
            }
            if (read_11) {
                const materials::Declaration *layer_field;
                diagnostics::Failure layer_field_failure;
                if (!materials::declarations::field(input, "layer", layer_field, layer_field_failure)) {
                    operation_failure = layer_field_failure;
                    return false;
                }
                std::uint32_t operation_checked;
                if (!integer((*layer_field), operation_checked, operation_failure)) {
                    return false;
                }

                bool condition_read_10 = static_cast<bool>(contract.contains("layer_capacity"));
                if (condition_read_10) {
                    const materials::Declaration *layer_field;
                    if (diagnostics::Failure layer_field_failure;
                        !materials::declarations::field(input, "layer", layer_field, layer_field_failure)) {
                        operation_failure = layer_field_failure;
                        return false;
                    }
                    std::uint32_t read_7;
                    if (diagnostics::Failure read_7_failure;
                        !materials::declarations::scalar((*layer_field), read_7, read_7_failure)) {
                        operation_failure = read_7_failure;
                        return false;
                    }
                    const materials::Declaration *layer_capacity_field;
                    if (diagnostics::Failure layer_capacity_field_failure; !materials::declarations::field(
                            contract, "layer_capacity", layer_capacity_field, layer_capacity_field_failure)) {
                        operation_failure = layer_capacity_field_failure;
                        return false;
                    }
                    std::uint32_t read_9;
                    if (diagnostics::Failure read_9_failure;
                        !materials::declarations::scalar((*layer_capacity_field), read_9, read_9_failure)) {
                        operation_failure = read_9_failure;
                        return false;
                    }
                    condition_read_10 = static_cast<bool>(read_7 >= read_9);
                }
                if (condition_read_10) {
                    operation_failure = config(qcodex::localization::message(
                        "message.material-words.word_source_exceeds_compiled_layer_capacity"));
                    return false;
                }
            }

            bool read_14;
            if (!has(input, "select_layer", read_14, operation_failure)) {
                return false;
            }
            if (read_14) {
                const materials::Declaration *select_layer_field;
                if (diagnostics::Failure select_layer_field_failure; !materials::declarations::field(
                        input, "select_layer", select_layer_field, select_layer_field_failure)) {
                    operation_failure = select_layer_field_failure;
                    return false;
                }
                if (!serialization::equal_values((*select_layer_field), materials::Declaration("partition_base"))) {
                    operation_failure =
                        config(qcodex::localization::message("message.material-words.unknown_layer_selection"));
                    return false;
                }

                unsigned int layer;
                if (diagnostics::Failure layer_failure;
                    !materials::declarations::optional(input, "layer", 0u, layer, layer_failure)) {
                    operation_failure = layer_failure;
                    return false;
                }
                std::uint8_t read_13;
                if (!material_selected_resource(resource, layer, layer, false, read_13, operation_failure)) {
                    return false;
                }

                (void)std::move(read_13);
            }

            bool read_18;
            if (!has(input, "consumer", read_18, operation_failure)) {
                return false;
            }
            if (read_18) {
                const materials::Declaration *consumer_field;
                if (diagnostics::Failure consumer_field_failure;
                    !materials::declarations::field(input, "consumer", consumer_field, consumer_field_failure)) {
                    operation_failure = consumer_field_failure;
                    return false;
                }
                const auto &consumer = (*consumer_field);
                if (!owner) {
                    operation_failure = config(qcodex::localization::message(
                        "message.material-words.word_consumer_has_no_native_layer_owner"));
                    return false;
                }
                if (consumer.is_object()) {
                    if (consumer.size() != 1) {
                        operation_failure = config(qcodex::localization::message(
                            "message.material-words.word_consumer_must_name_one_operation"));
                        return false;
                    }
                    const auto key = consumer.get_object().begin()->first;
                    if (key != "samples" && key != "local_uv_samples" && key != "file_uv_pass") {
                        operation_failure = config(
                            qcodex::localization::message("message.material-words.unknown_word_sample_consumer"));
                        return false;
                    }
                    bool condition_read_17 = static_cast<bool>(key == "samples");
                    if (condition_read_17) {
                        bool read_16;
                        if (!has(input, "layer", read_16, operation_failure)) {
                            return false;
                        }
                        condition_read_17 = static_cast<bool>(!read_16);
                    }
                    if (condition_read_17) {
                        operation_failure = config(qcodex::localization::message(
                            "message.material-words.sampled_word_requires_an_explicit_layer_owner"));
                        return false;
                    }

                } else if (!serialization::equal_values(consumer, materials::Declaration("emission")) &&
                    !serialization::equal_values(consumer, materials::Declaration("side_colour")) &&
                    !serialization::equal_values(consumer, materials::Declaration("side_shape")) &&
                    !serialization::equal_values(consumer, materials::Declaration("side_or_emission")) &&
                    !serialization::equal_values(consumer, materials::Declaration("height_affine")) &&
                    !serialization::equal_values(consumer, materials::Declaration("weight_height")) &&
                    !serialization::equal_values(consumer, materials::Declaration("surface_or_weight_height"))) {
                    operation_failure =
                        config(qcodex::localization::message("message.material-words.unknown_word_consumer"));
                    return false;
                }
                if ((serialization::equal_values(consumer, materials::Declaration("side_colour")) ||
                        serialization::equal_values(consumer, materials::Declaration("side_shape")) ||
                        serialization::equal_values(consumer, materials::Declaration("side_or_emission"))) &&
                    !contract.contains("side_consumers")) {
                    operation_failure = config(
                        qcodex::localization::message("message.material-words.side_word_has_no_output_consumer"));
                    return false;
                }
                if ((serialization::equal_values(consumer, materials::Declaration("weight_height")) ||
                        serialization::equal_values(consumer, materials::Declaration("surface_or_weight_height"))) &&
                    !contract.contains("weight_consumers")) {
                    operation_failure = config(qcodex::localization::message(
                        "message.material-words.weight_word_has_no_compiled_weight_entry"));
                    return false;
                }
            }
        }
        for (const auto &[name, input] : table_object(contract, "halves").get_object()) {
            const materials::Declaration *resource_field;
            if (diagnostics::Failure resource_field_failure;
                !materials::declarations::field(input, "resource", resource_field, resource_field_failure)) {
                operation_failure = resource_field_failure;
                return false;
            }
            if (std::uint32_t validated_count; !integer((*resource_field), validated_count, operation_failure, 255)) {
                return false;
            }
            const materials::Declaration *lanes_field;
            if (diagnostics::Failure lanes_field_failure;
                !materials::declarations::field(input, "lanes", lanes_field, lanes_field_failure)) {
                operation_failure = lanes_field_failure;
                return false;
            }
            const auto &lanes = (*lanes_field);
            if (!lanes.is_array() || lanes.empty()) {
                operation_failure = config(qcodex::localization::message("message.material-words.empty_half_operand"));
                return false;
            }
            for (const auto &lane : lanes.get_array()) {
                std::uint32_t operation_checked;
                if (!integer(lane, operation_checked, operation_failure, 7)) {
                    return false;
                }
            }
            if (!expect(schema, name, ParameterScalar::f32, lanes.size(), operation_failure)) {
                return false;
            }

            std::optional<std::uint32_t> layer;
            if (!atlas_layer(input, layer, operation_failure)) {
                return false;
            }
            bool condition_read_25 = static_cast<bool>(layer);
            if (condition_read_25) {
                bool condition_read_24 = static_cast<bool>(lanes.size() != 1);
                if (!condition_read_24) {
                    bool condition_read_23 = static_cast<bool>(contract.contains("layer_capacity"));
                    if (condition_read_23) {
                        const materials::Declaration *layer_capacity_field;
                        if (diagnostics::Failure layer_capacity_field_failure; !materials::declarations::field(
                                contract, "layer_capacity", layer_capacity_field, layer_capacity_field_failure)) {
                            operation_failure = layer_capacity_field_failure;
                            return false;
                        }
                        std::uint32_t read_22;
                        if (diagnostics::Failure read_22_failure;
                            !materials::declarations::scalar((*layer_capacity_field), read_22, read_22_failure)) {
                            operation_failure = read_22_failure;
                            return false;
                        }
                        condition_read_23 = static_cast<bool>(*layer >= read_22);
                    }
                    condition_read_24 = static_cast<bool>(condition_read_23);
                }
                condition_read_25 = static_cast<bool>(condition_read_24);
            }
            if (condition_read_25) {
                operation_failure = config(
                    qcodex::localization::message("message.material-words.atlas_phase_exceeds_its_compiled_interface"));
                return false;
            }
        }
        for (const auto &[name, input] : table_object(contract, "uv_fields").get_object()) {
            std::uint32_t layer;
            if (!uv_layer(input, layer, operation_failure)) {
                return false;
            }
            std::vector<std::uint32_t> lanes;
            if (!uv_lanes(input, lanes, operation_failure)) {
                return false;
            }
            bool condition_read_30 = static_cast<bool>(lanes.empty());
            if (!condition_read_30) {
                bool condition_read_29 = static_cast<bool>(lanes.size() > 4);
                if (!condition_read_29) {
                    bool condition_read_28 = static_cast<bool>(contract.contains("layer_capacity"));
                    if (condition_read_28) {
                        const materials::Declaration *layer_capacity_field;
                        if (diagnostics::Failure layer_capacity_field_failure; !materials::declarations::field(
                                contract, "layer_capacity", layer_capacity_field, layer_capacity_field_failure)) {
                            operation_failure = layer_capacity_field_failure;
                            return false;
                        }
                        std::uint32_t read_27;
                        if (diagnostics::Failure read_27_failure;
                            !materials::declarations::scalar((*layer_capacity_field), read_27, read_27_failure)) {
                            operation_failure = read_27_failure;
                            return false;
                        }
                        condition_read_28 = static_cast<bool>(layer >= read_27);
                    }
                    condition_read_29 = static_cast<bool>(condition_read_28);
                }
                condition_read_30 = static_cast<bool>(condition_read_29);
            }
            if (condition_read_30) {
                operation_failure = config(qcodex::localization::message(
                    "message.material-words.uv_projection_exceeds_its_compiled_interface"));
                return false;
            }

            if (!expect(schema, name, ParameterScalar::f32, lanes.size(), operation_failure)) {
                return false;
            }

            MaterialUvScaleSource read_31;
            if (!scale_source(input, read_31, operation_failure)) {
                return false;
            }
            (void)std::move(read_31);
        }
        if (contract.contains("weight_consumers")) {
            for (const auto *key : {"operation_param", "scope_param"}) {
                const materials::Declaration *weight_consumers_field;
                diagnostics::Failure weight_consumers_field_failure;
                if (!materials::declarations::field(
                        contract, "weight_consumers", weight_consumers_field, weight_consumers_field_failure)) {
                    operation_failure = weight_consumers_field_failure;
                    return false;
                }
                bool read_36;
                if (!has((*weight_consumers_field), key, read_36, operation_failure)) {
                    return false;
                }
                if (read_36) {
                    const materials::Declaration *weight_consumers_field;
                    if (diagnostics::Failure weight_consumers_field_failure; !materials::declarations::field(
                            contract, "weight_consumers", weight_consumers_field, weight_consumers_field_failure)) {
                        operation_failure = weight_consumers_field_failure;
                        return false;
                    }
                    const materials::Declaration *read_33;
                    if (diagnostics::Failure read_33_failure;
                        !materials::declarations::field((*weight_consumers_field), key, read_33, read_33_failure)) {
                        operation_failure = read_33_failure;
                        return false;
                    }
                    std::string read_34;
                    if (diagnostics::Failure read_34_failure;
                        !materials::declarations::scalar((*read_33), read_34, read_34_failure)) {
                        operation_failure = read_34_failure;
                        return false;
                    }
                    if (!expect(schema, std::move(read_34), ParameterScalar::u32, 1, operation_failure)) {
                        return false;
                    }
                }
            }
        }

        return true;
    }
    bool project_material_word_fields(const materials::Declaration &schema,
        const MaterialPacket &packet,
        const MaterialDemand &demand,
        NativeMaterialBindings &target,
        MaterialError &operation_failure) {

        bool read_1;
        if (!demand.requires_record(read_1, operation_failure)) {
            return false;
        }

        if (!std::move(read_1)) {
            return true;
        }
        const auto &contract = demand.contract();
        for (const auto &[name, declared] : table_object(contract, "words").get_object()) {
            std::optional<materials::Declaration> resolved;
            if (!selected(declared, demand, resolved, operation_failure)) {
                return false;
            }
            bool condition_read_3 = static_cast<bool>(!resolved);
            if (!condition_read_3) {
                bool read_2;
                if (!word_active(*resolved, demand, read_2, operation_failure)) {
                    return false;
                }
                condition_read_3 = static_cast<bool>(!read_2);
            }
            if (condition_read_3) {
                continue;
            }

            const auto &input = *resolved;
            const materials::Declaration *resource_field;
            if (diagnostics::Failure resource_field_failure;
                !materials::declarations::field(input, "resource", resource_field, resource_field_failure)) {
                operation_failure = resource_field_failure;
                return false;
            }
            std::uint8_t resource;
            if (diagnostics::Failure resource_failure;
                !materials::declarations::scalar((*resource_field), resource, resource_failure)) {
                operation_failure = resource_failure;
                return false;
            }
            std::size_t count;
            if (diagnostics::Failure count_failure;
                !materials::declarations::optional(input, "lanes", std::size_t{4}, count, count_failure)) {
                operation_failure = count_failure;
                return false;
            }
            if (!expect(schema, name, ParameterScalar::u32, count, operation_failure)) {
                return false;
            }

            fastfile::ByteSpan bytes;
            bool read_8;
            if (!has(input, "layer", read_8, operation_failure)) {
                return false;
            }
            if (read_8) {
                const materials::Declaration *layer_field;
                if (diagnostics::Failure layer_field_failure;
                    !materials::declarations::field(input, "layer", layer_field, layer_field_failure)) {
                    operation_failure = layer_field_failure;
                    return false;
                }
                std::uint32_t read_6;
                if (diagnostics::Failure read_6_failure;
                    !materials::declarations::scalar((*layer_field), read_6, read_6_failure)) {
                    operation_failure = read_6_failure;
                    return false;
                }
                fastfile::ByteSpan read_7_input_value;
                if (!packet.scoped_constant(resource, read_6, read_7_input_value, operation_failure)) {
                    return false;
                }
                auto read_7 = std::move(read_7_input_value);
                bytes = std::move(read_7);
            } else {
                fastfile::ByteSpan read_9_input_value;
                if (!packet.file_constant(resource, read_9_input_value, operation_failure)) {
                    return false;
                }
                auto read_9 = std::move(read_9_input_value);
                bytes = std::move(read_9);
            }

            std::vector<std::uint32_t> values;
            for (std::size_t n = 0; n < count; ++n) {
                std::uint32_t read_10;
                if (diagnostics::Failure read_10_failure; !fastfile::u32(bytes, n * 4, read_10, read_10_failure)) {
                    operation_failure = read_10_failure;
                    return false;
                }
                values.push_back(read_10);
            }
            target.params[name] = std::move(values);
        }
        if (contract.contains("weight_consumers")) {
            const materials::Declaration *weight_consumers_field;
            if (diagnostics::Failure weight_consumers_field_failure; !materials::declarations::field(
                    contract, "weight_consumers", weight_consumers_field, weight_consumers_field_failure)) {
                operation_failure = weight_consumers_field_failure;
                return false;
            }
            const auto &weights = (*weight_consumers_field);
            bool read_15;
            if (!has(weights, "operation_param", read_15, operation_failure)) {
                return false;
            }
            if (read_15) {
                const materials::Declaration *operation_param_field;
                if (diagnostics::Failure operation_param_field_failure; !materials::declarations::field(
                        weights, "operation_param", operation_param_field, operation_param_field_failure)) {
                    operation_failure = operation_param_field_failure;
                    return false;
                }
                std::string read_13;
                if (diagnostics::Failure read_13_failure;
                    !materials::declarations::scalar((*operation_param_field), read_13, read_13_failure)) {
                    operation_failure = read_13_failure;
                    return false;
                }
                std::string read_14;
                if (diagnostics::Failure read_14_failure; !materials::declarations::optional(
                        weights, "operation", std::string{"multiply"}, read_14, read_14_failure)) {
                    operation_failure = read_14_failure;
                    return false;
                }
                target.params[std::move(read_13)] =
                    std::vector<std::uint32_t>{std::move(read_14) == "replace" ? 1u : 0u};
            }

            bool read_18;
            if (!has(weights, "scope_param", read_18, operation_failure)) {
                return false;
            }
            if (read_18) {
                std::string scope;
                if (diagnostics::Failure scope_failure; !materials::declarations::optional(
                        weights, "instance_scale_scope", std::string{"layers"}, scope, scope_failure)) {
                    operation_failure = scope_failure;
                    return false;
                }
                const materials::Declaration *scope_param_field;
                if (diagnostics::Failure scope_param_field_failure; !materials::declarations::field(
                        weights, "scope_param", scope_param_field, scope_param_field_failure)) {
                    operation_failure = scope_param_field_failure;
                    return false;
                }
                std::string read_17;
                if (diagnostics::Failure read_17_failure;
                    !materials::declarations::scalar((*scope_param_field), read_17, read_17_failure)) {
                    operation_failure = read_17_failure;
                    return false;
                }
                target.params[std::move(read_17)] = std::vector<std::uint32_t>{scope == "base" ? 0u
                        : scope == "later_layers"                                              ? 1u
                                                                                               : 2u};
            }
        }

        return true;
    }
    bool project_material_half_fields(const MaterialPacket &packet,
        const MaterialDemand &demand,
        NativeMaterialBindings &target,
        MaterialError &operation_failure) {

        bool read_1;
        if (!demand.requires_record(read_1, operation_failure)) {
            return false;
        }

        if (!std::move(read_1)) {
            return true;
        }
        for (const auto &[name, input] : table_object(demand.contract(), "halves").get_object()) {
            const materials::Declaration *resource_field;
            if (diagnostics::Failure resource_field_failure;
                !materials::declarations::field(input, "resource", resource_field, resource_field_failure)) {
                operation_failure = resource_field_failure;
                return false;
            }
            std::uint8_t resource;
            if (diagnostics::Failure resource_failure;
                !materials::declarations::scalar((*resource_field), resource, resource_failure)) {
                operation_failure = resource_failure;
                return false;
            }
            std::optional<std::uint32_t> atlas;
            if (!atlas_layer(input, atlas, operation_failure)) {
                return false;
            }
            const auto layer = atlas ? atlas : local_layer(resource);
            bool condition_read_6 = static_cast<bool>(atlas);
            if (condition_read_6) {
                bool read_3;
                if (!demand.uv_consumed(*atlas, read_3, operation_failure)) {
                    return false;
                }

                bool condition_read_5 = static_cast<bool>(!std::move(read_3));
                if (!condition_read_5) {
                    bool read_4;
                    if (!demand.atlas_phase(*atlas, read_4, operation_failure)) {
                        return false;
                    }

                    condition_read_5 = static_cast<bool>(!std::move(read_4));
                }
                condition_read_6 = static_cast<bool>(condition_read_5);
            }
            if (condition_read_6) {
                continue;
            }

            bool condition_read_10 = static_cast<bool>(layer);
            if (condition_read_10) {
                bool condition_read_9 = static_cast<bool>(*layer >= demand.layer_count());
                if (!condition_read_9) {
                    bool condition_read_8 = static_cast<bool>(demand.guarded_layers());
                    if (condition_read_8) {
                        bool read_7;
                        if (!demand.layer_active(*layer, read_7, operation_failure)) {
                            return false;
                        }

                        condition_read_8 = static_cast<bool>(!std::move(read_7));
                    }
                    condition_read_9 = static_cast<bool>(condition_read_8);
                }
                condition_read_10 = static_cast<bool>(condition_read_9);
            }
            if (condition_read_10) {
                continue;
            }

            fastfile::ByteSpan bytes;
            if (atlas) {
                fastfile::ByteSpan read_11_input_value;
                if (!packet.scoped_constant(resource, *atlas, read_11_input_value, operation_failure)) {
                    return false;
                }
                auto read_11 = std::move(read_11_input_value);
                bytes = std::move(read_11);
            } else {
                fastfile::ByteSpan read_12_input_value;
                if (!packet.file_constant(resource, read_12_input_value, operation_failure)) {
                    return false;
                }
                auto read_12 = std::move(read_12_input_value);
                bytes = std::move(read_12);
            }
            std::vector<float> values;
            const materials::Declaration *lanes_field;
            if (diagnostics::Failure lanes_field_failure;
                !materials::declarations::field(input, "lanes", lanes_field, lanes_field_failure)) {
                operation_failure = lanes_field_failure;
                return false;
            }
            for (const auto &lane : lanes_field->get_array()) {
                std::size_t n;
                if (diagnostics::Failure n_failure; !materials::declarations::scalar(lane, n, n_failure)) {
                    operation_failure = n_failure;
                    return false;
                }
                const auto value = geometry::half(
                    static_cast<std::uint16_t>(std::uint16_t(bytes[n * 2]) | (std::uint16_t(bytes[n * 2 + 1]) << 8)));
                if (!std::isfinite(value)) {
                    operation_failure = invalid(
                        qcodex::localization::message("message.material-words.native_half_operand_is_nonfinite"));
                    return false;
                }
                values.push_back(value);
            }

            target.params[name] = std::move(values);
        }

        return true;
    }
    bool project_material_uv_fields(const materials::Declaration &schema,
        const MaterialPacket &packet,
        const MaterialDemand &demand,
        NativeMaterialBindings &target,
        MaterialError &operation_failure) {

        bool read_1;
        if (!demand.requires_record(read_1, operation_failure)) {
            return false;
        }

        if (!std::move(read_1)) {
            return true;
        }
        const auto &contract = demand.contract();
        for (const auto &[name, input] : table_object(contract, "uv_fields").get_object()) {
            std::uint32_t read_3;
            if (!uv_layer(input, read_3, operation_failure)) {
                return false;
            }
            bool read_4;
            if (!uv_active(read_3, demand, read_4, operation_failure)) {
                return false;
            }
            if (read_4) {
                std::vector<float> read_2;
                if (!uv_value(input, packet, read_2, operation_failure)) {
                    return false;
                }
                target.params[name] = std::move(read_2);
            }
        }
        constexpr std::string_view model_uv_field = "model_layer_uv";
        if (packet.uses_half_layer_uv_scale() &&
            std::ranges::any_of(materials::declarations::items(schema, "param"), [](const auto &parameter) {
                return parameter.contains("name") && parameter.at("name").is_string() &&
                    parameter.at("name").get_string() == model_uv_field;
            })) {
            // 着色器最多采样四层本地 UV。每层三行依次为比例和角度、偏移和中心伸缩、速率和来源有效位。
            constexpr std::uint32_t max_layers = 4;
            constexpr std::size_t values_per_layer = 12;
            std::vector<float> values(max_layers * values_per_layer);
            for (std::uint32_t layer = 0; layer < (std::min)(max_layers, demand.layer_count()); ++layer) {
                bool used;
                if (!uv_active(layer, demand, used, operation_failure)) {
                    return false;
                }
                if (!used) {
                    continue;
                }
                MaterialLocalUv uv;
                if (!material_local_uv(packet, demand, layer, uv, operation_failure)) {
                    return false;
                }
                const std::array row{uv.scale[0], uv.scale[1], uv.angle, uv.alternate ? 1.0f : 0.0f,
                    uv.offset[0], uv.offset[1], uv.stretch[0], uv.stretch[1], uv.rates[1], uv.rates[2], uv.rates[0],
                    1.0f};
                std::ranges::copy(row, values.begin() + layer * values_per_layer);
            }
            target.params[std::string(model_uv_field)] = std::move(values);
        }

        bool read_8;
        if (!has(contract, "coverage_param", read_8, operation_failure)) {
            return false;
        }
        if (read_8) {
            const materials::Declaration *coverage_param_field;
            if (diagnostics::Failure coverage_param_field_failure; !materials::declarations::field(
                    contract, "coverage_param", coverage_param_field, coverage_param_field_failure)) {
                operation_failure = coverage_param_field_failure;
                return false;
            }
            std::string read_6;
            if (diagnostics::Failure read_6_failure;
                !materials::declarations::scalar((*coverage_param_field), read_6, read_6_failure)) {
                operation_failure = read_6_failure;
                return false;
            }
            std::optional<std::uint32_t> read_7_input_value;
            if (!demand.coverage_kind(read_7_input_value, operation_failure)) {
                return false;
            }
            auto read_7 = std::move(read_7_input_value);
            target.params[std::move(read_6)] = std::vector<std::uint32_t>{std::move(read_7).value_or(0)};
        }

        return true;
    }
} // namespace qcodex::asset_readers::ff25::native
