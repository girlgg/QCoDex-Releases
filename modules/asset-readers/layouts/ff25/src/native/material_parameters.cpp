#include <qcodex/materials/declaration_values.hpp>
#include <qcodex/localization/message.hpp>
// Native parameter reads retain the current packet's source operand ownership.
#include "material_parameters.hpp"
#include "geometry.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>

namespace qcodex::asset_readers::ff25::native {
    namespace {
        diagnostics::Failure config(std::string_view subject, localization::Text detail) {
            return diagnostics::Failure{"material_config_invalid", std::string(subject) + ": " + detail};
        }
        bool shape(const materials::Declaration &type,
            std::string_view subject,
            MaterialParameterShape &output,
            MaterialError &failure) {
            if (type.is_object() && type.size() == 1) {
                const auto &item = *type.get_object().begin();
                std::uint32_t count = 0;
                if (serialization::read_integer_value(item.second, count) && count && count <= 4096) {
                    if (item.first == "vec4f_array") {
                        output = {ParameterScalar::f32, count * 4};
                        return true;
                    }
                    if (item.first == "vec4u_array") {
                        output = {ParameterScalar::u32, count * 4};
                        return true;
                    }
                    if (item.first == "vec4i_array") {
                        output = {ParameterScalar::i32, count * 4};
                        return true;
                    }
                }
            } else if (type.is_string()) {
                const auto &text = type.get_string();
                if (text == "f32") {
                    output = {ParameterScalar::f32, 1};
                    return true;
                }
                if (text == "u32") {
                    output = {ParameterScalar::u32, 1};
                    return true;
                }
                if (text == "i32") {
                    output = {ParameterScalar::i32, 1};
                    return true;
                }
                if (text.size() == 5 && text.starts_with("vec") && text[3] >= '2' && text[3] <= '4') {
                    const auto lanes = std::size_t(text[3] - '0');
                    if (text[4] == 'f') {
                        output = {ParameterScalar::f32, lanes};
                        return true;
                    }
                    if (text[4] == 'u') {
                        output = {ParameterScalar::u32, lanes};
                        return true;
                    }
                    if (text[4] == 'i') {
                        output = {ParameterScalar::i32, lanes};
                        return true;
                    }
                }
            }
            failure = config(subject, "Invalid material parameter type");
            return false;
        }
        bool literal(const materials::Declaration &value,
            MaterialParameterShape type,
            std::string_view subject,
            material::Value &output,
            MaterialError &failure) {
            const auto values = value.is_array() ? value.get_array() : materials::Declaration::array_t{value};
            if (values.size() != type.lanes) {
                failure = config(subject,
                    localization::message(
                        "message.material-parameters.literal_lane_count_differs_from_parameter_shape"));
                return false;
            }
            diagnostics::Failure scalar_failure;
            if (type.scalar == ParameterScalar::f32) {
                std::vector<float> result;
                for (const auto &item : values) {
                    float number = 0;
                    if (!materials::declarations::scalar(item, number, scalar_failure)) {
                        failure = scalar_failure;
                        return false;
                    }
                    result.push_back(number);
                }
                output = std::move(result);
                return true;
            }
            if (type.scalar == ParameterScalar::u32) {
                std::vector<std::uint32_t> result;
                for (const auto &item : values) {
                    std::uint32_t number = 0;
                    if (!materials::declarations::scalar(item, number, scalar_failure)) {
                        failure = scalar_failure;
                        return false;
                    }
                    result.push_back(number);
                }
                output = std::move(result);
                return true;
            }
            std::vector<std::int32_t> result;
            for (const auto &item : values) {
                std::int32_t number = 0;
                if (!materials::declarations::scalar(item, number, scalar_failure)) {
                    failure = scalar_failure;
                    return false;
                }
                result.push_back(number);
            }
            output = std::move(result);
            return true;
        }
        bool default_value(const materials::Declaration &field,
            MaterialParameterShape type,
            std::string_view subject,
            std::optional<material::Value> &operation_output,
            MaterialError &operation_failure) {

            if (!field.contains("default")) {
                operation_output = std::optional<material::Value>{};
                return true;
            }
            const materials::Declaration *default_field;
            if (diagnostics::Failure default_field_failure;
                !materials::declarations::field(field, "default", default_field, default_field_failure)) {
                operation_failure = default_field_failure;
                return false;
            }
            const auto &value = (*default_field);
            const materials::Declaration *type_field;
            if (diagnostics::Failure type_field_failure;
                !materials::declarations::field(field, "type", type_field, type_field_failure)) {
                operation_failure = type_field_failure;
                return false;
            }
            bool condition_read_4 = static_cast<bool>((*type_field).is_object());
            if (condition_read_4) {
                condition_read_4 = static_cast<bool>(!value.is_array());
            }
            if (condition_read_4) {
                materials::Declaration::array_t repeated;
                for (std::size_t n = 0; n < type.lanes; ++n) {
                    repeated.push_back(value);
                }
                material::Value read_2;
                if (!literal(repeated, type, subject, read_2, operation_failure)) {
                    return false;
                }
                operation_output = std::move(read_2);
                return true;
            }

            material::Value read_5;
            if (!literal(value, type, subject, read_5, operation_failure)) {
                return false;
            }
            operation_output = std::move(read_5);
            return true;
        }
    } // namespace

    bool material_parameter_shape(const materials::Declaration &value,
        std::string_view subject,
        MaterialParameterShape &output,
        MaterialError &failure) {
        return shape(value, subject, output, failure);
    }
    bool material_parameter_defaults(
        const materials::Declaration &schema, material::Values &operation_output, MaterialError &operation_failure) {

        material::Values result;
        for (const auto &field : materials::declarations::items(schema, "param")) {
            const materials::Declaration *name_field;
            if (diagnostics::Failure name_field_failure;
                !materials::declarations::field(field, "name", name_field, name_field_failure)) {
                operation_failure = name_field_failure;
                return false;
            }
            std::string name;
            if (diagnostics::Failure name_failure;
                !materials::declarations::scalar((*name_field), name, name_failure)) {
                operation_failure = name_failure;
                return false;
            }
            const materials::Declaration *type_field;
            if (diagnostics::Failure type_field_failure;
                !materials::declarations::field(field, "type", type_field, type_field_failure)) {
                operation_failure = type_field_failure;
                return false;
            }
            MaterialParameterShape read_3;
            if (!shape((*type_field), name, read_3, operation_failure)) {
                return false;
            }
            std::optional<material::Value> read_4;
            if (!default_value(field, std::move(read_3), name, read_4, operation_failure)) {
                return false;
            }
            if (auto value = std::move(read_4)) {
                result.emplace(name, std::move(*value));
            }
        }
        operation_output = std::move(result);
        return true;
    }
    bool MaterialParameter::read(const material_evidence::MaterialSnapshot &raw,
        const MaterialPacket &packet,
        material::Value &operation_output,
        MaterialError &operation_failure) const {

        if (source == Source::literal) {
            operation_output = tail;
            return true;
        }
        if (source == Source::header) {
            const auto value = header == MaterialHeaderField::layer_count ? raw.gpu.layer_count : raw.gpu.flags;
            if (nonzero && !value) {
                operation_failure = MaterialInputError(MaterialFailure::unsupported_output_scope,
                    "header_projection",
                    qcodex::localization::message(
                        "message.material-parameters.compiled_output_requires_a_nonzero_header_operand"));
                return false;
            }
            if (shape.scalar == ParameterScalar::i32 && value > 0x7fffffffu) {
                operation_failure = MaterialInputError(MaterialFailure::invalid_operand,
                    "header_projection",
                    qcodex::localization::message("message.material-parameters.native_header_exceeds_i32_domain"));
                return false;
            }
            operation_output = std::visit([&](auto result) -> material::Value {
                using T = typename decltype(result)::value_type;
                result.insert(result.begin(), static_cast<T>(value));
                return result;
            }, tail);
            return true;
        }
        fastfile::ByteSpan bytes;
        if (layer) {
            fastfile::ByteSpan read_3_input_value;
            if (!packet.scoped_constant(resource, *layer, read_3_input_value, operation_failure)) {
                return false;
            }
            auto read_3 = std::move(read_3_input_value);
            bytes = std::move(read_3);
        } else if (offset) {
            fastfile::ByteSpan read_4_input_value;
            if (!packet.runtime_constant(resource, *offset, read_4_input_value, operation_failure)) {
                return false;
            }
            auto read_4 = std::move(read_4_input_value);
            bytes = std::move(read_4);
        } else {
            fastfile::ByteSpan read_5_input_value;
            if (!packet.file_constant(resource, read_5_input_value, operation_failure)) {
                return false;
            }
            auto read_5 = std::move(read_5_input_value);
            bytes = std::move(read_5);
        }
        if (shape.scalar == ParameterScalar::f32) {
            std::vector<float> result;
            result.reserve(shape.lanes);
            for (const auto lane : lanes) {
                float value = 0;
                switch (decode) {
                case ParameterDecode::f32: {
                    std::uint32_t read_7;
                    if (diagnostics::Failure read_7_failure; !fastfile::u32(bytes, lane * 4, read_7, read_7_failure)) {
                        operation_failure = read_7_failure;
                        return false;
                    }
                    value = std::bit_cast<float>(read_7);
                    break;
                }
                case ParameterDecode::f16: {
                    value = geometry::half(std::uint16_t(bytes[lane * 2]) | (std::uint16_t(bytes[lane * 2 + 1]) << 8));
                    break;
                }
                case ParameterDecode::unorm8: {
                    value = static_cast<float>(bytes[lane]) / 255.0f;
                    break;
                }
                case ParameterDecode::u8: {
                    value = static_cast<float>(bytes[lane]);
                    break;
                }
                case ParameterDecode::u32: {
                    std::uint32_t read_9;
                    if (diagnostics::Failure read_9_failure; !fastfile::u32(bytes, lane * 4, read_9, read_9_failure)) {
                        operation_failure = read_9_failure;
                        return false;
                    }
                    value = static_cast<float>(read_9);
                    break;
                }
                }
                value = value * scale + bias;
                if (square) {
                    value *= value;
                }
                if (!std::isfinite(value)) {
                    operation_failure = MaterialInputError(MaterialFailure::invalid_operand,
                        "numeric_projection",
                        qcodex::localization::message(
                            "message.material-parameters.consumed_lane_decodes_to_a_nonfinite_value"));
                    return false;
                }
                result.push_back(value);
            }
            const auto &append = std::get<std::vector<float>>(tail);
            result.insert(result.end(), append.begin(), append.end());
            operation_output = std::move(result);
            return true;
        }
        const auto integer_lane =
            [&](std::size_t lane, std::uint32_t &operation_output, MaterialError &operation_failure) -> bool {
            std::uint32_t value = 0;
            if (decode == ParameterDecode::u8) {
                value = bytes[lane];
            } else {
                std::uint32_t read_1;
                if (diagnostics::Failure read_1_failure; !fastfile::u32(bytes, lane * 4, read_1, read_1_failure)) {
                    operation_failure = read_1_failure;
                    return false;
                }
                value = read_1;
            }
            operation_output = (value >> shift) & mask;
            return true;
        };
        if (shape.scalar == ParameterScalar::u32) {
            std::vector<std::uint32_t> result;
            for (const auto lane : lanes) {
                std::uint32_t read_10;
                if (!integer_lane(lane, read_10, operation_failure)) {
                    return false;
                }
                result.push_back(read_10);
            }
            const auto &append = std::get<std::vector<std::uint32_t>>(tail);
            result.insert(result.end(), append.begin(), append.end());
            operation_output = std::move(result);
            return true;
        }
        std::vector<std::int32_t> result;
        for (const auto lane : lanes) {
            std::uint32_t read_11;
            if (!integer_lane(lane, read_11, operation_failure)) {
                return false;
            }
            result.push_back(std::bit_cast<std::int32_t>(read_11));
        }
        const auto &append = std::get<std::vector<std::int32_t>>(tail);
        result.insert(result.end(), append.begin(), append.end());
        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native
