#include <qcodex/localization/message.hpp>
#include <qcodex/asset_readers/model/encoding.hpp>
#include "material_program_inputs.hpp"
#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <format>
namespace qcodex::asset_readers::ff24::native::rules {
    namespace {
        /// @brief 读取低字节声明的资源对应的高字节下标；同一资源存在不同下标时无唯一绑定。
        std::optional<std::uint8_t> binding_index(std::span<const std::uint16_t> bindings, std::uint8_t resource) {
            std::optional<std::uint8_t> result;
            for (const auto binding : bindings) {
                if (static_cast<std::uint8_t>(binding) != resource) {
                    continue;
                }
                const auto index = static_cast<std::uint8_t>(binding >> 8u);
                if (result && *result != index) {
                    return {};
                }
                result = index;
            }
            return result;
        }
    }

    std::optional<model::BasicMaterialInput> basic_model_preview_input(
        const MaterialSnapshot &fields, const asset::MaterialData &source, std::size_t image_count) {
        Input native_input{fields};
        diagnostics::Failure failure;
        if (!native_input.initialize(failure)) {
            return {};
        }
        const auto constant = [&](std::uint8_t resource) -> const Block * {
            const auto index = binding_index(native_input.table38, resource);
            return index ? &native_input.values[*index] : nullptr;
        };
        const auto image = [&](std::uint8_t resource) -> std::optional<std::uint32_t> {
            const auto slot = binding_index(native_input.table28, resource);
            if (!slot || *slot >= source.texture_slots.size()) {
                return {};
            }
            const auto index = source.texture_slots[*slot].image;
            return index && *index < image_count ? index : std::nullopt;
        };

        // 与层解析相同：C0 控制首层的 R0 基础色（位4）和 R4 NOG（位5）。
        constexpr std::uint32_t base_color_enabled = 1u << 4u, packed_normal_enabled = 1u << 5u;
        RuleFailure issue;
        std::array<std::uint32_t, 4> control{};
        const auto *base = constant(0u);
        if (!base || !words(*base, control, issue) || (control[0] & base_color_enabled) == 0u) {
            return {};
        }
        const auto base_color = image(0u);
        if (!base_color) {
            return {};
        }

        model::BasicMaterialInput result;
        result.color = *base_color;
        const auto warning = [&](const char *code, const char *behavior, const char *message) {
            result.issues.push_back({material::IssueSeverity::warning, "algorithm", code, behavior, message});
        };
        for (std::uint8_t layer = 1u; layer < 4u; ++layer) {
            const auto *block = constant(layer);
            std::array<std::uint32_t, 4> later{};
            if (block && words(*block, later, issue) && (later[0] | later[1]) != 0u) {
                warning("native_slot_layers_omitted", "layer_composition", "The preview draws only the first native layer");
                break;
            }
        }

        const auto *color = native_input.technique(24u);
        State draw_state;
        if (color && state(*color, draw_state, issue)) {
            result.two_sided = draw_state.two_sided;
            if (draw_state.blend == "additive") {
                result.blend = material::BlendMode::additive;
            } else if (draw_state.blend == "translucent") {
                result.blend = material::BlendMode::translucent;
            } else if (draw_state.blend == "premultiplied") {
                result.blend = material::BlendMode::premultiplied;
            } else if (draw_state.blend != "opaque") {
                warning("native_slot_draw_state_approximated", "blend_and_depth",
                    "The preview uses opaque draw state for native scene composition");
            }
            if (result.blend) {
                result.depth = !draw_state.depth_test ? material::DepthMode::disabled
                    : draw_state.depth_write        ? material::DepthMode::read_write
                                                    : material::DepthMode::read_only;
                warning("native_slot_opacity_approximated", "opacity",
                    "The preview retains the native blend mode with unit opacity and local lighting");
            }
        } else {
            warning("native_slot_draw_state_approximated", "blend_and_depth",
                "The native color pass state is unavailable; the preview uses opaque draw state");
        }
        if (native_input.technique(0u)) {
            warning("native_slot_depth_coverage_omitted", "depth_coverage",
                "The preview omits native depth-pass coverage outside the local surface implementation");
        }

        const auto *coefficients_block = constant(4u);
        std::array<std::uint32_t, 4> coefficients{};
        const bool has_coefficients = coefficients_block && words(*coefficients_block, coefficients, issue);
        result.normal_expected = (control[0] & packed_normal_enabled) != 0u;
        if (has_coefficients) {
            result.reflectance_word = coefficients[0];
            result.normal_word = coefficients[1];
            if (result.normal_expected) {
                result.normal = image(4u);
            }
        }
        if (const auto *tint = constant(12u)) {
            result.tint = squared_rgb(*tint);
        }

        // 仅在原首层静态主 UV 与单格图集下应用文件变换。未知坐标分支仍可用网格 UV 检视基础色。
        const auto *uv_block = constant(16u);
        std::array<std::uint32_t, 4> uv{};
        if (has_coefficients && (coefficients[0] >> 16u) == 0x0101u && control[1] == 0u && uv_block &&
            words(*uv_block, uv, issue) && (uv[1] >> 16u) == 0u && uv[2] == 0u && uv[3] == 0x3c003c00u) {
            const auto half = [](std::uint32_t value) {
                return model::half_float(static_cast<std::uint16_t>(value));
            };
            const asset::Vec2 scale{half((control[2] << 4u) & 32752u), half((control[2] >> 7u) & 32752u)};
            const asset::Vec2 offset{half(control[3]), half(control[3] >> 16u)};
            const auto angle = half((control[2] >> 22u) << 5u);
            if (std::isfinite(scale[0]) && std::isfinite(scale[1]) && scale[0] > 0.0f && scale[1] > 0.0f &&
                std::isfinite(offset[0]) && std::isfinite(offset[1]) && std::isfinite(angle)) {
                result.scale = scale;
                result.offset = offset;
                result.angle = angle;
                return result;
            }
        }
        warning("native_slot_uv_approximated", "uv",
            "The preview uses primary mesh UV without unsupported or invalid native UV controls");
        return result;
    }

    bool Input::initialize(diagnostics::Failure &operation_failure) {
        const auto &value = fields;
        this->table28 = value.table_28;
        this->table38 = value.table_38;
        this->values.clear();
        this->values.reserve(value.values.size());
        for (const auto &row : value.values) {
            if (row.size() != 16) {
                operation_failure = {"invalid_content", "Invalid material constant row length"};
                return false;
            }
            Block block;
            std::ranges::copy(row, block.begin());
            this->values.push_back(block);
        }
        const auto [binding_count, image_count, constant_count, value_count] = value.coordinates().counts;
        if (!value.has_header() || this->table28.size() != value.header[binding_count] ||
            this->table38.size() != value.header[constant_count] || this->values.size() != value.header[value_count] ||
            value.images.size() != value.header[image_count]) {
            operation_failure = {"invalid_content",
                localization::message(
                    "message.material-rule-inputs.iw_ff24_rule_input_counts_differ_from_its_native_header")};
            return false;
        }
        for (const auto binding : this->table28) {
            if ((binding >> 8) >= value.header[image_count]) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    localization::message(
                        "message.material-rule-inputs.iw_ff24_texture_binding_exceeds_image_records")};
                return false;
            }
        }
        for (const auto binding : this->table38) {
            if ((binding >> 8) >= this->values.size()) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    localization::message("message.material-rule-inputs.iw_ff24_constant_binding_exceeds_values")};
                return false;
            }
        }
        return true;
    }

    bool Input::constant(
        std::uint8_t resource, std::size_t offset, Block &operation_output, RuleFailure &operation_failure) const {
        if (offset < 36 || (offset - 36) % 16) {
            operation_failure = Issue{
                "layout", qcodex::localization::message("message.material-rule-inputs.constant_offset_is_not_aligned")};
            return false;
        }
        const auto index = (offset - 36) / 16;
        if (index >= table38.size() || std::uint8_t(table38[index]) != resource) {
            operation_failure = Issue{"layout",
                qcodex::localization::message(
                    "message.material-rule-inputs.constant_resource_is_not_at", {resource, offset})};
            return false;
        }
        const auto value = table38[index] >> 8;
        if (value >= values.size()) {
            operation_failure = Issue{"constant",
                qcodex::localization::message(
                    "message.material-rule-inputs.constant_resource_has_no_value", {resource})};
            return false;
        }
        operation_output = values[value];
        return true;
    }
    bool Input::texture(std::uint8_t resource,
        std::size_t offset,
        std::uint32_t &operation_output,
        RuleFailure &operation_failure) const {
        const auto start = 36 + table38.size() * 16;
        if (offset < start || (offset - start) % 4) {
            operation_failure = Issue{"layout",
                qcodex::localization::message("message.material-rule-inputs.texture_descriptor_offset_is_not_aligned")};
            return false;
        }
        const auto index = (offset - start) / 4;
        if (index >= table28.size() || std::uint8_t(table28[index]) != resource) {
            operation_failure = Issue{"layout",
                qcodex::localization::message(
                    "message.material-rule-inputs.texture_resource_is_not_at", {resource, offset})};
            return false;
        }
        const auto slot = std::uint32_t(table28[index] >> 8);
        if (slot >= fields.images.size()) {
            operation_failure = Issue{"texture",
                qcodex::localization::message(
                    "message.material-rule-inputs.texture_binding_exceeds_native_image_array")};
            return false;
        }
        operation_output = slot;
        return true;
    }
    const MaterialTechnique *Input::technique(std::uint32_t kind) const {
        if (fields.techset) {
            for (const auto &technique : fields.techset->techniques) {
                if (technique && technique->kind == kind) {
                    return &*technique;
                }
            }
        }
        return nullptr;
    }
    std::uint64_t shader_native_key(const MaterialShader &shader) {
        const auto &layout = shader.coordinates();
        std::uint64_t key;
        diagnostics::Failure failure;
        return shader.header.size() == layout.size && u64(shader.header, layout.key, key, failure) ? key : 0;
    }
    std::uint64_t native_stage_key(const MaterialTechnique &technique, std::string_view stage) {
        const MaterialShader *match = nullptr;
        for (const auto &shader : technique.shaders) {
            if (!shader || shader->stage != stage) {
                continue;
            }
            if (match) {
                return 0;
            }
            match = &*shader;
        }
        return match ? shader_native_key(*match) : 0;
    }
    bool stage_matches(const MaterialTechnique &technique, std::string_view name, std::string_view program) {
        const auto &declared = name == "vs" ? technique.program_vertex : technique.program_pixel;
        return !declared.empty() && declared == program &&
            std::ranges::any_of(technique.shaders, [&](const auto &shader) {
                return shader && shader->stage == name;
            });
    }
    bool state(const MaterialTechnique &technique, State &operation_output, RuleFailure &operation_failure) {
        const auto &header = technique.header;
        if (!technique.has_header()) {
            operation_failure = Issue{"state",
                qcodex::localization::message(
                    "message.material-rule-inputs.technique_header_size_differs_from_iw_ff24_layout")};
            return false;
        }
        std::uint64_t raster;
        if (diagnostics::Failure raster_failure; !u64(header, technique.coordinates().raster, raster, raster_failure)) {
            operation_failure = raster_failure;
            return false;
        }
        std::uint64_t field;
        if (diagnostics::Failure field_failure; !u64(header, technique.coordinates().blend, field, field_failure)) {
            operation_failure = field_failure;
            return false;
        }
        constexpr std::array src = {2, 1, 3, 4, 5, 6, 7, 8, 9, 10, 16, 17, 18, 19, 2, 1};
        constexpr std::array dst = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 16, 17, 18, 19, 1, 2};
        constexpr std::array op = {1, 2, 3, 4, 5, 0, 8, 4};
        State value;
        if (!(field & 0x3fffff)) {
            value.blend = "opaque";
        } else {
            const auto source = src[field & 15];
            const auto destination = dst[(field >> 4) & 15];
            const auto operation = op[(field >> 8) & 7];
            if (operation == 1 && source == 2 && destination == 1) {
                value.blend = "opaque";
            } else if (operation == 1 && source == 2 && destination == 2) {
                value.blend = "additive";
            } else if (operation == 1 && source == 5 && destination == 6) {
                value.blend = "translucent";
            } else if (operation == 1 && source == 2 && destination == 6) {
                value.blend = "premultiplied";
            } else if (operation == 1 && source == 2 && destination == 17) {
                value.blend = "scene_composite";
            } else {
                operation_failure = Issue{"state",
                    qcodex::localization::message(
                        "message.material-rule-inputs.native_blend_field_exceeds_original_preview_states",
                        {std::format("{:016x}", field)})};
                return false;
            }
        }
        value.color_mask = std::uint8_t(~(field >> 32) & 15);
        constexpr std::array cull = {1, 3, 2, 0};
        const auto mode = cull[raster & 3];
        if (mode != 1 && mode != 3) {
            operation_failure = Issue{"state",
                qcodex::localization::message(
                    "message.material-rule-inputs.native_cull_mode_exceeds_original_preview_states")};
            return false;
        }
        value.two_sided = mode == 1;
        value.depth_test = (raster & 0xe00) != 0;
        value.depth_write = (raster & 0x200) != 0;
        operation_output = std::move(value);
        return true;
    }
    bool positive_half(std::uint32_t half, float &operation_output, RuleFailure &operation_failure) {
        if (half & 0x8000) {
            operation_failure = Issue{"coefficient",
                qcodex::localization::message(
                    "message.material-rule-inputs.native_coefficient_requires_a_nonnegative_half")};
            return false;
        }
        const auto exponent = (half >> 10) & 31;
        const auto fraction = half & 1023;
        if (exponent == 31) {
            operation_failure = Issue{"transmission_factor",
                qcodex::localization::message("message.material-rule-inputs.native_half_coefficient_is_not_finite")};
            return false;
        }
        operation_output = exponent ? std::ldexp(1.f + float(fraction) / 1024.f, int(exponent) - 15)
                                    : std::ldexp(float(fraction), -24);
        return true;
    }
    bool finite_half(std::uint32_t half, float &operation_output, RuleFailure &operation_failure) {
        float value;
        if (!positive_half(half & 0x7fff, value, operation_failure)) {
            return false;
        }
        operation_output = half & 0x8000 ? -value : value;
        return true;
    }
    bool words(const Block &value, std::array<std::uint32_t, 4> &operation_output, RuleFailure &operation_failure) {
        std::uint32_t read_1;
        if (diagnostics::Failure read_1_failure; !u32(value, 0, read_1, read_1_failure)) {
            operation_failure = read_1_failure;
            return false;
        }
        std::uint32_t read_2;
        if (diagnostics::Failure read_2_failure; !u32(value, 4, read_2, read_2_failure)) {
            operation_failure = read_2_failure;
            return false;
        }
        std::uint32_t read_3;
        if (diagnostics::Failure read_3_failure; !u32(value, 8, read_3, read_3_failure)) {
            operation_failure = read_3_failure;
            return false;
        }
        std::uint32_t read_4;
        if (diagnostics::Failure read_4_failure; !u32(value, 12, read_4, read_4_failure)) {
            operation_failure = read_4_failure;
            return false;
        }
        operation_output = std::array<std::uint32_t, 4>{read_1, read_2, read_3, read_4};
        return true;
    }
    std::array<float, 3> squared_rgb(const Block &value) {
        std::array<float, 3> rgb{};
        for (std::size_t n = 0; n < 3; ++n) {
            const float c = float(value[n]) / 255.f;
            rgb[n] = c * c;
        }
        return rgb;
    }
    bool projection(const Input &native, std::optional<std::string> &output, RuleFailure &) {
        if (!native.fields.techset || !native.fields.techset->appearance_projection) {
            output.reset();
            return true;
        }
        const auto &issue = native.fields.techset->appearance_projection->complete_graph_diagnostic;
        output = localization::render(
            localization::message(
                "message.material-rule-inputs.only_fully_compared_color_depth_techniques_0_24_participate_complete_techset_conflict",
                {issue.code, issue.message}),
            "en");
        return true;
    }
    bool emission(const Input &native,
        std::uint8_t layer,
        std::uint32_t word,
        std::optional<MaterialEmission> &operation_output,
        RuleFailure &operation_failure) {
        if (!(word & 64)) {
            operation_output.reset();
            return true;
        }
        Block read_1;
        if (!native.constant(8 + layer, 164 + std::size_t(layer) * 16, read_1, operation_failure)) {
            return false;
        }
        const auto &value = std::move(read_1);
        std::uint32_t packed;
        if (diagnostics::Failure packed_failure; !u32(value, 4, packed, packed_failure)) {
            operation_failure = packed_failure;
            return false;
        }
        std::uint32_t read_2;
        if (!native.texture(
                8 + layer, 36 + native.table38.size() * 16 + 32 + std::size_t(layer) * 4, read_2, operation_failure)) {
            return false;
        }
        float read_3;
        if (!positive_half((packed << 4) & 32752, read_3, operation_failure)) {
            return false;
        }
        float read_4;
        if (!positive_half((packed >> 7) & 32752, read_4, operation_failure)) {
            return false;
        }
        float read_5;
        if (!positive_half((packed >> 22) << 5, read_5, operation_failure)) {
            return false;
        }
        operation_output = MaterialEmission{read_2, {read_3, read_4, read_5}, (word & 131072) != 0};
        return true;
    }
    bool distortion(
        const Input &native, std::optional<MaterialDistortion> &operation_output, RuleFailure &operation_failure) {
        Block read_1;
        if (!native.constant(36, 484, read_1, operation_failure)) {
            return false;
        }
        const auto &flags = std::move(read_1);
        std::uint32_t read_2;
        if (diagnostics::Failure read_2_failure; !u32(flags, 4, read_2, read_2_failure)) {
            operation_failure = read_2_failure;
            return false;
        }
        if (read_2 & 0x04000000) {
            operation_failure = Issue{"distortion_uv",
                qcodex::localization::message(
                    "message.material-rule-inputs.uv_disturbance_uses_an_unavailable_second_vertex_uv")};
            return false;
        }

        Block read_3;
        if (!native.constant(52, 500, read_3, operation_failure)) {
            return false;
        }
        const auto &control = std::move(read_3);
        Block read_4;
        if (!native.constant(53, 516, read_4, operation_failure)) {
            return false;
        }
        const auto &strength = std::move(read_4);
        std::array<float, 4> a{}, b{};
        for (std::size_t n = 0; n < 4; ++n) {
            std::uint32_t read_5;
            if (diagnostics::Failure read_5_failure; !u32(control, n * 4, read_5, read_5_failure)) {
                operation_failure = read_5_failure;
                return false;
            }
            a[n] = std::bit_cast<float>(read_5);
            std::uint32_t read_6;
            if (diagnostics::Failure read_6_failure; !u32(strength, n * 4, read_6, read_6_failure)) {
                operation_failure = read_6_failure;
                return false;
            }
            b[n] = std::bit_cast<float>(read_6);
            if (!std::isfinite(a[n]) || !std::isfinite(b[n])) {
                operation_failure = Issue{"distortion_uv",
                    qcodex::localization::message(
                        "message.material-rule-inputs.uv_disturbance_parameters_are_not_finite")};
                return false;
            }
        }
        std::uint32_t read_7;
        if (!native.texture(20, 36 + native.table38.size() * 16 + 80, read_7, operation_failure)) {
            return false;
        }
        operation_output = MaterialDistortion{read_7, material_evidence_floats(a), material_evidence_floats(b)};
        return true;
    }
    bool height_weights(const Input &native,
        bool view,
        std::size_t image_offset,
        std::optional<MaterialHeightWeights> &operation_output,
        RuleFailure &operation_failure) {
        std::array<std::array<std::uint32_t, 4>, 4> flags{}, coefficients{};
        std::array<std::array<std::uint32_t, 4>, 3> controls{};
        for (std::uint8_t i = 0; i < 4; ++i) {
            Block read_1;
            if (!native.constant(i, 36 + 16 * i, read_1, operation_failure)) {
                return false;
            }
            std::array<std::uint32_t, 4> read_2;
            if (!words(std::move(read_1), read_2, operation_failure)) {
                return false;
            }
            flags[i] = std::move(read_2);
            Block read_3;
            if (!native.constant(4 + i, 100 + 16 * i, read_3, operation_failure)) {
                return false;
            }
            std::array<std::uint32_t, 4> read_4;
            if (!words(std::move(read_3), read_4, operation_failure)) {
                return false;
            }
            coefficients[i] = std::move(read_4);
            const auto packed = coefficients[i][3];
            if (float validated_value; !positive_half((packed << 4) & 32752, validated_value, operation_failure)) {
                return false;
            }
            if (float validated_value; !positive_half((packed >> 7) & 32752, validated_value, operation_failure)) {
                return false;
            }
        }
        for (std::uint8_t i = 0; i < 3; ++i) {
            Block read_5;
            if (!native.constant(25 + i, 436 + 16 * i, read_5, operation_failure)) {
                return false;
            }
            std::array<std::uint32_t, 4> read_6;
            if (!words(std::move(read_5), read_6, operation_failure)) {
                return false;
            }
            controls[i] = std::move(read_6);
            for (std::size_t j = 0; j < 3; ++j) {
                for (const auto bits : {controls[i][j] & 0xffff, controls[i][j] >> 16}) {
                    if ((bits & 0x7c00) == 0x7c00) {
                        operation_failure = Issue{"height_weight",
                            qcodex::localization::message(
                                "message.material-rule-inputs.layer_weight_contains_a_non_finite_half_control")};
                        return false;
                    }
                }
            }
        }
        Block read_7;
        if (!native.constant(8, 164, read_7, operation_failure)) {
            return false;
        }
        std::uint32_t packed;
        if (diagnostics::Failure packed_failure; !u32(std::move(read_7), 4, packed, packed_failure)) {
            operation_failure = packed_failure;
            return false;
        }
        std::uint32_t read_8;
        if (!native.texture(51, 36 + native.table38.size() * 16 + image_offset, read_8, operation_failure)) {
            return false;
        }
        float read_9;
        if (!positive_half((packed << 4) & 32752, read_9, operation_failure)) {
            return false;
        }
        operation_output = MaterialHeightWeights{read_8, flags, coefficients, controls, read_9, view};
        return true;
    }
    namespace {
        bool layer_transmission(const Input &native,
            std::uint8_t layer,
            std::uint32_t word,
            std::optional<MaterialLayerTransmission> &operation_output,
            RuleFailure &operation_failure) {
            const auto start = 36 + 16 * native.table38.size();
            Block read_1;
            if (!native.constant(8 + layer, 164 + 16 * layer, read_1, operation_failure)) {
                return false;
            }
            const auto &value = std::move(read_1);
            std::uint32_t packed;
            if (diagnostics::Failure packed_failure; !u32(value, 8, packed, packed_failure)) {
                operation_failure = packed_failure;
                return false;
            }
            std::optional<std::uint32_t> absorption, thickness;
            if (word & 1024) {
                std::uint32_t read_2;
                if (!native.texture(34 + layer, start + 108 + 4 * layer, read_2, operation_failure)) {
                    return false;
                }
                absorption = read_2;
            }
            if (word & 2048) {
                std::uint32_t read_3;
                if (!native.texture(38 + layer, start + 124 + 4 * layer, read_3, operation_failure)) {
                    return false;
                }
                thickness = read_3;
            }
            const auto rgb = squared_rgb(value);
            float read_4;
            if (!positive_half((packed >> 7) & 32752, read_4, operation_failure)) {
                return false;
            }
            float read_5;
            if (!positive_half((packed << 4) & 32752, read_5, operation_failure)) {
                return false;
            }
            operation_output =
                MaterialLayerTransmission{absorption, thickness, {rgb[0], rgb[1], rgb[2], read_4}, read_5};
            return true;
        }
    } // namespace
    bool layers(const Input &native,
        std::size_t mask_offset,
        bool height,
        std::optional<MaterialLayers> &operation_output,
        RuleFailure &operation_failure,
        bool transmission) {
        const auto start = 36 + native.table38.size() * 16;
        Block read_1;
        if (!native.constant(36, 484, read_1, operation_failure)) {
            return false;
        }
        const auto &controls = std::move(read_1);
        std::optional<std::uint32_t> mask;
        std::uint32_t read_3;
        if (diagnostics::Failure read_3_failure; !u32(controls, 0, read_3, read_3_failure)) {
            operation_failure = read_3_failure;
            return false;
        }
        if (read_3 & 128) {
            std::uint32_t read_2;
            if (!native.texture(50, start + mask_offset, read_2, operation_failure)) {
                return false;
            }
            mask = read_2;
        }

        std::vector<std::optional<MaterialLayer>> fields;
        for (std::uint8_t i = 1; i <= 3; ++i) {
            Block read_4;
            if (!native.constant(i, 36 + 16 * i, read_4, operation_failure)) {
                return false;
            }
            std::array<std::uint32_t, 4> flags;
            if (!words(std::move(read_4), flags, operation_failure)) {
                return false;
            }
            if (!(flags[0] | flags[1])) {
                fields.push_back(std::nullopt);
                continue;
            }
            if ((flags[0] & (0x100 | 0x200 | 0x4000000 | 0x8000000 | 0x10000000)) ||
                (flags[1] & ~std::uint32_t(height ? 0x1c7 : 4))) {
                operation_failure = Issue{"layers_formula",
                    qcodex::localization::message(
                        "message.material-rule-inputs.layer_has_unrecovered_weight_tint_or_uv_branches", {i})};
                return false;
            }
            Block read_5;
            if (!native.constant(4 + i, 100 + 16 * i, read_5, operation_failure)) {
                return false;
            }
            const auto &coefficients = std::move(read_5);
            if (!coefficients[2] || !coefficients[3]) {
                operation_failure = Issue{"layers_uv",
                    qcodex::localization::message(
                        "message.material-rule-inputs.layer_texture_sequence_grid_is_zero", {i})};
                return false;
            }
            Block read_6;
            if (!native.constant(12 + i, 228 + 16 * i, read_6, operation_failure)) {
                return false;
            }
            const auto &tint = std::move(read_6);
            Block read_7;
            if (!native.constant(16 + i, 292 + 16 * i, read_7, operation_failure)) {
                return false;
            }
            std::array<std::uint32_t, 4> uv;
            if (!words(std::move(read_7), uv, operation_failure)) {
                return false;
            }
            for (const auto bits : std::array<std::uint16_t, 10>{std::uint16_t((flags[2] << 4) & 32752),
                     std::uint16_t((flags[2] >> 7) & 32752),
                     std::uint16_t((flags[2] >> 22) << 5),
                     std::uint16_t(flags[3]),
                     std::uint16_t(flags[3] >> 16),
                     std::uint16_t(uv[1] >> 16),
                     std::uint16_t(uv[2]),
                     std::uint16_t(uv[2] >> 16),
                     std::uint16_t(uv[3]),
                     std::uint16_t(uv[3] >> 16)}) {
                if ((bits & 0x7c00) == 0x7c00) {
                    operation_failure = Issue{"layers_uv",
                        qcodex::localization::message(
                            "message.material-rule-inputs.native_layer_uv_contains_a_non_finite_half")};
                    return false;
                }
            }
            const bool has_normal = (flags[0] & 32) != 0;
            std::optional<std::uint32_t> color, normal, opacity;
            if (flags[0] & 16) {
                std::uint32_t read_8;
                if (!native.texture(i, start + 4 * i, read_8, operation_failure)) {
                    return false;
                }
                color = read_8;
            }
            if (has_normal) {
                std::uint32_t read_9;
                if (!native.texture(4 + i, start + 16 + 4 * i, read_9, operation_failure)) {
                    return false;
                }
                normal = read_9;
            }
            if (flags[0] & 128) {
                std::uint32_t read_10;
                if (!native.texture(12 + i, start + 48 + 4 * i, read_10, operation_failure)) {
                    return false;
                }
                opacity = read_10;
            }
            std::array<float, 3> rgb{};
            for (std::size_t n = 0; n < 3; ++n) {
                const float c = float(tint[n]) / 255.f;
                rgb[n] = c * c;
            }
            std::optional<MaterialLayerTransmission> transmission_fields;
            if (transmission) {
                std::optional<MaterialLayerTransmission> value;
                if (!layer_transmission(native, i, flags[0], value, operation_failure)) {
                    return false;
                }
                transmission_fields = std::move(value);
            }
            std::optional<MaterialEmission> read_11;
            if (!emission(native, i, flags[0], read_11, operation_failure)) {
                return false;
            }
            std::uint32_t read_12;
            if (diagnostics::Failure read_12_failure; !u32(tint, 12, read_12, read_12_failure)) {
                operation_failure = read_12_failure;
                return false;
            }
            float read_13;
            if (!finite_half(read_12 >> 16, read_13, operation_failure)) {
                return false;
            }
            fields.emplace_back(MaterialLayer{color,
                normal,
                opacity,
                std::move(read_11),
                std::move(transmission_fields),
                flags,
                {float(coefficients[0]) / 255.f,
                    float(coefficients[1]) / 255.f,
                    has_normal ? float(coefficients[4]) / 255.f : 0.f,
                    has_normal ? float(coefficients[5]) / 255.f : 0.35f},
                {float(coefficients[6]) / 255.f, read_13, float(coefficients[2]), float(coefficients[3])},
                material_evidence_floats(rgb),
                uv});
        }
        operation_output = MaterialLayers{std::move(mask), std::move(fields)};
        return true;
    }
} // namespace qcodex::asset_readers::ff24::native::rules
