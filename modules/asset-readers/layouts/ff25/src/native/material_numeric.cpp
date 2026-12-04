#include <qcodex/materials/declaration_values.hpp>
#include <qcodex/localization/message.hpp>
#include "material_numeric.hpp"
#include "geometry.hpp"
#include "material_words.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <set>

namespace qcodex::asset_readers::ff25::native {
    namespace {
        diagnostics::Failure config(localization::Text detail) {
            return diagnostics::Failure{"material_config_invalid", "native_numeric: " + detail};
        }
        MaterialInputError invalid(localization::Text detail) {
            return MaterialInputError(MaterialFailure::invalid_operand, "native_input", std::move(detail));
        }
        const materials::Declaration::array_t &table_rows(const materials::Declaration &j, const char *key) {
            return materials::declarations::items(j, key);
        }

        const materials::Declaration &table_object(const materials::Declaration &j, const char *key) {
            static const materials::Declaration empty = materials::Declaration::object_t{};
            return j.contains(key) ? j.at(key) : empty;
        }

        bool integer(const materials::Declaration &j,
            std::uint64_t maximum,
            std::uint32_t &operation_output,
            MaterialError &operation_failure) {
            std::uint32_t value;
            if (diagnostics::Failure value_failure; !materials::declarations::scalar(j, value, value_failure)) {
                operation_failure = value_failure;
                return false;
            }
            if (value > maximum) {
                operation_failure =
                    config(localization::message("message.material-numeric.integer_is_outside_its_declared_domain"));
                return false;
            }
            operation_output = value;
            return true;
        }

        std::optional<std::uint32_t> layer_of(std::uint8_t resource) {
            return resource >= 85 && resource < 129 ? std::optional{std::uint32_t(resource - 85) / 11} : std::nullopt;
        }
        bool field(const materials::Declaration &schema,
            const std::string &name,
            const materials::Declaration *&operation_output,
            MaterialError &operation_failure) {

            const auto &fields = materials::declarations::items(schema, "param");
            for (const auto &value : fields) {
                std::string candidate;
                if (diagnostics::Failure candidate_failure;
                    !materials::declarations::named(value, "name", candidate, candidate_failure)) {
                    operation_failure = candidate_failure;
                    return false;
                }
                if (candidate == name) {
                    operation_output = &value;
                    return true;
                }
            }
            operation_failure = config(
                localization::message("message.material-numeric.destination_is_absent_from_programme_abi", {name}));
            return false;
        }

        using Encoding = MaterialFloatEncoding;
        bool encoding(const materials::Declaration &j, Encoding &operation_output, MaterialError &operation_failure) {
            std::string name;
            if (diagnostics::Failure name_failure;
                !materials::declarations::optional(j, "encoding", std::string{"f32"}, name, name_failure)) {
                operation_failure = name_failure;
                return false;
            }
            if (name == "f32") {
                operation_output = Encoding::f32;
                return true;
            }
            if (name == "half") {
                operation_output = Encoding::half;
                return true;
            }
            if (name == "packed3") {
                operation_output = Encoding::packed3;
                return true;
            }
            if (name == "u8") {
                operation_output = Encoding::u8;
                return true;
            }
            if (name == "unorm8") {
                operation_output = Encoding::unorm8;
                return true;
            }
            if (name == "affine_unorm8_endpoint") {
                operation_output = Encoding::affine;
                return true;
            }
            operation_failure =
                config(qcodex::localization::message("message.material-numeric.unknown_native_float_encoding"));
            return false;
        }
        std::size_t lanes(Encoding value) {
            switch (value) {
            case Encoding::half:
                return 8;
            case Encoding::packed3:
                return 12;
            case Encoding::u8:
            case Encoding::unorm8:
                return 16;
            default:
                return 4;
            }
        }
        bool decode(fastfile::ByteSpan bytes,
            std::size_t lane,
            Encoding type,
            float &operation_output,
            MaterialError &operation_failure) {

            switch (type) {
            case Encoding::f32: {
                std::uint32_t read_2;
                if (diagnostics::Failure read_2_failure; !fastfile::u32(bytes, lane * 4, read_2, read_2_failure)) {
                    operation_failure = read_2_failure;
                    return false;
                }
                operation_output = std::bit_cast<float>(read_2);
                return true;
            }
            case Encoding::half: {
                operation_output = geometry::half(static_cast<std::uint16_t>(
                    std::uint16_t(bytes[lane * 2]) | (std::uint16_t(bytes[lane * 2 + 1]) << 8)));
                return true;
            }
            case Encoding::u8: {
                operation_output = static_cast<float>(bytes[lane]);
                return true;
            }
            case Encoding::unorm8: {
                operation_output = static_cast<float>(bytes[lane]) / 255.0f;
                return true;
            }
            case Encoding::affine: {
                operation_output =
                    (static_cast<float>(bytes[lane * 4]) + static_cast<float>(bytes[lane * 4 + 1])) / 255.0f;
                return true;
            }
            case Encoding::packed3: {
                std::uint32_t word;
                if (diagnostics::Failure word_failure; !fastfile::u32(bytes, lane / 3 * 4, word, word_failure)) {
                    operation_failure = word_failure;
                    return false;
                }
                const auto half = lane % 3 == 0 ? (word << 4) & 32752u
                    : lane % 3 == 1             ? (word >> 7) & 32752u
                                                : (word >> 22) << 5;
                operation_output = geometry::half(static_cast<std::uint16_t>(half));
                return true;
            }
            }
            operation_failure =
                config(qcodex::localization::message("message.material-numeric.unknown_native_float_encoding"));
            return false;
        }
        bool validate_lanes(const materials::Declaration &input, bool unique, MaterialError &operation_failure) {
            const materials::Declaration *lanes_field;
            if (diagnostics::Failure lanes_field_failure;
                !materials::declarations::field(input, "lanes", lanes_field, lanes_field_failure)) {
                operation_failure = lanes_field_failure;
                return false;
            }
            const auto &values = (*lanes_field);
            if (!values.is_array() || values.empty()) {
                operation_failure =
                    config(qcodex::localization::message("message.material-numeric.empty_numeric_operand_lanes"));
                return false;
            }
            std::set<std::uint32_t> seen;
            for (const auto &lane : values.get_array()) {
                Encoding read_2;
                if (!encoding(input, read_2, operation_failure)) {
                    return false;
                }
                std::uint32_t n;
                if (!integer(lane, lanes(std::move(read_2)) - 1, n, operation_failure)) {
                    return false;
                }
                if (unique && !seen.insert(n).second) {
                    operation_failure = config(
                        qcodex::localization::message("message.material-numeric.duplicate_numeric_operand_lane"));
                    return false;
                }
            }
            return true;
        }
        bool tests(const materials::Declaration &when,
            std::vector<materials::Declaration> &operation_output,
            MaterialError &operation_failure) {
            if (when.is_array()) {
                std::vector<materials::Declaration> read_1;
                if (diagnostics::Failure read_1_failure;
                    !materials::declarations::scalar(when, read_1, read_1_failure)) {
                    operation_failure = read_1_failure;
                    return false;
                }
                operation_output = std::move(read_1);
                return true;
            }
            operation_output = std::vector<materials::Declaration>{when};
            return true;
        }
        bool validate_condition(const materials::Declaration &when, MaterialError &operation_failure) {
            std::vector<materials::Declaration> all;
            if (!tests(when, all, operation_failure)) {
                return false;
            }
            if (all.empty()) {
                operation_failure =
                    config(qcodex::localization::message("message.material-numeric.empty_numeric_activation"));
                return false;
            }
            for (const auto &test : all) {
                const materials::Declaration *resource_field;
                if (diagnostics::Failure resource_field_failure;
                    !materials::declarations::field(test, "resource", resource_field, resource_field_failure)) {
                    operation_failure = resource_field_failure;
                    return false;
                }
                if (std::uint32_t validated_count;
                    !integer((*resource_field), 255, validated_count, operation_failure)) {
                    return false;
                }
                const materials::Declaration *word_field;
                if (diagnostics::Failure word_field_failure;
                    !materials::declarations::field(test, "word", word_field, word_field_failure)) {
                    operation_failure = word_field_failure;
                    return false;
                }
                if (std::uint32_t validated_count; !integer((*word_field), 3, validated_count, operation_failure)) {
                    return false;
                }
                if (test.contains("offset")) {
                    const materials::Declaration *offset_field;
                    if (diagnostics::Failure offset_field_failure;
                        !materials::declarations::field(test, "offset", offset_field, offset_field_failure)) {
                        operation_failure = offset_field_failure;
                        return false;
                    }
                    std::uint32_t operation_checked;
                    if (!integer((*offset_field), 0xffffffffu, operation_checked, operation_failure)) {
                        return false;
                    }
                }
                for (const auto *key : {"bits_set", "bits_any"}) {
                    if (test.contains(key)) {
                        const materials::Declaration *read_4;
                        if (diagnostics::Failure read_4_failure;
                            !materials::declarations::field(test, key, read_4, read_4_failure)) {
                            operation_failure = read_4_failure;
                            return false;
                        }
                        std::uint32_t operation_checked;
                        if (!integer((*read_4), 0xffffffffu, operation_checked, operation_failure)) {
                            return false;
                        }
                    }
                }
            }
            return true;
        }
        bool activated(const materials::Declaration &when,
            const MaterialPacket &packet,
            bool &operation_output,
            MaterialError &operation_failure) {
            bool active = true;

            std::vector<materials::Declaration> control_tests;
            if (!tests(when, control_tests, operation_failure)) {
                return false;
            }
            for (const auto &test : std::move(control_tests)) {
                std::optional<std::uint32_t> offset;
                if (test.contains("offset")) {
                    const materials::Declaration *offset_field;
                    if (diagnostics::Failure offset_field_failure;
                        !materials::declarations::field(test, "offset", offset_field, offset_field_failure)) {
                        operation_failure = offset_field_failure;
                        return false;
                    }
                    std::uint32_t read_2;
                    if (diagnostics::Failure read_2_failure;
                        !materials::declarations::scalar((*offset_field), read_2, read_2_failure)) {
                        operation_failure = read_2_failure;
                        return false;
                    }
                    offset = read_2;
                }
                // Every declared control is read, even after a previous test was false.
                const materials::Declaration *resource_field;
                if (diagnostics::Failure resource_field_failure;
                    !materials::declarations::field(test, "resource", resource_field, resource_field_failure)) {
                    operation_failure = resource_field_failure;
                    return false;
                }
                std::uint8_t resource;
                if (diagnostics::Failure resource_failure;
                    !materials::declarations::scalar((*resource_field), resource, resource_failure)) {
                    operation_failure = resource_failure;
                    return false;
                }
                fastfile::ByteSpan source;
                if (offset) {
                    fastfile::ByteSpan read_4_input_value;
                    if (!packet.file_constant(resource, read_4_input_value, operation_failure, *offset)) {
                        return false;
                    }
                    auto read_4 = std::move(read_4_input_value);
                    source = std::move(read_4);
                } else {
                    fastfile::ByteSpan read_5_input_value;
                    if (!packet.file_constant(resource, read_5_input_value, operation_failure)) {
                        return false;
                    }
                    auto read_5 = std::move(read_5_input_value);
                    source = std::move(read_5);
                }
                const materials::Declaration *word_field;
                if (diagnostics::Failure word_field_failure;
                    !materials::declarations::field(test, "word", word_field, word_field_failure)) {
                    operation_failure = word_field_failure;
                    return false;
                }
                std::size_t read_7;
                if (diagnostics::Failure read_7_failure;
                    !materials::declarations::scalar((*word_field), read_7, read_7_failure)) {
                    operation_failure = read_7_failure;
                    return false;
                }
                std::uint32_t value;
                if (diagnostics::Failure value_failure; !fastfile::u32(source, read_7 * 4, value, value_failure)) {
                    operation_failure = value_failure;
                    return false;
                }
                unsigned int set;
                if (diagnostics::Failure set_failure;
                    !materials::declarations::optional(test, "bits_set", 0u, set, set_failure)) {
                    operation_failure = set_failure;
                    return false;
                }
                unsigned int any;
                if (diagnostics::Failure any_failure;
                    !materials::declarations::optional(test, "bits_any", 0u, any, any_failure)) {
                    operation_failure = any_failure;
                    return false;
                }
                active = (((value & set) == set) && (!any || bool(value & any))) && active;
            }

            operation_output = std::move(active);
            return true;
        }
        bool domain(float value, const std::string &name, bool &operation_output, MaterialError &operation_failure) {

            if (!std::isfinite(value)) {
                operation_output = bool(false);
                return true;
            }
            if (name == "finite") {
                operation_output = bool(true);
                return true;
            }
            if (name == "positive") {
                operation_output = value > 0;
                return true;
            }
            if (name == "grid_dimension") {
                operation_output = value >= 2 && std::trunc(value) == value;
                return true;
            }
            if (name == "nonnegative") {
                operation_output = value >= 0;
                return true;
            }
            if (name == "negative") {
                operation_output = value < 0;
                return true;
            }
            if (name == "unit") {
                operation_output = value >= 0 && value <= 1;
                return true;
            }
            if (name == "open_unit") {
                operation_output = value > 0 && value < 1;
                return true;
            }
            if (name == "signed_integer_convertible") {
                operation_output = value >= -2147483648.0f && value < 2147483648.0f;
                return true;
            }
            operation_failure =
                config(qcodex::localization::message("message.material-numeric.unknown_float_operand_domain"));
            return false;
        }
        bool numeric(const materials::Declaration &input,
            const MaterialPacket &packet,
            const MaterialDemand &demand,
            std::uint32_t count,
            std::optional<std::vector<float>> &operation_output,
            MaterialError &operation_failure) {
            const materials::Declaration *layer_field;
            if (diagnostics::Failure layer_field_failure;
                !materials::declarations::field(input, "layer", layer_field, layer_field_failure)) {
                operation_failure = layer_field_failure;
                return false;
            }
            std::uint32_t layer;
            if (diagnostics::Failure layer_failure;
                !materials::declarations::scalar((*layer_field), layer, layer_failure)) {
                operation_failure = layer_failure;
                return false;
            }
            bool condition_read_3 = static_cast<bool>(layer >= count);
            if (!condition_read_3) {
                bool read_2;
                if (!demand.layer_active(layer, read_2, operation_failure)) {
                    return false;
                }

                condition_read_3 = static_cast<bool>(!std::move(read_2));
            }
            if (condition_read_3) {
                operation_output = std::optional<std::vector<float>>{};
                return true;
            }

            const materials::Declaration *consumer_field;
            if (diagnostics::Failure consumer_field_failure;
                !materials::declarations::field(input, "consumer", consumer_field, consumer_field_failure)) {
                operation_failure = consumer_field_failure;
                return false;
            }
            const auto &consumer = (*consumer_field);
            bool used = false;
            if (consumer.is_object() && consumer.contains("samples")) {
                const materials::Declaration *samples_field;
                if (diagnostics::Failure samples_field_failure;
                    !materials::declarations::field(consumer, "samples", samples_field, samples_field_failure)) {
                    operation_failure = samples_field_failure;
                    return false;
                }
                for (const auto &role : samples_field->get_array()) {
                    std::string read_5;
                    if (diagnostics::Failure read_5_failure;
                        !materials::declarations::scalar(role, read_5, read_5_failure)) {
                        operation_failure = read_5_failure;
                        return false;
                    }
                    bool read_6;
                    if (!demand.texture_active(layer, std::move(read_5), read_6, operation_failure)) {
                        return false;
                    }

                    if (std::move(read_6)) {
                        used = true;
                        break;
                    }
                }

            } else if (serialization::equal_values(consumer, materials::Declaration("colour"))) {
                bool read_8;
                if (!demand.texture_active(layer, "color", read_8, operation_failure)) {
                    return false;
                }

                used = std::move(read_8);
            } else if (serialization::equal_values(consumer, materials::Declaration("layer_colour"))) {
                used = true;
            } else if (serialization::equal_values(consumer, materials::Declaration("colour_remap"))) {
                bool read_10;
                if (!demand.texture_active(layer, "color", read_10, operation_failure)) {
                    return false;
                }

                if (std::move(read_10)) {
                    std::array<std::uint32_t, 4> read_9_input_value;
                    if (!demand.control_words(layer, read_9_input_value, operation_failure)) {
                        return false;
                    }
                    auto read_9 = std::move(read_9_input_value);
                    used = bool(std::move(read_9)[0] & (1u << 29));
                }

            } else if (serialization::equal_values(consumer, materials::Declaration("emission"))) {
                bool read_11;
                if (!demand.texture_active(layer, "emission", read_11, operation_failure)) {
                    return false;
                }

                used = std::move(read_11);
            } else {
                operation_failure =
                    config(qcodex::localization::message("message.material-numeric.unknown_numeric_consumer"));
                return false;
            }
            if (!used) {
                operation_output = std::optional<std::vector<float>>{};
                return true;
            }
            const materials::Declaration *resource_field;
            if (diagnostics::Failure resource_field_failure;
                !materials::declarations::field(input, "resource", resource_field, resource_field_failure)) {
                operation_failure = resource_field_failure;
                return false;
            }
            std::uint8_t read_13;
            if (diagnostics::Failure read_13_failure;
                !materials::declarations::scalar((*resource_field), read_13, read_13_failure)) {
                operation_failure = read_13_failure;
                return false;
            }
            fastfile::ByteSpan bytes_input_value;
            if (!packet.scoped_constant(read_13, layer, bytes_input_value, operation_failure)) {
                return false;
            }
            auto bytes = std::move(bytes_input_value);
            std::vector<float> result;
            const materials::Declaration *lanes_field;
            if (diagnostics::Failure lanes_field_failure;
                !materials::declarations::field(input, "lanes", lanes_field, lanes_field_failure)) {
                operation_failure = lanes_field_failure;
                return false;
            }
            for (const auto &lane : lanes_field->get_array()) {
                std::size_t read_14;
                if (diagnostics::Failure read_14_failure;
                    !materials::declarations::scalar(lane, read_14, read_14_failure)) {
                    operation_failure = read_14_failure;
                    return false;
                }
                Encoding read_15;
                if (!encoding(input, read_15, operation_failure)) {
                    return false;
                }
                float read_16;
                if (!decode(bytes, read_14, std::move(read_15), read_16, operation_failure)) {
                    return false;
                }
                float read_17;
                if (diagnostics::Failure read_17_failure;
                    !materials::declarations::optional(input, "scale", 1.0f, read_17, read_17_failure)) {
                    operation_failure = read_17_failure;
                    return false;
                }
                const auto value = read_16 * std::move(read_17);
                if (!std::isfinite(value)) {
                    operation_failure = invalid(qcodex::localization::message(
                        "message.material-numeric.consumed_numeric_operand_is_nonfinite"));
                    return false;
                }
                result.push_back(value);
            }

            operation_output = std::move(result);
            return true;
        }
        bool count_fields(const materials::Declaration &contract,
            std::vector<std::string> &operation_output,
            MaterialError &operation_failure) {

            std::vector<std::string> names;
            if (contract.contains("layer_count_param")) {
                const materials::Declaration *layer_count_param_field;
                if (diagnostics::Failure layer_count_param_field_failure; !materials::declarations::field(
                        contract, "layer_count_param", layer_count_param_field, layer_count_param_field_failure)) {
                    operation_failure = layer_count_param_field_failure;
                    return false;
                }
                std::string read_2;
                if (diagnostics::Failure read_2_failure;
                    !materials::declarations::scalar((*layer_count_param_field), read_2, read_2_failure)) {
                    operation_failure = read_2_failure;
                    return false;
                }
                names.push_back(std::move(read_2));
            }
            for (const auto &name : table_rows(contract, "layer_count_params")) {
                std::string read_3;
                if (diagnostics::Failure read_3_failure;
                    !materials::declarations::scalar(name, read_3, read_3_failure)) {
                    operation_failure = read_3_failure;
                    return false;
                }
                names.push_back(std::move(read_3));
            }
            operation_output = std::move(names);
            return true;
        }
        bool dielectric(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &demand,
            MaterialError &operation_failure) {

            float maximum = 0.035614367574453354f;
            const auto count = raw.gpu.layer_count;
            for (std::uint32_t layer = 0; layer < count; ++layer) {
                bool read_3;
                if (!demand.layer_active(layer, read_3, operation_failure)) {
                    return false;
                }

                if (!std::move(read_3)) {
                    continue;
                }
                std::array<std::uint32_t, 4> read_4_input_value;
                if (!demand.control_words(layer, read_4_input_value, operation_failure)) {
                    return false;
                }
                auto read_4 = std::move(read_4_input_value);
                const auto flags = std::move(read_4)[0];
                if (layer && (!(flags & (1u << 7)) || (flags & 3) != 0)) {
                    continue;
                }
                float current = 0.035614367574453354f;
                if (flags & (1u << 7)) {
                    const auto resource = 86ull + 11ull * layer;
                    if (resource > 255) {
                        operation_failure = invalid(qcodex::localization::message(
                            "message.material-numeric.reflectance_resource_overflows_native_namespace"));
                        return false;
                    }
                    fastfile::ByteSpan bytes_input_value;
                    if (!packet.scoped_constant(
                            static_cast<std::uint8_t>(resource), layer, bytes_input_value, operation_failure)) {
                        return false;
                    }
                    auto bytes = std::move(bytes_input_value);
                    current = (static_cast<float>(bytes[0]) + static_cast<float>(bytes[1])) * 0.003921568393707275f;
                    if (flags & (1u << 29)) {
                        if (resource + 2 > 255) {
                            operation_failure = invalid(qcodex::localization::message(
                                "message.material-numeric.reflectance_remap_resource_overflows_native_namespace"));
                            return false;
                        }
                        fastfile::ByteSpan remap_input_value;
                        if (!packet.scoped_constant(
                                static_cast<std::uint8_t>(resource + 2), layer, remap_input_value, operation_failure)) {
                            return false;
                        }
                        auto remap = std::move(remap_input_value);
                        const auto delta =
                            (static_cast<float>(remap[3]) - static_cast<float>(remap[7])) * 0.003921568859368563f;
                        const auto changed = std::clamp(current + delta, 0.0f, 1.0f);
                        current = flags & (1u << 12) ? (std::max)(current, changed) : changed;
                    }
                }
                maximum = layer ? (std::max)(maximum, current) : current;
            }
            if (maximum > 0.10000000149011612f) {
                operation_failure = MaterialInputError(MaterialFailure::unsupported_output_scope,
                    "dielectric_reflectance",
                    qcodex::localization::message(
                        "message.material-numeric.scalar_and_rgb_specular_outputs_require_an_unavailable_metallic_response"));
                return false;
            }

            return true;
        }
    } // namespace
    bool material_float_value(fastfile::ByteSpan bytes,
        std::size_t lane,
        MaterialFloatEncoding encoding,
        float &operation_output,
        MaterialError &operation_failure) {

        float read_1;
        if (!decode(bytes, lane, encoding, read_1, operation_failure)) {
            return false;
        }
        operation_output = read_1;
        return true;
    }
    bool validate_material_numeric_plan(const materials::Declaration &schema,
        const materials::Declaration &contract,
        MaterialError &operation_failure) {

        for (const auto &[name, resources] : table_object(contract, "register_banks").get_object()) {
            const materials::Declaration *read_1;
            if (!field(schema, name, read_1, operation_failure)) {
                return false;
            }
            const auto &destination = *read_1;
            const materials::Declaration *type_field;
            if (diagnostics::Failure type_field_failure;
                !materials::declarations::field(destination, "type", type_field, type_field_failure)) {
                operation_failure = type_field_failure;
                return false;
            }
            MaterialParameterShape shape_input_value;
            if (!material_parameter_shape((*type_field), name, shape_input_value, operation_failure)) {
                return false;
            }
            auto shape = std::move(shape_input_value);
            bool condition_read_6 = static_cast<bool>(shape.scalar != ParameterScalar::u32);
            if (!condition_read_6) {
                bool condition_read_5 = static_cast<bool>(shape.lanes != 1024);
                if (!condition_read_5) {
                    bool read_3;
                    if (diagnostics::Failure read_3_failure;
                        !materials::declarations::optional(destination, "editable", false, read_3, read_3_failure)) {
                        operation_failure = read_3_failure;
                        return false;
                    }
                    bool condition_read_4 = static_cast<bool>(std::move(read_3));
                    if (!condition_read_4) {
                        condition_read_4 = static_cast<bool>(resources.empty());
                    }
                    condition_read_5 = static_cast<bool>(condition_read_4);
                }
                condition_read_6 = static_cast<bool>(condition_read_5);
            }
            if (condition_read_6) {
                operation_failure = config(qcodex::localization::message(
                    "message.material-numeric.register_bank_requires_a_noneditable_256x4_u32_abi"));
                return false;
            }

            const materials::Declaration *default_field;
            if (diagnostics::Failure default_field_failure;
                !materials::declarations::field(destination, "default", default_field, default_field_failure)) {
                operation_failure = default_field_failure;
                return false;
            }
            const auto &defaults = (*default_field);
            if (defaults.is_array()) {
                if (defaults.size() != 1024) {
                    operation_failure = config(qcodex::localization::message(
                        "message.material-numeric.register_bank_default_has_wrong_width"));
                    return false;
                }
                for (const auto &word : defaults.get_array()) {
                    std::uint32_t read_8;
                    if (diagnostics::Failure failure; !materials::declarations::scalar(word, read_8, failure)) {
                        operation_failure = failure;
                        return false;
                    }
                    if (read_8 != 0) {
                        operation_failure = config(qcodex::localization::message(
                            "message.material-numeric.register_bank_default_is_not_zero"));
                        return false;
                    }
                }
            } else {
                std::uint32_t read_9;
                if (diagnostics::Failure failure; !materials::declarations::scalar(defaults, read_9, failure)) {
                    operation_failure = failure;
                    return false;
                }
                if (read_9 != 0) {
                    operation_failure = config(
                        qcodex::localization::message("message.material-numeric.register_bank_default_is_not_zero"));
                    return false;
                }
            }
            std::set<std::uint32_t> seen;
            for (const auto &resource : resources.get_array()) {
                std::uint32_t read_10;
                if (!integer(resource, 255, read_10, operation_failure)) {
                    return false;
                }
                if (!seen.insert(read_10).second) {
                    operation_failure = config(
                        qcodex::localization::message("message.material-numeric.duplicate_register_operand_demand"));
                    return false;
                }
            }
        }
        std::set<std::string> counts;

        std::vector<std::string> declared_count_fields;
        if (!count_fields(contract, declared_count_fields, operation_failure)) {
            return false;
        }
        for (const auto &name : std::move(declared_count_fields)) {
            const materials::Declaration *read_11;
            if (!field(schema, name, read_11, operation_failure)) {
                return false;
            }
            const materials::Declaration *type_field;
            if (diagnostics::Failure type_field_failure;
                !materials::declarations::field(*read_11, "type", type_field, type_field_failure)) {
                operation_failure = type_field_failure;
                return false;
            }
            MaterialParameterShape type_input_value;
            if (!material_parameter_shape((*type_field), name, type_input_value, operation_failure)) {
                return false;
            }
            auto type = std::move(type_input_value);
            if (!counts.insert(name).second || type.lanes != 1 ||
                (type.scalar != ParameterScalar::u32 && type.scalar != ParameterScalar::f32)) {
                operation_failure = config(qcodex::localization::message(
                    "message.material-numeric.layer_count_requires_distinct_u32_f32_scalar_destinations"));
                return false;
            }
        }

        for (const auto &[name, input] : table_object(contract, "numeric_fields").get_object()) {
            const materials::Declaration *resource_field;
            if (diagnostics::Failure resource_field_failure;
                !materials::declarations::field(input, "resource", resource_field, resource_field_failure)) {
                operation_failure = resource_field_failure;
                return false;
            }
            if (std::uint32_t validated_count; !integer((*resource_field), 255, validated_count, operation_failure)) {
                return false;
            }
            const materials::Declaration *layer_field;
            diagnostics::Failure layer_field_failure;
            if (!materials::declarations::field(input, "layer", layer_field, layer_field_failure)) {
                operation_failure = layer_field_failure;
                return false;
            }
            if (std::uint32_t validated_count;
                !integer((*layer_field), 0xffffffffu, validated_count, operation_failure)) {
                return false;
            }
            if (!validate_lanes(input, true, operation_failure)) {
                return false;
            }

            const materials::Declaration *read_15;
            if (!field(schema, name, read_15, operation_failure)) {
                return false;
            }
            const materials::Declaration *type_field;
            if (diagnostics::Failure type_field_failure;
                !materials::declarations::field(*read_15, "type", type_field, type_field_failure)) {
                operation_failure = type_field_failure;
                return false;
            }
            MaterialParameterShape type_input_value;
            if (!material_parameter_shape((*type_field), name, type_input_value, operation_failure)) {
                return false;
            }
            auto type = std::move(type_input_value);
            bool condition_read_26 = static_cast<bool>(type.scalar != ParameterScalar::f32);
            if (!condition_read_26) {
                const materials::Declaration *lanes_field;
                if (diagnostics::Failure lanes_field_failure;
                    !materials::declarations::field(input, "lanes", lanes_field, lanes_field_failure)) {
                    operation_failure = lanes_field_failure;
                    return false;
                }
                bool condition_read_25 = static_cast<bool>(type.lanes != (*lanes_field).size());
                if (!condition_read_25) {
                    float read_18;
                    if (diagnostics::Failure read_18_failure;
                        !materials::declarations::optional(input, "scale", 1.0f, read_18, read_18_failure)) {
                        operation_failure = read_18_failure;
                        return false;
                    }
                    bool condition_read_24 = static_cast<bool>(!std::isfinite(std::move(read_18)));
                    if (!condition_read_24) {
                        bool condition_read_23 = static_cast<bool>(contract.contains("layer_capacity"));
                        if (condition_read_23) {
                            const materials::Declaration *layer_field;
                            if (diagnostics::Failure layer_field_failure;
                                !materials::declarations::field(input, "layer", layer_field, layer_field_failure)) {
                                operation_failure = layer_field_failure;
                                return false;
                            }
                            std::uint32_t read_20;
                            if (diagnostics::Failure read_20_failure;
                                !materials::declarations::scalar((*layer_field), read_20, read_20_failure)) {
                                operation_failure = read_20_failure;
                                return false;
                            }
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
                            condition_read_23 = static_cast<bool>(read_20 >= read_22);
                        }
                        condition_read_24 = static_cast<bool>(condition_read_23);
                    }
                    condition_read_25 = static_cast<bool>(condition_read_24);
                }
                condition_read_26 = static_cast<bool>(condition_read_25);
            }
            if (condition_read_26) {
                operation_failure = config(qcodex::localization::message(
                    "message.material-numeric.numeric_projection_does_not_fit_its_compiled_interface"));
                return false;
            }
        }
        for (const auto &input : table_rows(contract, "floats")) {
            const materials::Declaration *resource_field;
            if (diagnostics::Failure resource_field_failure;
                !materials::declarations::field(input, "resource", resource_field, resource_field_failure)) {
                operation_failure = resource_field_failure;
                return false;
            }
            std::uint32_t operation_checked;
            if (!integer((*resource_field), 255, operation_checked, operation_failure)) {
                return false;
            }

            if (!validate_lanes(input, true, operation_failure)) {
                return false;
            }

            if (input.contains("when")) {
                const materials::Declaration *when_field;
                if (diagnostics::Failure when_field_failure;
                    !materials::declarations::field(input, "when", when_field, when_field_failure)) {
                    operation_failure = when_field_failure;
                    return false;
                }
                if (!validate_condition((*when_field), operation_failure)) {
                    return false;
                }
            }
        }

        return true;
    }
    bool validate_material_numeric_record(const material_evidence::MaterialSnapshot &raw,
        const MaterialPacket &packet,
        const MaterialDemand &demand,
        MaterialError &operation_failure) {

        const auto &contract = demand.contract();
        const auto count = demand.layer_count();
        bool condition_read_2 = static_cast<bool>(contract.contains("reflectance_input"));
        if (condition_read_2) {
            const materials::Declaration *reflectance_input_field;
            if (diagnostics::Failure reflectance_input_field_failure; !materials::declarations::field(
                    contract, "reflectance_input", reflectance_input_field, reflectance_input_field_failure)) {
                operation_failure = reflectance_input_field_failure;
                return false;
            }
            condition_read_2 = static_cast<bool>(
                serialization::equal_values((*reflectance_input_field), materials::Declaration("dielectric_unit")));
        }
        if (condition_read_2) {
            if (!dielectric(raw, packet, demand, operation_failure)) {
                return false;
            }
        }

        for (const auto &[name, input] : table_object(contract, "numeric_fields").get_object()) {
            std::optional<std::vector<float>> read_3;
            if (!numeric(input, packet, demand, count, read_3, operation_failure)) {
                return false;
            }
            (void)std::move(read_3);
        }

        return true;
    }
    bool validate_material_float_record(
        const MaterialPacket &packet, const MaterialDemand &demand, MaterialError &operation_failure) {

        const auto &contract = demand.contract();
        const auto count = demand.layer_count();
        for (const auto &input : table_rows(contract, "floats")) {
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
            const auto layer = layer_of(resource);
            bool condition_read_5 = static_cast<bool>(layer);
            if (condition_read_5) {
                bool condition_read_4 = static_cast<bool>(*layer >= count);
                if (!condition_read_4) {
                    bool condition_read_3 = static_cast<bool>(demand.guarded_layers());
                    if (condition_read_3) {
                        bool read_2;
                        if (!demand.layer_active(*layer, read_2, operation_failure)) {
                            return false;
                        }

                        condition_read_3 = static_cast<bool>(!std::move(read_2));
                    }
                    condition_read_4 = static_cast<bool>(condition_read_3);
                }
                condition_read_5 = static_cast<bool>(condition_read_4);
            }
            if (condition_read_5) {
                continue;
            }

            bool condition_read_8 = static_cast<bool>(input.contains("when"));
            if (condition_read_8) {
                const materials::Declaration *when_field;
                if (diagnostics::Failure when_field_failure;
                    !materials::declarations::field(input, "when", when_field, when_field_failure)) {
                    operation_failure = when_field_failure;
                    return false;
                }
                bool read_7;
                if (!activated((*when_field), packet, read_7, operation_failure)) {
                    return false;
                }
                condition_read_8 = static_cast<bool>(!read_7);
            }
            if (condition_read_8) {
                continue;
            }

            fastfile::ByteSpan bytes_input_value;
            if (!packet.file_constant(resource, bytes_input_value, operation_failure)) {
                return false;
            }
            auto bytes = std::move(bytes_input_value);
            Encoding type;
            if (!encoding(input, type, operation_failure)) {
                return false;
            }
            std::string name;
            if (diagnostics::Failure name_failure;
                !materials::declarations::optional(input, "domain", std::string{"finite"}, name, name_failure)) {
                operation_failure = name_failure;
                return false;
            }
            const materials::Declaration *lanes_field;
            if (diagnostics::Failure lanes_field_failure;
                !materials::declarations::field(input, "lanes", lanes_field, lanes_field_failure)) {
                operation_failure = lanes_field_failure;
                return false;
            }
            for (const auto &lane : lanes_field->get_array()) {
                std::size_t read_9;
                if (diagnostics::Failure read_9_failure;
                    !materials::declarations::scalar(lane, read_9, read_9_failure)) {
                    operation_failure = read_9_failure;
                    return false;
                }
                float read_10;
                if (!decode(bytes, read_9, type, read_10, operation_failure)) {
                    return false;
                }
                bool read_11;
                if (!domain(read_10, name, read_11, operation_failure)) {
                    return false;
                }
                if (!read_11) {
                    operation_failure = invalid(qcodex::localization::message(
                        "message.material-numeric.shader_float_operand_is_outside_its_declared_arithmetic_domain"));
                    return false;
                }
            }
        }

        return true;
    }
    bool project_material_numeric(const materials::Declaration &schema,
        const material_evidence::MaterialSnapshot &raw,
        const MaterialPacket &packet,
        const MaterialDemand &demand,
        NativeMaterialBindings &target,
        MaterialError &operation_failure) {

        const auto &contract = demand.contract();
        const auto count = raw.gpu.layer_count;
        for (const auto &[name, resources] : table_object(contract, "register_banks").get_object()) {
            std::vector<std::uint32_t> values(1024, 0);
            for (const auto &item : resources.get_array()) {
                std::uint8_t resource;
                if (diagnostics::Failure resource_failure;
                    !materials::declarations::scalar(item, resource, resource_failure)) {
                    operation_failure = resource_failure;
                    return false;
                }
                bool read_3;
                if (!demand.word_active(resource, read_3, operation_failure)) {
                    return false;
                }

                if (!std::move(read_3)) {
                    continue;
                }
                fastfile::ByteSpan bytes_input_value;
                if (!packet.file_constant(resource, bytes_input_value, operation_failure)) {
                    return false;
                }
                auto bytes = std::move(bytes_input_value);
                for (std::size_t lane = 0; lane < 4; ++lane) {
                    std::uint32_t read_4;
                    if (diagnostics::Failure read_4_failure; !fastfile::u32(bytes, lane * 4, read_4, read_4_failure)) {
                        operation_failure = read_4_failure;
                        return false;
                    }
                    values[std::size_t(resource) * 4 + lane] = read_4;
                }
            }
            target.params[name] = std::move(values);
        }
        if (!project_material_word_fields(schema, packet, demand, target, operation_failure)) {
            return false;
        }

        std::vector<std::string> destination_count_fields;
        if (!count_fields(contract, destination_count_fields, operation_failure)) {
            return false;
        }
        for (const auto &name : std::move(destination_count_fields)) {
            const materials::Declaration *read_5;
            if (!field(schema, name, read_5, operation_failure)) {
                return false;
            }
            const materials::Declaration *type_field;
            if (diagnostics::Failure type_field_failure;
                !materials::declarations::field(*read_5, "type", type_field, type_field_failure)) {
                operation_failure = type_field_failure;
                return false;
            }
            MaterialParameterShape type_input_value;
            if (!material_parameter_shape((*type_field), name, type_input_value, operation_failure)) {
                return false;
            }
            auto type = std::move(type_input_value);
            if (type.scalar == ParameterScalar::u32) {
                target.params[name] = std::vector<std::uint32_t>{count};
            } else {
                const auto value = static_cast<float>(count);
                if (static_cast<double>(value) != static_cast<double>(count)) {
                    operation_failure = invalid(qcodex::localization::message(
                        "message.material-numeric.native_layer_count_is_not_exactly_representable_by_this_float_abi"));
                    return false;
                }
                target.params[name] = std::vector<float>{value};
            }
        }

        if (!project_material_half_fields(packet, demand, target, operation_failure)) {
            return false;
        }
        for (const auto &[name, input] : table_object(contract, "numeric_fields").get_object()) {
            std::optional<std::vector<float>> read_7;
            if (!numeric(input, packet, demand, count, read_7, operation_failure)) {
                return false;
            }
            if (auto values = std::move(read_7)) {
                target.params[name] = std::move(*values);
            }
        }
        return project_material_uv_fields(schema, packet, demand, target, operation_failure);
    }
} // namespace qcodex::asset_readers::ff25::native
