#include <qcodex/materials/declaration_values.hpp>
#include <qcodex/localization/message.hpp>
// Source references, image metadata and native payloads have separate duties.
#include "material_images.hpp"
#include "material_layers.hpp"
#include <qcodex/image/pixels.hpp>
#include <qcodex/material/bundle.hpp>
#include <glaze/toml.hpp>
#include <algorithm>
#include <array>
#include <optional>
#include <bit>
#include <charconv>
#include <cmath>
#include <limits>
#include <set>

namespace qcodex::asset_readers::ff25::native::global_images {
    /// @brief 全局代码纹理的来源约束；load_shape 仅在声明时约束原生整数 Load 的尺寸。
    struct Source {
        std::uint32_t resource = 0;
        std::string key, dimension;
        std::vector<std::uint32_t> formats;
        std::optional<std::array<std::uint32_t, 4>> load_shape;
        std::string profile;
    };
    struct Document {
        std::int64_t schema = 0;
        std::vector<Source> source;
    };
}
template<> struct glz::meta<qcodex::asset_readers::ff25::native::global_images::Source> {
    static constexpr bool requires_key(std::string_view key, bool) {
        return key != "load_shape" && key != "profile";
    }
};
namespace qcodex::asset_readers::ff25::native {
    namespace {
        diagnostics::Failure config(localization::Text detail) {
            return diagnostics::Failure{"material_config_invalid", "native_images: " + detail};
        }
        MaterialInputError unresolved(localization::Text detail) {
            return MaterialInputError(MaterialFailure::unresolved_source, "native_input", std::move(detail));
        }
        MaterialInputError invalid(localization::Text detail) {
            return MaterialInputError(MaterialFailure::invalid_operand, "native_input", std::move(detail));
        }
        const materials::Declaration::array_t &table_rows(const materials::Declaration &j, const char *key) {
            return materials::declarations::items(j, key);
        }

        bool hash(std::string_view text, std::size_t count = 64) {
            return text.size() == count && std::ranges::all_of(text, [](unsigned char c) {
                return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
            });
        }
        bool key(std::string_view text, std::uint64_t &operation_output, MaterialError &operation_failure) {

            std::uint64_t value = 0;
            const auto r = std::from_chars(text.data(), text.data() + text.size(), value, 16);
            if (r.ec != std::errc{} || r.ptr != text.data() + text.size()) {
                operation_failure =
                    config(qcodex::localization::message("message.material-images.invalid_global_image_key"));
                return false;
            }
            operation_output = std::move(value);
            return true;
        }
        bool dimension(
            std::string_view value, asset::ImageDimension &operation_output, MaterialError &operation_failure) {
            if (value == "d2") {
                operation_output = asset::ImageDimension::d2;
                return true;
            }
            if (value == "d2_array") {
                operation_output = asset::ImageDimension::d2_array;
                return true;
            }
            if (value == "d3") {
                operation_output = asset::ImageDimension::d3;
                return true;
            }
            if (value == "cube") {
                operation_output = asset::ImageDimension::cube;
                return true;
            }
            operation_failure =
                config(qcodex::localization::message("message.material-images.unknown_image_dimension"));
            return false;
        }
        bool view(const materials::Declaration &input,
            material::TextureView &operation_output,
            MaterialError &operation_failure) {
            const materials::Declaration *view_field;
            if (diagnostics::Failure view_field_failure;
                !materials::declarations::field(input, "view", view_field, view_field_failure)) {
                operation_failure = view_field_failure;
                return false;
            }
            std::string value;
            if (diagnostics::Failure value_failure;
                !materials::declarations::scalar((*view_field), value, value_failure)) {
                operation_failure = value_failure;
                return false;
            }
            if (value == "linear") {
                operation_output = material::TextureView::linear;
                return true;
            }
            if (value == "srgb") {
                operation_output = material::TextureView::srgb;
                return true;
            }
            if (value == "native") {
                operation_output = material::TextureView::native;
                return true;
            }
            operation_failure = config(qcodex::localization::message("message.material-images.unknown_image_view"));
            return false;
        }
        using GlobalSourceMap = std::map<std::pair<std::string, std::uint32_t>, global_images::Source>;
        bool sources(const GlobalSourceMap *&output, MaterialError &failure) {
            struct GlobalImageSources {
                GlobalSourceMap sources;
                MaterialError failure;
                bool ready = false;
            };
            static const auto value = [] {
                GlobalImageSources parsed;
                parsed.ready = [&] {
                    material::Bundle bundle;
#include "material_global_sources.inc"
                    const auto entry = bundle.files.find("globals.toml");
                    if (entry == bundle.files.end()) {
                        std::terminate();
                    }
                    global_images::Document document;
                    constexpr glz::opts options{
                        .format = glz::TOML, .error_on_unknown_keys = true, .error_on_missing_keys = true};
                    if (const auto error = glz::read<options>(document, entry->second); error) {
                        parsed.failure = config(glz::format_error(error, entry->second));
                        return false;
                    }
                    if (document.schema != 1 || document.source.empty()) {
                        parsed.failure =
                            config(localization::message("message.material-images.invalid_global_source_schema"));
                        return false;
                    }
                    for (auto &input : document.source) {
                        if (!hash(input.key, 16) || input.dimension == "cube" || input.formats.empty()) {
                            parsed.failure = config(
                                localization::message("message.material-images.invalid_global_source_declaration"));
                            return false;
                        }
                        asset::ImageDimension image_dimension;
                        if (!dimension(input.dimension, image_dimension, parsed.failure)) {
                            return false;
                        }
                        if (std::ranges::find(input.formats, 0u) != input.formats.end()) {
                            parsed.failure =
                                config(localization::message("message.material-images.zero_global_format"));
                            return false;
                        }
                        if (input.load_shape && std::ranges::find(*input.load_shape, 0u) != input.load_shape->end()) {
                            parsed.failure =
                                config(localization::message("message.material-images.zero_global_load_extent"));
                            return false;
                        }
                        const auto identity = std::pair{input.profile, input.resource};
                        if (!parsed.sources.emplace(identity, std::move(input)).second) {
                            parsed.failure = config(
                                localization::message("message.material-images.duplicate_global_source_resource"));
                            return false;
                        }
                    }
                    return true;
                }();
                return parsed;
            }();
            if (!value.ready) {
                failure = value.failure;
                return false;
            }
            output = &value.sources;
            return true;
        }
        bool global(std::uint32_t resource,
            std::string_view profile,
            const global_images::Source *&output,
            MaterialError &failure) {
            const GlobalSourceMap *values;
            if (!sources(values, failure)) {
                return false;
            }
            const auto found = values->find({std::string(profile), resource});
            if (found == values->end()) {
                failure = config(localization::message("message.material-images.unknown_global_image_resource"));
                return false;
            }
            output = &found->second;
            return true;
        }

        bool named(const materials::Declaration &contract,
            const char *collection,
            std::string_view slot,
            const materials::Declaration *&operation_output,
            MaterialError &operation_failure) {

            const auto &values = table_rows(contract, collection);
            for (const auto &item : values) {
                const materials::Declaration *slot_field;
                if (diagnostics::Failure slot_field_failure;
                    !materials::declarations::field(item, "slot", slot_field, slot_field_failure)) {
                    operation_failure = slot_field_failure;
                    return false;
                }
                if (slot_field->is_string() && slot_field->get_string() == slot) {
                    operation_output = &item;
                    return true;
                }
            }
            operation_output = nullptr;
            return true;
        }

        bool local(const materials::Declaration &declared,
            const MaterialDemand &demand,
            std::optional<materials::Declaration> &operation_output,
            MaterialError &operation_failure) {
            auto input = declared;
            if (input.contains("select_layer")) {
                const materials::Declaration *select_layer_field;
                if (diagnostics::Failure select_layer_field_failure; !materials::declarations::field(
                        input, "select_layer", select_layer_field, select_layer_field_failure)) {
                    operation_failure = select_layer_field_failure;
                    return false;
                }
                bool condition_read_2 = static_cast<bool>(
                    !serialization::equal_values((*select_layer_field), materials::Declaration("partition_base")));
                if (!condition_read_2) {
                    condition_read_2 = static_cast<bool>(input.contains("when"));
                }
                if (condition_read_2) {
                    operation_failure = config(
                        qcodex::localization::message("message.material-images.invalid_selected_image_activation"));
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
                if (!material_selected_resource(read_4, std::move(read_5), *layer, true, read_6, operation_failure)) {
                    return false;
                }

                input["resource"] = std::uint64_t(read_6);
                input["layer"] = std::uint64_t(*layer);
                input.get_object().erase("select_layer");
            }
            bool read_7;
            if (!demand.image_input_active(input, read_7, operation_failure)) {
                return false;
            }

            bool condition_read_11 = static_cast<bool>(!std::move(read_7));
            if (!condition_read_11) {
                bool read_8;
                if (diagnostics::Failure read_8_failure;
                    !materials::declarations::optional(input, "coverage_only", false, read_8, read_8_failure)) {
                    operation_failure = read_8_failure;
                    return false;
                }
                bool condition_read_10 = static_cast<bool>(std::move(read_8));
                if (condition_read_10) {
                    std::optional<std::uint32_t> read_9_input_value;
                    if (!demand.coverage_kind(read_9_input_value, operation_failure)) {
                        return false;
                    }
                    auto read_9 = std::move(read_9_input_value);
                    condition_read_10 = static_cast<bool>(!std::move(read_9));
                }
                condition_read_11 = static_cast<bool>(condition_read_10);
            }
            if (condition_read_11) {
                operation_output = std::optional<materials::Declaration>{};
                return true;
            }
            operation_output = std::move(input);
            return true;
        }
        bool descriptor(const materials::Declaration &declared,
            const MaterialDemand &demand,
            std::optional<materials::Declaration> &operation_output,
            MaterialError &operation_failure) {

            std::optional<materials::Declaration> local_image;
            if (!local(declared, demand, local_image, operation_failure)) {
                return false;
            }
            if (auto input = std::move(local_image)) {
                operation_output = std::move(input);
                return true;
            }

            bool read_2;
            if (diagnostics::Failure read_2_failure; !materials::declarations::optional(
                    declared, "validate_before_activation", false, read_2, read_2_failure)) {
                operation_failure = read_2_failure;
                return false;
            }
            if (!std::move(read_2)) {
                operation_output = std::optional<materials::Declaration>{};
                return true;
            }

            const materials::Declaration *layer_field;
            if (diagnostics::Failure layer_field_failure;
                !materials::declarations::field(declared, "layer", layer_field, layer_field_failure)) {
                operation_failure = layer_field_failure;
                return false;
            }
            std::uint32_t read_4;
            if (diagnostics::Failure read_4_failure;
                !materials::declarations::scalar((*layer_field), read_4, read_4_failure)) {
                operation_failure = read_4_failure;
                return false;
            }
            if (read_4 >= demand.layer_count()) {
                operation_output = std::optional<materials::Declaration>{};
                return true;
            }
            if (read_4 == 0u && !demand.validates_unconsumed_base_gate()) {
                const materials::Declaration *role;
                std::string role_name;
                diagnostics::Failure decode_failure;
                if (!materials::declarations::field(declared, "role", role, decode_failure) ||
                    !materials::declarations::scalar(*role, role_name, decode_failure)) {
                    operation_failure = decode_failure;
                    return false;
                }
                if (role_name == "gate" || role_name == "pre_read_gate") {
                    operation_output.reset();
                    return true;
                }
            }

            operation_output = declared;
            return true;
        }
        bool reference(const materials::Declaration &input,
            const MaterialPacket &packet,
            std::optional<std::uint32_t> &operation_output,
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
            bool read_6;
            if (diagnostics::Failure read_6_failure;
                !materials::declarations::optional(input, "required", false, read_6, read_6_failure)) {
                operation_failure = read_6_failure;
                return false;
            }
            if (std::move(read_6)) {
                if (input.contains("layer")) {
                    const materials::Declaration *layer_field;
                    if (diagnostics::Failure layer_field_failure;
                        !materials::declarations::field(input, "layer", layer_field, layer_field_failure)) {
                        operation_failure = layer_field_failure;
                        return false;
                    }
                    std::uint32_t read_3;
                    if (diagnostics::Failure read_3_failure;
                        !materials::declarations::scalar((*layer_field), read_3, read_3_failure)) {
                        operation_failure = read_3_failure;
                        return false;
                    }
                    std::uint32_t read_4;
                    if (!packet.scoped_texture(resource, read_3, read_4, operation_failure)) {
                        return false;
                    }

                    operation_output = std::move(read_4);
                    return true;
                }
                std::uint32_t read_5;
                if (!packet.texture(resource, read_5, operation_failure)) {
                    return false;
                }

                operation_output = std::move(read_5);
                return true;
            }

            std::optional<std::uint32_t> read_7_input_value;
            if (!packet.find_texture(resource, read_7_input_value, operation_failure)) {
                return false;
            }
            auto read_7 = std::move(read_7_input_value);
            operation_output = std::move(read_7);
            return true;
        }
        bool metadata(const materials::Declaration &input,
            const asset::ImageData &image,
            bool &operation_output,
            MaterialError &operation_failure) {
            bool condition_read_14 = static_cast<bool>(image.width);
            if (condition_read_14) {
                bool condition_read_13 = static_cast<bool>(image.height);
                if (condition_read_13) {
                    bool condition_read_12 = static_cast<bool>(image.depth);
                    if (condition_read_12) {
                        bool condition_read_11 = static_cast<bool>(image.dxgi_format);
                        if (condition_read_11) {
                            bool condition_read_4 = static_cast<bool>(!input.contains("dimension"));
                            if (!condition_read_4) {
                                const materials::Declaration *dimension_field;
                                if (diagnostics::Failure dimension_field_failure; !materials::declarations::field(
                                        input, "dimension", dimension_field, dimension_field_failure)) {
                                    operation_failure = dimension_field_failure;
                                    return false;
                                }
                                std::string read_2;
                                if (diagnostics::Failure read_2_failure;
                                    !materials::declarations::scalar((*dimension_field), read_2, read_2_failure)) {
                                    operation_failure = read_2_failure;
                                    return false;
                                }
                                asset::ImageDimension read_3;
                                if (!dimension(std::move(read_2), read_3, operation_failure)) {
                                    return false;
                                }
                                condition_read_4 = static_cast<bool>(std::move(read_3) == image.dimension);
                            }
                            bool condition_read_10 = static_cast<bool>(condition_read_4);
                            if (condition_read_10) {
                                bool condition_read_6 = static_cast<bool>(!input.contains("array_layers"));
                                if (!condition_read_6) {
                                    const materials::Declaration *array_layers_field;
                                    if (diagnostics::Failure array_layers_field_failure;
                                        !materials::declarations::field(
                                            input, "array_layers", array_layers_field, array_layers_field_failure)) {
                                        operation_failure = array_layers_field_failure;
                                        return false;
                                    }
                                    condition_read_6 =
                                        static_cast<bool>(materials::declarations::builtin<std::uint32_t>(
                                                              *array_layers_field) == image.array_layers);
                                }
                                bool condition_read_9 = static_cast<bool>(condition_read_6);
                                if (condition_read_9) {
                                    bool condition_read_8 = static_cast<bool>(!input.contains("srgb"));
                                    if (!condition_read_8) {
                                        const materials::Declaration *srgb_field;
                                        if (diagnostics::Failure srgb_field_failure; !materials::declarations::field(
                                                input, "srgb", srgb_field, srgb_field_failure)) {
                                            operation_failure = srgb_field_failure;
                                            return false;
                                        }
                                        condition_read_8 = static_cast<bool>(
                                            materials::declarations::builtin<bool>(*srgb_field) == image.srgb);
                                    }
                                    condition_read_9 = static_cast<bool>(condition_read_8);
                                }
                                condition_read_10 = static_cast<bool>(condition_read_9);
                            }
                            condition_read_11 = static_cast<bool>(condition_read_10);
                        }
                        condition_read_12 = static_cast<bool>(condition_read_11);
                    }
                    condition_read_13 = static_cast<bool>(condition_read_12);
                }
                condition_read_14 = static_cast<bool>(condition_read_13);
            }
            operation_output = std::move(condition_read_14);
            return true;
        }
        struct TableDomain {
            std::uint32_t width, height;
        };
        bool table_domain(const materials::Declaration &table,
            const NativeMaterialBindings &bindings,
            TableDomain &operation_output,
            MaterialError &operation_failure) {
            std::uint64_t rows = 1;
            const materials::Declaration *row_factors_field;
            if (diagnostics::Failure row_factors_field_failure;
                !materials::declarations::field(table, "row_factors", row_factors_field, row_factors_field_failure)) {
                operation_failure = row_factors_field_failure;
                return false;
            }
            for (const auto &factor : row_factors_field->get_array()) {
                const materials::Declaration *parameter_field;
                if (diagnostics::Failure parameter_field_failure;
                    !materials::declarations::field(factor, "parameter", parameter_field, parameter_field_failure)) {
                    operation_failure = parameter_field_failure;
                    return false;
                }
                std::string name;
                if (diagnostics::Failure name_failure;
                    !materials::declarations::scalar((*parameter_field), name, name_failure)) {
                    operation_failure = name_failure;
                    return false;
                }
                const materials::Declaration *lane_field;
                if (diagnostics::Failure lane_field_failure;
                    !materials::declarations::field(factor, "lane", lane_field, lane_field_failure)) {
                    operation_failure = lane_field_failure;
                    return false;
                }
                std::size_t lane;
                if (diagnostics::Failure lane_failure;
                    !materials::declarations::scalar((*lane_field), lane, lane_failure)) {
                    operation_failure = lane_failure;
                    return false;
                }
                const materials::Declaration *representation_field;
                if (diagnostics::Failure representation_field_failure; !materials::declarations::field(
                        factor, "representation", representation_field, representation_field_failure)) {
                    operation_failure = representation_field_failure;
                    return false;
                }
                std::string repr;
                if (diagnostics::Failure repr_failure;
                    !materials::declarations::scalar((*representation_field), repr, repr_failure)) {
                    operation_failure = repr_failure;
                    return false;
                }
                std::optional<double> value;
                const auto found = bindings.params.find(name);
                if (found != bindings.params.end()) {
                    if (repr == "float") {
                        const auto *values = std::get_if<std::vector<float>>(&found->second);
                        if (values && lane < values->size()) {
                            value = (*values)[lane];
                        }

                    } else {
                        const auto *values = std::get_if<std::vector<std::uint32_t>>(&found->second);
                        if (values && lane < values->size()) {
                            value = repr == "float_bits" ? static_cast<double>(std::bit_cast<float>((*values)[lane]))
                                                         : static_cast<double>((*values)[lane]);
                        }
                    }
                }
                if (!value) {
                    operation_failure = diagnostics::Failure{"semantic_unknown",
                        qcodex::localization::message(
                            "message.material-images.table_addressing_parameter_unavailable", {name})};
                    return false;
                }
                if (!std::isfinite(*value) || *value < 1 || std::trunc(*value) != *value || *value > INT32_MAX) {
                    operation_failure = diagnostics::Failure{"semantic_unknown",
                        qcodex::localization::message(
                            "message.material-images.table_addressing_requires_positive_integer_factors")};
                    return false;
                }
                rows *= static_cast<std::uint32_t>(*value);
                if (rows > INT32_MAX) {
                    operation_failure = diagnostics::Failure{"semantic_unknown",
                        qcodex::localization::message("message.material-images.table_addressing_extent_overflows")};
                    return false;
                }
            }

            const materials::Declaration *minimum_width_field;
            if (diagnostics::Failure minimum_width_field_failure; !materials::declarations::field(
                    table, "minimum_width", minimum_width_field, minimum_width_field_failure)) {
                operation_failure = minimum_width_field_failure;
                return false;
            }
            std::uint32_t read_6;
            if (diagnostics::Failure read_6_failure;
                !materials::declarations::scalar((*minimum_width_field), read_6, read_6_failure)) {
                operation_failure = read_6_failure;
                return false;
            }
            operation_output = TableDomain{read_6, static_cast<std::uint32_t>(rows)};
            return true;
        }
        bool bytes_complete(const asset::ImageData &image, bool chain) {
            if (!image.selected_mip || !image.width || !image.height || !image.mip_count || image.mip_count > 32) {
                return bool(false);
            }
            const auto start = *image.selected_mip;
            const auto dim = image.dimension;
            const bool topology = dim == asset::ImageDimension::d2 ? (image.depth == 1 && image.array_layers == 1)
                : dim == asset::ImageDimension::d3                 ? (image.depth > 0 && image.array_layers == 1)
                : dim == asset::ImageDimension::cube
                ? (image.depth == 1 && image.array_layers == 6 && image.width == image.height)
                : (image.depth == 1 && image.array_layers > 0);
            if (!topology || start >= image.mip_count ||
                image.mip_count >
                    static_cast<std::uint32_t>(std::bit_width((
                        std::max)({image.width, image.height, dim == asset::ImageDimension::d3 ? image.depth : 1u})))) {
                return bool(false);
            }
            std::uint32_t bpp = 0, block = 0;
            switch (image.dxgi_format) {
            case 2:
                bpp = 16;
                break;
            case 6:
                bpp = 12;
                break;
            case 10:
            case 16:
                bpp = 8;
                break;
            case 24:
            case 26:
            case 28:
            case 29:
            case 34:
            case 35:
            case 41:
            case 42:
            case 43:
            case 87:
            case 91:
                bpp = 4;
                break;
            case 49:
            case 50:
            case 54:
            case 56:
            case 57:
            case 58:
            case 59:
                bpp = 2;
                break;
            case 61:
            case 62:
            case 63:
            case 64:
            case 65:
                bpp = 1;
                break;
            case 71:
            case 72:
            case 80:
            case 81:
                block = 8;
                break;
            case 74:
            case 75:
            case 77:
            case 78:
            case 83:
            case 84:
            case 95:
            case 96:
            case 98:
            case 99:
                block = 16;
                break;
            default:
                return bool(false);
            }
            const auto size = [&](std::uint32_t level) -> std::optional<std::size_t> {
                std::size_t total = 1;
                const auto w = (std::max)(1u, image.width >> level), h = (std::max)(1u, image.height >> level),
                           d = dim == asset::ImageDimension::d3 ? (std::max)(1u, image.depth >> level) : image.depth;
                for (const auto n :
                    {block ? (w + 3) / 4 : w, block ? (h + 3) / 4 : h, d, image.array_layers, block ? block : bpp}) {
                    if (n && total > SIZE_MAX / n) {
                        return {};
                    }
                    total *= n;
                }
                return total;
            };
            if (image.native_payload().empty() || size(start) != image.native_payload().size()) {
                return bool(false);
            }
            if (image.native_mips().empty()) {
                return !chain || start + 1 == image.mip_count;
            }
            if (image.native_mips().size() != image.mip_count - start) {
                return bool(false);
            }
            for (std::size_t n = 0; n < image.native_mips().size(); ++n) {
                const auto level = start + static_cast<std::uint32_t>(n);
                const auto &mip = image.native_mips()[n];
                if (mip.level != level || mip.width != (std::max)(1u, image.width >> level) ||
                    mip.height != (std::max)(1u, image.height >> level) ||
                    mip.depth !=
                        (dim == asset::ImageDimension::d3 ? (std::max)(1u, image.depth >> level) : image.depth) ||
                    mip.array_layers != image.array_layers || size(level) != mip.bytes.size()) {
                    return bool(false);
                }
            }
            return bool(true);
        }
    } // namespace
    bool material_global_image_key(
        std::uint32_t resource, std::string_view source_profile, std::uint64_t &output, MaterialError &failure) {
        const global_images::Source *input;
        if (!global(resource, source_profile, input, failure)) {
            return false;
        }
        return key(input->key, output, failure);
    }
    bool material_global_image_matches(std::uint32_t resource,
        std::string_view source_profile,
        const asset::ImageData &image,
        bool &output,
        MaterialError &failure) {
        const global_images::Source *input;
        if (!global(resource, source_profile, input, failure)) {
            return false;
        }
        asset::ImageDimension image_dimension;
        if (!dimension(input->dimension, image_dimension, failure)) {
            return false;
        }
        if (image.dimension != image_dimension ||
            std::ranges::find(input->formats, image.dxgi_format) == input->formats.end() ||
            !hash(image.logical_key, 16) ||
            (input->load_shape &&
                *input->load_shape != std::array{image.width, image.height, image.depth, image.array_layers})) {
            output = false;
            return true;
        }
        std::uint64_t image_key, source_key;
        if (!key(image.logical_key, image_key, failure) || !key(input->key, source_key, failure)) {
            return false;
        }
        output = (image_key & 0x0fffffffffffffffull) == (source_key & 0x0fffffffffffffffull);
        return true;
    }
    bool validate_material_image_plan(const materials::Declaration &schema,
        const materials::Declaration &contract,
        MaterialError &operation_failure) {

        const auto texture =
            [&](std::string_view slot, bool &operation_output, MaterialError &operation_failure) -> bool {
            for (const auto &field : materials::declarations::items(schema, "texture")) {
                const materials::Declaration *name_field;
                if (diagnostics::Failure name_field_failure;
                    !materials::declarations::field(field, "name", name_field, name_field_failure)) {
                    operation_failure = name_field_failure;
                    return false;
                }
                if (name_field->is_string() && name_field->get_string() == slot) {
                    operation_output = bool(true);
                    return true;
                }
            }
            operation_output = bool(false);
            return true;
        };
        std::set<std::string> slots, tables;
        for (const auto &input : table_rows(contract, "globals")) {
            const materials::Declaration *slot_field;
            if (diagnostics::Failure slot_field_failure;
                !materials::declarations::field(input, "slot", slot_field, slot_field_failure)) {
                operation_failure = slot_field_failure;
                return false;
            }
            std::string slot;
            if (diagnostics::Failure slot_failure;
                !materials::declarations::scalar((*slot_field), slot, slot_failure)) {
                operation_failure = slot_failure;
                return false;
            }
            materials::Declaration owner;
            if (diagnostics::Failure owner_failure; !materials::declarations::optional(
                    input, "owner", materials::Declaration("main"), owner, owner_failure)) {
                operation_failure = owner_failure;
                return false;
            }
            bool read_2;
            if (!texture(slot, read_2, operation_failure)) {
                return false;
            }
            bool condition_read_10 = static_cast<bool>(!read_2);
            if (!condition_read_10) {
                bool condition_read_9 = static_cast<bool>(!slots.insert(slot).second);
                if (!condition_read_9) {
                    bool condition_read_7 = static_cast<bool>(owner.is_object());
                    if (condition_read_7) {
                        bool condition_read_6 = static_cast<bool>(owner.size() != 1);
                        if (!condition_read_6) {
                            bool condition_read_5 = static_cast<bool>(!owner.contains("program"));
                            if (!condition_read_5) {
                                const materials::Declaration *program_field;
                                if (diagnostics::Failure program_field_failure; !materials::declarations::field(
                                        owner, "program", program_field, program_field_failure)) {
                                    operation_failure = program_field_failure;
                                    return false;
                                }
                                std::string read_4;
                                if (diagnostics::Failure read_4_failure;
                                    !materials::declarations::scalar((*program_field), read_4, read_4_failure)) {
                                    operation_failure = read_4_failure;
                                    return false;
                                }
                                condition_read_5 = static_cast<bool>(!hash(std::move(read_4)));
                            }
                            condition_read_6 = static_cast<bool>(condition_read_5);
                        }
                        condition_read_7 = static_cast<bool>(condition_read_6);
                    }
                    bool condition_read_8 = static_cast<bool>(condition_read_7);
                    if (!condition_read_8) {
                        condition_read_8 = static_cast<bool>(
                            (!owner.is_object() && !(owner.is_string() && owner.get_string() == "main") &&
                                !(owner.is_string() && owner.get_string() == "depth")));
                    }
                    condition_read_9 = static_cast<bool>(condition_read_8);
                }
                condition_read_10 = static_cast<bool>(condition_read_9);
            }
            if (condition_read_10) {
                operation_failure = config(qcodex::localization::message(
                    "message.material-images.invalid_owning_program_image_declaration", {slot}));
                return false;
            }

            const materials::Declaration *resource_field;
            if (diagnostics::Failure resource_field_failure;
                !materials::declarations::field(input, "resource", resource_field, resource_field_failure)) {
                operation_failure = resource_field_failure;
                return false;
            }
            std::uint32_t read_12;
            if (diagnostics::Failure read_12_failure;
                !materials::declarations::scalar((*resource_field), read_12, read_12_failure)) {
                operation_failure = read_12_failure;
                return false;
            }
            std::uint64_t read_13;
            std::string source_profile;
            if (diagnostics::Failure profile_failure; !materials::declarations::optional(
                    input, "source_profile", std::string{}, source_profile, profile_failure)) {
                operation_failure = profile_failure;
                return false;
            }
            if (!material_global_image_key(read_12, source_profile, read_13, operation_failure)) {
                return false;
            }
            (void)read_13;
            material::TextureView read_14;
            if (!view(input, read_14, operation_failure)) {
                return false;
            }
            (void)std::move(read_14);
        }
        for (const auto &input : table_rows(contract, "local_images")) {
            bool unit_rgba8, unit_bc4;
            if (diagnostics::Failure field_failure;
                !materials::declarations::optional(input, "unit_rgba8", false, unit_rgba8, field_failure) ||
                !materials::declarations::optional(input, "unit_bc4", false, unit_bc4, field_failure)) {
                operation_failure = field_failure;
                return false;
            }

            const materials::Declaration *slot_field;
            if (diagnostics::Failure slot_field_failure;
                !materials::declarations::field(input, "slot", slot_field, slot_field_failure)) {
                operation_failure = slot_field_failure;
                return false;
            }
            std::string slot;
            if (diagnostics::Failure slot_failure;
                !materials::declarations::scalar((*slot_field), slot, slot_failure)) {
                operation_failure = slot_failure;
                return false;
            }
            bool read_16;
            if (!texture(slot, read_16, operation_failure)) {
                return false;
            }
            bool condition_read_31 = static_cast<bool>(!read_16);
            if (!condition_read_31) {
                bool condition_read_30 = static_cast<bool>(!slots.insert(slot).second);
                if (!condition_read_30) {
                    bool condition_read_19 = static_cast<bool>(input.contains("array_layers"));
                    if (condition_read_19) {
                        const materials::Declaration *array_layers_field;
                        if (diagnostics::Failure array_layers_field_failure; !materials::declarations::field(
                                input, "array_layers", array_layers_field, array_layers_field_failure)) {
                            operation_failure = array_layers_field_failure;
                            return false;
                        }
                        std::uint32_t read_18;
                        if (diagnostics::Failure read_18_failure;
                            !materials::declarations::scalar((*array_layers_field), read_18, read_18_failure)) {
                            operation_failure = read_18_failure;
                            return false;
                        }
                        condition_read_19 = static_cast<bool>(!read_18);
                    }
                    bool condition_read_29 = static_cast<bool>(condition_read_19);
                    if (!condition_read_29) {
                        bool condition_read_22 = static_cast<bool>(input.contains("layer"));
                        if (condition_read_22) {
                            const materials::Declaration *layer_field;
                            if (diagnostics::Failure layer_field_failure;
                                !materials::declarations::field(input, "layer", layer_field, layer_field_failure)) {
                                operation_failure = layer_field_failure;
                                return false;
                            }
                            std::uint32_t read_21;
                            if (diagnostics::Failure read_21_failure;
                                !materials::declarations::scalar((*layer_field), read_21, read_21_failure)) {
                                operation_failure = read_21_failure;
                                return false;
                            }
                            condition_read_22 = static_cast<bool>(read_21 >= 4);
                        }
                        bool condition_read_28 = static_cast<bool>(condition_read_22);
                        if (!condition_read_28) {
                            bool condition_read_27 =
                                static_cast<bool>((input.contains("role") && !input.contains("layer")));
                            if (!condition_read_27) {
                                bool condition_read_26 = static_cast<bool>(input.contains("when"));
                                if (condition_read_26) {
                                    const materials::Declaration *when_field;
                                    if (diagnostics::Failure when_field_failure; !materials::declarations::field(
                                            input, "when", when_field, when_field_failure)) {
                                        operation_failure = when_field_failure;
                                        return false;
                                    }
                                    const materials::Declaration *word_field;
                                    if (diagnostics::Failure word_field_failure; !materials::declarations::field(
                                            (*when_field), "word", word_field, word_field_failure)) {
                                        operation_failure = word_field_failure;
                                        return false;
                                    }
                                    std::uint32_t read_25;
                                    if (diagnostics::Failure read_25_failure;
                                        !materials::declarations::scalar((*word_field), read_25, read_25_failure)) {
                                        operation_failure = read_25_failure;
                                        return false;
                                    }
                                    condition_read_26 = static_cast<bool>(read_25 >= 4);
                                }
                                condition_read_27 = static_cast<bool>(condition_read_26);
                            }
                            condition_read_28 = static_cast<bool>(condition_read_27);
                        }
                        condition_read_29 = static_cast<bool>(condition_read_28);
                    }
                    condition_read_30 = static_cast<bool>(condition_read_29);
                }
                condition_read_31 = static_cast<bool>(condition_read_30);
            }
            if (condition_read_31) {
                operation_failure = config(
                    qcodex::localization::message("message.material-images.invalid_local_image_declaration", {slot}));
                return false;
            }

            const materials::Declaration *resource_field;
            if (diagnostics::Failure resource_field_failure;
                !materials::declarations::field(input, "resource", resource_field, resource_field_failure)) {
                operation_failure = resource_field_failure;
                return false;
            }
            std::uint8_t read_33;
            if (diagnostics::Failure read_33_failure;
                !materials::declarations::scalar((*resource_field), read_33, read_33_failure)) {
                operation_failure = read_33_failure;
                return false;
            }
            (void)read_33;
            material::TextureView read_34;
            if (!view(input, read_34, operation_failure)) {
                return false;
            }
            (void)std::move(read_34);
            if (input.contains("dimension")) {
                const materials::Declaration *dimension_field;
                if (diagnostics::Failure dimension_field_failure;
                    !materials::declarations::field(input, "dimension", dimension_field, dimension_field_failure)) {
                    operation_failure = dimension_field_failure;
                    return false;
                }
                std::string read_36;
                if (diagnostics::Failure read_36_failure;
                    !materials::declarations::scalar((*dimension_field), read_36, read_36_failure)) {
                    operation_failure = read_36_failure;
                    return false;
                }
                asset::ImageDimension read_37;
                if (!dimension(std::move(read_36), read_37, operation_failure)) {
                    return false;
                }
                (void)std::move(read_37);
            }
            bool condition_read_44 = static_cast<bool>(input.contains("validate_before_activation"));
            if (condition_read_44) {
                const materials::Declaration *validate_before_activation_field;
                if (diagnostics::Failure validate_before_activation_field_failure;
                    !materials::declarations::field(input,
                        "validate_before_activation",
                        validate_before_activation_field,
                        validate_before_activation_field_failure)) {
                    operation_failure = validate_before_activation_field_failure;
                    return false;
                }
                bool condition_read_43 = static_cast<bool>(!(*validate_before_activation_field).is_boolean());
                if (!condition_read_43) {
                    bool condition_read_42 = static_cast<bool>(!input.contains("layer"));
                    if (!condition_read_42) {
                        bool condition_read_41 = static_cast<bool>(input.contains("when"));
                        if (!condition_read_41) {
                            bool condition_read_40 = static_cast<bool>(input.contains("select_layer"));
                            if (!condition_read_40) {
                                bool read_39;
                                if (diagnostics::Failure read_39_failure; !materials::declarations::optional(
                                        input, "coverage_only", false, read_39, read_39_failure)) {
                                    operation_failure = read_39_failure;
                                    return false;
                                }
                                condition_read_40 = static_cast<bool>(std::move(read_39));
                            }
                            condition_read_41 = static_cast<bool>(condition_read_40);
                        }
                        condition_read_42 = static_cast<bool>(condition_read_41);
                    }
                    condition_read_43 = static_cast<bool>(condition_read_42);
                }
                condition_read_44 = static_cast<bool>(condition_read_43);
            }
            if (condition_read_44) {
                operation_failure = config(
                    qcodex::localization::message("message.material-images.invalid_local_image_declaration", {slot}));
                return false;
            }
        }
        if (contract.contains("sample_ranges")) {
            const materials::Declaration *sample_ranges_field;
            if (diagnostics::Failure sample_ranges_field_failure; !materials::declarations::field(
                    contract, "sample_ranges", sample_ranges_field, sample_ranges_field_failure)) {
                operation_failure = sample_ranges_field_failure;
                return false;
            }
            for (const auto &[slot, range] : sample_ranges_field->get_object()) {
                bool read_45;
                if (!texture(slot, read_45, operation_failure)) {
                    return false;
                }
                bool condition_read_46 = static_cast<bool>(!read_45);
                if (!condition_read_46) {
                    condition_read_46 =
                        static_cast<bool>((!serialization::equal_values(range, materials::Declaration("unit")) &&
                            !serialization::equal_values(range, materials::Declaration("hdr"))));
                }
                if (condition_read_46) {
                    operation_failure = config(
                        qcodex::localization::message("message.material-images.invalid_sample_range_declaration"));
                    return false;
                }
            }
        }
        for (const auto &table : table_rows(contract, "data_tables")) {
            const materials::Declaration *slot_field;
            if (diagnostics::Failure slot_field_failure;
                !materials::declarations::field(table, "slot", slot_field, slot_field_failure)) {
                operation_failure = slot_field_failure;
                return false;
            }
            std::string slot;
            if (diagnostics::Failure slot_failure;
                !materials::declarations::scalar((*slot_field), slot, slot_failure)) {
                operation_failure = slot_failure;
                return false;
            }
            const materials::Declaration *minimum_width_field;
            if (diagnostics::Failure minimum_width_field_failure; !materials::declarations::field(
                    table, "minimum_width", minimum_width_field, minimum_width_field_failure)) {
                operation_failure = minimum_width_field_failure;
                return false;
            }
            std::uint32_t width;
            if (diagnostics::Failure width_failure;
                !materials::declarations::scalar((*minimum_width_field), width, width_failure)) {
                operation_failure = width_failure;
                return false;
            }
            bool read_50;
            if (!texture(slot, read_50, operation_failure)) {
                return false;
            }
            bool condition_read_56 = static_cast<bool>(!read_50);
            if (!condition_read_56) {
                bool condition_read_55 = static_cast<bool>(!tables.insert(slot).second);
                if (!condition_read_55) {
                    bool condition_read_54 = static_cast<bool>(!width);
                    if (!condition_read_54) {
                        bool condition_read_53 = static_cast<bool>(width > INT32_MAX);
                        if (!condition_read_53) {
                            bool condition_read_52 = static_cast<bool>(table_rows(table, "row_factors").empty());
                            if (!condition_read_52) {
                                const materials::Declaration *format_field;
                                if (diagnostics::Failure format_field_failure; !materials::declarations::field(
                                        table, "format", format_field, format_field_failure)) {
                                    operation_failure = format_field_failure;
                                    return false;
                                }
                                condition_read_52 = static_cast<bool>(!serialization::equal_values(
                                    (*format_field), materials::Declaration("rgba8_unorm")));
                            }
                            condition_read_53 = static_cast<bool>(condition_read_52);
                        }
                        condition_read_54 = static_cast<bool>(condition_read_53);
                    }
                    condition_read_55 = static_cast<bool>(condition_read_54);
                }
                condition_read_56 = static_cast<bool>(condition_read_55);
            }
            if (condition_read_56) {
                operation_failure = config(
                    qcodex::localization::message("message.material-images.invalid_integer_data_table_declaration"));
                return false;
            }

            const materials::Declaration *row_factors_field;
            if (diagnostics::Failure row_factors_field_failure;
                !materials::declarations::field(table, "row_factors", row_factors_field, row_factors_field_failure)) {
                operation_failure = row_factors_field_failure;
                return false;
            }
            for (const auto &factor : row_factors_field->get_array()) {
                const materials::Declaration *parameter_field;
                if (diagnostics::Failure parameter_field_failure;
                    !materials::declarations::field(factor, "parameter", parameter_field, parameter_field_failure)) {
                    operation_failure = parameter_field_failure;
                    return false;
                }
                std::string name;
                if (diagnostics::Failure name_failure;
                    !materials::declarations::scalar((*parameter_field), name, name_failure)) {
                    operation_failure = name_failure;
                    return false;
                }
                const materials::Declaration *representation_field;
                if (diagnostics::Failure representation_field_failure; !materials::declarations::field(
                        factor, "representation", representation_field, representation_field_failure)) {
                    operation_failure = representation_field_failure;
                    return false;
                }
                std::string repr;
                if (diagnostics::Failure repr_failure;
                    !materials::declarations::scalar((*representation_field), repr, repr_failure)) {
                    operation_failure = repr_failure;
                    return false;
                }
                const auto &params = materials::declarations::items(schema, "param");
                auto field = params.end();
                for (auto at = params.begin(); at != params.end(); ++at) {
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
                if (field == params.end() || (repr != "unsigned" && repr != "float" && repr != "float_bits")) {
                    operation_failure =
                        config(qcodex::localization::message("message.material-images.unknown_table_factor_interface"));
                    return false;
                }
                const materials::Declaration *type_field;
                if (diagnostics::Failure type_field_failure;
                    !materials::declarations::field((*field), "type", type_field, type_field_failure)) {
                    operation_failure = type_field_failure;
                    return false;
                }
                MaterialParameterShape shape;
                if (!material_parameter_shape((*type_field), name, shape, operation_failure)) {
                    return false;
                }
                bool condition_read_63 =
                    static_cast<bool>(shape.scalar != (repr == "float" ? ParameterScalar::f32 : ParameterScalar::u32));
                if (!condition_read_63) {
                    const materials::Declaration *lane_field;
                    if (diagnostics::Failure lane_field_failure;
                        !materials::declarations::field(factor, "lane", lane_field, lane_field_failure)) {
                        operation_failure = lane_field_failure;
                        return false;
                    }
                    std::size_t read_62;
                    if (diagnostics::Failure read_62_failure;
                        !materials::declarations::scalar((*lane_field), read_62, read_62_failure)) {
                        operation_failure = read_62_failure;
                        return false;
                    }
                    condition_read_63 = static_cast<bool>(read_62 >= shape.lanes);
                }
                if (condition_read_63) {
                    operation_failure = config(qcodex::localization::message(
                        "message.material-images.table_factor_does_not_fit_parameter_interface"));
                    return false;
                }
            }
        }

        return true;
    }
    bool material_global_image_requests(const material_evidence::MaterialSnapshot &raw,
        const MaterialDemand &demand,
        std::optional<std::uint32_t> technique,
        std::vector<MaterialGlobalImageRequest> &operation_output,
        MaterialError &operation_failure) {

        std::vector<MaterialGlobalImageRequest> out;
        for (const auto &input : table_rows(demand.contract(), "globals")) {
            bool active;
            if (!demand.image_input_active(input, active, operation_failure)) {
                return false;
            }
            if (!active) {
                continue;
            }
            bool read_1;
            if (diagnostics::Failure read_1_failure;
                !materials::declarations::optional(input, "coverage_only", false, read_1, read_1_failure)) {
                operation_failure = read_1_failure;
                return false;
            }
            bool condition_read_3 = static_cast<bool>(std::move(read_1));
            if (condition_read_3) {
                std::optional<std::uint32_t> read_2_input_value;
                if (!demand.coverage_kind(read_2_input_value, operation_failure)) {
                    return false;
                }
                auto read_2 = std::move(read_2_input_value);
                condition_read_3 = static_cast<bool>(!std::move(read_2));
            }
            if (condition_read_3) {
                continue;
            }

            materials::Declaration owner;
            if (diagnostics::Failure owner_failure; !materials::declarations::optional(
                    input, "owner", materials::Declaration("main"), owner, owner_failure)) {
                operation_failure = owner_failure;
                return false;
            }
            std::optional<std::string> shader;
            if (owner.is_object()) {
                const materials::Declaration *program_field;
                if (diagnostics::Failure program_field_failure;
                    !materials::declarations::field(owner, "program", program_field, program_field_failure)) {
                    operation_failure = program_field_failure;
                    return false;
                }
                std::string read_5;
                if (diagnostics::Failure read_5_failure;
                    !materials::declarations::scalar((*program_field), read_5, read_5_failure)) {
                    operation_failure = read_5_failure;
                    return false;
                }
                shader = std::move(read_5);
            } else {
                const material_evidence::Technique *selected = nullptr;
                if ((owner.is_string() && owner.get_string() == "depth")) {
                    const material_evidence::Technique *read_6;
                    if (!material_prepass(raw, read_6, operation_failure)) {
                        return false;
                    }

                    selected = std::move(read_6);
                } else {
                    const material_evidence::Technique *read_7;
                    if (!material_technique(raw, technique, read_7, operation_failure)) {
                        return false;
                    }

                    selected = std::move(read_7);
                }
                if (!selected) {
                    continue;
                }
                std::uint32_t resource;
                if (diagnostics::Failure resource_failure;
                    !materials::declarations::named(input, "resource", resource, resource_failure)) {
                    operation_failure = resource_failure;
                    return false;
                }
                if (qcodex::asset_readers::ff25::native::MaterialError checked_failure;
                    !require_material_code_image(*selected, resource, checked_failure)) {
                    if (std::holds_alternative<MaterialInputError>(checked_failure)) {
                        continue;
                    }
                    operation_failure = std::get<diagnostics::Failure>(checked_failure);
                    return false;
                }
                std::optional<std::string> read_8_input_value;
                if (!material_shader_identity(selected, "ps", read_8_input_value, operation_failure)) {
                    return false;
                }
                auto read_8 = std::move(read_8_input_value);
                shader = std::move(read_8);
            }
            if (shader) {
                if (input.contains("shader_sha256")) {
                    bool admitted = false;
                    for (const auto &identity : table_rows(input, "shader_sha256")) {
                        std::string expected;
                        if (diagnostics::Failure identity_failure;
                            !materials::declarations::scalar(identity, expected, identity_failure)) {
                            operation_failure = identity_failure;
                            return false;
                        }
                        admitted = admitted || expected == *shader;
                    }
                    if (!admitted) {
                        continue;
                    }
                }
                const materials::Declaration *slot_field;
                if (diagnostics::Failure slot_field_failure;
                    !materials::declarations::field(input, "slot", slot_field, slot_field_failure)) {
                    operation_failure = slot_field_failure;
                    return false;
                }
                std::string read_10;
                if (diagnostics::Failure read_10_failure;
                    !materials::declarations::scalar((*slot_field), read_10, read_10_failure)) {
                    operation_failure = read_10_failure;
                    return false;
                }
                const materials::Declaration *resource_field;
                if (diagnostics::Failure resource_field_failure;
                    !materials::declarations::field(input, "resource", resource_field, resource_field_failure)) {
                    operation_failure = resource_field_failure;
                    return false;
                }
                std::uint32_t read_12;
                if (diagnostics::Failure read_12_failure;
                    !materials::declarations::scalar((*resource_field), read_12, read_12_failure)) {
                    operation_failure = read_12_failure;
                    return false;
                }
                std::string source_profile;
                if (diagnostics::Failure profile_failure; !materials::declarations::optional(
                        input, "source_profile", std::string{}, source_profile, profile_failure)) {
                    operation_failure = profile_failure;
                    return false;
                }
                out.push_back({std::move(read_10), *shader, read_12, std::move(source_profile)});
            }
        }
        operation_output = std::move(out);
        return true;
    }
    bool validate_material_image_sources(
        const MaterialPacket &packet, const MaterialDemand &demand, MaterialError &operation_failure) {

        for (const auto &resource : table_rows(demand.contract(), "image_sources")) {
            std::uint8_t read_1;
            if (diagnostics::Failure read_1_failure;
                !materials::declarations::scalar(resource, read_1, read_1_failure)) {
                operation_failure = read_1_failure;
                return false;
            }
            std::uint32_t read_2;
            if (!packet.texture(read_1, read_2, operation_failure)) {
                return false;
            }

            (void)std::move(read_2);
        }
        for (const auto &declared : table_rows(demand.contract(), "local_images")) {
            bool read_5;
            if (diagnostics::Failure read_5_failure;
                !materials::declarations::optional(declared, "required", false, read_5, read_5_failure)) {
                operation_failure = read_5_failure;
                return false;
            }
            if (std::move(read_5)) {
                std::optional<materials::Declaration> read_4;
                if (!descriptor(declared, demand, read_4, operation_failure)) {
                    return false;
                }
                if (const auto input = std::move(read_4)) {
                    std::optional<std::uint32_t> read_3;
                    if (!reference(*input, packet, read_3, operation_failure)) {
                        return false;
                    }
                    (void)std::move(read_3);
                }
            }
        }

        return true;
    }
    bool material_sample_formats(const materials::Declaration &contract,
        std::string_view slot,
        std::vector<std::uint32_t> &operation_output,
        MaterialError &operation_failure) {

        const materials::Declaration *read_1;
        if (!named(contract, "data_tables", slot, read_1, operation_failure)) {
            return false;
        }
        if (read_1) {
            operation_output = std::vector<std::uint32_t>{28};
            return true;
        }

        bool condition_read_4 = static_cast<bool>(contract.contains("sample_ranges"));
        if (condition_read_4) {
            const materials::Declaration *sample_ranges_field;
            if (diagnostics::Failure sample_ranges_field_failure; !materials::declarations::field(
                    contract, "sample_ranges", sample_ranges_field, sample_ranges_field_failure)) {
                operation_failure = sample_ranges_field_failure;
                return false;
            }
            std::string read_3;
            if (diagnostics::Failure read_3_failure; !materials::declarations::optional(
                    (*sample_ranges_field), std::string(slot), std::string{}, read_3, read_3_failure)) {
                operation_failure = read_3_failure;
                return false;
            }
            condition_read_4 = static_cast<bool>(std::move(read_3) == "hdr");
        }
        if (condition_read_4) {
            operation_output = std::vector<std::uint32_t>{
                2, 10, 28, 29, 54, 61, 71, 72, 74, 75, 77, 78, 80, 83, 87, 91, 95, 96, 98, 99};
            return true;
        }

        operation_output = std::vector<std::uint32_t>{28, 29, 61, 71, 72, 74, 75, 77, 78, 80, 83, 87, 91, 98, 99};
        return true;
    }
    bool publish_material_images(const material_evidence::MaterialSnapshot &raw,
        const MaterialPacket &packet,
        const MaterialDemand &demand,
        std::optional<std::uint32_t> technique,
        std::span<const asset::MaterialImage> images,
        NativeMaterialBindings &target,
        MaterialError &operation_failure) {

        std::vector<std::uint32_t> formats;
        for (const auto &image : images) {
            formats.push_back(image.description.dxgi_format);
        }
        if (!project_material_layer_images(packet, demand, formats, images, target, operation_failure)) {
            return false;
        }
        for (const auto &resource : table_rows(demand.contract(), "image_sources")) {
            std::uint8_t read_1;
            if (diagnostics::Failure read_1_failure;
                !materials::declarations::scalar(resource, read_1, read_1_failure)) {
                operation_failure = read_1_failure;
                return false;
            }
            std::uint32_t read_2;
            if (!packet.texture(read_1, read_2, operation_failure)) {
                return false;
            }

            (void)std::move(read_2);
        }
        std::vector<MaterialGlobalImageRequest> requests;
        if (!material_global_image_requests(raw, demand, technique, requests, operation_failure)) {
            return false;
        }
        for (const auto &input : table_rows(demand.contract(), "globals")) {
            bool active;
            if (!demand.image_input_active(input, active, operation_failure)) {
                return false;
            }
            if (!active) {
                continue;
            }
            const materials::Declaration *slot_field;
            if (diagnostics::Failure slot_field_failure;
                !materials::declarations::field(input, "slot", slot_field, slot_field_failure)) {
                operation_failure = slot_field_failure;
                return false;
            }
            std::string slot;
            if (diagnostics::Failure slot_failure;
                !materials::declarations::scalar((*slot_field), slot, slot_failure)) {
                operation_failure = slot_failure;
                return false;
            }
            const auto request = std::find_if(requests.begin(), requests.end(), [&](const auto &r) {
                return r.slot == slot;
            });
            if (request == requests.end()) {
                if (input.contains("shader_sha256")) {
                    const material_evidence::Technique *selected;
                    std::optional<std::string> identity;
                    if (!material_technique(raw, technique, selected, operation_failure) ||
                        !material_shader_identity(selected, "ps", identity, operation_failure)) {
                        return false;
                    }
                    bool admitted = false;
                    for (const auto &expected : table_rows(input, "shader_sha256")) {
                        std::string value;
                        if (diagnostics::Failure identity_failure;
                            !materials::declarations::scalar(expected, value, identity_failure)) {
                            operation_failure = identity_failure;
                            return false;
                        }
                        admitted = admitted || (identity && value == *identity);
                    }
                    if (identity && !admitted) {
                        continue;
                    }
                }
                bool read_4;
                if (diagnostics::Failure read_4_failure;
                    !materials::declarations::optional(input, "required", false, read_4, read_4_failure)) {
                    operation_failure = read_4_failure;
                    return false;
                }
                bool condition_read_8 = static_cast<bool>(std::move(read_4));
                if (condition_read_8) {
                    bool read_5;
                    if (diagnostics::Failure read_5_failure;
                        !materials::declarations::optional(input, "coverage_only", false, read_5, read_5_failure)) {
                        operation_failure = read_5_failure;
                        return false;
                    }
                    bool condition_read_7 = static_cast<bool>(!std::move(read_5));
                    if (!condition_read_7) {
                        std::optional<std::uint32_t> read_6_input_value;
                        if (!demand.coverage_kind(read_6_input_value, operation_failure)) {
                            return false;
                        }
                        auto read_6 = std::move(read_6_input_value);
                        condition_read_7 = static_cast<bool>(std::move(read_6));
                    }
                    condition_read_8 = static_cast<bool>(condition_read_7);
                }
                if (condition_read_8) {
                    operation_failure = unresolved(qcodex::localization::message(
                        "message.material-images.required_image_has_no_owning_program", {slot}));
                    return false;
                }

                continue;
            }
            const material_evidence::GlobalTexture *binding = nullptr;
            bool duplicate = false;
            for (const auto &candidate : raw.global_textures) {
                if (candidate.shader_sha256 == request->shader && candidate.resource == request->resource) {
                    if (binding) {
                        duplicate = true;
                    } else {
                        binding = &candidate;
                    }
                }
            }
            bool good = binding && !duplicate && !binding->diagnostic && binding->source_path &&
                !binding->source_path->empty() && binding->source_input_sha256 && hash(*binding->source_input_sha256) &&
                binding->source_revision && !binding->source_revision->empty() && binding->source_patched.has_value() &&
                binding->image.has_value();
            const std::uint32_t index = good ? *binding->image : 0;
            if (good) {
                bool condition_read_35 = static_cast<bool>(index < images.size());
                if (condition_read_35) {
                    bool read_34;
                    if (!material_global_image_matches(request->resource,
                            request->source_profile,
                            images[index].description,
                            read_34,
                            operation_failure)) {
                        return false;
                    }
                    condition_read_35 = static_cast<bool>(read_34);
                }
                if (condition_read_35) {
                    good = true;
                } else {
                    good = false;
                }
            }
            if (good) {
                material::TextureView read_36;
                if (!view(input, read_36, operation_failure)) {
                    return false;
                }
                target.textures[slot] = {index, std::move(read_36), {}};
            } else {
                bool read_37;
                if (diagnostics::Failure read_37_failure;
                    !materials::declarations::optional(input, "required", false, read_37, read_37_failure)) {
                    operation_failure = read_37_failure;
                    return false;
                }
                if (std::move(read_37)) {
                    operation_failure = unresolved(qcodex::localization::message(
                        "message.material-images.required_program_image_has_no_original_source_reference", {slot}));
                    return false;
                }
            }
        }
        for (const auto &declared : table_rows(demand.contract(), "local_images")) {
            std::optional<materials::Declaration> input;
            if (!descriptor(declared, demand, input, operation_failure)) {
                return false;
            }
            if (!input) {
                continue;
            }
            std::optional<std::uint32_t> index;
            if (!reference(*input, packet, index, operation_failure)) {
                return false;
            }
            const materials::Declaration *slot_field;
            if (diagnostics::Failure slot_field_failure;
                !materials::declarations::field((*input), "slot", slot_field, slot_field_failure)) {
                operation_failure = slot_field_failure;
                return false;
            }
            std::string slot;
            if (diagnostics::Failure slot_failure;
                !materials::declarations::scalar((*slot_field), slot, slot_failure)) {
                operation_failure = slot_failure;
                return false;
            }
            if (!index || *index >= images.size()) {
                bool read_39;
                if (diagnostics::Failure read_39_failure;
                    !materials::declarations::optional((*input), "required", false, read_39, read_39_failure)) {
                    operation_failure = read_39_failure;
                    return false;
                }
                if (std::move(read_39)) {
                    operation_failure = unresolved(qcodex::localization::message(
                        "message.material-images.required_local_image_has_no_source_metadata", {slot}));
                    return false;
                }

                continue;
            }
            bool read_41;
            if (!metadata(*input, images[*index].description, read_41, operation_failure)) {
                return false;
            }
            if (!read_41) {
                bool read_40;
                if (diagnostics::Failure read_40_failure;
                    !materials::declarations::optional((*input), "required", false, read_40, read_40_failure)) {
                    operation_failure = read_40_failure;
                    return false;
                }
                if (std::move(read_40)) {
                    operation_failure = invalid(qcodex::localization::message(
                        "message.material-images.required_local_image_metadata_does_not_satisfy_shader_input", {slot}));
                    return false;
                }

                continue;
            }

            std::optional<materials::Declaration> read_43;
            if (!local(declared, demand, read_43, operation_failure)) {
                return false;
            }
            if (std::move(read_43)) {
                material::TextureView read_42;
                if (!view(*input, read_42, operation_failure)) {
                    return false;
                }
                target.textures[slot] = {*index, std::move(read_42), {}};
            }
        }

        return true;
    }
    bool material_image_reads(const materials::Declaration &contract,
        const NativeMaterialBindings &bindings,
        std::map<std::uint32_t, asset::ImageReadOptions> &operation_output,
        MaterialError &operation_failure) {

        std::map<std::uint32_t, asset::ImageReadOptions> out;
        for (const auto &[slot, ref] : bindings.textures) {
            auto &options = out[ref.image];
            const materials::Declaration *read_1;
            if (!named(contract, "globals", slot, read_1, operation_failure)) {
                return false;
            }
            if (read_1) {
                options.mip = 0;
            } else {
                const materials::Declaration *read_2;
                if (!named(contract, "local_images", slot, read_2, operation_failure)) {
                    return false;
                }
                const auto *input = read_2;
                bool condition_read_4 = static_cast<bool>(input);
                if (condition_read_4) {
                    bool read_3;
                    if (diagnostics::Failure read_3_failure;
                        !materials::declarations::optional((*input), "mip_zero", false, read_3, read_3_failure)) {
                        operation_failure = read_3_failure;
                        return false;
                    }
                    condition_read_4 = static_cast<bool>(std::move(read_3));
                }
                if (condition_read_4) {
                    options.mip = 0;
                }
            }
        }
        for (const auto &table : table_rows(contract, "data_tables")) {
            const materials::Declaration *slot_field;
            if (diagnostics::Failure slot_field_failure;
                !materials::declarations::field(table, "slot", slot_field, slot_field_failure)) {
                operation_failure = slot_field_failure;
                return false;
            }
            std::string slot;
            if (diagnostics::Failure slot_failure;
                !materials::declarations::scalar((*slot_field), slot, slot_failure)) {
                operation_failure = slot_failure;
                return false;
            }
            const auto found = bindings.textures.find(slot);
            if (found == bindings.textures.end()) {
                operation_failure = diagnostics::Failure{"required_input_missing",
                    qcodex::localization::message(
                        "message.material-images.original_data_table_binding_unavailable", {slot})};
                return false;
            }
            TableDomain read_6;
            if (!table_domain(table, bindings, read_6, operation_failure)) {
                return false;
            }
            (void)std::move(read_6);
            auto &options = out[found->second.image];
            options.mip = 0;
            options.rgba = true;
        }
        operation_output = std::move(out);
        return true;
    }
    bool validate_material_image_payloads(const materials::Declaration &contract,
        const NativeMaterialBindings &bindings,
        std::span<const asset::MaterialImage> images,
        MaterialError &operation_failure) {

        for (const auto &[slot, ref] : bindings.textures) {
            if (ref.image >= images.size()) {
                operation_failure = diagnostics::Failure{"required_input_missing",
                    qcodex::localization::message("message.material-images.image_binding_exceeds_inputs", {slot})};
                return false;
            }
            const auto &record = images[ref.image];
            const auto &image = record.description;
            asset::ImageDimension dim = asset::ImageDimension::d2;
            std::vector<std::uint32_t> formats;
            if (!material_sample_formats(contract, slot, formats, operation_failure)) {
                return false;
            }
            bool zero = false, chain = false, unit_rgba8 = false, unit_bc4 = false;
            const materials::Declaration *read_8;
            if (!named(contract, "globals", slot, read_8, operation_failure)) {
                return false;
            }
            if (const auto *input = read_8) {
                const materials::Declaration *resource_field;
                if (diagnostics::Failure resource_field_failure;
                    !materials::declarations::field((*input), "resource", resource_field, resource_field_failure)) {
                    operation_failure = resource_field_failure;
                    return false;
                }
                std::uint32_t read_2;
                if (diagnostics::Failure read_2_failure;
                    !materials::declarations::scalar((*resource_field), read_2, read_2_failure)) {
                    operation_failure = read_2_failure;
                    return false;
                }
                const global_images::Source *source;
                std::string source_profile;
                if (diagnostics::Failure profile_failure; !materials::declarations::optional(
                        *input, "source_profile", std::string{}, source_profile, profile_failure)) {
                    operation_failure = profile_failure;
                    return false;
                }
                if (!global(read_2, source_profile, source, operation_failure)) {
                    return false;
                }
                if (!dimension(source->dimension, dim, operation_failure)) {
                    return false;
                }
                formats = source->formats;
            } else {
                const materials::Declaration *read_14;
                if (!named(contract, "local_images", slot, read_14, operation_failure)) {
                    return false;
                }
                if (const auto *local_input = read_14) {
                    if (diagnostics::Failure field_failure;
                        !materials::declarations::optional(
                            *local_input, "unit_rgba8", false, unit_rgba8, field_failure) ||
                        !materials::declarations::optional(*local_input, "unit_bc4", false, unit_bc4, field_failure)) {
                        operation_failure = field_failure;
                        return false;
                    }

                    if (local_input->contains("dimension")) {
                        const materials::Declaration *dimension_field;
                        if (diagnostics::Failure dimension_field_failure; !materials::declarations::field(
                                (*local_input), "dimension", dimension_field, dimension_field_failure)) {
                            operation_failure = dimension_field_failure;
                            return false;
                        }
                        std::string read_10;
                        if (diagnostics::Failure read_10_failure;
                            !materials::declarations::scalar((*dimension_field), read_10, read_10_failure)) {
                            operation_failure = read_10_failure;
                            return false;
                        }
                        asset::ImageDimension read_11;
                        if (!dimension(std::move(read_10), read_11, operation_failure)) {
                            return false;
                        }
                        dim = std::move(read_11);
                    }
                    bool read_12;
                    if (diagnostics::Failure read_12_failure; !materials::declarations::optional(
                            (*local_input), "mip_zero", false, read_12, read_12_failure)) {
                        operation_failure = read_12_failure;
                        return false;
                    }
                    zero = std::move(read_12);
                    bool read_13;
                    if (diagnostics::Failure read_13_failure; !materials::declarations::optional(
                            (*local_input), "mip_chain", false, read_13, read_13_failure)) {
                        operation_failure = read_13_failure;
                        return false;
                    }
                    chain = std::move(read_13);
                }
            }

            const bool preview_pixels = !zero && !chain && dim == asset::ImageDimension::d2 &&
                image.native_preview_omitted && image.selected_mip && image.native_payload().empty() &&
                image.pixel_width && image.pixel_height &&
                std::uint64_t(image.pixel_width) * image.pixel_height * 4 == image.rgba.size();
            if (record.diagnostic || image.dimension != dim ||
                std::find(formats.begin(), formats.end(), image.dxgi_format) == formats.end() || image.source.empty() ||
                !hash(image.source_sha256) || (zero && image.selected_mip != 0) ||
                (!bytes_complete(image, chain) && !preview_pixels)) {
                operation_failure = diagnostics::Failure{"required_input_missing",
                    qcodex::localization::message(
                        "message.material-images.actual_selected_native_payload_topology_unavailable", {slot})};
                return false;
            }
            // 单位覆盖由本次实际原图核验；BC4 用生产解码器核对单块的全部 16 个红通道值。
            if (unit_rgba8 || unit_bc4) {
                const auto &bytes = image.native_payload();
                const bool complete_plane =
                    image.depth == 1u && image.array_layers == 1u && image.mip_count == 1u && image.selected_mip == 0u;
                const auto full_value = [](std::uint8_t value) {
                    return value == 255u;
                };
                bool unit = complete_plane && unit_rgba8 && image.dxgi_format == 29u && image.width == 1u &&
                    image.height == 1u && bytes.size() == 4u && std::ranges::all_of(bytes, full_value);
                if (complete_plane && unit_bc4 && image.dxgi_format == 80u && !image.srgb && image.width == 4u &&
                    image.height == 4u && bytes.size() == 8u) {
                    qcodex::image::PixelBuffer decoded;
                    diagnostics::Failure decode_failure;
                    if (!qcodex::image::decode_surface({4, 4, 80, bytes}, decoded, decode_failure)) {
                        operation_failure = std::move(decode_failure);
                        return false;
                    }
                    unit = decoded.width == 4u && decoded.height == 4u && decoded.dxgi_format == 61u &&
                        decoded.bytes.size() == 16u && std::ranges::all_of(decoded.bytes, full_value);
                }
                if (!unit) {
                    operation_failure = MaterialInputError(MaterialFailure::unresolved_source,
                        "native_map6e91.pre_coverage_unit",
                        "Own unit pre coverage requires a complete original mip0 with unit values in the declared "
                        "RGBA8-sRGB or BC4 layout");
                    return false;
                }
            }
        }
        return validate_material_data_tables(contract, bindings, images, operation_failure);
    }
    bool validate_material_data_tables(const materials::Declaration &contract,
        const NativeMaterialBindings &bindings,
        std::span<const asset::MaterialImage> images,
        MaterialError &operation_failure) {

        for (const auto &table : table_rows(contract, "data_tables")) {
            const materials::Declaration *slot_field;
            if (diagnostics::Failure slot_field_failure;
                !materials::declarations::field(table, "slot", slot_field, slot_field_failure)) {
                operation_failure = slot_field_failure;
                return false;
            }
            std::string slot;
            if (diagnostics::Failure slot_failure;
                !materials::declarations::scalar((*slot_field), slot, slot_failure)) {
                operation_failure = slot_failure;
                return false;
            }
            const auto found = bindings.textures.find(slot);
            if (found == bindings.textures.end()) {
                operation_failure = diagnostics::Failure{"required_input_missing",
                    qcodex::localization::message(
                        "message.material-images.original_data_table_binding_unavailable", {slot})};
                return false;
            }
            if (found->second.image >= images.size()) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.material-images.data_table_image_index_exceeds_inputs")};
                return false;
            }
            const auto &record = images[found->second.image];
            const auto &image = record.description;
            TableDomain domain;
            if (!table_domain(table, bindings, domain, operation_failure)) {
                return false;
            }
            if (image.width < domain.width || image.height < domain.height || !image.mip_count ||
                image.dxgi_format != 28 || image.srgb) {
                operation_failure = diagnostics::Failure{"semantic_unknown",
                    qcodex::localization::message(
                        "message.material-images.original_data_table_format_or_extent_differs", {slot})};
                return false;
            }
            const auto size = std::uint64_t(image.width) * image.height * 4;
            if (record.diagnostic || image.selected_mip != 0 || image.pixel_width != image.width ||
                image.pixel_height != image.height || size != image.native_payload().size() ||
                image.rgba != image.native_payload()) {
                operation_failure = diagnostics::Failure{"required_input_missing",
                    qcodex::localization::message(
                        "message.material-images.complete_original_mip0_data_unavailable", {slot})};
                return false;
            }
            if (image.source.empty() || !hash(image.source_sha256)) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message(
                        "message.material-images.original_data_table_source_unavailable", {slot})};
                return false;
            }
        }

        return true;
    }
} // namespace qcodex::asset_readers::ff25::native
