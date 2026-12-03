#include <qcodex/materials/declaration_values.hpp>
#include <qcodex/localization/message.hpp>
#include "material_layers.hpp"
#include "material_coordinates.hpp"
#include "geometry.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <set>

namespace qcodex::asset_readers::ff25::native {
    namespace {
        diagnostics::Failure config(localization::Text detail) {
            return diagnostics::Failure{"material_config_invalid", "native_layers: " + detail};
        }
        MaterialInputError invalid(std::string operation, localization::Text detail) {
            return MaterialInputError(MaterialFailure::invalid_operand, std::move(operation), std::move(detail));
        }
        MaterialInputError unsupported(localization::Text detail) {
            return MaterialInputError(MaterialFailure::unsupported_output_scope, "native_input", std::move(detail));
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
        const materials::Declaration::array_t &table_rows(const materials::Declaration &j, const char *key) {
            return materials::declarations::items(j, key);
        }

        bool unit(std::uint32_t format) {
            constexpr std::array<std::uint32_t, 15> formats = {
                28, 29, 61, 71, 72, 74, 75, 77, 78, 80, 83, 87, 91, 98, 99};
            return std::ranges::find(formats, format) != formats.end();
        }
        bool constant_resource(std::size_t layer,
            std::uint32_t relative,
            std::uint8_t &operation_output,
            MaterialError &operation_failure) {

            const auto result = 85ull + 11ull * layer + relative;
            if (result > 255) {
                operation_failure = invalid("native_input",
                    qcodex::localization::message("message.material-layers.native_curve_constant_resource_overflow"));
                return false;
            }
            operation_output = static_cast<std::uint8_t>(result);
            return true;
        }
        bool image_resource(
            std::size_t layer, std::size_t role, std::uint8_t &operation_output, MaterialError &operation_failure) {

            constexpr std::array<std::uint32_t, 7> roles = {71, 72, 73, 76, 78, 81, 82};
            const auto result = roles[role] + 16ull * layer;
            if (result > 255) {
                operation_failure = invalid("native_input",
                    qcodex::localization::message("message.material-layers.native_curve_image_resource_overflow"));
                return false;
            }
            operation_output = static_cast<std::uint8_t>(result);
            return true;
        }
        float half(std::uint32_t word) {
            return geometry::half(static_cast<std::uint16_t>(word));
        }
        bool packed(
            fastfile::ByteSpan bytes, std::size_t lane, float &operation_output, MaterialError &operation_failure) {

            std::uint32_t word;
            if (diagnostics::Failure word_failure; !fastfile::u32(bytes, lane / 3 * 4, word, word_failure)) {
                operation_failure = word_failure;
                return false;
            }
            operation_output = half(lane % 3 == 0 ? (word << 4) & 32752u
                    : lane % 3 == 1               ? (word >> 7) & 32752u
                                                  : (word >> 22) << 5);
            return true;
        }
        bool active(const MaterialCurveLayer &c) {
            return c.execution & (1u << 13);
        }
        bool weighted(const MaterialCurveLayer &c) {
            return c.execution & 1;
        }
        bool cumulative(const MaterialCurveLayer &c) {
            return c.execution & (1u << 3);
        }
        bool base_carry(const MaterialCurveLayer &c) {
            return c.execution & (1u << 11);
        }
        bool view_weight(const MaterialCurveLayer &c) {
            return c.execution & (1u << 9);
        }
        bool fold(const MaterialCurveLayer &c) {
            const auto rgb = c.flags & 3, aux = (c.flags >> 2) & 3;
            return (rgb != 3 && (c.flags & (1u << 7))) || (rgb <= 1 && (c.flags & (1u << 9))) ||
                (aux != 3 &&
                    (((c.flags & (1u << 8)) && (c.flags & ((1u << 25) | (1u << 26) | (1u << 27)))) ||
                        (c.flags & (1u << 18)))) ||
                (c.flags & ((1u << 15) | (1u << 17)));
        }
        float down(float v) {
            return std::nextafter(v, -std::numeric_limits<float>::infinity());
        }
        float up(float v) {
            return std::nextafter(v, std::numeric_limits<float>::infinity());
        }
        struct Range {
            float min, max;
            static Range point(float value) {
                return {value, value};
            }
            std::optional<float> constant() const {
                return std::bit_cast<std::uint32_t>(min) == std::bit_cast<std::uint32_t>(max) ? std::optional{min}
                                                                                              : std::nullopt;
            }
            Range mul(Range other) const {
                float lo = INFINITY, hi = -INFINITY;
                for (const auto v : {min * other.min, min * other.max, max * other.min, max * other.max}) {
                    lo = std::fmin(lo, v);
                    hi = std::fmax(hi, v);
                }
                return {down(lo), up(hi)};
            }
            Range sum(Range other) const {
                return {std::clamp(down(min + other.min), 0.0f, 1.0f), std::clamp(up(max + other.max), 0.0f, 1.0f)};
            }
        };
        bool fitted(const MaterialCurveLayer &c, float x, float &operation_output, MaterialError &operation_failure) {

            const auto b = half((c.shape >> 7) & 32752u);
            const float bits = static_cast<float>(std::bit_cast<std::int32_t>(x));
            const float shifted = bits - 1065292416.0f;
            const float product = shifted * b;
            const float result = product + 1065292416.0f;
            if (!std::isfinite(b) || !std::isfinite(result) || result < -2147483648.0f || result >= 2147483648.0f) {
                operation_failure = invalid("fitted",
                    qcodex::localization::message(
                        "message.material-layers.native_signed_curve_fit_exceeds_implemented_finite_i32_arithmetic"));
                return false;
            }
            const auto value = std::bit_cast<float>(static_cast<std::uint32_t>(static_cast<std::int32_t>(result)));
            operation_output = std::isnan(value) ? 0.0f : std::clamp(value, 0.0f, 1.0f);
            return true;
        }
        bool curve_range(
            const MaterialCurveLayer &c, bool known_unit, Range &operation_output, MaterialError &operation_failure) {

            const auto a = half((c.shape << 4) & 32752u);
            const auto b = half((c.shape >> 7) & 32752u);
            if (!std::isfinite(a) || !std::isfinite(b)) {
                operation_failure = invalid("range",
                    qcodex::localization::message(
                        "message.material-layers.native_curve_has_nonfinite_consumed_coefficients"));
                return false;
            }
            if ((c.execution & 6) == 6) {
                operation_output = Range{0, 1};
                return true;
            }
            float low;
            if (!fitted(c, 0, low, operation_failure)) {
                return false;
            }
            if (known_unit && (!(c.execution & (1u << 5)) || (c.execution & 2))) {
                operation_output = Range::point(low);
                return true;
            }
            float high;
            if (!fitted(c, 1, high, operation_failure)) {
                return false;
            }
            if (known_unit && std::bit_cast<std::uint32_t>(low) == std::bit_cast<std::uint32_t>(high)) {
                operation_output = Range::point(low);
                return true;
            }
            operation_output = Range{0, 1};
            return true;
        }
        bool state(const MaterialPacket &packet,
            std::uint32_t layer,
            std::array<float, 6> &operation_output,
            MaterialError &operation_failure) {

            std::uint8_t read_1;
            if (!constant_resource(layer, 6, read_1, operation_failure)) {
                return false;
            }
            fastfile::ByteSpan bytes_input_value;
            if (!packet.scoped_constant(read_1, layer, bytes_input_value, operation_failure)) {
                return false;
            }
            auto bytes = std::move(bytes_input_value);
            std::array<float, 6> out{};
            for (std::size_t n = 0; n < 6; ++n) {
                out[n] = half(std::uint16_t(bytes[n * 2]) | (std::uint16_t(bytes[n * 2 + 1]) << 8));
            }
            operation_output = std::move(out);
            return true;
        }
        bool role_active(const MaterialCurveLayer &c, std::size_t layer, std::size_t role) {
            const auto f = c.flags;
            const bool colour = !layer || (f & 3) != 3, aux = !layer || ((f >> 2) & 3) != 3;
            switch (role) {
            case 0:
                return c.body_possible && colour && (f & (1u << 7));
            case 1:
                return c.body_possible && aux && (f & (1u << 8));
            case 2:
                return c.body_possible && (!layer || (f & 3) <= 1) && (f & (1u << 9));
            case 3:
                return c.body_possible && colour && (f & (1u << 7)) && (f & (1u << 12));
            case 4:
                return c.body_possible && aux && (f & (1u << 18)) && !(f & (1u << 24));
            case 5:
                return c.body_possible && layer > 0;
            case 6:
                return c.curve_needed && !c.constant;
            default:
                return bool(false);
            }
        }
        bool validate_curve(const MaterialCurvePlan &plan,
            const MaterialPacket &packet,
            const MaterialDemand &demand,
            MaterialError &operation_failure) {

            if (!plan.layers.front().body_possible) {
                operation_failure = unsupported(qcodex::localization::message(
                    "message.material-layers.curve_output_requires_an_active_base_layer"));
                return false;
            }
            for (std::size_t layer = 0; layer < plan.layers.size(); ++layer) {
                const auto &node = plan.layers[layer];
                if (!node.body_possible) {
                    continue;
                }
                const auto flags = node.flags;
                const auto e = node.execution;
                if ((flags & ((1u << 15) | (1u << 17))) || (e & ((1u << 8) | (1u << 16) | (1u << 21) | (1u << 27))) ||
                    (layer && (flags & ((1u << 10) | (1u << 11) | (1u << 28))))) {
                    operation_failure = unsupported(qcodex::localization::message(
                        "message.material-layers.curve_output_needs_an_unimplemented_film_side_coordinate_weight_producer"));
                    return false;
                }
                MaterialLocalUv uv;
                if (!material_local_uv(packet, demand, static_cast<std::uint32_t>(layer), uv, operation_failure)) {
                    return false;
                }
                if (uv.alternate || uv.parallax || uv.pass_transform || uv.unit_scale) {
                    operation_failure = unsupported(qcodex::localization::message(
                        "message.material-layers.curve_local_uv_requires_an_unavailable_secondary_pass_parallax_producer"));
                    return false;
                }
                if (uv.atlas) {
                    if (!uv.dimensions[0] || !uv.dimensions[1]) {
                        operation_failure = invalid("native_input",
                            qcodex::localization::message(
                                "message.material-layers.native_curve_atlas_has_a_zero_divisor"));
                        return false;
                    }
                    std::uint8_t read_1;
                    if (!constant_resource(layer, 10, read_1, operation_failure)) {
                        return false;
                    }
                    fastfile::ByteSpan read_2_input_value;
                    if (!packet.file_constant(read_1, read_2_input_value, operation_failure)) {
                        return false;
                    }
                    auto read_2 = std::move(read_2_input_value);
                    std::uint32_t read_3;
                    if (diagnostics::Failure read_3_failure;
                        !fastfile::u32(std::move(read_2), 0, read_3, read_3_failure)) {
                        operation_failure = read_3_failure;
                        return false;
                    }
                    if (!std::isfinite(half(read_3))) {
                        operation_failure = invalid("native_input",
                            qcodex::localization::message("message.material-layers.curve_atlas_phase_is_nonfinite"));
                        return false;
                    }
                }
                const auto finite = [&](std::uint32_t relative,
                                        bool packed3,
                                        std::initializer_list<std::size_t> lanes,
                                        MaterialError &operation_failure) -> bool {
                    std::uint8_t read_1;
                    if (!constant_resource(layer, relative, read_1, operation_failure)) {
                        return false;
                    }
                    fastfile::ByteSpan bytes_input_value;
                    if (!packet.file_constant(read_1, bytes_input_value, operation_failure)) {
                        return false;
                    }
                    auto bytes = std::move(bytes_input_value);
                    for (const auto lane : lanes) {
                        float v = 0;
                        if (packed3) {
                            float read_2;
                            if (!packed(bytes, lane, read_2, operation_failure)) {
                                return false;
                            }
                            v = read_2;
                        } else {
                            v = half(std::uint16_t(bytes[lane * 2]) | (std::uint16_t(bytes[lane * 2 + 1]) << 8));
                        }
                        if (!std::isfinite(v)) {
                            operation_failure = invalid("native_input",
                                qcodex::localization::message(
                                    "message.material-layers.curve_local_numeric_operand_is_nonfinite"));
                            return false;
                        }
                    }
                    return true;
                };
                if (role_active(node, layer, 2)) {
                    if (!finite(2, true, {3, 4, 5}, operation_failure)) {
                        return false;
                    }
                }
                if (role_active(node, layer, 0) && (flags & (1u << 29))) {
                    if (!finite(3, false, {4, 5, 6}, operation_failure)) {
                        return false;
                    }
                }
                if (role_active(node, layer, 1) && (flags & (1u << 30))) {
                    if (!finite(4, false, {0, 1, 2}, operation_failure)) {
                        return false;
                    }
                }
                if ((flags & (1u << 18)) && (!layer || ((flags >> 2) & 3) != 3) &&
                    !std::isfinite(half((node.shape >> 22) << 5))) {
                    operation_failure = invalid("native_input",
                        qcodex::localization::message("message.material-layers.curve_retro_coefficient_is_nonfinite"));
                    return false;
                }
            }

            return true;
        }
        bool bank_source(const MaterialPacket &packet,
            std::uint8_t resource,
            std::span<const std::uint32_t> formats,
            std::optional<std::span<const asset::MaterialImage>> images,
            std::uint32_t &operation_output,
            MaterialError &operation_failure) {

            std::uint32_t image;
            if (!packet.texture(resource, image, operation_failure)) {
                return false;
            }

            if (image >= formats.size() || !formats[image]) {
                operation_failure = MaterialInputError(MaterialFailure::unresolved_source,
                    "sample_format",
                    qcodex::localization::message("message.material-layers.resolved_bank_image_format_is_uninspected"));
                return false;
            }
            if (!unit(formats[image])) {
                operation_failure = unsupported(qcodex::localization::message(
                    "message.material-layers.bank_image_has_no_implemented_finite_unit_sampling_format"));
                return false;
            }
            if (images) {
                if (image >= images->size()) {
                    operation_failure = MaterialInputError(MaterialFailure::unresolved_source,
                        "native_input",
                        qcodex::localization::message("message.material-layers.bank_image_metadata_unavailable"));
                    return false;
                }
                const auto &metadata = (*images)[image].description;
                if (!metadata.width || !metadata.height || metadata.depth != 1 || metadata.array_layers != 1 ||
                    metadata.dimension != asset::ImageDimension::d2) {
                    operation_failure = unsupported(qcodex::localization::message(
                        "message.material-layers.bank_image_has_an_unsupported_finite_unit_2d_sampling_domain"));
                    return false;
                }
            }
            operation_output = std::move(image);
            return true;
        }
        bool expect(const materials::Declaration &schema,
            std::string_view name,
            ParameterScalar scalar,
            std::size_t lanes,
            MaterialError &operation_failure) {

            const auto &params = materials::declarations::items(schema, "param");
            auto found = params.end();
            for (auto at = params.begin(); at != params.end(); ++at) {
                const materials::Declaration *name_field;
                if (diagnostics::Failure name_field_failure;
                    !materials::declarations::field((*at), "name", name_field, name_field_failure)) {
                    operation_failure = name_field_failure;
                    return false;
                }
                if (name_field->is_string() && name_field->get_string() == name) {
                    found = at;
                    break;
                }
            }
            if (found == params.end()) {
                operation_failure = config(
                    qcodex::localization::message("message.material-layers.destination_missing_from_program_abi"));
                return false;
            }
            const materials::Declaration *type_field;
            if (diagnostics::Failure type_field_failure;
                !materials::declarations::field((*found), "type", type_field, type_field_failure)) {
                operation_failure = type_field_failure;
                return false;
            }
            MaterialParameterShape type_input_value;
            if (!material_parameter_shape((*type_field), name, type_input_value, operation_failure)) {
                return false;
            }
            auto type = std::move(type_input_value);
            if (type.scalar != scalar || type.lanes != lanes) {
                operation_failure = config(qcodex::localization::message(
                    "message.material-layers.destination_scalar_or_width_differs_from_program_abi"));
                return false;
            }

            return true;
        }
    } // namespace
    bool material_curve_plan(const MaterialPacket &packet,
        const MaterialDemand &demand,
        std::span<const std::uint32_t> formats,
        MaterialCurvePlan &operation_output,
        MaterialError &operation_failure) {

        const auto count = demand.layer_count();
        const materials::Declaration *curve_field;
        if (diagnostics::Failure curve_field_failure;
            !materials::declarations::field(demand.contract(), "curve", curve_field, curve_field_failure)) {
            operation_failure = curve_field_failure;
            return false;
        }
        const materials::Declaration *layers_field;
        if (diagnostics::Failure layers_field_failure;
            !materials::declarations::field((*curve_field), "layers", layers_field, layers_field_failure)) {
            operation_failure = layers_field_failure;
            return false;
        }
        const auto capacity = (*layers_field).size();
        if (!count || count > capacity || capacity > 8) {
            operation_failure = MaterialInputError(MaterialFailure::unsupported_output_scope,
                "decode",
                qcodex::localization::message(
                    "message.material-layers.native_curve_loop_exceeds_compiled_shader_capacity"));
            return false;
        }
        MaterialCurvePlan plan;
        plan.layers.resize(count);
        for (std::uint32_t layer = 0; layer < count; ++layer) {
            std::array<std::uint32_t, 4> words_input_value;
            if (!demand.control_words(layer, words_input_value, operation_failure)) {
                return false;
            }
            auto words = std::move(words_input_value);
            plan.layers[layer].flags = words[0];
            plan.layers[layer].execution = words[1];
        }
        for (std::size_t layer = 1; layer < count; ++layer) {
            auto &c = plan.layers[layer];
            if (active(c) && fold(c) && weighted(c)) {
                c.curve_needed = true;
                if (cumulative(c)) {
                    for (std::size_t n = 0; n <= layer; ++n) {
                        plan.layers[n].curve_needed = true;
                    }
                }
                if (base_carry(c)) {
                    plan.layers[0].curve_needed = true;
                }
            }
        }
        for (std::size_t layer = 1; layer < count; ++layer) {
            if (plan.layers[layer].curve_needed && base_carry(plan.layers[layer])) {
                plan.layers[0].curve_needed = true;
            }
        }
        const auto known_unit =
            [&](std::size_t layer, std::size_t role, bool &operation_output, MaterialError &operation_failure) -> bool {
            std::uint8_t curve_field;
            if (!image_resource(layer, role, curve_field, operation_failure)) {
                return false;
            }
            std::optional<std::uint32_t> image_input_value;
            if (!packet.find_texture(curve_field, image_input_value, operation_failure)) {
                return false;
            }
            auto image = std::move(image_input_value);
            operation_output = image && *image < formats.size() && unit(formats[*image]);
            return true;
        };
        auto sum = Range::point(0);
        auto base = Range::point(1);
        for (std::uint32_t layer = 0; layer < count; ++layer) {
            auto &c = plan.layers[layer];
            auto value = Range::point(1);
            if (c.curve_needed || (active(c) && (!layer || fold(c)))) {
                std::uint8_t read_3;
                if (!constant_resource(layer, 1, read_3, operation_failure)) {
                    return false;
                }
                fastfile::ByteSpan read_4_input_value;
                if (!packet.scoped_constant(read_3, layer, read_4_input_value, operation_failure)) {
                    return false;
                }
                auto read_4 = std::move(read_4_input_value);
                std::uint32_t read_5;
                if (diagnostics::Failure read_5_failure;
                    !fastfile::u32(std::move(read_4), 12, read_5, read_5_failure)) {
                    operation_failure = read_5_failure;
                    return false;
                }
                c.shape = read_5;
            }
            if (c.curve_needed) {
                bool condition_read_8 = static_cast<bool>(!layer);
                if (condition_read_8) {
                    fastfile::ByteSpan read_6_input_value;
                    if (!packet.file_constant(8, read_6_input_value, operation_failure)) {
                        return false;
                    }
                    auto read_6 = std::move(read_6_input_value);
                    std::uint32_t read_7;
                    if (diagnostics::Failure read_7_failure;
                        !fastfile::u32(std::move(read_6), 8, read_7, read_7_failure)) {
                        operation_failure = read_7_failure;
                        return false;
                    }
                    condition_read_8 = static_cast<bool>(read_7 & (1u << 5));
                }
                if (condition_read_8) {
                    operation_failure = MaterialInputError(MaterialFailure::unsupported_output_scope,
                        "decode",
                        qcodex::localization::message(
                            "message.material-layers.curve_state_requires_an_unimplemented_object_plane_producer"));
                    return false;
                }

                bool read_9;
                if (!known_unit(layer, 6, read_9, operation_failure)) {
                    return false;
                }
                Range read_10;
                if (!curve_range(c, read_9, read_10, operation_failure)) {
                    return false;
                }
                value = std::move(read_10);
                c.constant = value.constant();
                if (!layer) {
                    base = value;
                }
                if (layer && base_carry(c)) {
                    std::array<float, 6> operands;
                    if (!state(packet, layer, operands, operation_failure)) {
                        return false;
                    }
                    if (!std::isfinite(operands[3]) || !std::isfinite(operands[4]) || !std::isfinite(operands[5])) {
                        operation_failure = invalid("decode",
                            qcodex::localization::message(
                                "message.material-layers.native_curve_carry_has_nonfinite_consumed_operands"));
                        return false;
                    }
                    const auto scaled = Range::point(operands[5]).mul(base);
                    const Range complement = {down(1.0f - scaled.max), up(1.0f - scaled.min)};
                    value = Range::point(operands[4]).mul(value).mul(complement).mul(Range::point(operands[3]));
                }
                sum = value.sum(sum);
            }
            const auto chosen = cumulative(c) ? sum : value;
            auto weight = weighted(c) ? chosen : Range{0, 1};
            bool read_11;
            if (!known_unit(layer, 5, read_11, operation_failure)) {
                return false;
            }
            bool condition_read_12 = static_cast<bool>(!read_11);
            if (condition_read_12) {
                condition_read_12 = static_cast<bool>(layer);
            }
            if (condition_read_12) {
                weight = {0, INFINITY};
            } else if (layer) {
                weight = weight.mul({0, 1});
            }

            if (layer && active(c) && fold(c) && view_weight(c)) {
                std::array<float, 6> operands;
                if (!state(packet, layer, operands, operation_failure)) {
                    return false;
                }
                if (!std::isfinite(operands[1]) || !std::isfinite(operands[2]) || operands[1] <= 0) {
                    operation_failure = invalid("decode",
                        qcodex::localization::message(
                            "message.material-layers.view_curve_requires_a_positive_finite_exponent_and_finite_gain"));
                    return false;
                }
                const auto viewed = weight.mul(Range::point(operands[2])).mul({0, 1});
                weight.max = std::isfinite(viewed.max) ? std::clamp(viewed.max, 0.0f, 1.0f) : 1;
            }
            c.body_possible =
                active(c) && (!layer || fold(c)) && (!layer || weight.max >= std::bit_cast<float>(0x3b808081u));
            if (c.body_possible && layer) {
                const auto selector = (c.flags >> 4) & 7;
                if (selector < 4) {
                    plan.colour_lanes[selector] = true;
                } else if (selector == 4 && layer < 4) {
                    plan.colour_lanes[layer] = true;
                }
            }
        }
        operation_output = std::move(plan);
        return true;
    }
    bool validate_material_curve_record(const MaterialPacket &packet,
        const MaterialDemand &demand,
        std::span<const std::uint32_t> formats,
        MaterialError &operation_failure) {

        if (demand.contract().contains("curve")) {
            MaterialCurvePlan read_1;
            if (!material_curve_plan(packet, demand, formats, read_1, operation_failure)) {
                return false;
            }
            if (!validate_curve(std::move(read_1), packet, demand, operation_failure)) {
                return false;
            }
        }
        return true;
    }
    bool validate_material_layer_plan(const materials::Declaration &schema,
        const materials::Declaration &contract,
        MaterialError &operation_failure) {

        const auto texture =
            [&](const materials::Declaration &slot, bool &operation_output, MaterialError &operation_failure) -> bool {
            for (const auto &field : materials::declarations::items(schema, "texture")) {
                const materials::Declaration *name_field;
                if (diagnostics::Failure name_field_failure;
                    !materials::declarations::field(field, "name", name_field, name_field_failure)) {
                    operation_failure = name_field_failure;
                    return false;
                }
                if (name_field->is_string() && slot.is_string() && name_field->get_string() == slot.get_string()) {
                    operation_output = bool(true);
                    return true;
                }
            }
            operation_output = bool(false);
            return true;
        };
        bool read_20;
        if (!has(contract, "layer_bank", read_20, operation_failure)) {
            return false;
        }
        if (read_20) {
            const materials::Declaration *layer_bank_field;
            if (diagnostics::Failure layer_bank_field_failure;
                !materials::declarations::field(contract, "layer_bank", layer_bank_field, layer_bank_field_failure)) {
                operation_failure = layer_bank_field_failure;
                return false;
            }
            const auto &bank = (*layer_bank_field);
            std::set<std::string> slots, maps;
            bool condition_read_6 = static_cast<bool>(table_rows(bank, "bank_slots").empty());
            if (!condition_read_6) {
                const materials::Declaration *bank_slots_field;
                if (diagnostics::Failure bank_slots_field_failure;
                    !materials::declarations::field(bank, "bank_slots", bank_slots_field, bank_slots_field_failure)) {
                    operation_failure = bank_slots_field_failure;
                    return false;
                }
                bool condition_read_5 = static_cast<bool>((*bank_slots_field).size() > 15);
                if (!condition_read_5) {
                    bool condition_read_4 = static_cast<bool>(table_rows(bank, "maps").empty());
                    if (!condition_read_4) {
                        bool read_3;
                        if (!has(contract, "curve", read_3, operation_failure)) {
                            return false;
                        }
                        condition_read_4 = static_cast<bool>(read_3);
                    }
                    condition_read_5 = static_cast<bool>(condition_read_4);
                }
                condition_read_6 = static_cast<bool>(condition_read_5);
            }
            if (condition_read_6) {
                operation_failure = config(qcodex::localization::message(
                    "message.material-layers.local_role_bank_does_not_fit_compiled_shader_interface"));
                return false;
            }

            const materials::Declaration *bank_bank_slots_field;
            if (diagnostics::Failure bank_bank_slots_field_failure; !materials::declarations::field(
                    bank, "bank_slots", bank_bank_slots_field, bank_bank_slots_field_failure)) {
                operation_failure = bank_bank_slots_field_failure;
                return false;
            }
            for (const auto &slot : bank_bank_slots_field->get_array()) {
                bool read_7;
                if (!texture(slot, read_7, operation_failure)) {
                    return false;
                }
                bool condition_read_9 = static_cast<bool>(!read_7);
                if (!condition_read_9) {
                    std::string read_8;
                    if (diagnostics::Failure read_8_failure;
                        !materials::declarations::scalar(slot, read_8, read_8_failure)) {
                        operation_failure = read_8_failure;
                        return false;
                    }
                    condition_read_9 = static_cast<bool>(!slots.insert(std::move(read_8)).second);
                }
                if (condition_read_9) {
                    operation_failure = config(
                        qcodex::localization::message("message.material-layers.invalid_local_bank_texture_slot"));
                    return false;
                }

                for (const auto *collection : {"local_images", "globals"}) {
                    for (const auto &input : table_rows(contract, collection)) {
                        const materials::Declaration *slot_field;
                        if (diagnostics::Failure slot_field_failure;
                            !materials::declarations::field(input, "slot", slot_field, slot_field_failure)) {
                            operation_failure = slot_field_failure;
                            return false;
                        }
                        if (serialization::equal_values(*slot_field, slot)) {
                            operation_failure = config(qcodex::localization::message(
                                "message.material-layers.local_bank_texture_is_also_declared_as_an_independent_image"));
                            return false;
                        }
                    }
                }
            }

            const materials::Declaration *maps_field;
            if (diagnostics::Failure maps_field_failure;
                !materials::declarations::field(bank, "maps", maps_field, maps_field_failure)) {
                operation_failure = maps_field_failure;
                return false;
            }
            for (const auto &map : maps_field->get_array()) {
                const materials::Declaration *param_field;
                if (diagnostics::Failure param_field_failure;
                    !materials::declarations::field(map, "param", param_field, param_field_failure)) {
                    operation_failure = param_field_failure;
                    return false;
                }
                std::string name;
                if (diagnostics::Failure name_failure;
                    !materials::declarations::scalar((*param_field), name, name_failure)) {
                    operation_failure = name_failure;
                    return false;
                }
                if (!expect(schema, name, ParameterScalar::u32, 1, operation_failure)) {
                    return false;
                }

                bool condition_read_15 = static_cast<bool>(!maps.insert(name).second);
                if (!condition_read_15) {
                    bool condition_read_14 = static_cast<bool>(table_rows(map, "roles").empty());
                    if (!condition_read_14) {
                        const materials::Declaration *roles_field;
                        if (diagnostics::Failure roles_field_failure;
                            !materials::declarations::field(map, "roles", roles_field, roles_field_failure)) {
                            operation_failure = roles_field_failure;
                            return false;
                        }
                        condition_read_14 = static_cast<bool>((*roles_field).size() > 8);
                    }
                    condition_read_15 = static_cast<bool>(condition_read_14);
                }
                if (condition_read_15) {
                    operation_failure =
                        config(qcodex::localization::message("message.material-layers.invalid_local_bank_role_map"));
                    return false;
                }

                const materials::Declaration *read_18;
                if (diagnostics::Failure read_18_failure;
                    !materials::declarations::field(map, "roles", read_18, read_18_failure)) {
                    operation_failure = read_18_failure;
                    return false;
                }
                for (const auto &role : read_18->get_array()) {
                    bool read_16;
                    if (!has(role, "resource", read_16, operation_failure)) {
                        return false;
                    }
                    bool read_17;
                    if (!has(role, "role", read_17, operation_failure)) {
                        return false;
                    }
                    if (read_16 != read_17) {
                        operation_failure = config(qcodex::localization::message(
                            "message.material-layers.bank_resource_and_consumer_must_be_declared_together"));
                        return false;
                    }
                }
            }
        }

        bool read_41;
        if (!has(contract, "curve", read_41, operation_failure)) {
            return false;
        }
        if (read_41) {
            const materials::Declaration *curve_field;
            if (diagnostics::Failure curve_field_failure;
                !materials::declarations::field(contract, "curve", curve_field, curve_field_failure)) {
                operation_failure = curve_field_failure;
                return false;
            }
            const auto &curve = (*curve_field);
            std::set<std::string> names;
            bool condition_read_33 = static_cast<bool>(table_rows(curve, "layers").empty());
            if (!condition_read_33) {
                const materials::Declaration *layers_field;
                if (diagnostics::Failure layers_field_failure;
                    !materials::declarations::field(curve, "layers", layers_field, layers_field_failure)) {
                    operation_failure = layers_field_failure;
                    return false;
                }
                bool condition_read_32 = static_cast<bool>((*layers_field).size() > 8);
                if (!condition_read_32) {
                    bool condition_read_31 = static_cast<bool>(table_rows(curve, "bank_slots").size() != 9);
                    if (!condition_read_31) {
                        std::string read_23;
                        if (diagnostics::Failure read_23_failure; !materials::declarations::optional(
                                contract, "geometry", std::string{}, read_23, read_23_failure)) {
                            operation_failure = read_23_failure;
                            return false;
                        }
                        bool condition_read_30 = static_cast<bool>(std::move(read_23) != "inspected_primary");
                        if (!condition_read_30) {
                            bool condition_read_29 = static_cast<bool>(!contract.contains("colors"));
                            if (!condition_read_29) {
                                const materials::Declaration *colors_field;
                                if (diagnostics::Failure colors_field_failure; !materials::declarations::field(
                                        contract, "colors", colors_field, colors_field_failure)) {
                                    operation_failure = colors_field_failure;
                                    return false;
                                }
                                bool condition_read_28 = static_cast<bool>(
                                    !serialization::equal_values((*colors_field), materials::Declaration("argb")));
                                if (!condition_read_28) {
                                    bool read_25;
                                    if (!has(contract, "layer_outputs", read_25, operation_failure)) {
                                        return false;
                                    }
                                    bool condition_read_27 = static_cast<bool>(read_25);
                                    if (!condition_read_27) {
                                        bool read_26;
                                        if (!has(contract, "uv_transform", read_26, operation_failure)) {
                                            return false;
                                        }
                                        condition_read_27 = static_cast<bool>(read_26);
                                    }
                                    condition_read_28 = static_cast<bool>(condition_read_27);
                                }
                                condition_read_29 = static_cast<bool>(condition_read_28);
                            }
                            condition_read_30 = static_cast<bool>(condition_read_29);
                        }
                        condition_read_31 = static_cast<bool>(condition_read_30);
                    }
                    condition_read_32 = static_cast<bool>(condition_read_31);
                }
                condition_read_33 = static_cast<bool>(condition_read_32);
            }
            if (condition_read_33) {
                operation_failure = config(qcodex::localization::message(
                    "message.material-layers.curve_interface_does_not_fit_compiled_source_bank_capabilities"));
                return false;
            }

            const materials::Declaration *bank_slots_field;
            if (diagnostics::Failure bank_slots_field_failure;
                !materials::declarations::field(curve, "bank_slots", bank_slots_field, bank_slots_field_failure)) {
                operation_failure = bank_slots_field_failure;
                return false;
            }
            for (const auto &slot : bank_slots_field->get_array()) {
                bool read_34;
                if (!texture(slot, read_34, operation_failure)) {
                    return false;
                }
                bool condition_read_36 = static_cast<bool>(!read_34);
                if (!condition_read_36) {
                    std::string read_35;
                    if (diagnostics::Failure read_35_failure;
                        !materials::declarations::scalar(slot, read_35, read_35_failure)) {
                        operation_failure = read_35_failure;
                        return false;
                    }
                    condition_read_36 = static_cast<bool>(!names.insert(std::move(read_35)).second);
                }
                if (condition_read_36) {
                    operation_failure =
                        config(qcodex::localization::message("message.material-layers.invalid_curve_bank_slot"));
                    return false;
                }
            }

            const materials::Declaration *read_40;
            if (diagnostics::Failure read_40_failure;
                !materials::declarations::field(curve, "layers", read_40, read_40_failure)) {
                operation_failure = read_40_failure;
                return false;
            }
            for (const auto &layer : read_40->get_array()) {
                for (const auto *key : {"words", "r86", "r87", "r88", "r89", "r91"}) {
                    const materials::Declaration *read_38;
                    if (diagnostics::Failure read_38_failure;
                        !materials::declarations::field(layer, key, read_38, read_38_failure)) {
                        operation_failure = read_38_failure;
                        return false;
                    }
                    std::string name;
                    if (diagnostics::Failure name_failure;
                        !materials::declarations::scalar((*read_38), name, name_failure)) {
                        operation_failure = name_failure;
                        return false;
                    }
                    if (!expect(schema, name, ParameterScalar::u32, 4, operation_failure)) {
                        return false;
                    }

                    if (!names.insert(name).second) {
                        operation_failure = config(qcodex::localization::message(
                            "message.material-layers.curve_record_destination_declared_twice"));
                        return false;
                    }
                }
                for (const auto *key : {"uv", "atlas_phase", "roles", "operations", "curve_value"}) {
                    const materials::Declaration *read_39;
                    if (diagnostics::Failure read_39_failure;
                        !materials::declarations::field(layer, key, read_39, read_39_failure)) {
                        operation_failure = read_39_failure;
                        return false;
                    }
                    std::string name;
                    if (diagnostics::Failure name_failure;
                        !materials::declarations::scalar((*read_39), name, name_failure)) {
                        operation_failure = name_failure;
                        return false;
                    }
                    if (!expect(schema,
                            name,
                            (std::string_view(key) == "roles" || std::string_view(key) == "operations")
                                ? ParameterScalar::u32
                                : ParameterScalar::f32,
                            std::string_view(key) == "uv" ? 4 : 1,
                            operation_failure)) {
                        return false;
                    }

                    if (!names.insert(name).second) {
                        operation_failure = config(qcodex::localization::message(
                            "message.material-layers.curve_derived_destination_declared_twice"));
                        return false;
                    }
                }
            }
        }

        return true;
    }
    bool project_material_layer_images(const MaterialPacket &packet,
        const MaterialDemand &demand,
        std::span<const std::uint32_t> formats,
        std::optional<std::span<const asset::MaterialImage>> document,
        NativeMaterialBindings &target,
        MaterialError &operation_failure) {

        const auto &contract = demand.contract();
        bool read_21;
        if (!has(contract, "curve", read_21, operation_failure)) {
            return false;
        }
        if (read_21) {
            const materials::Declaration *curve_field;
            if (diagnostics::Failure curve_field_failure;
                !materials::declarations::field(contract, "curve", curve_field, curve_field_failure)) {
                operation_failure = curve_field_failure;
                return false;
            }
            const auto &curve = (*curve_field);
            MaterialCurvePlan plan;
            if (!material_curve_plan(packet, demand, formats, plan, operation_failure)) {
                return false;
            }
            if (!validate_curve(plan, packet, demand, operation_failure)) {
                return false;
            }

            const materials::Declaration *bank_slots_field;
            diagnostics::Failure bank_slots_field_failure;
            if (!materials::declarations::field(curve, "bank_slots", bank_slots_field, bank_slots_field_failure)) {
                operation_failure = bank_slots_field_failure;
                return false;
            }
            std::vector<std::string> slots;
            if (diagnostics::Failure slots_failure;
                !materials::declarations::scalar((*bank_slots_field), slots, slots_failure)) {
                operation_failure = slots_failure;
                return false;
            }
            std::vector<std::uint32_t> aliases;
            for (std::size_t layer = 0; layer < plan.layers.size(); ++layer) {
                const auto &node = plan.layers[layer];
                const materials::Declaration *layers_field;
                diagnostics::Failure layers_field_failure;
                if (!materials::declarations::field(curve, "layers", layers_field, layers_field_failure)) {
                    operation_failure = layers_field_failure;
                    return false;
                }
                const materials::Declaration *read_4;
                diagnostics::Failure read_4_failure;
                if (!materials::declarations::field((*layers_field), layer, read_4, read_4_failure)) {
                    operation_failure = read_4_failure;
                    return false;
                }
                const auto &fields = (*read_4);
                const auto publish =
                    [&](const char *field, std::uint32_t relative, MaterialError &operation_failure) -> bool {
                    std::uint8_t curve_field;
                    if (!constant_resource(layer, relative, curve_field, operation_failure)) {
                        return false;
                    }
                    fastfile::ByteSpan bytes_input_value;
                    if (!packet.scoped_constant(
                            curve_field, static_cast<std::uint32_t>(layer), bytes_input_value, operation_failure)) {
                        return false;
                    }
                    auto bytes = std::move(bytes_input_value);
                    std::vector<std::uint32_t> values;
                    for (std::size_t n = 0; n < 4; ++n) {
                        std::uint32_t bank_slots_field;
                        if (diagnostics::Failure bank_slots_field_failure;
                            !fastfile::u32(bytes, n * 4, bank_slots_field, bank_slots_field_failure)) {
                            operation_failure = bank_slots_field_failure;
                            return false;
                        }
                        values.push_back(bank_slots_field);
                    }
                    const materials::Declaration *layers_field;
                    if (diagnostics::Failure layers_field_failure;
                        !materials::declarations::field(fields, field, layers_field, layers_field_failure)) {
                        operation_failure = layers_field_failure;
                        return false;
                    }
                    std::string read_4;
                    if (diagnostics::Failure read_4_failure;
                        !materials::declarations::scalar((*layers_field), read_4, read_4_failure)) {
                        operation_failure = read_4_failure;
                        return false;
                    }
                    target.params[std::move(read_4)] = std::move(values);
                    return true;
                };
                if (!publish("words", 0, operation_failure)) {
                    return false;
                }

                if (node.curve_needed || node.body_possible) {
                    if (!publish("r86", 1, operation_failure)) {
                        return false;
                    }
                }
                if (node.body_possible) {
                    if (role_active(node, layer, 2)) {
                        if (!publish("r87", 2, operation_failure)) {
                            return false;
                        }
                    }
                    if (role_active(node, layer, 0)) {
                        if (!publish("r88", 3, operation_failure)) {
                            return false;
                        }
                    }
                    if (!publish("r89", 4, operation_failure)) {
                        return false;
                    }
                }
                if ((node.curve_needed && layer && base_carry(node)) ||
                    (node.body_possible && layer && view_weight(node))) {
                    if (!publish("r91", 6, operation_failure)) {
                        return false;
                    }
                }
                const materials::Declaration *operations_field;
                if (diagnostics::Failure operations_field_failure;
                    !materials::declarations::field(fields, "operations", operations_field, operations_field_failure)) {
                    operation_failure = operations_field_failure;
                    return false;
                }
                std::string read_6;
                if (diagnostics::Failure read_6_failure;
                    !materials::declarations::scalar((*operations_field), read_6, read_6_failure)) {
                    operation_failure = read_6_failure;
                    return false;
                }
                target.params[std::move(read_6)] = std::vector<std::uint32_t>{std::uint32_t(node.curve_needed) |
                    (std::uint32_t(node.body_possible) << 1) | (std::uint32_t(node.constant.has_value()) << 2)};
                const materials::Declaration *curve_value_field;
                if (diagnostics::Failure curve_value_field_failure; !materials::declarations::field(
                        fields, "curve_value", curve_value_field, curve_value_field_failure)) {
                    operation_failure = curve_value_field_failure;
                    return false;
                }
                std::string read_8;
                if (diagnostics::Failure read_8_failure;
                    !materials::declarations::scalar((*curve_value_field), read_8, read_8_failure)) {
                    operation_failure = read_8_failure;
                    return false;
                }
                target.params[std::move(read_8)] = std::vector<float>{node.constant.value_or(1)};
                if (node.body_possible) {
                    MaterialLocalUv uv;
                    if (!material_local_uv(packet, demand, static_cast<std::uint32_t>(layer), uv, operation_failure)) {
                        return false;
                    }
                    const materials::Declaration *uv_field;
                    if (diagnostics::Failure uv_field_failure;
                        !materials::declarations::field(fields, "uv", uv_field, uv_field_failure)) {
                        operation_failure = uv_field_failure;
                        return false;
                    }
                    std::string read_10;
                    if (diagnostics::Failure read_10_failure;
                        !materials::declarations::scalar((*uv_field), read_10, read_10_failure)) {
                        operation_failure = read_10_failure;
                        return false;
                    }
                    target.params[std::move(read_10)] =
                        std::vector<float>{uv.scale[0], uv.scale[1], uv.offset[0], uv.offset[1]};
                    float phase = 0;
                    if (uv.atlas) {
                        std::uint8_t read_11;
                        if (!constant_resource(layer, 10, read_11, operation_failure)) {
                            return false;
                        }
                        fastfile::ByteSpan read_12_input_value;
                        if (!packet.file_constant(read_11, read_12_input_value, operation_failure)) {
                            return false;
                        }
                        auto read_12 = std::move(read_12_input_value);
                        std::uint32_t read_13;
                        if (diagnostics::Failure read_13_failure;
                            !fastfile::u32(std::move(read_12), 0, read_13, read_13_failure)) {
                            operation_failure = read_13_failure;
                            return false;
                        }
                        phase = half(read_13);
                    }
                    const materials::Declaration *atlas_phase_field;
                    if (diagnostics::Failure atlas_phase_field_failure; !materials::declarations::field(
                            fields, "atlas_phase", atlas_phase_field, atlas_phase_field_failure)) {
                        operation_failure = atlas_phase_field_failure;
                        return false;
                    }
                    std::string read_15;
                    if (diagnostics::Failure read_15_failure;
                        !materials::declarations::scalar((*atlas_phase_field), read_15, read_15_failure)) {
                        operation_failure = read_15_failure;
                        return false;
                    }
                    target.params[std::move(read_15)] = std::vector<float>{phase};
                }
                std::uint32_t packed_indices = 0;
                bool any_active = false;
                for (std::size_t role = 0; role < 7; ++role) {
                    const auto consumed = role_active(node, layer, role);
                    any_active = any_active || consumed;
                    std::uint32_t index = 15;
                    if (consumed) {
                        std::uint8_t read_16;
                        if (!image_resource(layer, role, read_16, operation_failure)) {
                            return false;
                        }
                        std::uint32_t read_17;
                        if (!bank_source(packet, read_16, formats, document, read_17, operation_failure)) {
                            return false;
                        }
                        std::uint32_t read_18;
                        if (!bind_material_bank_image(slots,
                                aliases,
                                read_17,
                                material::TextureView::native,
                                {},
                                target,
                                read_18,
                                operation_failure)) {
                            return false;
                        }

                        index = std::move(read_18);
                    }
                    packed_indices |= index << (4 * role);
                }
                const materials::Declaration *roles_field;
                if (diagnostics::Failure roles_field_failure;
                    !materials::declarations::field(fields, "roles", roles_field, roles_field_failure)) {
                    operation_failure = roles_field_failure;
                    return false;
                }
                std::string read_20;
                if (diagnostics::Failure read_20_failure;
                    !materials::declarations::scalar((*roles_field), read_20, read_20_failure)) {
                    operation_failure = read_20_failure;
                    return false;
                }
                target.params[std::move(read_20)] = std::vector<std::uint32_t>{any_active ? packed_indices : 0u};
            }
        }

        bool read_38;
        if (!has(contract, "layer_bank", read_38, operation_failure)) {
            return false;
        }
        if (read_38) {
            const materials::Declaration *layer_bank_field;
            if (diagnostics::Failure layer_bank_field_failure;
                !materials::declarations::field(contract, "layer_bank", layer_bank_field, layer_bank_field_failure)) {
                operation_failure = layer_bank_field_failure;
                return false;
            }
            const auto &bank = (*layer_bank_field);
            const materials::Declaration *bank_slots_field;
            if (diagnostics::Failure bank_slots_field_failure;
                !materials::declarations::field(bank, "bank_slots", bank_slots_field, bank_slots_field_failure)) {
                operation_failure = bank_slots_field_failure;
                return false;
            }
            std::vector<std::string> slots;
            if (diagnostics::Failure slots_failure;
                !materials::declarations::scalar((*bank_slots_field), slots, slots_failure)) {
                operation_failure = slots_failure;
                return false;
            }
            std::vector<std::uint32_t> aliases;
            const materials::Declaration *maps_field;
            if (diagnostics::Failure maps_field_failure;
                !materials::declarations::field(bank, "maps", maps_field, maps_field_failure)) {
                operation_failure = maps_field_failure;
                return false;
            }
            for (const auto &map : maps_field->get_array()) {
                std::uint32_t indices = 0;
                std::size_t lane = 0;
                const materials::Declaration *roles_field;
                if (diagnostics::Failure roles_field_failure;
                    !materials::declarations::field(map, "roles", roles_field, roles_field_failure)) {
                    operation_failure = roles_field_failure;
                    return false;
                }
                for (const auto &role : roles_field->get_array()) {
                    bool read_24;
                    if (!has(role, "role", read_24, operation_failure)) {
                        return false;
                    }
                    bool condition_read_29 = static_cast<bool>(read_24);
                    if (condition_read_29) {
                        unsigned int read_25;
                        if (diagnostics::Failure read_25_failure;
                            !materials::declarations::optional(role, "layer", 0u, read_25, read_25_failure)) {
                            operation_failure = read_25_failure;
                            return false;
                        }
                        const materials::Declaration *role_field;
                        if (diagnostics::Failure role_field_failure;
                            !materials::declarations::field(role, "role", role_field, role_field_failure)) {
                            operation_failure = role_field_failure;
                            return false;
                        }
                        std::string read_27;
                        if (diagnostics::Failure read_27_failure;
                            !materials::declarations::scalar((*role_field), read_27, read_27_failure)) {
                            operation_failure = read_27_failure;
                            return false;
                        }
                        bool read_28;
                        if (!demand.texture_active(
                                std::move(read_25), std::move(read_27), read_28, operation_failure)) {
                            return false;
                        }

                        condition_read_29 = static_cast<bool>(std::move(read_28));
                    }
                    const bool consumed = condition_read_29;
                    std::uint32_t index = 15;
                    if (consumed) {
                        const materials::Declaration *resource_field;
                        if (diagnostics::Failure resource_field_failure;
                            !materials::declarations::field(role, "resource", resource_field, resource_field_failure)) {
                            operation_failure = resource_field_failure;
                            return false;
                        }
                        std::uint8_t read_31;
                        if (diagnostics::Failure read_31_failure;
                            !materials::declarations::scalar((*resource_field), read_31, read_31_failure)) {
                            operation_failure = read_31_failure;
                            return false;
                        }
                        std::uint32_t read_32;
                        if (!bank_source(packet, read_31, formats, document, read_32, operation_failure)) {
                            return false;
                        }
                        std::uint32_t read_33;
                        if (!bind_material_bank_image(slots,
                                aliases,
                                read_32,
                                material::TextureView::native,
                                {},
                                target,
                                read_33,
                                operation_failure)) {
                            return false;
                        }

                        index = std::move(read_33);
                    }
                    indices |= index << (4 * lane++);
                }

                const materials::Declaration *param_field;
                if (diagnostics::Failure param_field_failure;
                    !materials::declarations::field(map, "param", param_field, param_field_failure)) {
                    operation_failure = param_field_failure;
                    return false;
                }
                std::string read_36;
                if (diagnostics::Failure read_36_failure;
                    !materials::declarations::scalar((*param_field), read_36, read_36_failure)) {
                    operation_failure = read_36_failure;
                    return false;
                }
                target.params[std::move(read_36)] = std::vector<std::uint32_t>{indices};
            }
        }

        return true;
    }
} // namespace qcodex::asset_readers::ff25::native
