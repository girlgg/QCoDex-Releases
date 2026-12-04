#include <qcodex/materials/declaration_values.hpp>
#include <qcodex/localization/message.hpp>
#include "material_coordinates.hpp"
#include "geometry.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace qcodex::asset_readers::ff25::native {
    namespace {
        diagnostics::Failure config(localization::Text detail) {
            return diagnostics::Failure{"material_config_invalid", "native_uv: " + detail};
        }
        MaterialInputError invalid(std::string operation, localization::Text detail) {
            return MaterialInputError(MaterialFailure::invalid_operand, std::move(operation), std::move(detail));
        }
        MaterialInputError unsupported(localization::Text detail) {
            return MaterialInputError(MaterialFailure::unsupported_output_scope, "main_uv_current", std::move(detail));
        }
        const materials::Declaration::array_t &table_rows(const materials::Declaration &j, const char *key) {
            return materials::declarations::items(j, key);
        }

        bool one_of(std::string_view value, std::initializer_list<std::string_view> choices) {
            return std::find(choices.begin(), choices.end(), value) != choices.end();
        }
        bool resource(std::uint32_t layer,
            std::uint32_t relative,
            std::string_view operation,
            std::uint8_t &operation_output,
            MaterialError &operation_failure) {

            const auto value = 85ull + 11ull * layer + relative;
            if (value > 255) {
                operation_failure = invalid(std::string(operation),
                    qcodex::localization::message("message.material-coordinates.uv_resource_exceeds_native_namespace"));
                return false;
            }
            operation_output = static_cast<std::uint8_t>(value);
            return true;
        }
        float half(std::uint32_t value) {
            return geometry::half(static_cast<std::uint16_t>(value));
        }
        std::array<float, 2> pair(std::uint32_t word) {
            return {half(word), half(word >> 16)};
        }
        std::array<float, 3> packed(std::uint32_t word) {
            return {half((word << 4) & 32752u), half((word >> 7) & 32752u), half((word >> 22) << 5)};
        }
        /** @brief 当前模型把静态 UV 角度移到每层 +144 的首字高 half，旧布局仍与缩放同字。 */
        bool layer_uv_angle(const MaterialPacket &packet,
            std::uint32_t layer,
            std::uint32_t scale_word,
            float &output,
            MaterialError &failure) {
            if (!packet.uses_model_half_uv_scale()) {
                output = packed(scale_word)[2];
                return true;
            }
            std::uint8_t angle_resource;
            fastfile::ByteSpan bytes;
            if (!resource(layer, 10u, "decode_uv_angle", angle_resource, failure) ||
                !packet.scoped_constant(angle_resource, layer, bytes, failure)) {
                return false;
            }
            std::uint32_t angle_word;
            diagnostics::Failure read_failure;
            if (!fastfile::u32(bytes, 0u, angle_word, read_failure)) {
                failure = read_failure;
                return false;
            }
            output = half(angle_word >> 16u);
            return true;
        }
        template<class T> bool finite(const T &values) {
            return std::ranges::all_of(values, [](float value) {
                return std::isfinite(value);
            });
        }
        template<class T> void append(std::vector<float> &target, const T &values) {
            target.insert(target.end(), values.begin(), values.end());
        }
        bool affine(const MaterialPacket &packet, std::uint32_t layer, MaterialError &operation_failure) {

            std::uint8_t read_1;
            if (!resource(layer, 5, "affine_pass_operands", read_1, operation_failure)) {
                return false;
            }
            fastfile::ByteSpan bytes_input_value;
            if (!packet.scoped_constant(read_1, layer, bytes_input_value, operation_failure)) {
                return false;
            }
            auto bytes = std::move(bytes_input_value);
            std::uint32_t read_2;
            if (diagnostics::Failure read_2_failure; !fastfile::u32(bytes, 0, read_2, read_2_failure)) {
                operation_failure = read_2_failure;
                return false;
            }
            bool condition_read_4 = static_cast<bool>(!finite(packed(read_2)));
            if (!condition_read_4) {
                std::uint32_t read_3;
                if (diagnostics::Failure read_3_failure; !fastfile::u32(bytes, 4, read_3, read_3_failure)) {
                    operation_failure = read_3_failure;
                    return false;
                }
                condition_read_4 = static_cast<bool>(!finite(pair(read_3)));
            }
            if (condition_read_4) {
                operation_failure = invalid("affine_pass_operands",
                    qcodex::localization::message(
                        "message.material-coordinates.native_affine_pass_contains_nonfinite_operands"));
                return false;
            }

            return true;
        }
        bool projected(const MaterialPacket &packet,
            const MaterialDemand &demand,
            std::uint32_t layer,
            bool &operation_output,
            MaterialError &operation_failure) {

            const auto read = [&](std::uint32_t relative,
                                  fastfile::ByteSpan &operation_output,
                                  MaterialError &operation_failure) -> bool {
                std::uint8_t read_1;
                if (!resource(layer, relative, "projected_uv_operands", read_1, operation_failure)) {
                    return false;
                }
                fastfile::ByteSpan read_2_input_value;
                if (!packet.scoped_constant(read_1, layer, read_2_input_value, operation_failure)) {
                    return false;
                }
                auto read_2 = std::move(read_2_input_value);
                operation_output = std::move(read_2);
                return true;
            };
            fastfile::ByteSpan flags;
            if (!read(0, flags, operation_failure)) {
                return false;
            }
            std::uint32_t execution;
            if (diagnostics::Failure execution_failure; !fastfile::u32(flags, 4, execution, execution_failure)) {
                operation_failure = execution_failure;
                return false;
            }

            bool layer_is_active;
            if (!demand.layer_active(layer, layer_is_active, operation_failure)) {
                return false;
            }

            if (!std::move(layer_is_active)) {
                operation_output = bool(false);
                return true;
            }

            std::uint32_t read_2;
            if (diagnostics::Failure read_2_failure; !fastfile::u32(flags, 8, read_2, read_2_failure)) {
                operation_failure = read_2_failure;
                return false;
            }
            const auto transform = packed(read_2);
            std::vector<float> values;
            std::uint32_t read_3;
            if (diagnostics::Failure read_3_failure; !fastfile::u32(flags, 12, read_3, read_3_failure)) {
                operation_failure = read_3_failure;
                return false;
            }
            append(values, pair(read_3));
            if (!(execution & (1u << 22))) {
                values.push_back(transform[0]);
                values.push_back(transform[1]);
            }
            values.push_back(transform[2]);
            fastfile::ByteSpan uv;
            if (!read(4, uv, operation_failure)) {
                return false;
            }
            std::uint32_t read_4;
            if (diagnostics::Failure read_4_failure; !fastfile::u32(uv, 12, read_4, read_4_failure)) {
                operation_failure = read_4_failure;
                return false;
            }
            append(values, pair(read_4));
            std::uint32_t read_5;
            if (diagnostics::Failure read_5_failure; !fastfile::u32(uv, 8, read_5, read_5_failure)) {
                operation_failure = read_5_failure;
                return false;
            }
            append(values, pair(read_5));
            std::uint32_t read_6;
            if (diagnostics::Failure read_6_failure; !fastfile::u32(uv, 4, read_6, read_6_failure)) {
                operation_failure = read_6_failure;
                return false;
            }
            values.push_back(half(read_6 >> 16));
            if (execution & (1u << 6)) {
                fastfile::ByteSpan pass;
                if (!read(5, pass, operation_failure)) {
                    return false;
                }
                std::uint32_t read_7;
                if (diagnostics::Failure read_7_failure; !fastfile::u32(pass, 0, read_7, read_7_failure)) {
                    operation_failure = read_7_failure;
                    return false;
                }
                append(values, packed(read_7));
                std::uint32_t read_8;
                if (diagnostics::Failure read_8_failure; !fastfile::u32(pass, 4, read_8, read_8_failure)) {
                    operation_failure = read_8_failure;
                    return false;
                }
                append(values, pair(read_8));
            }
            if (execution & (1u << 8)) {
                fastfile::ByteSpan read_9;
                if (!read(6, read_9, operation_failure)) {
                    return false;
                }
                std::uint32_t read_10;
                if (diagnostics::Failure read_10_failure;
                    !fastfile::u32(std::move(read_9), 0, read_10, read_10_failure)) {
                    operation_failure = read_10_failure;
                    return false;
                }
                values.push_back(half(read_10));
            }
            fastfile::ByteSpan tile;
            if (!read(1, tile, operation_failure)) {
                return false;
            }
            if (tile[2] > 1 || tile[3] > 1) {
                if (!tile[2] || !tile[3]) {
                    operation_failure = invalid("projected_uv_operands",
                        qcodex::localization::message("message.material-coordinates.native_atlas_has_a_zero_divisor"));
                    return false;
                }
                fastfile::ByteSpan read_11;
                if (!read(3, read_11, operation_failure)) {
                    return false;
                }
                std::uint32_t read_12;
                if (diagnostics::Failure read_12_failure;
                    !fastfile::u32(std::move(read_11), 12, read_12, read_12_failure)) {
                    operation_failure = read_12_failure;
                    return false;
                }
                values.push_back(half(read_12 >> 16));
                fastfile::ByteSpan read_13;
                if (!read(10, read_13, operation_failure)) {
                    return false;
                }
                std::uint32_t read_14;
                if (diagnostics::Failure read_14_failure;
                    !fastfile::u32(std::move(read_13), 0, read_14, read_14_failure)) {
                    operation_failure = read_14_failure;
                    return false;
                }
                values.push_back(half(read_14));
            }
            if (!finite(values)) {
                operation_failure = invalid("projected_uv_operands",
                    qcodex::localization::message(
                        "message.material-coordinates.native_projected_uv_has_nonfinite_consumed_operands"));
                return false;
            }
            std::uint32_t read_15;
            if (diagnostics::Failure read_15_failure; !fastfile::u32(flags, 0, read_15, read_15_failure)) {
                operation_failure = read_15_failure;
                return false;
            }
            operation_output = bool(read_15 & (1u << 21));
            return true;
        }
    } // namespace
    std::array<float, 2> material_layer_uv_scale(const MaterialPacket &packet, std::uint32_t word) {
        if (packet.uses_model_half_uv_scale()) {
            return pair(word);
        }
        const auto transform = packed(word);
        return {transform[0], transform[1]};
    }
    bool material_unit_layer_uv_scale(const MaterialPacket &packet, std::uint32_t word) {
        return material_layer_uv_scale(packet, word) == std::array{1.0f, 1.0f} &&
            (packet.uses_model_half_uv_scale() || packed(word)[2] == 0.0f);
    }
    bool material_local_uv(const MaterialPacket &packet,
        const MaterialDemand &demand,
        std::uint32_t layer,
        MaterialLocalUv &operation_output,
        MaterialError &operation_failure) {

        std::uint8_t read_1;
        if (!resource(layer, 0, "decode_uv", read_1, operation_failure)) {
            return false;
        }
        fastfile::ByteSpan flags_input_value;
        if (!packet.scoped_constant(read_1, layer, flags_input_value, operation_failure)) {
            return false;
        }
        auto flags = std::move(flags_input_value);
        std::uint8_t read_2;
        if (!resource(layer, 1, "decode_uv", read_2, operation_failure)) {
            return false;
        }
        fastfile::ByteSpan tile_input_value;
        if (!packet.scoped_constant(read_2, layer, tile_input_value, operation_failure)) {
            return false;
        }
        auto tile = std::move(tile_input_value);
        std::uint8_t read_3;
        if (!resource(layer, 4, "decode_uv", read_3, operation_failure)) {
            return false;
        }
        fastfile::ByteSpan uv_input_value;
        if (!packet.scoped_constant(read_3, layer, uv_input_value, operation_failure)) {
            return false;
        }
        auto uv = std::move(uv_input_value);
        std::uint32_t f;
        if (diagnostics::Failure f_failure; !fastfile::u32(flags, 0, f, f_failure)) {
            operation_failure = f_failure;
            return false;
        }
        std::uint32_t e;
        if (diagnostics::Failure e_failure; !fastfile::u32(flags, 4, e, e_failure)) {
            operation_failure = e_failure;
            return false;
        }
        std::uint32_t read_4;
        if (diagnostics::Failure read_4_failure; !fastfile::u32(flags, 8, read_4, read_4_failure)) {
            operation_failure = read_4_failure;
            return false;
        }
        float angle;
        if (!layer_uv_angle(packet, layer, read_4, angle, operation_failure)) {
            return false;
        }
        const auto scale = material_layer_uv_scale(packet, read_4);
        // 现装 4AFAA 的 %1226/%1227 以执行字 bit20 控制单位缩放。
        const auto unit_scale = 1u << (packet.uses_model_half_uv_scale() ? 20u : 22u);
        bool read_5;
        if (!demand.layer_active(layer, read_5, operation_failure)) {
            return false;
        }

        std::uint32_t read_6;
        if (diagnostics::Failure read_6_failure; !fastfile::u32(flags, 12, read_6, read_6_failure)) {
            operation_failure = read_6_failure;
            return false;
        }
        std::uint32_t read_7;
        if (diagnostics::Failure read_7_failure; !fastfile::u32(uv, 12, read_7, read_7_failure)) {
            operation_failure = read_7_failure;
            return false;
        }
        std::uint32_t read_8;
        if (diagnostics::Failure read_8_failure; !fastfile::u32(uv, 4, read_8, read_8_failure)) {
            operation_failure = read_8_failure;
            return false;
        }
        std::uint32_t read_9;
        if (diagnostics::Failure read_9_failure; !fastfile::u32(uv, 8, read_9, read_9_failure)) {
            operation_failure = read_9_failure;
            return false;
        }
        std::uint32_t read_10;
        if (diagnostics::Failure read_10_failure; !fastfile::u32(uv, 8, read_10, read_10_failure)) {
            operation_failure = read_10_failure;
            return false;
        }
        MaterialLocalUv result{std::move(read_5),
            bool(f & (1u << 21)),
            bool(e & (1u << 8)),
            bool(e & (1u << 30)),
            bool(e & (1u << 6)),
            bool(e & unit_scale),
            tile[2] > 1 || tile[3] > 1,
            {tile[2], tile[3]},
            e & unit_scale ? std::array<float, 2>{1, 1} : scale,
            pair(read_6),
            pair(read_7),
            angle,
            {half(read_8 >> 16), half(read_9), half(read_10 >> 16)}};
        // Preview-time-zero paths do not consume the spin/scroll rates.
        if (!finite(result.scale) || !std::isfinite(result.angle) || !finite(result.offset) ||
            !finite(result.stretch)) {
            operation_failure = invalid("decode_uv",
                qcodex::localization::message("message.material-coordinates.layer_uv_has_nonfinite_native_operands"));
            return false;
        }
        operation_output = std::move(result);
        return true;
    }
    namespace {
        bool secondary_unavailable(
            const materials::Declaration &contract, bool &operation_output, MaterialError &operation_failure) {

            std::string source;
            if (diagnostics::Failure source_failure;
                !materials::declarations::optional(contract, "uv_source", std::string{}, source, source_failure)) {
                operation_failure = source_failure;
                return false;
            }
            std::string geometry;
            if (diagnostics::Failure geometry_failure;
                !materials::declarations::optional(contract, "geometry", std::string{}, geometry, geometry_failure)) {
                operation_failure = geometry_failure;
                return false;
            }
            bool condition_read_3 =
                static_cast<bool>(!one_of(source, {"world_ordinal", "model_ordinal", "fixed_primary"}));
            if (condition_read_3) {
                bool read_1;
                if (diagnostics::Failure read_1_failure; !materials::declarations::optional(
                        contract, "secondary_coordinates", false, read_1, read_1_failure)) {
                    operation_failure = read_1_failure;
                    return false;
                }
                bool condition_read_2 = static_cast<bool>(!std::move(read_1));
                if (condition_read_2) {
                    condition_read_2 = static_cast<bool>(!one_of(geometry,
                        {"inspected_layered",
                            "packed_layered",
                            "inspected_multiple",
                            "packed_multiple",
                            "ordinary_layered",
                            "primary_or_ordinary_layered"}));
                }
                condition_read_3 = static_cast<bool>(condition_read_2);
            }
            operation_output = std::move(condition_read_3);
            return true;
        }
    } // namespace
    bool material_uv_scale_source(
        std::string_view value, MaterialUvScaleSource &operation_output, MaterialError &operation_failure) {

        if (value == "packed") {
            operation_output = MaterialUvScaleSource::packed;
            return true;
        }
        if (value == "unit_when_execution22") {
            operation_output = MaterialUvScaleSource::unit_when_execution22;
            return true;
        }
        if (value == "packed_when_flags22") {
            operation_output = MaterialUvScaleSource::packed_when_flags22;
            return true;
        }
        operation_failure =
            config(qcodex::localization::message("message.material-coordinates.unknown_scalar_source_selection"));
        return false;
    }
    bool material_uv_operand(const MaterialPacket &packet,
        std::uint32_t layer,
        MaterialUvOperand operand,
        float &operation_output,
        MaterialError &operation_failure,
        std::optional<MaterialUvScaleSource> source) {

        const bool ancillary = operand == MaterialUvOperand::center_x || operand == MaterialUvOperand::center_y ||
            operand == MaterialUvOperand::spin || operand == MaterialUvOperand::scroll_x ||
            operand == MaterialUvOperand::scroll_y;
        std::uint8_t read_1;
        if (!resource(layer, ancillary ? 4 : 0, "uv_operand", read_1, operation_failure)) {
            return false;
        }
        fastfile::ByteSpan bytes_input_value;
        if (!packet.scoped_constant(read_1, layer, bytes_input_value, operation_failure)) {
            return false;
        }
        auto bytes = std::move(bytes_input_value);
        const auto word =
            [&](std::size_t offset, std::uint32_t &operation_output, MaterialError &operation_failure) -> bool {
            std::uint32_t read_1;
            if (diagnostics::Failure read_1_failure; !fastfile::u32(bytes, offset, read_1, read_1_failure)) {
                operation_failure = read_1_failure;
                return false;
            }
            operation_output = read_1;
            return true;
        };
        switch (operand) {
        case MaterialUvOperand::scale_x: {
        }
        case MaterialUvOperand::scale_y: {
            if (!source) {
                operation_failure = config(qcodex::localization::message(
                    "message.material-coordinates.scale_arithmetic_has_no_declared_scalar_source_selection"));
                return false;
            }
            bool selected = *source == MaterialUvScaleSource::packed;
            if (!selected) {
                if (*source == MaterialUvScaleSource::unit_when_execution22) {
                    std::uint32_t read_4;
                    if (!word(4, read_4, operation_failure)) {
                        return false;
                    }
                    const auto unit_scale = 1u << (packet.uses_model_half_uv_scale() ? 20u : 22u);
                    selected = !(read_4 & unit_scale);
                } else {
                    std::uint32_t read_5;
                    if (!word(0, read_5, operation_failure)) {
                        return false;
                    }
                    selected = bool(read_5 & (1u << 22));
                }
            }
            if (!selected) {
                operation_output = 1;
                return true;
            }
            std::uint32_t packed_word;
            if (!word(8, packed_word, operation_failure)) {
                return false;
            }
            const auto transform = material_layer_uv_scale(packet, packed_word);
            operation_output = transform[operand == MaterialUvOperand::scale_x ? 0 : 1];
            return true;
        }
        case MaterialUvOperand::angle: {
            std::uint32_t read_7;
            if (!word(8, read_7, operation_failure)) {
                return false;
            }
            return layer_uv_angle(packet, layer, read_7, operation_output, operation_failure);
        }
        case MaterialUvOperand::offset_x: {
        }
        case MaterialUvOperand::center_x: {
            std::uint32_t read_9;
            if (!word(12, read_9, operation_failure)) {
                return false;
            }
            operation_output = half(read_9);
            return true;
        }
        case MaterialUvOperand::offset_y: {
        }
        case MaterialUvOperand::center_y: {
            std::uint32_t read_11;
            if (!word(12, read_11, operation_failure)) {
                return false;
            }
            operation_output = half(read_11 >> 16);
            return true;
        }
        case MaterialUvOperand::spin: {
            std::uint32_t read_13;
            if (!word(4, read_13, operation_failure)) {
                return false;
            }
            operation_output = half(read_13 >> 16);
            return true;
        }
        case MaterialUvOperand::scroll_x: {
            std::uint32_t read_15;
            if (!word(8, read_15, operation_failure)) {
                return false;
            }
            operation_output = half(read_15);
            return true;
        }
        case MaterialUvOperand::scroll_y: {
            std::uint32_t read_17;
            if (!word(8, read_17, operation_failure)) {
                return false;
            }
            operation_output = half(read_17 >> 16);
            return true;
        }
        }
        operation_failure =
            config(qcodex::localization::message("message.material-coordinates.unknown_native_uv_operand"));
        return false;
    }
    bool validate_material_uv_plan(const materials::Declaration &schema,
        const materials::Declaration &contract,
        MaterialError &operation_failure) {

        bool condition_read_4 = static_cast<bool>(contract.contains("uv_scale_domain"));
        if (condition_read_4) {
            bool condition_read_3 = static_cast<bool>(!contract.contains("uv_transform"));
            if (!condition_read_3) {
                const materials::Declaration *uv_scale_domain_field;
                if (diagnostics::Failure uv_scale_domain_field_failure; !materials::declarations::field(
                        contract, "uv_scale_domain", uv_scale_domain_field, uv_scale_domain_field_failure)) {
                    operation_failure = uv_scale_domain_field_failure;
                    return false;
                }
                std::string read_2;
                if (diagnostics::Failure read_2_failure;
                    !materials::declarations::scalar((*uv_scale_domain_field), read_2, read_2_failure)) {
                    operation_failure = read_2_failure;
                    return false;
                }
                condition_read_3 = static_cast<bool>(!one_of(std::move(read_2), {"finite", "positive"}));
            }
            condition_read_4 = static_cast<bool>(condition_read_3);
        }
        if (condition_read_4) {
            operation_failure = config(qcodex::localization::message(
                "message.material-coordinates.uv_scale_domain_requires_an_operation_and_finite_positive_domain"));
            return false;
        }

        bool condition_read_7 = static_cast<bool>(contract.contains("uv_transform"));
        if (condition_read_7) {
            const materials::Declaration *uv_transform_field;
            if (diagnostics::Failure uv_transform_field_failure; !materials::declarations::field(
                    contract, "uv_transform", uv_transform_field, uv_transform_field_failure)) {
                operation_failure = uv_transform_field_failure;
                return false;
            }
            std::string read_6;
            if (diagnostics::Failure read_6_failure;
                !materials::declarations::scalar((*uv_transform_field), read_6, read_6_failure)) {
                operation_failure = read_6_failure;
                return false;
            }
            condition_read_7 = static_cast<bool>(!one_of(std::move(read_6),
                {"scale",
                    "translate",
                    "static",
                    "scrolling",
                    "animated",
                    "animated_local",
                    "reference",
                    "authored_pass",
                    "split_height_pass",
                    "projected"}));
        }
        if (condition_read_7) {
            operation_failure =
                config(qcodex::localization::message("message.material-coordinates.unknown_uv_operation"));
            return false;
        }

        bool condition_read_10 = static_cast<bool>(contract.contains("uv_source"));
        if (condition_read_10) {
            const materials::Declaration *uv_source_field;
            if (diagnostics::Failure uv_source_field_failure;
                !materials::declarations::field(contract, "uv_source", uv_source_field, uv_source_field_failure)) {
                operation_failure = uv_source_field_failure;
                return false;
            }
            std::string read_9;
            if (diagnostics::Failure read_9_failure;
                !materials::declarations::scalar((*uv_source_field), read_9, read_9_failure)) {
                operation_failure = read_9_failure;
                return false;
            }
            condition_read_10 = static_cast<bool>(!one_of(std::move(read_9),
                {"primary", "primary_secondary", "fixed_primary", "model_ordinal", "world_ordinal"}));
        }
        if (condition_read_10) {
            operation_failure =
                config(qcodex::localization::message("message.material-coordinates.unknown_coordinate_producer"));
            return false;
        }

        if (contract.contains("uv_arithmetic")) {
            const materials::Declaration *uv_arithmetic_field;
            if (diagnostics::Failure uv_arithmetic_field_failure; !materials::declarations::field(
                    contract, "uv_arithmetic", uv_arithmetic_field, uv_arithmetic_field_failure)) {
                operation_failure = uv_arithmetic_field_failure;
                return false;
            }
            const auto &arithmetic = (*uv_arithmetic_field);
            const materials::Declaration *operations_field;
            if (diagnostics::Failure operations_field_failure;
                !materials::declarations::field(arithmetic, "operations", operations_field, operations_field_failure)) {
                operation_failure = operations_field_failure;
                return false;
            }
            const auto &operations = (*operations_field);
            bool condition_read_14 = static_cast<bool>(operations.contains("scale_source"));
            if (condition_read_14) {
                const materials::Declaration *scale_source_field;
                if (diagnostics::Failure scale_source_field_failure; !materials::declarations::field(
                        operations, "scale_source", scale_source_field, scale_source_field_failure)) {
                    operation_failure = scale_source_field_failure;
                    return false;
                }
                condition_read_14 = static_cast<bool>(!(*scale_source_field).is_null());
            }
            const bool declared_scale = condition_read_14;

            const materials::Declaration *scale_contract_field;
            if (diagnostics::Failure scale_contract_field_failure; !materials::declarations::field(
                    operations, "scale", scale_contract_field, scale_contract_field_failure)) {
                operation_failure = scale_contract_field_failure;
                return false;
            }
            bool scale_contract_enabled;
            if (diagnostics::Failure scale_contract_enabled_failure; !materials::declarations::scalar(
                    (*scale_contract_field), scale_contract_enabled, scale_contract_enabled_failure)) {
                operation_failure = scale_contract_enabled_failure;
                return false;
            }
            if (scale_contract_enabled != declared_scale) {
                operation_failure = config(qcodex::localization::message(
                    "message.material-coordinates.scale_demand_and_actual_scalar_selection_must_be_declared_together"));
                return false;
            }

            const materials::Declaration *scale_execution_field;
            if (diagnostics::Failure scale_execution_field_failure; !materials::declarations::field(
                    operations, "scale", scale_execution_field, scale_execution_field_failure)) {
                operation_failure = scale_execution_field_failure;
                return false;
            }
            bool scale_execution_enabled;
            if (diagnostics::Failure scale_execution_enabled_failure; !materials::declarations::scalar(
                    (*scale_execution_field), scale_execution_enabled, scale_execution_enabled_failure)) {
                operation_failure = scale_execution_enabled_failure;
                return false;
            }
            if (scale_execution_enabled) {
                const materials::Declaration *scale_source_field;
                if (diagnostics::Failure scale_source_field_failure; !materials::declarations::field(
                        operations, "scale_source", scale_source_field, scale_source_field_failure)) {
                    operation_failure = scale_source_field_failure;
                    return false;
                }
                std::string read_18;
                if (diagnostics::Failure read_18_failure;
                    !materials::declarations::scalar((*scale_source_field), read_18, read_18_failure)) {
                    operation_failure = read_18_failure;
                    return false;
                }
                MaterialUvScaleSource read_19;
                if (!material_uv_scale_source(std::move(read_18), read_19, operation_failure)) {
                    return false;
                }
                (void)std::move(read_19);
            }

            for (const auto *key : {"angle", "offset", "centered", "spin", "scroll"}) {
                const materials::Declaration *read_22;
                if (diagnostics::Failure read_22_failure;
                    !materials::declarations::field(operations, key, read_22, read_22_failure)) {
                    operation_failure = read_22_failure;
                    return false;
                }
                bool read_23;
                if (diagnostics::Failure read_23_failure;
                    !materials::declarations::scalar((*read_22), read_23, read_23_failure)) {
                    operation_failure = read_23_failure;
                    return false;
                }
                (void)read_23;
            }
            const materials::Declaration *arithmetic_phase_field;
            if (diagnostics::Failure arithmetic_phase_field_failure; !materials::declarations::field(
                    arithmetic, "phase", arithmetic_phase_field, arithmetic_phase_field_failure)) {
                operation_failure = arithmetic_phase_field_failure;
                return false;
            }
            std::string read_25;
            if (diagnostics::Failure read_25_failure;
                !materials::declarations::scalar((*arithmetic_phase_field), read_25, read_25_failure)) {
                operation_failure = read_25_failure;
                return false;
            }
            if (!one_of(std::move(read_25), {"file", "deferred"})) {
                operation_failure =
                    config(qcodex::localization::message("message.material-coordinates.unknown_uv_arithmetic_phase"));
                return false;
            }
            if (!contract.contains("uv_samples")) {
                operation_failure = config(qcodex::localization::message(
                    "message.material-coordinates.uv_arithmetic_requires_an_explicit_positive_sample_plan"));
                return false;
            }
        }
        for (const auto &sample : table_rows(contract, "uv_samples")) {
            if (sample.is_object()) {
                const materials::Declaration *slot_field;
                diagnostics::Failure slot_field_failure;
                if (!materials::declarations::field(sample, "slot", slot_field, slot_field_failure)) {
                    operation_failure = slot_field_failure;
                    return false;
                }
                const auto &slot = (*slot_field);
                const materials::Declaration *layer_field;
                if (diagnostics::Failure layer_field_failure;
                    !materials::declarations::field(sample, "layer", layer_field, layer_field_failure)) {
                    operation_failure = layer_field_failure;
                    return false;
                }
                std::uint32_t layer;
                if (diagnostics::Failure layer_failure;
                    !materials::declarations::scalar((*layer_field), layer, layer_failure)) {
                    operation_failure = layer_failure;
                    return false;
                }
                bool texture_present = false;
                for (const auto &field : materials::declarations::items(schema, "texture")) {
                    const materials::Declaration *name_field;
                    if (diagnostics::Failure name_field_failure;
                        !materials::declarations::field(field, "name", name_field, name_field_failure)) {
                        operation_failure = name_field_failure;
                        return false;
                    }
                    if (name_field->is_string() && slot.is_string() && name_field->get_string() == slot.get_string()) {
                        texture_present = true;
                        break;
                    }
                }
                std::size_t inputs = 0;
                for (const auto &input : table_rows(contract, "local_images")) {
                    const materials::Declaration *slot_field;
                    if (diagnostics::Failure slot_field_failure;
                        !materials::declarations::field(input, "slot", slot_field, slot_field_failure)) {
                        operation_failure = slot_field_failure;
                        return false;
                    }
                    if (serialization::equal_values(*slot_field, slot)) {
                        ++inputs;
                    }
                }
                if (!texture_present || inputs != 1) {
                    operation_failure = config(localization::message(
                        "message.material-coordinates.positive_uv_sample_slot_needs_one_compiled_local_image_declaration"));
                    return false;
                }

                bool condition_read_32 = static_cast<bool>(contract.contains("layer_capacity"));
                if (condition_read_32) {
                    const materials::Declaration *layer_capacity_field;
                    if (diagnostics::Failure layer_capacity_field_failure; !materials::declarations::field(
                            contract, "layer_capacity", layer_capacity_field, layer_capacity_field_failure)) {
                        operation_failure = layer_capacity_field_failure;
                        return false;
                    }
                    std::uint32_t read_31;
                    if (diagnostics::Failure read_31_failure;
                        !materials::declarations::scalar((*layer_capacity_field), read_31, read_31_failure)) {
                        operation_failure = read_31_failure;
                        return false;
                    }
                    condition_read_32 = static_cast<bool>(layer >= read_31);
                }
                if (condition_read_32) {
                    operation_failure = config(qcodex::localization::message(
                        "message.material-coordinates.positive_uv_sample_coordinate_exceeds_compiled_output_capacity"));
                    return false;
                }
            }
        }

        return true;
    }
    bool validate_material_file_uv(
        const MaterialPacket &packet, const MaterialDemand &demand, MaterialError &operation_failure) {

        const auto &contract = demand.contract();
        bool condition_read_3 = static_cast<bool>(!contract.contains("uv_arithmetic"));
        if (!condition_read_3) {
            const materials::Declaration *uv_arithmetic_field;
            if (diagnostics::Failure uv_arithmetic_field_failure; !materials::declarations::field(
                    contract, "uv_arithmetic", uv_arithmetic_field, uv_arithmetic_field_failure)) {
                operation_failure = uv_arithmetic_field_failure;
                return false;
            }
            const materials::Declaration *phase_field;
            if (diagnostics::Failure phase_field_failure;
                !materials::declarations::field((*uv_arithmetic_field), "phase", phase_field, phase_field_failure)) {
                operation_failure = phase_field_failure;
                return false;
            }
            condition_read_3 =
                static_cast<bool>(!serialization::equal_values((*phase_field), materials::Declaration("file")));
        }
        if (condition_read_3) {
            return true;
        }

        const materials::Declaration *read_4;
        if (diagnostics::Failure read_4_failure;
            !materials::declarations::field(contract, "uv_arithmetic", read_4, read_4_failure)) {
            operation_failure = read_4_failure;
            return false;
        }
        const materials::Declaration *operations_field;
        if (diagnostics::Failure operations_field_failure;
            !materials::declarations::field((*read_4), "operations", operations_field, operations_field_failure)) {
            operation_failure = operations_field_failure;
            return false;
        }
        const auto &operations = (*operations_field);
        std::vector<MaterialUvOperand> operands;
        const auto add = [&](const char *key,
                             std::initializer_list<MaterialUvOperand> values,
                             MaterialError &operation_failure) -> bool {
            const materials::Declaration *read_1;
            if (diagnostics::Failure read_1_failure;
                !materials::declarations::field(operations, key, read_1, read_1_failure)) {
                operation_failure = read_1_failure;
                return false;
            }
            bool read_2;
            if (diagnostics::Failure read_2_failure;
                !materials::declarations::scalar((*read_1), read_2, read_2_failure)) {
                operation_failure = read_2_failure;
                return false;
            }
            if (read_2) {
                operands.insert(operands.end(), values.begin(), values.end());
            }

            return true;
        };
        if (!add("scale", {MaterialUvOperand::scale_x, MaterialUvOperand::scale_y}, operation_failure)) {
            return false;
        }

        if (!add("angle", {MaterialUvOperand::angle}, operation_failure)) {
            return false;
        }

        if (!add("offset", {MaterialUvOperand::offset_x, MaterialUvOperand::offset_y}, operation_failure)) {
            return false;
        }

        if (!add("centered", {MaterialUvOperand::center_x, MaterialUvOperand::center_y}, operation_failure)) {
            return false;
        }

        if (!add("spin", {MaterialUvOperand::spin}, operation_failure)) {
            return false;
        }

        if (!add("scroll", {MaterialUvOperand::scroll_x, MaterialUvOperand::scroll_y}, operation_failure)) {
            return false;
        }

        std::optional<MaterialUvScaleSource> source;
        const materials::Declaration *scale_field;
        if (diagnostics::Failure scale_field_failure;
            !materials::declarations::field(operations, "scale", scale_field, scale_field_failure)) {
            operation_failure = scale_field_failure;
            return false;
        }
        bool read_10;
        if (diagnostics::Failure read_10_failure;
            !materials::declarations::scalar((*scale_field), read_10, read_10_failure)) {
            operation_failure = read_10_failure;
            return false;
        }
        if (read_10) {
            const materials::Declaration *scale_source_field;
            if (diagnostics::Failure scale_source_field_failure; !materials::declarations::field(
                    operations, "scale_source", scale_source_field, scale_source_field_failure)) {
                operation_failure = scale_source_field_failure;
                return false;
            }
            std::string read_7;
            if (diagnostics::Failure read_7_failure;
                !materials::declarations::scalar((*scale_source_field), read_7, read_7_failure)) {
                operation_failure = read_7_failure;
                return false;
            }
            MaterialUvScaleSource read_8;
            if (!material_uv_scale_source(std::move(read_7), read_8, operation_failure)) {
                return false;
            }
            source = std::move(read_8);
        }

        for (std::uint32_t layer = 0; layer < demand.layer_count(); ++layer) {
            bool read_12;
            if (!demand.uv_consumed(layer, read_12, operation_failure)) {
                return false;
            }

            if (std::move(read_12)) {
                for (const auto operand : operands) {
                    float read_11;
                    if (!material_uv_operand(packet, layer, operand, read_11, operation_failure, source)) {
                        return false;
                    }
                    if (!std::isfinite(read_11)) {
                        operation_failure = invalid("uv_arithmetic",
                            qcodex::localization::message(
                                "message.material-coordinates.consumed_native_uv_arithmetic_operand_is_nonfinite"));
                        return false;
                    }
                }
            }
        }

        return true;
    }
    bool validate_material_coverage_uv(
        const MaterialPacket &packet, const MaterialDemand &demand, MaterialError &operation_failure) {

        bool read_1;
        if (!demand.requires_record(read_1, operation_failure)) {
            return false;
        }

        if (!std::move(read_1)) {
            return true;
        }
        const auto &contract = demand.contract();
        bool condition_read_3 = static_cast<bool>(contract.contains("coverage_uv"));
        if (condition_read_3) {
            const materials::Declaration *coverage_uv_field;
            if (diagnostics::Failure coverage_uv_field_failure; !materials::declarations::field(
                    contract, "coverage_uv", coverage_uv_field, coverage_uv_field_failure)) {
                operation_failure = coverage_uv_field_failure;
                return false;
            }
            condition_read_3 =
                static_cast<bool>(serialization::equal_values((*coverage_uv_field), materials::Declaration("vertex")));
        }
        if (condition_read_3) {
            MaterialLocalUv uv;
            if (!material_local_uv(packet, demand, 0, uv, operation_failure)) {
                return false;
            }
            if (uv.atlas || uv.stretch != std::array<float, 2>{1, 1} || uv.rates != std::array<float, 3>{0, 0, 0} ||
                uv.clamp) {
                operation_failure = MaterialInputError(MaterialFailure::unsupported_output_scope,
                    "coverage_uv_current",
                    qcodex::localization::message(
                        "message.material-coordinates.coverage_uv_needs_unimplemented_post_vertex_operations"));
                return false;
            }
        }

        return true;
    }
    bool validate_material_uv_transform(
        const MaterialPacket &packet, const MaterialDemand &demand, MaterialError &operation_failure) {

        const auto &contract = demand.contract();
        if (!contract.contains("uv_transform")) {
            return true;
        }
        const materials::Declaration *uv_transform_field;
        if (diagnostics::Failure uv_transform_field_failure;
            !materials::declarations::field(contract, "uv_transform", uv_transform_field, uv_transform_field_failure)) {
            operation_failure = uv_transform_field_failure;
            return false;
        }
        std::string transform;
        if (diagnostics::Failure transform_failure;
            !materials::declarations::scalar((*uv_transform_field), transform, transform_failure)) {
            operation_failure = transform_failure;
            return false;
        }
        for (std::uint32_t layer = 0; layer < demand.layer_count(); ++layer) {
            bool read_2;
            if (!demand.height_affine(layer, read_2, operation_failure)) {
                return false;
            }

            if (std::move(read_2)) {
                if (!affine(packet, layer, operation_failure)) {
                    return false;
                }
            }
            bool read_3;
            if (!demand.uv_consumed(layer, read_3, operation_failure)) {
                return false;
            }

            bool condition_read_6 = static_cast<bool>(!std::move(read_3));
            if (!condition_read_6) {
                bool condition_read_5 = static_cast<bool>(demand.guarded_layers());
                if (condition_read_5) {
                    bool read_4;
                    if (!demand.layer_active(layer, read_4, operation_failure)) {
                        return false;
                    }

                    condition_read_5 = static_cast<bool>(!std::move(read_4));
                }
                condition_read_6 = static_cast<bool>(condition_read_5);
            }
            if (condition_read_6) {
                continue;
            }
            if (transform == "projected") {
                bool alternate;
                if (!projected(packet, demand, layer, alternate, operation_failure)) {
                    return false;
                }
                bool condition_read_8 = static_cast<bool>(alternate);
                if (condition_read_8) {
                    std::string read_7;
                    if (diagnostics::Failure read_7_failure; !materials::declarations::optional(
                            contract, "uv_source", std::string{}, read_7, read_7_failure)) {
                        operation_failure = read_7_failure;
                        return false;
                    }
                    condition_read_8 = static_cast<bool>(std::move(read_7) == "primary");
                }
                if (condition_read_8) {
                    operation_failure = unsupported(qcodex::localization::message(
                        "message.material-coordinates.projected_uv_input_requires_the_primary_coordinate_producer"));
                    return false;
                }

                bool condition_read_10 = static_cast<bool>(alternate);
                if (condition_read_10) {
                    bool read_9;
                    if (!secondary_unavailable(contract, read_9, operation_failure)) {
                        return false;
                    }
                    condition_read_10 = static_cast<bool>(read_9);
                }
                if (condition_read_10) {
                    operation_failure = unsupported(qcodex::localization::message(
                        "message.material-coordinates.projected_uv_input_requires_an_unavailable_secondary_coordinate_producer"));
                    return false;
                }

                continue;
            }
            MaterialLocalUv uv;
            if (!material_local_uv(packet, demand, layer, uv, operation_failure)) {
                return false;
            }
            if (!uv.active) {
                continue;
            }
            std::string read_11;
            if (diagnostics::Failure read_11_failure; !materials::declarations::optional(
                    contract, "uv_scale_domain", std::string{}, read_11, read_11_failure)) {
                operation_failure = read_11_failure;
                return false;
            }
            bool condition_read_12 = static_cast<bool>(std::move(read_11) == "positive");
            if (condition_read_12) {
                condition_read_12 = static_cast<bool>(std::ranges::any_of(uv.scale, [](float value) {
                    return value <= 0;
                }));
            }
            if (condition_read_12) {
                operation_failure = unsupported(qcodex::localization::message(
                    "message.material-coordinates.uv_operation_requires_positive_consumed_scale"));
                return false;
            }
            if (one_of(transform, {"animated", "animated_local", "scrolling"}) && !finite(uv.rates)) {
                operation_failure = invalid("main_uv_current",
                    qcodex::localization::message(
                        "message.material-coordinates.animated_uv_has_nonfinite_consumed_time_operands"));
                return false;
            }
            bool condition_read_14 = static_cast<bool>(uv.alternate);
            if (condition_read_14) {
                std::string read_13;
                if (diagnostics::Failure read_13_failure; !materials::declarations::optional(
                        contract, "uv_source", std::string{}, read_13, read_13_failure)) {
                    operation_failure = read_13_failure;
                    return false;
                }
                condition_read_14 = static_cast<bool>(std::move(read_13) == "primary");
            }
            if (condition_read_14) {
                operation_failure = unsupported(qcodex::localization::message(
                    "message.material-coordinates.shader_uv_input_requires_the_primary_coordinate_producer"));
                return false;
            }

            const bool atlas = one_of(transform, {"reference", "authored_pass", "split_height_pass"});
            bool condition_read_16 = static_cast<bool>(uv.alternate);
            if (condition_read_16) {
                bool read_15;
                if (!secondary_unavailable(contract, read_15, operation_failure)) {
                    return false;
                }
                condition_read_16 = static_cast<bool>(read_15);
            }
            bool condition_read_21 = static_cast<bool>(condition_read_16);
            if (!condition_read_21) {
                bool condition_read_20 = static_cast<bool>(uv.parallax);
                if (!condition_read_20) {
                    bool condition_read_18 = static_cast<bool>(uv.clamp);
                    if (condition_read_18) {
                        bool read_17;
                        if (diagnostics::Failure read_17_failure;
                            !materials::declarations::optional(contract, "uv_clamp", false, read_17, read_17_failure)) {
                            operation_failure = read_17_failure;
                            return false;
                        }
                        condition_read_18 = static_cast<bool>(!std::move(read_17));
                    }
                    bool condition_read_19 = static_cast<bool>(condition_read_18);
                    if (!condition_read_19) {
                        condition_read_19 = static_cast<bool>((uv.atlas && !atlas));
                    }
                    condition_read_20 = static_cast<bool>(condition_read_19);
                }
                condition_read_21 = static_cast<bool>(condition_read_20);
            }
            if (condition_read_21) {
                operation_failure = unsupported(qcodex::localization::message(
                    "message.material-coordinates.shader_input_needs_an_unimplemented_alternate_parallax_clamp_atlas_uv_producer"));
                return false;
            }

            if (uv.pass_transform && transform == "authored_pass") {
                if (!affine(packet, layer, operation_failure)) {
                    return false;
                }
            }
            if (uv.atlas && atlas) {
                if (!uv.dimensions[0] || !uv.dimensions[1]) {
                    operation_failure = invalid("main_uv_current",
                        qcodex::localization::message("message.material-coordinates.native_atlas_has_a_zero_divisor"));
                    return false;
                }
                std::uint8_t read_22;
                if (!resource(layer, 10, "main_uv_current", read_22, operation_failure)) {
                    return false;
                }
                fastfile::ByteSpan phase_input_value;
                if (!packet.scoped_constant(read_22, layer, phase_input_value, operation_failure)) {
                    return false;
                }
                auto phase = std::move(phase_input_value);
                std::uint32_t read_23;
                if (diagnostics::Failure read_23_failure; !fastfile::u32(phase, 0, read_23, read_23_failure)) {
                    operation_failure = read_23_failure;
                    return false;
                }
                if (!std::isfinite(half(read_23))) {
                    operation_failure = invalid("main_uv_current",
                        qcodex::localization::message(
                            "message.material-coordinates.native_atlas_has_nonfinite_consumed_phase"));
                    return false;
                }
            }
            if (!one_of(transform, {"animated", "authored_pass", "split_height_pass"}) &&
                (uv.pass_transform || uv.unit_scale)) {
                operation_failure = unsupported(qcodex::localization::message(
                    "message.material-coordinates.shader_uv_path_does_not_implement_pass_transform_or_scale_override"));
                return false;
            }
            if (!one_of(transform,
                    {"animated", "animated_local", "scrolling", "reference", "authored_pass", "split_height_pass"}) &&
                uv.rates != std::array<float, 3>{0, 0, 0}) {
                operation_failure = unsupported(qcodex::localization::message(
                    "message.material-coordinates.shader_uv_path_does_not_implement_time_driven_operands"));
                return false;
            }
            if (transform == "scale" &&
                (uv.angle != 0 || uv.offset != std::array<float, 2>{0, 0} ||
                    uv.stretch != std::array<float, 2>{1, 1})) {
                operation_failure = unsupported(
                    qcodex::localization::message("message.material-coordinates.shader_uv_path_implements_scale_only"));
                return false;
            }
            if (transform == "translate" && (uv.angle != 0 || uv.stretch != std::array<float, 2>{1, 1})) {
                operation_failure = unsupported(qcodex::localization::message(
                    "message.material-coordinates.shader_uv_path_implements_scale_and_translation_only"));
                return false;
            }
        }

        return true;
    }
} // namespace qcodex::asset_readers::ff25::native
