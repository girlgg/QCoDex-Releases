#include <qcodex/materials/declaration_values.hpp>
#include <qcodex/localization/message.hpp>
#include "material_demand.hpp"
#include <qcodex/serialization/cbor_values.hpp>
#include "geometry.hpp"
#include <algorithm>

namespace qcodex::asset_readers::ff25::native {
    namespace {
        diagnostics::Failure config(localization::Text detail) {
            return {"material_config_invalid", "material_demand: " + detail};
        }
        bool choice(const materials::Declaration &object,
            const char *key,
            const char *fallback,
            std::initializer_list<std::string_view> allowed,
            std::string &operation_output,
            MaterialError &operation_failure) {
            std::decay_t<decltype(std::string(fallback))> value;
            if (diagnostics::Failure value_failure;
                !materials::declarations::optional(object, key, std::string(fallback), value, value_failure)) {
                operation_failure = value_failure;
                return false;
            }
            if (std::find(allowed.begin(), allowed.end(), value) == allowed.end()) {
                operation_failure = config("unknown " + std::string(key) + " value");
                return false;
            }
            operation_output = std::move(value);
            return true;
        }
        bool contains(const std::string &scope, std::uint32_t layer) {
            return scope == "layers" || (scope == "base" && layer == 0) || (scope == "later_layers" && layer > 0);
        }
    } // namespace
    bool material_selected_resource(std::uint8_t resource,
        std::uint32_t declared,
        std::uint32_t selected,
        bool texture,
        std::uint8_t &operation_output,
        MaterialError &operation_failure) {

        const auto first = texture ? 71ull : 85ull;
        const auto stride = texture ? 16ull : 11ull;
        const auto start = first + stride * declared;
        if (resource < start || resource - start >= stride) {
            operation_failure = config(qcodex::localization::message(
                "message.material-demand.selected_resource_is_outside_its_declared_layer_namespace"));
            return false;
        }
        const auto target = first + stride * selected + (resource - start);
        if (target > 255) {
            operation_failure = MaterialInputError(MaterialFailure::invalid_operand,
                "layer_selection",
                qcodex::localization::message("message.material-demand.selected_resource_exceeds_native_namespace"));
            return false;
        }
        operation_output = static_cast<std::uint8_t>(target);
        return true;
    }
    bool material_input_data(
        const std::optional<material::ProviderInputs> &inputs, materials::Declaration &output, MaterialError &failure) {
        if (!inputs) {
            output = materials::Declaration::object_t{};
            return true;
        }
        const auto &value = *inputs;
        if (value.identity.format.provider_id != "native" || value.format != "ff25.material-inputs" ||
            value.version != 1 || value.identity.format.family_id != "ff25.material" ||
            value.identity.format.format_version != "1" || value.identity.adapter_revision != "material-inputs-1") {
            failure = config(localization::message(
                "message.material-demand.input_contract_belongs_to_another_native_material_schema"));
            return false;
        }
        materials::Declaration candidate;
        constexpr glz::opts options{.format = glz::CBOR, .error_on_unknown_keys = false};
        const auto error = glz::read<options>(candidate, value.bytes);
        if (error || error.count != value.bytes.size() || !candidate.is_object()) {
            failure = config(localization::message("message.material-demand.input_contract_data_is_not_an_object"));
            return false;
        }
        output = std::move(candidate);
        return true;
    }
    bool MaterialDemand::initialize(
        const std::optional<material::ProviderInputs> &inputs, MaterialError &operation_failure) {

        materials::Declaration contract;
        if (!material_input_data(inputs, contract, operation_failure)) {
            return false;
        }
        input_contract = std::move(contract);
        this->layers = raw.gpu.layer_count;
        if (diagnostics::Failure control_failure; !materials::declarations::optional(
                input_contract, "layer_control_resource", std::uint8_t{85}, layer_control_resource, control_failure)) {
            operation_failure = control_failure;
            return false;
        }

        std::string read_1;
        if (!choice(input_contract,
                "layer_activation",
                "execution_enabled",
                {"execution_enabled", "nonzero_control_words", "auxiliary_colour"},
                read_1,
                operation_failure)) {
            return false;
        }
        activation = std::move(read_1);
        if (input_contract.contains("layer_execution_bit")) {
            std::uint32_t bit;
            if (diagnostics::Failure bit_failure;
                !materials::declarations::named(input_contract, "layer_execution_bit", bit, bit_failure)) {
                operation_failure = bit_failure;
                return false;
            }
            if (bit > 31) {
                operation_failure = config("layer_execution_bit: " +
                    localization::message("message.material-numeric.integer_is_outside_its_declared_domain"));
                return false;
            }
            execution_bit = bit;
        }

        if (input_contract.contains("surface_consumers")) {
            std::string read_2;
            if (!choice(input_contract,
                    "surface_consumers",
                    "",
                    {"local_six", "colour_normal_emission"},
                    read_2,
                    operation_failure)) {
                return false;
            }
            surface_demand = std::move(read_2);
        }
        if (input_contract.contains("transport")) {
            const materials::Declaration *transport_field;
            if (diagnostics::Failure transport_field_failure; !materials::declarations::field(
                    input_contract, "transport", transport_field, transport_field_failure)) {
                operation_failure = transport_field_failure;
                return false;
            }
            const auto &t = (*transport_field);
            if (std::string validated_text;
                !choice(t, "ready_scope", "layers", {"base", "layers"}, validated_text, operation_failure)) {
                return false;
            }
            if (std::string validated_text;
                !choice(t, "thickness", "", {"always_sampled", "prefix_selected"}, validated_text, operation_failure)) {
                return false;
            }
            if (std::string validated_text; !choice(t,
                    "mfp",
                    "",
                    {"unconsumed", "ready_back_lobe", "unavailable_ready_back_lobe"},
                    validated_text,
                    operation_failure)) {
                return false;
            }
            if (std::string validated_text; !choice(t,
                    "back",
                    "ready",
                    {"ready", "prefix_ready_or_diffuse", "prefix_ready"},
                    validated_text,
                    operation_failure)) {
                return false;
            }
        }
        if (input_contract.contains("weight_consumers")) {
            const materials::Declaration *weight_consumers_field;
            if (diagnostics::Failure weight_consumers_field_failure; !materials::declarations::field(
                    input_contract, "weight_consumers", weight_consumers_field, weight_consumers_field_failure)) {
                operation_failure = weight_consumers_field_failure;
                return false;
            }
            const auto &w = (*weight_consumers_field);
            if (std::string validated_text; !choice(w,
                    "base",
                    "unconsumed",
                    {"unconsumed", "always", "prefix_thickness"},
                    validated_text,
                    operation_failure)) {
                return false;
            }
            if (std::string validated_text;
                !choice(w, "later", "unconsumed", {"unconsumed", "local_surface"}, validated_text, operation_failure)) {
                return false;
            }
            if (std::string validated_text; !choice(w,
                    "operation",
                    "multiply",
                    {"multiply", "replace", "unavailable"},
                    validated_text,
                    operation_failure)) {
                return false;
            }
            if (std::string validated_text; !choice(w,
                    "instance_scale_scope",
                    "layers",
                    {"base", "later_layers", "layers"},
                    validated_text,
                    operation_failure)) {
                return false;
            }
        }
        return true;
    }

    bool MaterialDemand::words(
        std::uint32_t layer, std::array<std::uint32_t, 4> &operation_output, MaterialError &operation_failure) const {

        if (layer >= this->layers) {
            operation_failure = MaterialInputError(MaterialFailure::invalid_operand,
                "layer_control_words",
                qcodex::localization::message("message.material-demand.layer_ordinal_is_outside_the_current_packet"));
            return false;
        }
        if (const auto i = this->controls.find(layer); i != this->controls.end()) {
            operation_output = i->second;
            return true;
        }
        const auto resource = layer_control_resource + 11ull * layer;
        if (resource > 255) {
            operation_failure = MaterialInputError(MaterialFailure::invalid_operand,
                "layer_control_words",
                qcodex::localization::message("message.material-demand.native_control_resource_overflows_u8"));
            return false;
        }
        fastfile::ByteSpan bytes_input_value;
        if (!this->packet.scoped_constant(
                static_cast<std::uint8_t>(resource), layer, bytes_input_value, operation_failure)) {
            return false;
        }
        auto bytes = std::move(bytes_input_value);
        std::array<std::uint32_t, 4> result{};
        for (std::size_t n = 0; n < 4; ++n) {
            std::uint32_t read_1;
            if (diagnostics::Failure read_1_failure; !fastfile::u32(bytes, n * 4, read_1, read_1_failure)) {
                operation_failure = read_1_failure;
                return false;
            }
            result[n] = read_1;
        }
        this->controls.emplace(layer, result);
        operation_output = std::move(result);
        return true;
    }
    bool MaterialDemand::mean_free_path_nonzero(std::uint32_t layer, bool &output, MaterialError &failure) const {
        std::array<std::uint32_t, 4> control;
        if (!words(layer, control, failure)) {
            return false;
        }
        if (!active(control[0], control[1]) || !(control[0] & (1u << 16))) {
            output = false;
            return true;
        }
        const auto resource = 86ull + 11ull * layer;
        if (resource > 255) {
            failure = MaterialInputError(MaterialFailure::invalid_operand,
                "mean_free_path",
                "Layer coefficient resource exceeds the native namespace");
            return false;
        }
        fastfile::ByteSpan coefficients;
        if (!packet.scoped_constant(static_cast<std::uint8_t>(resource), layer, coefficients, failure)) {
            return false;
        }
        std::uint32_t packed_scale = 0;
        diagnostics::Failure decode_failure;
        if (!fastfile::u32(coefficients, 8, packed_scale, decode_failure)) {
            failure = decode_failure;
            return false;
        }
        // fb94 %1691..1693 and %2106..2109: byte2 times 2/255
        // precedes the sampled MFP lanes. A zero coefficient has no MFP contribution.
        output = ((packed_scale >> 16) & 255u) != 0;
        return true;
    }
    bool MaterialDemand::active(std::uint32_t flags, std::uint32_t execution) const {
        if (activation == "execution_enabled") {
            return execution & (1u << execution_bit);
        }
        return (flags | execution) != 0 && (activation != "auxiliary_colour" || !(execution & (1u << 23)));
    }
    bool MaterialDemand::layer_active(
        std::uint32_t layer, bool &operation_output, MaterialError &operation_failure) const {

        if (layer >= this->layers) {
            operation_output = bool(false);
            return true;
        }
        std::array<std::uint32_t, 4> control;
        if (!words(layer, control, operation_failure)) {
            return false;
        }
        operation_output = active(control[0], control[1]);
        return true;
    }
    bool MaterialDemand::emission(std::uint32_t layer, bool &operation_output, MaterialError &operation_failure) const {

        bool read_1;
        if (!layer_active(layer, read_1, operation_failure)) {
            return false;
        }
        if (!read_1) {
            operation_output = bool(false);
            return true;
        }

        std::array<std::uint32_t, 4> read_2;
        if (!words(layer, read_2, operation_failure)) {
            return false;
        }
        const auto flags = std::move(read_2)[0];
        if (!(flags & (1u << 9)) || (surface_demand == "local_six" && layer && ((flags & 3) > 1))) {
            operation_output = bool(false);
            return true;
        }
        if (!input_contract.contains("layer_outputs")) {
            operation_output = bool(true);
            return true;
        }
        const materials::Declaration *layer_outputs_field;
        if (diagnostics::Failure layer_outputs_field_failure; !materials::declarations::field(
                input_contract, "layer_outputs", layer_outputs_field, layer_outputs_field_failure)) {
            operation_failure = layer_outputs_field_failure;
            return false;
        }
        const auto &output = (*layer_outputs_field);
        if (!output.contains("later_emission")) {
            operation_output = bool(true);
            return true;
        }
        if (!layer) {
            bool read_4;
            if (diagnostics::Failure read_4_failure;
                !materials::declarations::optional(output, "emission", false, read_4, read_4_failure)) {
                operation_failure = read_4_failure;
                return false;
            }
            operation_output = std::move(read_4);
            return true;
        }
        const auto mode = flags & 3;
        const materials::Declaration *later_emission_field;
        if (diagnostics::Failure later_emission_field_failure; !materials::declarations::field(
                output, "later_emission", later_emission_field, later_emission_field_failure)) {
            operation_failure = later_emission_field_failure;
            return false;
        }
        const auto &operations = (*later_emission_field);
        operation_output = (mode == 0 &&
                               std::ranges::any_of(operations.get_array(),
                                   [&](const auto &value) {
            return value.is_string() && value.get_string() == "interpolate";
        })) ||
            (mode == 1 && std::ranges::any_of(operations.get_array(), [&](const auto &value) {
            return value.is_string() && value.get_string() == "modulate";
        }));
        return true;
    }
    bool MaterialDemand::surface(
        std::uint32_t layer, MaterialDemand::Surface &operation_output, MaterialError &operation_failure) const {

        bool read_1;
        if (!layer_active(layer, read_1, operation_failure)) {
            return false;
        }
        if (!read_1) {
            operation_output = Surface{};
            return true;
        }

        std::array<std::uint32_t, 4> read_2;
        if (!words(layer, read_2, operation_failure)) {
            return false;
        }
        const auto flags = std::move(read_2)[0];
        Surface result;
        if (surface_demand == "colour_normal_emission") {
            result.colour = bool(flags & (1u << 7));
            result.normal = bool(flags & (1u << 8));
            result.tint = result.colour && bool(flags & (1u << 12));
            bool read_3;
            if (!emission(layer, read_3, operation_failure)) {
                return false;
            }
            result.emission = read_3;
            operation_output = std::move(result);
            return true;
        }
        result.colour = bool(flags & (1u << 7)) && (!layer || (flags & 3) != 3);
        const bool auxiliary = !layer || ((flags >> 2) & 3) != 3;
        result.normal =
            bool(flags & (1u << 8)) && auxiliary && (!layer || bool(flags & ((1u << 25) | (1u << 26) | (1u << 27))));
        result.smoothness = result.normal && (!layer || bool(flags & (1u << 27)));
        result.tint = bool(flags & (1u << 12)) && (result.colour || (result.smoothness && bool(flags & (1u << 30))));
        bool read_4;
        if (!emission(layer, read_4, operation_failure)) {
            return false;
        }
        result.emission = read_4;
        result.frame = layer && result.normal && bool(flags & (1u << 25));
        operation_output = std::move(result);
        return true;
    }
    bool MaterialDemand::weight(std::uint32_t layer,
        std::optional<MaterialDemand::Weight> &operation_output,
        MaterialError &operation_failure) const {

        if (layer >= this->layers) {
            operation_output = std::optional<MaterialDemand::Weight>{};
            return true;
        }
        bool consumed = false;
        std::string operation = "multiply", scope = "layers";
        if (!input_contract.contains("weight_consumers")) {
            bool read_1;
            if (!layer_active(layer, read_1, operation_failure)) {
                return false;
            }
            consumed = read_1;
        } else {
            const materials::Declaration *weight_consumers_field;
            if (diagnostics::Failure weight_consumers_field_failure; !materials::declarations::field(
                    input_contract, "weight_consumers", weight_consumers_field, weight_consumers_field_failure)) {
                operation_failure = weight_consumers_field_failure;
                return false;
            }
            const auto &weights = (*weight_consumers_field);
            std::string read_3;
            if (diagnostics::Failure read_3_failure; !materials::declarations::optional(
                    weights, "operation", std::string{"multiply"}, read_3, read_3_failure)) {
                operation_failure = read_3_failure;
                return false;
            }
            operation = std::move(read_3);
            std::string read_4;
            if (diagnostics::Failure read_4_failure; !materials::declarations::optional(
                    weights, "instance_scale_scope", std::string{"layers"}, read_4, read_4_failure)) {
                operation_failure = read_4_failure;
                return false;
            }
            scope = std::move(read_4);
            if (layer) {
                std::string read_5;
                if (diagnostics::Failure read_5_failure; !materials::declarations::optional(
                        weights, "later", std::string{"unconsumed"}, read_5, read_5_failure)) {
                    operation_failure = read_5_failure;
                    return false;
                }
                if (std::move(read_5) == "local_surface") {
                    MaterialDemand::Surface current;
                    if (!surface(layer, current, operation_failure)) {
                        return false;
                    }
                    consumed = current.colour || current.normal || current.emission;
                }

            } else {
                std::string base;
                if (diagnostics::Failure base_failure; !materials::declarations::optional(
                        weights, "base", std::string{"unconsumed"}, base, base_failure)) {
                    operation_failure = base_failure;
                    return false;
                }
                if (base == "always") {
                    consumed = true;
                } else if (base == "prefix_thickness") {
                    fastfile::ByteSpan read_6_input_value;
                    if (!this->packet.scoped_constant(8, {}, read_6_input_value, operation_failure)) {
                        return false;
                    }
                    auto read_6 = std::move(read_6_input_value);
                    std::uint32_t read_7;
                    if (diagnostics::Failure read_7_failure;
                        !fastfile::u32(std::move(read_6), 4, read_7, read_7_failure)) {
                        operation_failure = read_7_failure;
                        return false;
                    }
                    consumed = read_7 & (1u << 22);
                }
            }
        }
        if (!consumed) {
            operation_output = std::optional<MaterialDemand::Weight>{};
            return true;
        }
        std::array<std::uint32_t, 4> control;
        if (!words(layer, control, operation_failure)) {
            return false;
        }
        const auto flags = control[0];
        const bool instance_scale = bool(flags & (1u << 28)) && contains(scope, layer);
        const bool initial = !(instance_scale && input_contract.contains("weight_consumers") && operation == "replace"),
                   mask = bool(flags & (1u << 10));
        operation_output = Weight{initial,
            mask,
            bool(flags & (1u << 11)),
            instance_scale,
            mask && bool(flags & (1u << 23)),
            initial && bool(control[1] & (1u << 9))};
        return true;
    }
    bool MaterialDemand::encoded_diffusion(bool &operation_output, MaterialError &operation_failure) const {

        fastfile::ByteSpan read_1_input_value;
        if (!this->packet.file_constant(8, read_1_input_value, operation_failure)) {
            return false;
        }
        auto read_1 = std::move(read_1_input_value);
        std::uint32_t read_2;
        if (diagnostics::Failure read_2_failure; !fastfile::u32(std::move(read_1), 4, read_2, read_2_failure)) {
            operation_failure = read_2_failure;
            return false;
        }
        operation_output = read_2 & (1u << 22);
        return true;
    }
    bool MaterialDemand::requires_record(bool &operation_output, MaterialError &operation_failure) const {

        for (const auto *key : {"layer_bank",
                 "reflectance_input",
                 "geometry",
                 "reflection_input",
                 "uv_transform",
                 "uv_arithmetic",
                 "uv_source",
                 "auxiliary_composition",
                 "diffusion_input",
                 "power_input",
                 "local_lobes",
                 "layer_outputs",
                 "side_consumers",
                 "weight_consumers",
                 "surface_consumers",
                 "layer_capacity",
                 "coverage_colour",
                 "curve",
                 "layer_count_param",
                 "opacity_output",
                 "scene_depth_response",
                 "bindless_texture_mix",
                 "albedo_diffusion",
                 "backface_tangent_flip"}) {
            bool condition_read_2 = static_cast<bool>(input_contract.contains(key));
            if (condition_read_2) {
                const materials::Declaration *read_1;
                if (diagnostics::Failure read_1_failure;
                    !materials::declarations::field(input_contract, key, read_1, read_1_failure)) {
                    operation_failure = read_1_failure;
                    return false;
                }
                condition_read_2 = static_cast<bool>(!(*read_1).is_null());
            }
            if (condition_read_2) {
                operation_output = bool(true);
                return true;
            }
        }
        for (const auto *key : {"source_coordinates", "source_frame", "depth_prepared"}) {
            bool read_3;
            if (diagnostics::Failure read_3_failure;
                !materials::declarations::optional(input_contract, key, false, read_3, read_3_failure)) {
                operation_failure = read_3_failure;
                return false;
            }
            if (std::move(read_3)) {
                operation_output = bool(true);
                return true;
            }
        }
        for (const auto *key : {"layer_count_params",
                 "vertex_sources",
                 "depth_vertex_sources",
                 "image_sources",
                 "words",
                 "register_banks",
                 "halves",
                 "floats",
                 "uv_fields",
                 "numeric_fields"}) {
            bool condition_read_5 = static_cast<bool>(input_contract.contains(key));
            if (condition_read_5) {
                const materials::Declaration *read_4;
                if (diagnostics::Failure read_4_failure;
                    !materials::declarations::field(input_contract, key, read_4, read_4_failure)) {
                    operation_failure = read_4_failure;
                    return false;
                }
                condition_read_5 = static_cast<bool>(!(*read_4).empty());
            }
            if (condition_read_5) {
                operation_output = bool(true);
                return true;
            }
        }
        if (input_contract.contains("local_images")) {
            const materials::Declaration *local_images_field;
            if (diagnostics::Failure local_images_field_failure; !materials::declarations::field(
                    input_contract, "local_images", local_images_field, local_images_field_failure)) {
                operation_failure = local_images_field_failure;
                return false;
            }
            for (const auto &image : local_images_field->get_array()) {
                bool read_6;
                if (diagnostics::Failure read_6_failure;
                    !materials::declarations::optional(image, "required", false, read_6, read_6_failure)) {
                    operation_failure = read_6_failure;
                    return false;
                }
                if (std::move(read_6)) {
                    operation_output = bool(true);
                    return true;
                }
            }
        }
        operation_output = bool(false);
        return true;
    }
    bool MaterialDemand::height_affine(
        std::uint32_t layer, bool &operation_output, MaterialError &operation_failure) const {

        bool condition_read_6 = static_cast<bool>(input_contract.contains("uv_transform"));
        if (condition_read_6) {
            const materials::Declaration *uv_transform_field;
            if (diagnostics::Failure uv_transform_field_failure; !materials::declarations::field(
                    input_contract, "uv_transform", uv_transform_field, uv_transform_field_failure)) {
                operation_failure = uv_transform_field_failure;
                return false;
            }
            bool condition_read_5 = static_cast<bool>(
                serialization::equal_values((*uv_transform_field), materials::Declaration("split_height_pass")));
            if (condition_read_5) {
                bool read_2;
                if (!texture_active(layer, "height", read_2, operation_failure)) {
                    return false;
                }
                bool condition_read_4 = static_cast<bool>(read_2);
                if (condition_read_4) {
                    std::array<std::uint32_t, 4> read_3;
                    if (!words(layer, read_3, operation_failure)) {
                        return false;
                    }
                    condition_read_4 = static_cast<bool>(bool(std::move(read_3)[1] & (1u << 6)));
                }
                condition_read_5 = static_cast<bool>(condition_read_4);
            }
            condition_read_6 = static_cast<bool>(condition_read_5);
        }
        operation_output = std::move(condition_read_6);
        return true;
    }
    bool MaterialDemand::local_uv_sampled(
        std::uint32_t layer, std::string_view role, bool &operation_output, MaterialError &operation_failure) const {

        bool read_1;
        if (!texture_active(layer, role, read_1, operation_failure)) {
            return false;
        }
        bool condition_read_4 = static_cast<bool>(read_1);
        if (condition_read_4) {
            bool condition_read_3 = static_cast<bool>(role == "height");
            if (condition_read_3) {
                bool read_2;
                if (!height_affine(layer, read_2, operation_failure)) {
                    return false;
                }
                condition_read_3 = static_cast<bool>(read_2);
            }
            condition_read_4 = static_cast<bool>(!(condition_read_3));
        }
        operation_output = std::move(condition_read_4);
        return true;
    }
    bool MaterialDemand::partition_layer(
        std::optional<std::uint32_t> &operation_output, MaterialError &operation_failure) const {

        fastfile::ByteSpan read_1_input_value;
        if (!this->packet.file_constant(8, read_1_input_value, operation_failure)) {
            return false;
        }
        auto read_1 = std::move(read_1_input_value);
        std::uint32_t read_2;
        if (diagnostics::Failure read_2_failure; !fastfile::u32(std::move(read_1), 0, read_2, read_2_failure)) {
            operation_failure = read_2_failure;
            return false;
        }
        const auto layer = ((read_2 >> 10) & 7) + 1;
        operation_output = layer < this->layers ? std::optional{layer} : std::nullopt;
        return true;
    }
    bool MaterialDemand::surface_controls(
        MaterialSurfaceControls &operation_output, MaterialError &operation_failure) const {

        fastfile::ByteSpan bytes_input_value;
        if (!this->packet.file_constant(8, bytes_input_value, operation_failure)) {
            return false;
        }
        auto bytes = std::move(bytes_input_value);
        std::uint32_t x;
        if (diagnostics::Failure x_failure; !fastfile::u32(bytes, 0, x, x_failure)) {
            operation_failure = x_failure;
            return false;
        }
        std::uint32_t y;
        if (diagnostics::Failure y_failure; !fastfile::u32(bytes, 4, y, y_failure)) {
            operation_failure = y_failure;
            return false;
        }
        const auto type = (x >> 7) & 7;
        operation_output = MaterialSurfaceControls{((x >> 10) & 7) + 1,
            type == 1,
            type == 1 || type == 3,
            type == 3,
            bool((x & ((1u << 19) | (1u << 20))) || (y & (1u << 23))),
            bool((x & (1u << 31)) || (y & 1)),
            bool(x & (1u << 17)),
            bool(y & (1u << 12)),
            bool(x & ((1u << 21) | (1u << 22))),
            bool(x & (1u << 27))};
        return true;
    }
    bool MaterialDemand::image_active(
        const materials::Declaration &declared, bool &operation_output, MaterialError &operation_failure) const {
        if (declared.contains("pixel_shader_keys")) {
            // pass_id 是原 technique 掩码位，紧凑表下标随 techset 变化。
            std::vector<std::string> keys;
            std::uint32_t pass_id;
            diagnostics::Failure declaration_failure;
            if (!materials::declarations::named(declared, "pixel_shader_keys", keys, declaration_failure) ||
                !materials::declarations::named(declared, "pass_id", pass_id, declaration_failure)) {
                operation_failure = declaration_failure;
                return false;
            }
            const material_evidence::Technique *pass;
            std::optional<std::string> pixel;
            if (!require_material_pass(raw, pass_id, pass, operation_failure) ||
                !material_shader_key(pass, "ps", pixel, operation_failure)) {
                return false;
            }
            if (!pixel || !std::ranges::contains(keys, *pixel)) {
                operation_output = false;
                return true;
            }
        }
        auto image = declared;
        if (image.contains("select_layer")) {
            const materials::Declaration *select_layer_field;
            if (diagnostics::Failure select_layer_field_failure; !materials::declarations::field(
                    image, "select_layer", select_layer_field, select_layer_field_failure)) {
                operation_failure = select_layer_field_failure;
                return false;
            }
            bool condition_read_2 = static_cast<bool>(
                !serialization::equal_values((*select_layer_field), materials::Declaration("partition_base")));
            if (!condition_read_2) {
                condition_read_2 = static_cast<bool>(image.contains("when"));
            }
            if (condition_read_2) {
                operation_failure =
                    config(qcodex::localization::message("message.material-demand.invalid_selected_image_activation"));
                return false;
            }

            std::optional<std::uint32_t> selected;
            if (!partition_layer(selected, operation_failure)) {
                return false;
            }
            if (!selected) {
                operation_output = bool(false);
                return true;
            }
            const materials::Declaration *resource_field;
            if (diagnostics::Failure resource_field_failure;
                !materials::declarations::field(image, "resource", resource_field, resource_field_failure)) {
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
                !materials::declarations::optional(image, "layer", 0u, read_5, read_5_failure)) {
                operation_failure = read_5_failure;
                return false;
            }
            std::uint8_t read_6;
            if (!material_selected_resource(read_4, std::move(read_5), *selected, true, read_6, operation_failure)) {
                return false;
            }
            image["resource"] = std::uint64_t(read_6);
            image["layer"] = std::uint64_t(*selected);
            image.get_object().erase("select_layer");
        }
        if (image.contains("layer")) {
            const materials::Declaration *layer_field;
            if (diagnostics::Failure layer_field_failure;
                !materials::declarations::field(image, "layer", layer_field, layer_field_failure)) {
                operation_failure = layer_field_failure;
                return false;
            }
            std::uint32_t layer;
            if (diagnostics::Failure layer_failure;
                !materials::declarations::scalar((*layer_field), layer, layer_failure)) {
                operation_failure = layer_failure;
                return false;
            }
            if (layer >= this->layers) {
                operation_output = bool(false);
                return true;
            }
            bool condition_read_11 = static_cast<bool>(image.contains("role"));
            if (condition_read_11) {
                const materials::Declaration *role_field;
                if (diagnostics::Failure role_field_failure;
                    !materials::declarations::field(image, "role", role_field, role_field_failure)) {
                    operation_failure = role_field_failure;
                    return false;
                }
                std::string read_9;
                if (diagnostics::Failure read_9_failure;
                    !materials::declarations::scalar((*role_field), read_9, read_9_failure)) {
                    operation_failure = read_9_failure;
                    return false;
                }
                bool read_10;
                if (!texture_active(layer, std::move(read_9), read_10, operation_failure)) {
                    return false;
                }
                condition_read_11 = static_cast<bool>(!read_10);
            }
            if (condition_read_11) {
                operation_output = bool(false);
                return true;
            }
        }
        if (!image.contains("when")) {
            operation_output = bool(true);
            return true;
        }
        const materials::Declaration *when_field;
        if (diagnostics::Failure when_field_failure;
            !materials::declarations::field(image, "when", when_field, when_field_failure)) {
            operation_failure = when_field_failure;
            return false;
        }
        const auto &condition = (*when_field);
        std::uint32_t minimum_layers;
        if (diagnostics::Failure read_failure;
            !materials::declarations::optional(condition, "minimum_layers", 0u, minimum_layers, read_failure)) {
            operation_failure = read_failure;
            return false;
        }
        if (this->layers < minimum_layers) {
            operation_output = false;
            return true;
        }
        const materials::Declaration *word_field;
        if (diagnostics::Failure word_field_failure;
            !materials::declarations::field(condition, "word", word_field, word_field_failure)) {
            operation_failure = word_field_failure;
            return false;
        }
        std::size_t word;
        if (diagnostics::Failure word_failure; !materials::declarations::scalar((*word_field), word, word_failure)) {
            operation_failure = word_failure;
            return false;
        }
        if (word >= 4) {
            operation_failure = config(
                qcodex::localization::message("message.material-demand.image_condition_word_outside_source_record"));
            return false;
        }
        const materials::Declaration *read_14;
        if (diagnostics::Failure read_14_failure;
            !materials::declarations::field(condition, "resource", read_14, read_14_failure)) {
            operation_failure = read_14_failure;
            return false;
        }
        std::uint8_t resource;
        if (diagnostics::Failure resource_failure;
            !materials::declarations::scalar((*read_14), resource, resource_failure)) {
            operation_failure = resource_failure;
            return false;
        }
        std::optional<std::uint32_t> named;
        if (condition.contains("offset")) {
            const materials::Declaration *offset_field;
            if (diagnostics::Failure offset_field_failure;
                !materials::declarations::field(condition, "offset", offset_field, offset_field_failure)) {
                operation_failure = offset_field_failure;
                return false;
            }
            std::uint32_t read_16;
            if (diagnostics::Failure read_16_failure;
                !materials::declarations::scalar((*offset_field), read_16, read_16_failure)) {
                operation_failure = read_16_failure;
                return false;
            }
            named = read_16;
        }
        fastfile::ByteSpan input_bytes;
        if (named) {
            fastfile::ByteSpan bytes_input_value;
            if (!this->packet.file_constant(resource, bytes_input_value, operation_failure, *named)) {
                return false;
            }
            auto bytes = std::move(bytes_input_value);
            input_bytes = bytes;
        } else {
            fastfile::ByteSpan bytes_input_value;
            if (!this->packet.file_constant(resource, bytes_input_value, operation_failure)) {
                return false;
            }
            auto bytes = std::move(bytes_input_value);
            input_bytes = bytes;
        }
        std::uint32_t value;
        if (diagnostics::Failure value_failure; !fastfile::u32(input_bytes, word * 4, value, value_failure)) {
            operation_failure = value_failure;
            return false;
        }
        unsigned int set;
        if (diagnostics::Failure set_failure;
            !materials::declarations::optional(condition, "bits_set", 0u, set, set_failure)) {
            operation_failure = set_failure;
            return false;
        }
        unsigned int any;
        if (diagnostics::Failure any_failure;
            !materials::declarations::optional(condition, "bits_any", 0u, any, any_failure)) {
            operation_failure = any_failure;
            return false;
        }
        operation_output = (value & set) == set && (!any || bool(value & any));
        return true;
    }
    bool MaterialDemand::coverage_kind(
        std::optional<std::uint32_t> &operation_output, MaterialError &operation_failure) const {

        const material_evidence::Technique *read_1;
        if (!material_prepass(this->raw, read_1, operation_failure)) {
            return false;
        }

        const auto *depth = std::move(read_1);
        std::optional<std::string> pixel_input_value;
        if (!material_shader_key(depth, "ps", pixel_input_value, operation_failure)) {
            return false;
        }
        auto pixel = std::move(pixel_input_value);
        if (!pixel || !input_contract.contains("coverage")) {
            operation_output = std::optional<std::uint32_t>{};
            return true;
        }
        const materials::Declaration *coverage_field;
        if (diagnostics::Failure coverage_field_failure;
            !materials::declarations::field(input_contract, "coverage", coverage_field, coverage_field_failure)) {
            operation_failure = coverage_field_failure;
            return false;
        }
        for (const auto &candidate : coverage_field->get_array()) {
            const materials::Declaration *shader_field;
            if (diagnostics::Failure shader_field_failure;
                !materials::declarations::field(candidate, "shader", shader_field, shader_field_failure)) {
                operation_failure = shader_field_failure;
                return false;
            }
            if (shader_field->is_string() && shader_field->get_string() == *pixel) {
                if (candidate.contains("vertex")) {
                    std::optional<std::string> vertex_input_value;
                    if (!material_shader_key(depth, "vs", vertex_input_value, operation_failure)) {
                        return false;
                    }
                    auto vertex = std::move(vertex_input_value);
                    bool condition_read_3 = static_cast<bool>(!vertex);
                    if (!condition_read_3) {
                        const materials::Declaration *vertex_field;
                        if (diagnostics::Failure vertex_field_failure;
                            !materials::declarations::field(candidate, "vertex", vertex_field, vertex_field_failure)) {
                            operation_failure = vertex_field_failure;
                            return false;
                        }
                        condition_read_3 =
                            static_cast<bool>(!vertex_field->is_string() || vertex_field->get_string() != *vertex);
                    }
                    if (condition_read_3) {
                        continue;
                    }
                }
                if (input_contract.contains("globals")) {
                    const materials::Declaration *globals_field;
                    if (diagnostics::Failure globals_field_failure; !materials::declarations::field(
                            input_contract, "globals", globals_field, globals_field_failure)) {
                        operation_failure = globals_field_failure;
                        return false;
                    }
                    for (const auto &image : globals_field->get_array()) {
                        materials::Declaration read_4;
                        if (diagnostics::Failure read_4_failure; !materials::declarations::optional(
                                image, "owner", materials::Declaration("main"), read_4, read_4_failure)) {
                            operation_failure = read_4_failure;
                            return false;
                        }
                        if ((read_4.is_string() && read_4.get_string() == "depth")) {
                            std::uint32_t resource;
                            if (diagnostics::Failure resource_failure;
                                !materials::declarations::named(image, "resource", resource, resource_failure)) {
                                operation_failure = resource_failure;
                                return false;
                            }
                            if (qcodex::asset_readers::ff25::native::MaterialError required_failure;
                                !require_material_code_image(*depth, resource, required_failure)) {
                                if (std::holds_alternative<MaterialInputError>(required_failure)) {
                                    operation_output = std::optional<std::uint32_t>{};
                                    return true;
                                }
                                operation_failure = std::get<diagnostics::Failure>(required_failure);
                                return false;
                            }
                        }
                    }
                }
                const materials::Declaration *kind_field;
                if (diagnostics::Failure kind_field_failure;
                    !materials::declarations::field(candidate, "kind", kind_field, kind_field_failure)) {
                    operation_failure = kind_field_failure;
                    return false;
                }
                std::uint32_t read_7;
                if (diagnostics::Failure read_7_failure;
                    !materials::declarations::scalar((*kind_field), read_7, read_7_failure)) {
                    operation_failure = read_7_failure;
                    return false;
                }
                operation_output = read_7;
                return true;
            }
        }

        operation_output = std::optional<std::uint32_t>{};
        return true;
    }
    bool MaterialDemand::uv_consumed(
        std::uint32_t layer, bool &operation_output, MaterialError &operation_failure) const {

        std::string scope;
        if (!choice(
                input_contract, "uv_scope", "layers", {"base", "later_layers", "layers"}, scope, operation_failure)) {
            return false;
        }
        bool condition_read_3 = static_cast<bool>(!contains(scope, layer));
        if (!condition_read_3) {
            bool condition_read_2 = static_cast<bool>(guarded_layers());
            if (condition_read_2) {
                bool read_1;
                if (!layer_active(layer, read_1, operation_failure)) {
                    return false;
                }
                condition_read_2 = static_cast<bool>(!read_1);
            }
            condition_read_3 = static_cast<bool>(condition_read_2);
        }
        if (condition_read_3) {
            operation_output = bool(false);
            return true;
        }

        if (!input_contract.contains("uv_samples")) {
            operation_output = bool(true);
            return true;
        }
        bool used = false;
        const materials::Declaration *uv_samples_field;
        if (diagnostics::Failure uv_samples_field_failure;
            !materials::declarations::field(input_contract, "uv_samples", uv_samples_field, uv_samples_field_failure)) {
            operation_failure = uv_samples_field_failure;
            return false;
        }
        for (const auto &sample : uv_samples_field->get_array()) {
            bool current = false;
            if (sample.is_string()) {
                std::string read_4;
                if (diagnostics::Failure read_4_failure;
                    !materials::declarations::scalar(sample, read_4, read_4_failure)) {
                    operation_failure = read_4_failure;
                    return false;
                }
                bool read_5;
                if (!local_uv_sampled(layer, std::move(read_4), read_5, operation_failure)) {
                    return false;
                }
                current = read_5;
            } else {
                const materials::Declaration *layer_field;
                if (diagnostics::Failure layer_field_failure;
                    !materials::declarations::field(sample, "layer", layer_field, layer_field_failure)) {
                    operation_failure = layer_field_failure;
                    return false;
                }
                if (materials::declarations::builtin<std::uint32_t>(*layer_field) != layer) {
                    continue;
                }

                if (!input_contract.contains("local_images")) {
                    operation_failure = config(qcodex::localization::message(
                        "message.material-demand.uv_sample_slot_has_no_input_declaration"));
                    return false;
                }
                const materials::Declaration *local_images_field;
                if (diagnostics::Failure local_images_field_failure; !materials::declarations::field(
                        input_contract, "local_images", local_images_field, local_images_field_failure)) {
                    operation_failure = local_images_field_failure;
                    return false;
                }
                const auto &sources = (*local_images_field);
                auto found = sources.get_array().end();
                const materials::Declaration *slot_field;
                diagnostics::Failure slot_field_failure;
                if (!materials::declarations::field(sample, "slot", slot_field, slot_field_failure)) {
                    operation_failure = slot_field_failure;
                    return false;
                }
                const auto &slot = (*slot_field);
                for (auto at = sources.get_array().begin(); at != sources.get_array().end(); ++at) {
                    const materials::Declaration *slot_field;
                    if (diagnostics::Failure slot_field_failure;
                        !materials::declarations::field((*at), "slot", slot_field, slot_field_failure)) {
                        operation_failure = slot_field_failure;
                        return false;
                    }
                    if (serialization::equal_values(*slot_field, slot)) {
                        found = at;
                        break;
                    }
                }
                if (found == sources.get_array().end()) {
                    operation_failure = config(qcodex::localization::message(
                        "message.material-demand.uv_sample_slot_has_no_input_declaration"));
                    return false;
                }
                bool read_13;
                if (!image_active(*found, read_13, operation_failure)) {
                    return false;
                }
                if (read_13) {
                    bool read_10;
                    if (diagnostics::Failure read_10_failure; !materials::declarations::optional(
                            (*found), "coverage_only", false, read_10, read_10_failure)) {
                        operation_failure = read_10_failure;
                        return false;
                    }
                    bool condition_read_12 = static_cast<bool>(!std::move(read_10));
                    if (!condition_read_12) {
                        std::optional<std::uint32_t> read_11;
                        if (!coverage_kind(read_11, operation_failure)) {
                            return false;
                        }
                        condition_read_12 = static_cast<bool>(std::move(read_11).has_value());
                    }
                    if (condition_read_12) {
                        current = true;
                    }
                }
            }
            used = current || used;
        }

        operation_output = std::move(used);
        return true;
    }
    bool MaterialDemand::atlas_phase(
        std::uint32_t layer, bool &operation_output, MaterialError &operation_failure) const {

        bool condition_read_2 = static_cast<bool>(layer >= this->layers);
        if (!condition_read_2) {
            bool read_1;
            if (!layer_active(layer, read_1, operation_failure)) {
                return false;
            }
            condition_read_2 = static_cast<bool>(!read_1);
        }
        if (condition_read_2) {
            operation_output = bool(false);
            return true;
        }

        const auto resource = 86ull + 11ull * layer;
        if (resource > 255) {
            operation_failure = MaterialInputError(MaterialFailure::invalid_operand,
                "atlas_phase_consumed",
                qcodex::localization::message("message.material-demand.atlas_resource_overflows_native_namespace"));
            return false;
        }
        fastfile::ByteSpan bytes_input_value;
        if (!this->packet.scoped_constant(
                static_cast<std::uint8_t>(resource), layer, bytes_input_value, operation_failure)) {
            return false;
        }
        auto bytes = std::move(bytes_input_value);
        operation_output = bytes[2] > 1 || bytes[3] > 1;
        return true;
    }
    bool MaterialDemand::word_active(
        std::uint8_t resource, bool &operation_output, MaterialError &operation_failure) const {

        if (resource < 85 || resource >= 129) {
            operation_output = bool(true);
            return true;
        }
        const auto layer = std::uint32_t(resource - 85) / 11;
        if (layer >= this->layers) {
            operation_output = bool(false);
            return true;
        }
        bool condition_read_3 = static_cast<bool>(guarded_layers());
        if (condition_read_3) {
            bool condition_read_2 = static_cast<bool>((resource - 85) % 11 != 0);
            if (condition_read_2) {
                bool read_1;
                if (!layer_active(layer, read_1, operation_failure)) {
                    return false;
                }
                condition_read_2 = static_cast<bool>(!read_1);
            }
            condition_read_3 = static_cast<bool>(condition_read_2);
        }
        if (condition_read_3) {
            operation_output = bool(false);
            return true;
        }

        if (input_contract.contains("transport") && (resource - 85) % 11 == 2) {
            std::array<std::uint32_t, 4> read_4;
            if (!words(layer, read_4, operation_failure)) {
                return false;
            }
            const auto flags = std::move(read_4)[0];
            const std::vector<MaterialDemand::Transport> *read_5;
            if (!transport(read_5, operation_failure)) {
                return false;
            }
            const auto &d = (*std::move(read_5))[layer];
            operation_output =
                d.ready || d.thickness || bool(flags & ((1u << 9) | (1u << 15) | (1u << 17) | (1u << 18)));
            return true;
        }
        operation_output = bool(true);
        return true;
    }
    bool MaterialDemand::transport(
        const std::vector<MaterialDemand::Transport> *&operation_output, MaterialError &operation_failure) const {

        if (transport_demand) {
            operation_output = &*transport_demand;
            return true;
        }
        if (!input_contract.contains("transport")) {
            operation_failure =
                config(qcodex::localization::message("message.material-demand.transport_consumer_scope_unavailable"));
            return false;
        }
        const materials::Declaration *transport_field;
        if (diagnostics::Failure transport_field_failure;
            !materials::declarations::field(input_contract, "transport", transport_field, transport_field_failure)) {
            operation_failure = transport_field_failure;
            return false;
        }
        const auto &consumer = (*transport_field);
        std::string back;
        if (diagnostics::Failure back_failure;
            !materials::declarations::optional(consumer, "back", std::string{"ready"}, back, back_failure)) {
            operation_failure = back_failure;
            return false;
        }
        bool condition_read_3 = static_cast<bool>(back == "prefix_ready_or_diffuse");
        if (condition_read_3) {
            bool read_2;
            if (!encoded_diffusion(read_2, operation_failure)) {
                return false;
            }
            condition_read_3 = static_cast<bool>(!read_2);
        }
        const bool diffuse = condition_read_3;
        bool condition_read_5 = static_cast<bool>(back != "prefix_ready");
        if (!condition_read_5) {
            bool read_4;
            if (!encoded_diffusion(read_4, operation_failure)) {
                return false;
            }
            condition_read_5 = static_cast<bool>(read_4);
        }
        const bool visible = condition_read_5;
        const materials::Declaration *thickness_field;
        if (diagnostics::Failure thickness_field_failure;
            !materials::declarations::field(consumer, "thickness", thickness_field, thickness_field_failure)) {
            operation_failure = thickness_field_failure;
            return false;
        }
        bool condition_read_8 = static_cast<bool>(
            serialization::equal_values((*thickness_field), materials::Declaration("always_sampled")));
        if (!condition_read_8) {
            bool read_7;
            if (!encoded_diffusion(read_7, operation_failure)) {
                return false;
            }
            condition_read_8 = static_cast<bool>(read_7);
        }
        const bool sampled = condition_read_8;
        bool potential = false;
        std::vector<Transport> layers;
        for (std::uint32_t layer = 0; layer < this->layers; ++layer) {
            std::array<std::uint32_t, 4> control;
            if (!words(layer, control, operation_failure)) {
                return false;
            }
            const auto flags = control[0];
            const bool enabled = active(flags, control[1]);
            std::string read_9;
            if (diagnostics::Failure read_9_failure; !materials::declarations::optional(
                    consumer, "ready_scope", std::string{"layers"}, read_9, read_9_failure)) {
                operation_failure = read_9_failure;
                return false;
            }
            bool condition_read_10 = static_cast<bool>(std::move(read_9) == "layers");
            if (!condition_read_10) {
                condition_read_10 = static_cast<bool>(!layer);
            }
            const bool scoped = condition_read_10;
            const bool ready = visible && !diffuse && enabled && scoped && bool(flags & (1u << 13));
            const auto mode = (flags >> 2) & 3;
            const bool current = ready && (!layer || mode == 0 || ((mode == 1 || mode == 2) && potential));
            if (!layer) {
                potential = ready;
            } else if (ready && mode == 0) {
                potential = true;
            }
            layers.push_back({current,
                enabled && bool(flags & (1u << 14)) && (diffuse || (current && sampled)),
                enabled && bool(flags & (1u << 16)) && (!layer || mode != 3)});
        }
        const materials::Declaration *mfp_field;
        diagnostics::Failure mfp_field_failure;
        if (!materials::declarations::field(consumer, "mfp", mfp_field, mfp_field_failure)) {
            operation_failure = mfp_field_failure;
            return false;
        }
        bool condition_read_13 =
            static_cast<bool>(serialization::equal_values((*mfp_field), materials::Declaration("ready_back_lobe")));
        if (!condition_read_13) {
            const materials::Declaration *mfp_field;
            if (diagnostics::Failure mfp_field_failure;
                !materials::declarations::field(consumer, "mfp", mfp_field, mfp_field_failure)) {
                operation_failure = mfp_field_failure;
                return false;
            }
            condition_read_13 = static_cast<bool>(
                serialization::equal_values((*mfp_field), materials::Declaration("unavailable_ready_back_lobe")));
        }
        const bool mfp = condition_read_13;
        for (auto &layer : layers) {
            layer.mfp = layer.mfp && (diffuse || (potential && mfp));
        }
        can_prepare_transport = potential;
        transport_demand = std::move(layers);
        operation_output = &*transport_demand;
        return true;
    }
    bool MaterialDemand::side(
        const std::vector<MaterialDemand::Side> *&operation_output, MaterialError &operation_failure) const {

        if (side_demand) {
            operation_output = &*side_demand;
            return true;
        }
        if (!input_contract.contains("side_consumers")) {
            operation_failure =
                config(qcodex::localization::message("message.material-demand.side_output_consumer_unavailable"));
            return false;
        }
        struct Control {
            bool active, fold;
            std::array<std::uint32_t, 4> words;
        };
        std::vector<Control> controls;
        bool amount_possible = false, side_possible = false;
        for (std::uint32_t layer = 0; layer < this->layers; ++layer) {
            std::array<std::uint32_t, 4> control;
            if (!words(layer, control, operation_failure)) {
                return false;
            }
            const bool enabled = active(control[0], control[1]), fold = !layer || ((control[0] >> 2) & 3) != 3;
            amount_possible = amount_possible || (enabled && fold && bool(control[0] & (1u << 17)));
            side_possible = side_possible || (enabled && fold && bool(control[0] & ((1u << 17) | (1u << 18)))) ||
                (enabled && bool(control[1] & (1u << 17)));
            controls.push_back({enabled, fold, control});
        }
        std::vector<Side> layers(controls.size());
        bool previous_colour = amount_possible;
        for (std::size_t n = controls.size(); n-- > 0;) {
            const auto &control = controls[n];
            if (!control.active) {
                continue;
            }
            const auto flags = control.words[0];
            const bool amount = control.fold && bool(flags & (1u << 17)),
                       retro = control.fold && bool(flags & (1u << 18));
            const bool colour =
                previous_colour && (!n ? bool(flags & ((1u << 14) | (1u << 16) | (1u << 17) | (1u << 18))) : amount);
            layers[n] = {colour, amount, amount, retro, (amount || retro) && !(flags & (1u << 24))};
            if (!n) {
                previous_colour = false;
            }
        }
        can_produce_side_output = side_possible;
        side_demand = std::move(layers);
        operation_output = &*side_demand;
        return true;
    }
    bool MaterialDemand::texture_active(
        std::uint32_t layer, std::string_view role, bool &operation_output, MaterialError &operation_failure) const {

        if (layer >= this->layers) {
            operation_output = bool(false);
            return true;
        }
        if (layer == 0u && role == "pre_read_gate") {
            // 原首层单位权重与是否读取原门控图是两项独立证据。
            operation_output = validates_unconsumed_base_gate();
            return true;
        }
        std::array<std::uint32_t, 4> control;
        if (!words(layer, control, operation_failure)) {
            return false;
        }
        const auto flags = control[0];
        if (input_contract.contains("weight_consumers") && (role == "gate" || role == "mask" || role == "height")) {
            std::optional<MaterialDemand::Weight> demand;
            if (!weight(layer, demand, operation_failure)) {
                return false;
            }
            if (!demand) {
                operation_output = bool(false);
                return true;
            }
            operation_output = role == "mask" ? demand->mask : role == "height" ? demand->height : demand->initial;
            return true;
        }
        if (!active(flags, control[1])) {
            operation_output = bool(false);
            return true;
        }
        if (role == "color") {
            if (surface_demand.empty()) {
                operation_output = bool(flags & (1u << 7));
                return true;
            }
            MaterialDemand::Surface read_1;
            if (!surface(layer, read_1, operation_failure)) {
                return false;
            }
            operation_output = std::move(read_1).colour;
            return true;
        }
        if (role == "normal") {
            if (surface_demand.empty()) {
                operation_output = bool(flags & (1u << 8));
                return true;
            }
            MaterialDemand::Surface read_2;
            if (!surface(layer, read_2, operation_failure)) {
                return false;
            }
            operation_output = std::move(read_2).normal;
            return true;
        }
        if (role == "emission") {
            bool read_3;
            if (!emission(layer, read_3, operation_failure)) {
                return false;
            }
            operation_output = read_3;
            return true;
        }
        if (role == "ready") {
            if (input_contract.contains("transport")) {
                const std::vector<MaterialDemand::Transport> *read_4;
                if (!transport(read_4, operation_failure)) {
                    return false;
                }
                operation_output = (*std::move(read_4))[layer].ready;
                return true;
            }
            operation_output = bool(flags & (1u << 13));
            return true;
        }
        if (role == "ready_thickness") {
            if (input_contract.contains("transport")) {
                const std::vector<MaterialDemand::Transport> *read_5;
                if (!transport(read_5, operation_failure)) {
                    return false;
                }
                operation_output = (*std::move(read_5))[layer].thickness;
                return true;
            }
            operation_output = (flags & ((1u << 13) | (1u << 14))) == ((1u << 13) | (1u << 14));
            return true;
        }
        if (role == "ready_transport") {
            const std::vector<MaterialDemand::Transport> *read_6;
            if (!transport(read_6, operation_failure)) {
                return false;
            }
            const auto &d = (*std::move(read_6))[layer];
            operation_output = d.thickness || d.mfp;
            return true;
        }
        if (role == "transport_side_response") {
            const std::vector<MaterialDemand::Transport> *read_7;
            if (!transport(read_7, operation_failure)) {
                return false;
            }
            const auto &t = (*std::move(read_7))[layer];
            const std::vector<MaterialDemand::Side> *read_8;
            if (!side(read_8, operation_failure)) {
                return false;
            }
            const auto &s = (*std::move(read_8))[layer];
            const bool film = layer == 0u && (flags & (1u << 15)) != 0u && (flags & (1u << 24)) == 0u &&
                input_contract.contains("layer_outputs") && input_contract.at("layer_outputs").contains("side_film") &&
                serialization::equal_values(input_contract.at("layer_outputs").at("side_film"), materials::Declaration(true));
            operation_output = t.thickness || t.mfp || s.sampled || film;
            return true;
        }
        if (role == "ready_thickness_retro") {
            const std::vector<MaterialDemand::Transport> *read_9;
            if (!transport(read_9, operation_failure)) {
                return false;
            }
            bool condition_read_10 = static_cast<bool>((*std::move(read_9))[layer].thickness);
            if (!condition_read_10) {
                condition_read_10 = static_cast<bool>(
                    (bool(flags & (1u << 18)) && !(flags & (1u << 24)) && (!layer || ((flags >> 2) & 3) != 3)));
            }
            operation_output = std::move(condition_read_10);
            return true;
        }
        if (role == "diffuse_transport") {
            operation_output = flags & ((1u << 14) | (1u << 16));
            return true;
        }
        if (role == "tint_mask") {
            if (surface_demand.empty()) {
                operation_output = bool(flags & (1u << 12));
                return true;
            }
            MaterialDemand::Surface read_11;
            if (!surface(layer, read_11, operation_failure)) {
                return false;
            }
            operation_output = std::move(read_11).tint;
            return true;
        }
        if (role == "colour_tint_mask") {
            operation_output = (flags & ((1u << 7) | (1u << 12))) == ((1u << 7) | (1u << 12));
            return true;
        }
        if (role == "gate") {
            operation_output = bool(true);
            return true;
        }
        if (role == "mask") {
            operation_output = flags & (1u << 10);
            return true;
        }
        if (role == "height") {
            operation_output = flags & (1u << 11);
            return true;
        }
        if (role == "side") {
            operation_output = flags & 507904u;
            return true;
        }
        if (role == "side_response") {
            if (input_contract.contains("side_consumers")) {
                const std::vector<MaterialDemand::Side> *read_12;
                if (!side(read_12, operation_failure)) {
                    return false;
                }
                operation_output = (*std::move(read_12))[layer].sampled;
                return true;
            }
            operation_output = bool(flags & ((1u << 17) | (1u << 18)));
            return true;
        }
        operation_failure = config(qcodex::localization::message("message.material-demand.unknown_local_texture_role"));
        return false;
    }
    bool MaterialDemand::side_shape(
        std::uint32_t layer, std::optional<float> &operation_output, MaterialError &operation_failure) const {

        bool read_1;
        if (!layer_active(layer, read_1, operation_failure)) {
            return false;
        }
        bool condition_read_3 = static_cast<bool>(!read_1);
        if (!condition_read_3) {
            std::array<std::uint32_t, 4> read_2;
            if (!words(layer, read_2, operation_failure)) {
                return false;
            }
            condition_read_3 = static_cast<bool>(!(std::move(read_2)[0] & (1u << 17)));
        }
        if (condition_read_3) {
            operation_output = std::optional<float>{};
            return true;
        }

        const auto resource = 90ull + 11ull * layer;
        if (resource > 255) {
            operation_failure = MaterialInputError(MaterialFailure::invalid_operand,
                "side_shape",
                qcodex::localization::message("message.material-operands.layer_resource_exceeds_native_namespace"));
            return false;
        }
        fastfile::ByteSpan read_4_input_value;
        if (!this->packet.scoped_constant(
                static_cast<std::uint8_t>(resource), layer, read_4_input_value, operation_failure)) {
            return false;
        }
        auto read_4 = std::move(read_4_input_value);
        std::uint32_t read_5;
        if (diagnostics::Failure read_5_failure; !fastfile::u32(std::move(read_4), 12, read_5, read_5_failure)) {
            operation_failure = read_5_failure;
            return false;
        }
        operation_output = geometry::half(static_cast<std::uint16_t>(read_5));
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native
