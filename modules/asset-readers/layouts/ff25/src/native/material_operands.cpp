#include <qcodex/materials/declaration_values.hpp>
#include <qcodex/localization/message.hpp>
// Only consumed branches acquire arithmetic input values.
#include "material_operands.hpp"
#include <algorithm>
#include <cmath>

namespace qcodex::asset_readers::ff25::native {
    namespace {
        using Encoding = MaterialFloatEncoding;
        diagnostics::Failure config(localization::Text detail) {
            return diagnostics::Failure{"material_config_invalid", "native_operand: " + detail};
        }
        MaterialInputError invalid(std::string operation, localization::Text detail) {
            return MaterialInputError(MaterialFailure::invalid_operand, std::move(operation), std::move(detail));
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
        bool read(const MaterialPacket &packet,
            std::uint32_t layer,
            std::uint32_t relative,
            const char *operation,
            fastfile::ByteSpan &operation_output,
            MaterialError &operation_failure) {

            const auto resource = 85ull + 11ull * layer + relative;
            if (resource > 255) {
                operation_failure = invalid(operation,
                    qcodex::localization::message("message.material-operands.layer_resource_exceeds_native_namespace"));
                return false;
            }
            fastfile::ByteSpan read_1_input_value;
            if (!packet.scoped_constant(
                    static_cast<std::uint8_t>(resource), layer, read_1_input_value, operation_failure)) {
                return false;
            }
            auto read_1 = std::move(read_1_input_value);
            operation_output = std::move(read_1);
            return true;
        }
        bool value(fastfile::ByteSpan bytes,
            std::size_t lane,
            float &operation_output,
            MaterialError &operation_failure,
            Encoding type = Encoding::packed3) {

            float read_1;
            if (!material_float_value(bytes, lane, type, read_1, operation_failure)) {
                return false;
            }
            operation_output = read_1;
            return true;
        }
        bool power(const MaterialPacket &packet, std::uint32_t layer, MaterialError &operation_failure) {

            fastfile::ByteSpan read_1;
            if (!read(packet, layer, 0, "power_operands", read_1, operation_failure)) {
                return false;
            }
            std::uint32_t flags;
            if (diagnostics::Failure flags_failure; !fastfile::u32(std::move(read_1), 0, flags, flags_failure)) {
                operation_failure = flags_failure;
                return false;
            }
            fastfile::ByteSpan words;
            if (!read(packet, layer, 2, "power_operands", words, operation_failure)) {
                return false;
            }
            float exponent;
            if (!value(words, 7, exponent, operation_failure)) {
                return false;
            }
            float thickness;
            if (!value(words, 6, thickness, operation_failure)) {
                return false;
            }
            if (!std::isfinite(exponent) || exponent <= 0 || !std::isfinite(thickness) || thickness < 0) {
                operation_failure = invalid("power_operands",
                    qcodex::localization::message(
                        "message.material-operands.native_power_transport_requires_positive_exponent_and_finite_nonnegative_thickness"));
                return false;
            }
            if (flags & (1u << 9)) {
                for (const auto lane : {3u, 4u, 5u}) {
                    float read_2;
                    if (!value(words, lane, read_2, operation_failure)) {
                        return false;
                    }
                    if (!std::isfinite(read_2)) {
                        operation_failure = invalid("power_operands",
                            qcodex::localization::message(
                                "message.material-operands.native_emission_colour_has_nonfinite_packed_operands"));
                        return false;
                    }
                }
            }

            return true;
        }
        bool ready_power(const MaterialPacket &packet,
            const MaterialDemand &demand,
            std::uint32_t layer,
            MaterialError &operation_failure) {

            fastfile::ByteSpan read_1;
            if (!read(packet, layer, 0, "ready_power_operands", read_1, operation_failure)) {
                return false;
            }
            std::uint32_t flags;
            if (diagnostics::Failure flags_failure; !fastfile::u32(std::move(read_1), 0, flags, flags_failure)) {
                operation_failure = flags_failure;
                return false;
            }
            bool ready, thickness;
            if (demand.contract().contains("transport")) {
                const std::vector<MaterialDemand::Transport> *read_2_input_value;
                if (!demand.transport_plan(read_2_input_value, operation_failure)) {
                    return false;
                }
                auto read_2 = std::move(read_2_input_value);
                const auto &input = (*std::move(read_2))[layer];
                ready = input.ready;
                thickness = input.thickness;
            } else {
                bool read_3;
                if (!demand.layer_active(layer, read_3, operation_failure)) {
                    return false;
                }

                ready = std::move(read_3) && bool(flags & (1u << 13));
                thickness = ready && bool(flags & (1u << 14));
            }
            if (!ready && !thickness) {
                return true;
            }
            fastfile::ByteSpan bytes;
            if (!read(packet, layer, 2, "ready_power_operands", bytes, operation_failure)) {
                return false;
            }
            bool condition_read_5 = static_cast<bool>(thickness);
            if (condition_read_5) {
                float read_4;
                if (!value(bytes, 6, read_4, operation_failure)) {
                    return false;
                }
                condition_read_5 = static_cast<bool>(!std::isfinite(read_4));
            }
            if (condition_read_5) {
                operation_failure = invalid("ready_power_operands",
                    qcodex::localization::message(
                        "message.material-operands.native_transport_requires_finite_sampled_thickness"));
                return false;
            }

            if (ready) {
                float exponent;
                if (!value(bytes, 7, exponent, operation_failure)) {
                    return false;
                }
                if (!std::isfinite(exponent) || exponent <= 0) {
                    operation_failure = invalid("ready_power_operands",
                        qcodex::localization::message(
                            "message.material-operands.native_ready_transport_requires_a_finite_positive_exponent"));
                    return false;
                }
            }

            return true;
        }
        bool positive_diffusion(const MaterialPacket &packet,
            const MaterialDemand &demand,
            std::uint32_t layer,
            MaterialError &operation_failure) {

            std::array<std::uint32_t, 4> controls_input_value;
            if (!demand.control_words(layer, controls_input_value, operation_failure)) {
                return false;
            }
            auto controls = std::move(controls_input_value);
            bool read_1;
            if (!demand.layer_active(layer, read_1, operation_failure)) {
                return false;
            }

            if (!std::move(read_1)) {
                return true;
            }
            fastfile::ByteSpan read_2;
            if (!read(packet, layer, 1, "positive_diffusion_operands", read_2, operation_failure)) {
                return false;
            }
            std::uint32_t gain;
            if (diagnostics::Failure gain_failure; !fastfile::u32(std::move(read_2), 8, gain, gain_failure)) {
                operation_failure = gain_failure;
                return false;
            }
            fastfile::ByteSpan read_3;
            if (!read(packet, layer, 2, "positive_diffusion_operands", read_3, operation_failure)) {
                return false;
            }
            float thickness;
            if (!value(std::move(read_3), 6, thickness, operation_failure)) {
                return false;
            }
            if (!(controls[0] & (1u << 16)) || !((gain >> 16) & 255) || !std::isfinite(thickness)) {
                operation_failure = invalid("positive_diffusion_operands",
                    qcodex::localization::message(
                        "message.material-operands.native_diffusion_requires_positive_mfp_gain_and_finite_thickness"));
                return false;
            }

            return true;
        }
        bool smoothness(const MaterialPacket &packet, const MaterialDemand &demand, MaterialError &operation_failure) {

            std::vector<std::pair<bool, std::uint32_t>> controls;
            std::optional<std::uint32_t> last;
            for (std::uint32_t layer = 0; layer < demand.layer_count(); ++layer) {
                std::array<std::uint32_t, 4> read_1_input_value;
                if (!demand.control_words(layer, read_1_input_value, operation_failure)) {
                    return false;
                }
                auto read_1 = std::move(read_1_input_value);
                const auto f = std::move(read_1)[0];
                bool read_2;
                if (!demand.layer_active(layer, read_2, operation_failure)) {
                    return false;
                }

                const bool active = std::move(read_2);
                if (layer && active && ((f >> 2) & 3) == 1 &&
                    (f & ((1u << 8) | (1u << 27))) == ((1u << 8) | (1u << 27))) {
                    last = layer;
                }
                controls.emplace_back(active, f);
            }
            if (!last) {
                return true;
            }
            for (std::uint32_t layer = 0; layer <= *last; ++layer) {
                const auto [active, flags] = controls[layer];
                if (!active || !(flags & (1u << 8)) || (layer && (!(flags & (1u << 27)) || ((flags >> 2) & 3) == 3))) {
                    continue;
                }
                const auto resource = 86ull + 11ull * layer;
                if (resource > 255) {
                    operation_failure = invalid("rational_smoothness_operands",
                        qcodex::localization::message("message.material-operands.smoothness_resource_overflow"));
                    return false;
                }
                fastfile::ByteSpan bytes_input_value;
                if (!packet.file_constant(static_cast<std::uint8_t>(resource), bytes_input_value, operation_failure)) {
                    return false;
                }
                auto bytes = std::move(bytes_input_value);
                if (std::uint32_t(bytes[4]) + bytes[5] > 255) {
                    operation_failure = invalid("rational_smoothness_operands",
                        qcodex::localization::message(
                            "message.material-operands.rational_smoothness_fold_requires_unit_affine_sample_operands"));
                    return false;
                }
            }

            return true;
        }
        bool local(const MaterialPacket &packet,
            const MaterialDemand &demand,
            std::uint32_t layer,
            std::string_view operand,
            MaterialError &operation_failure) {

            const bool is_height = operand == "height_weight" || operand == "unit_height_weight";
            if (demand.contract().contains("weight_consumers") && is_height) {
                std::optional<MaterialDemand::Weight> read_1_input_value;
                if (!demand.weight_controls(layer, read_1_input_value, operation_failure)) {
                    return false;
                }
                auto read_1 = std::move(read_1_input_value);
                if (!std::move(read_1)) {
                    return true;
                }

            } else {
                bool read_2;
                if (!demand.layer_active(layer, read_2, operation_failure)) {
                    return false;
                }

                if (!std::move(read_2)) {
                    return true;
                }
            }
            fastfile::ByteSpan read_3;
            if (!read(packet, layer, 0, "local_operands", read_3, operation_failure)) {
                return false;
            }
            std::uint32_t flags;
            if (diagnostics::Failure flags_failure; !fastfile::u32(std::move(read_3), 0, flags, flags_failure)) {
                operation_failure = flags_failure;
                return false;
            }
            const auto finite = [&](std::uint32_t relative,
                                    Encoding encoding,
                                    std::initializer_list<std::size_t> lanes,
                                    MaterialError &operation_failure) -> bool {
                fastfile::ByteSpan bytes;
                if (!read(packet, layer, relative, "local_operands", bytes, operation_failure)) {
                    return false;
                }
                for (const auto lane : lanes) {
                    float read_1;
                    if (!value(bytes, lane, read_1, operation_failure, encoding)) {
                        return false;
                    }
                    if (!std::isfinite(read_1)) {
                        operation_failure = invalid("local_operands",
                            qcodex::localization::message(
                                "message.material-operands.native_local_operation_has_nonfinite_consumed_operands"));
                        return false;
                    }
                }
                return true;
            };
            if (operand == "surface" || operand == "colour_emission") {
                bool condition_read_5 = static_cast<bool>((flags & (1u << 29)));
                if (condition_read_5) {
                    bool read_4;
                    if (!demand.texture_active(layer, "color", read_4, operation_failure)) {
                        return false;
                    }

                    condition_read_5 = static_cast<bool>(std::move(read_4));
                }
                if (condition_read_5) {
                    if (!finite(3, Encoding::half, {4, 5, 6}, operation_failure)) {
                        return false;
                    }
                }

                bool condition_read_10 = static_cast<bool>(operand == "surface");
                if (condition_read_10) {
                    bool condition_read_9 = static_cast<bool>((flags & (1u << 30)));
                    if (condition_read_9) {
                        bool read_6;
                        if (!demand.texture_active(layer, "normal", read_6, operation_failure)) {
                            return false;
                        }

                        bool condition_read_8 = static_cast<bool>(std::move(read_6));
                        if (condition_read_8) {
                            bool read_7;
                            if (!demand.smoothness_consumed(layer, read_7, operation_failure)) {
                                return false;
                            }

                            condition_read_8 = static_cast<bool>(std::move(read_7));
                        }
                        condition_read_9 = static_cast<bool>(condition_read_8);
                    }
                    condition_read_10 = static_cast<bool>(condition_read_9);
                }
                if (condition_read_10) {
                    if (!finite(4, Encoding::half, {0, 1, 2}, operation_failure)) {
                        return false;
                    }
                }

                bool read_11;
                if (!demand.emission(layer, read_11, operation_failure)) {
                    return false;
                }

                if (std::move(read_11)) {
                    if (!finite(2, Encoding::packed3, {3, 4, 5}, operation_failure)) {
                        return false;
                    }
                }

            } else if (is_height) {
                bool read_12;
                if (!demand.texture_active(layer, "height", read_12, operation_failure)) {
                    return false;
                }

                bool condition_read_16 = static_cast<bool>(std::move(read_12));
                if (condition_read_16) {
                    std::string read_13;
                    if (diagnostics::Failure read_13_failure; !materials::declarations::optional(
                            demand.contract(), "uv_transform", std::string{}, read_13, read_13_failure)) {
                        operation_failure = read_13_failure;
                        return false;
                    }
                    bool condition_read_15 = static_cast<bool>(std::move(read_13) != "split_height_pass");
                    if (!condition_read_15) {
                        std::array<std::uint32_t, 4> read_14_input_value;
                        if (!demand.control_words(layer, read_14_input_value, operation_failure)) {
                            return false;
                        }
                        auto read_14 = std::move(read_14_input_value);
                        condition_read_15 = static_cast<bool>(!(std::move(read_14)[1] & (1u << 16)));
                    }
                    condition_read_16 = static_cast<bool>(condition_read_15);
                }
                const bool fit = condition_read_16;
                if (fit) {
                    if (!finite(1, Encoding::packed3, {9, 10}, operation_failure)) {
                        return false;
                    }

                    if (operand == "unit_height_weight") {
                        fastfile::ByteSpan read_17;
                        if (!read(packet, layer, 1, "local_operands", read_17, operation_failure)) {
                            return false;
                        }
                        float exponent;
                        if (!value(std::move(read_17), 10, exponent, operation_failure)) {
                            return false;
                        }
                        for (const auto bits : {0.0f, 1065353216.0f}) {
                            const float shifted = bits - 1065292416.0f;
                            const float product = shifted * exponent;
                            const float fitted = product + 1065292416.0f;
                            if (!std::isfinite(fitted) || fitted < -2147483648.0f || fitted >= 2147483648.0f) {
                                operation_failure = invalid("local_operands",
                                    qcodex::localization::message(
                                        "message.material-operands.height_signed_power_fit_exceeds_finite_i32_conversion"));
                                return false;
                            }
                        }
                    }
                }
            } else if (operand == "sampled_thickness") {
                if (flags & (1u << 14)) {
                    if (!finite(2, Encoding::packed3, {6}, operation_failure)) {
                        return false;
                    }
                }
            } else if (operand == "transmission_log") {
                if (flags & (1u << 13)) {
                    fastfile::ByteSpan bytes;
                    if (!read(packet, layer, 2, "local_operands", bytes, operation_failure)) {
                        return false;
                    }
                    if (!bytes[0] || !bytes[1] || !bytes[2]) {
                        operation_failure = invalid("local_operands",
                            qcodex::localization::message(
                                "message.material-operands.logarithmic_transmission_needs_positive_gains_and_finite_nonnegative_coefficients"));
                        return false;
                    }
                    for (const auto lane : {6u, 7u, 8u}) {
                        float x;
                        if (!value(bytes, lane, x, operation_failure)) {
                            return false;
                        }
                        if (!std::isfinite(x) || x < 0) {
                            operation_failure = invalid("local_operands",
                                qcodex::localization::message(
                                    "message.material-operands.logarithmic_transmission_needs_positive_gains_and_finite_nonnegative_coefficients"));
                            return false;
                        }
                    }
                }
            } else if (operand == "transmission_nonnegative_log") {
                if (flags & (1u << 13)) {
                    fastfile::ByteSpan bytes;
                    if (!read(packet, layer, 2, "local_operands", bytes, operation_failure)) {
                        return false;
                    }
                    float thickness;
                    if (!value(bytes, 6, thickness, operation_failure)) {
                        return false;
                    }
                    float exponent;
                    if (!value(bytes, 7, exponent, operation_failure)) {
                        return false;
                    }
                    if (!std::isfinite(thickness) || thickness < 0 || !std::isfinite(exponent) || exponent <= 0) {
                        operation_failure = invalid("local_operands",
                            qcodex::localization::message(
                                "message.material-operands.native_power_transport_requires_positive_exponent_and_finite_nonnegative_thickness"));
                        return false;
                    }
                }
            } else if (operand == "side_colour") {
                bool read_18;
                if (!demand.side_colour(layer, read_18, operation_failure)) {
                    return false;
                }

                if (std::move(read_18)) {
                    fastfile::ByteSpan bytes;
                    if (!read(packet, layer, 8, "local_operands", bytes, operation_failure)) {
                        return false;
                    }
                    for (const auto lane : {3u, 4u, 5u}) {
                        float x;
                        if (!value(bytes, lane, x, operation_failure)) {
                            return false;
                        }
                        if (!std::isfinite(x) || x < 0) {
                            operation_failure = invalid("local_operands",
                                qcodex::localization::message(
                                    "message.material-operands.side_colour_requires_finite_nonnegative_packed_operands"));
                            return false;
                        }
                    }
                }

            } else if (operand == "side_shape") {
                bool read_19;
                if (!demand.side_shape_consumed(layer, read_19, operation_failure)) {
                    return false;
                }

                if (std::move(read_19)) {
                    std::optional<float> shape_input_value;
                    if (!demand.side_shape(layer, shape_input_value, operation_failure)) {
                        return false;
                    }
                    auto shape = std::move(shape_input_value);
                    if (shape && (!std::isfinite(*shape) || *shape < 0 || *shape > 1)) {
                        operation_failure = invalid("local_operands",
                            qcodex::localization::message(
                                "message.material-operands.side_shape_requires_a_finite_unit_operand"));
                        return false;
                    }
                }

            } else if (operand == "retro_response") {
                if ((flags & (1u << 18)) && (!layer || ((flags >> 2) & 3) != 3)) {
                    if (!finite(1, Encoding::packed3, {11}, operation_failure)) {
                        return false;
                    }
                }
            } else {
                operation_failure =
                    config(qcodex::localization::message("message.material-operands.unknown_local_operand"));
                return false;
            }

            return true;
        }
    } // namespace
    bool validate_material_lobe_operands(
        const MaterialPacket &packet, const MaterialDemand &demand, MaterialError &operation_failure) {

        const auto &contract = demand.contract();
        std::string read_1;
        if (diagnostics::Failure read_1_failure;
            !materials::declarations::optional(contract, "smoothness_input", std::string{}, read_1, read_1_failure)) {
            operation_failure = read_1_failure;
            return false;
        }
        if (std::move(read_1) == "rational_unit") {
            if (!smoothness(packet, demand, operation_failure)) {
                return false;
            }
        }
        if (contract.contains("power_input")) {
            for (std::uint32_t layer = 0; layer < demand.layer_count(); ++layer) {
                bool condition_read_3 = static_cast<bool>(demand.guarded_layers());
                if (condition_read_3) {
                    bool read_2;
                    if (!demand.layer_active(layer, read_2, operation_failure)) {
                        return false;
                    }

                    condition_read_3 = static_cast<bool>(!std::move(read_2));
                }
                if (condition_read_3) {
                    continue;
                }

                std::string read_6;
                if (diagnostics::Failure read_6_failure; !materials::declarations::optional(
                        contract, "power_scope", std::string{"layers"}, read_6, read_6_failure)) {
                    operation_failure = read_6_failure;
                    return false;
                }
                bool read_7;
                if (!scope(std::move(read_6), layer, read_7, operation_failure)) {
                    return false;
                }
                if (read_7) {
                    const materials::Declaration *power_input_field;
                    diagnostics::Failure power_input_field_failure;
                    if (!materials::declarations::field(
                            contract, "power_input", power_input_field, power_input_field_failure)) {
                        operation_failure = power_input_field_failure;
                        return false;
                    }
                    if (serialization::equal_values(
                            (*power_input_field), materials::Declaration("positive_exponent"))) {
                        if (!power(packet, layer, operation_failure)) {
                            return false;
                        }

                    } else {
                        const materials::Declaration *power_input_field;
                        if (diagnostics::Failure power_input_field_failure; !materials::declarations::field(
                                contract, "power_input", power_input_field, power_input_field_failure)) {
                            operation_failure = power_input_field_failure;
                            return false;
                        }
                        if (serialization::equal_values(
                                (*power_input_field), materials::Declaration("ready_positive_exponent"))) {
                            if (!ready_power(packet, demand, layer, operation_failure)) {
                                return false;
                            }

                        } else {
                            operation_failure =
                                config(qcodex::localization::message("message.material-operands.unknown_power_input"));
                            return false;
                        }
                    }
                }
            }
        }
        if (contract.contains("diffusion_input")) {
            fastfile::ByteSpan read_8_input_value;
            if (!packet.file_constant(8, read_8_input_value, operation_failure)) {
                return false;
            }
            auto read_8 = std::move(read_8_input_value);
            std::uint32_t read_9;
            if (diagnostics::Failure read_9_failure; !fastfile::u32(std::move(read_8), 4, read_9, read_9_failure)) {
                operation_failure = read_9_failure;
                return false;
            }
            const bool encoded = read_9 & (1u << 22);
            bool consumed = true;
            if (contract.contains("transport")) {
                bool read_10;
                if (!demand.transport_ready_possible(read_10, operation_failure)) {
                    return false;
                }

                consumed = std::move(read_10);
            }
            bool condition_read_12 = static_cast<bool>(consumed);
            if (condition_read_12) {
                const materials::Declaration *diffusion_input_field;
                if (diagnostics::Failure diffusion_input_field_failure; !materials::declarations::field(
                        contract, "diffusion_input", diffusion_input_field, diffusion_input_field_failure)) {
                    operation_failure = diffusion_input_field_failure;
                    return false;
                }
                condition_read_12 = static_cast<bool>(encoded !=
                    (serialization::equal_values((*diffusion_input_field), materials::Declaration("encoded"))));
            }
            if (condition_read_12) {
                operation_failure = MaterialInputError(MaterialFailure::unsupported_output_scope,
                    "native_input",
                    qcodex::localization::message(
                        "message.material-operands.native_diffusion_encoding_does_not_fit_shader_output"));
                return false;
            }

            const materials::Declaration *read_13;
            if (diagnostics::Failure read_13_failure;
                !materials::declarations::field(contract, "diffusion_input", read_13, read_13_failure)) {
                operation_failure = read_13_failure;
                return false;
            }
            if (serialization::equal_values((*read_13), materials::Declaration("positive_linear_rgb"))) {
                for (std::uint32_t layer = 0; layer < demand.layer_count(); ++layer) {
                    if (!positive_diffusion(packet, demand, layer, operation_failure)) {
                        return false;
                    }
                }
            }
        }

        return true;
    }
    bool validate_material_local_operands(
        const MaterialPacket &packet, const MaterialDemand &demand, MaterialError &operation_failure) {

        const auto &contract = demand.contract();
        if (!contract.contains("local_operands")) {
            return true;
        }
        const materials::Declaration *local_operands_field;
        if (diagnostics::Failure local_operands_field_failure; !materials::declarations::field(
                contract, "local_operands", local_operands_field, local_operands_field_failure)) {
            operation_failure = local_operands_field_failure;
            return false;
        }
        for (const auto &input : local_operands_field->get_array()) {
            for (std::uint32_t layer = 0; layer < demand.layer_count(); ++layer) {
                std::string read_3;
                if (diagnostics::Failure read_3_failure;
                    !materials::declarations::optional(input, "scope", std::string{"layers"}, read_3, read_3_failure)) {
                    operation_failure = read_3_failure;
                    return false;
                }
                bool read_4;
                if (!scope(std::move(read_3), layer, read_4, operation_failure)) {
                    return false;
                }
                if (read_4) {
                    const materials::Declaration *operand_field;
                    if (diagnostics::Failure operand_field_failure;
                        !materials::declarations::field(input, "operand", operand_field, operand_field_failure)) {
                        operation_failure = operand_field_failure;
                        return false;
                    }
                    std::string read_2;
                    if (diagnostics::Failure read_2_failure;
                        !materials::declarations::scalar((*operand_field), read_2, read_2_failure)) {
                        operation_failure = read_2_failure;
                        return false;
                    }
                    if (!local(packet, demand, layer, std::move(read_2), operation_failure)) {
                        return false;
                    }
                }
            }
        }

        return true;
    }
} // namespace qcodex::asset_readers::ff25::native
