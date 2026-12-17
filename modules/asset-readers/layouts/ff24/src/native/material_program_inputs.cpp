#include <qcodex/asset_readers/iw_fastfile/lighting_signature.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/asset_readers/model/encoding.hpp>
#include "material_program_inputs.hpp"
#include "packed_geometry.hpp"
#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <format>
namespace qcodex::asset_readers::ff24::native::preview_inputs {
    namespace {
        // 预通道取高八位，第二层线性混合取低八位。
        bool unpack_colors(ByteSpan colors, std::size_t vertices, material::VertexMaterialInputs &inputs) {
            if (colors.empty()) {
                return true;
            }
            if (colors.size() != vertices * 4) {
                return false;
            }
            std::vector<asset::Vec4> values;
            values.reserve(vertices);
            for (std::size_t i = 3; i < colors.size(); i += 4) {
                values.push_back({colors[i - 3] / 255.f, 1, 1, colors[i] / 255.f});
            }
            inputs.colors = std::move(values);
            return true;
        }

        bool read_vertex_inputs(const asset::MeshData &mesh, material::VertexMaterialInputs &inputs) {
            diagnostics::Failure failure;
            if (mesh.payload.format == "ff24.world_mesh") {
                WorldMeshSnapshot world;
                WorldMeshLayout layout;
                std::uint32_t offset;
                if (!read_world_mesh_snapshot(mesh.payload, world, layout) ||
                    world.material_policy != world_material_reference_policy || !world.layer_source ||
                    !world.ugb52_colour || !u32(world.ugb, layout.colour, offset, failure) ||
                    (offset == 0) != world.ugb52_colour->empty()) {
                    return false;
                }
                return unpack_colors(*world.ugb52_colour, mesh.positions.size(), inputs);
            }
            model_geometry::SurfaceSnapshot surface;
            return model_geometry::mesh_record(mesh, surface, failure) &&
                unpack_colors(surface.colors, mesh.positions.size(), inputs);
        }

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

    std::optional<model::BasicMaterialInput> basic_preview_input(const MaterialSnapshot &fields,
        const asset::MaterialData &source,
        std::size_t image_count,
        bool world,
        asset::DataDiagnostic &diagnostic) {
        Input native_input{fields};
        diagnostics::Failure failure;
        if (!native_input.initialize(failure)) {
            diagnostic = {failure.code, failure.message};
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

        const auto *color = native_input.technique(22u);
        const auto *depth = native_input.technique(0u);
        if (!color && !world) {
            color = native_input.technique(24u);
        }
        State draw_state, prepass;
        diagnostics::Failure issue;
        const bool color_state = color && state(*color, draw_state, issue);
        const bool paired = color_state && draw_state.blend == "opaque" && !draw_state.depth_write &&
            draw_state.depth_function == 2 && depth && state(*depth, prepass, issue) && prepass.depth_write &&
            prepass.depth_function == 3 && prepass.two_sided == draw_state.two_sided;
        if (world) {
            if (!color_state) {
                diagnostic = {"native_world_color", "Missing or unsupported FF24 world request 22"};
                return {};
            }
            if (draw_state.blend != "opaque") {
                diagnostic = draw_state.blend == "scene_composite"
                    ? asset::DataDiagnostic{"native_world_dual_source", "World surface needs dual-source blending"}
                    : asset::DataDiagnostic{"native_world_blend", "World surface needs a separate blend pass"};
                return {};
            }
            // FF24 03732a5d 与附件行。主色只读 Equal，预通道写 GE。RT2 可声明但禁止写入。
            const auto stages = [](const MaterialTechnique &pass) {
                return pass.shaders.size() == 4 && pass.shaders[0] && pass.shaders[0]->stage == "vs" &&
                    !pass.shaders[1] && !pass.shaders[2] && pass.shaders[3] && pass.shaders[3]->stage == "ps";
            };
            constexpr std::array<std::uint8_t, 5> hdr{0x18, 0x23, 0x23, 0, 0};
            const auto depth_targets = [](const MaterialTechnique &pass) {
                const auto &rows = pass.table_78;
                for (std::size_t i = 0; i + 5 <= rows.size(); i += 5) {
                    if (rows[i] == 0x18 && rows[i + 1] == 0x1b && rows[i + 2] == 0x1a &&
                        (rows[i + 3] == 6 || rows[i + 3] == 0x12) && rows[i + 4] == 0) {
                        return true;
                    }
                }
                return false;
            };
            if (!paired || !depth_targets(*depth) || !stages(*color) || !stages(*depth) ||
                !std::ranges::equal(color->table_78, hdr) || draw_state.color_mask != 15 || prepass.color_mask != 1 ||
                fields.techset->header.size() < 10) {
                diagnostic = {"native_world_depth_pair", "Expected matching FF24 depth and dual HDR world passes"};
                return {};
            }
        }

        // 与层解析相同：C0 控制首层的 R0 基础色（位4）和 R4 NOG（位5）。
        constexpr std::uint32_t base_color_enabled = 1u << 4u, packed_normal_enabled = 1u << 5u;
        std::array<std::uint32_t, 4> control{};
        const auto *base = constant(0u);
        if (!base || !words(*base, control, issue) || (control[0] & base_color_enabled) == 0u) {
            diagnostic = {"native_slot_unavailable", "No enabled FF24 base colour input"};
            return {};
        }
        const auto base_color = image(0u);
        if (!base_color) {
            diagnostic = {"native_slot_unavailable", "No unique FF24 R0 base colour image"};
            return {};
        }

        model::BasicMaterialInput result;
        result.color = *base_color;
        const auto warning = [&](const char *code, const char *behavior, const char *message) {
            result.issues.push_back({material::IssueSeverity::warning, "algorithm", code, behavior, message});
        };
        if (color_state) {
            std::string_view vs, ps;
            for (const auto &shader : color->shaders) {
                if (shader && shader->program.program) {
                    if (shader->stage == "vs") {
                        vs = shader->program.program->lighting_signature;
                    } else if (shader->stage == "ps") {
                        ps = shader->program.program->lighting_signature;
                    }
                }
            }
            result.irradiance_interface = iw_fastfile::irradiance_interface(vs, ps);
            result.two_sided = draw_state.two_sided;
            if (draw_state.blend == "additive") {
                result.blend = material::BlendMode::additive;
            } else if (draw_state.blend == "translucent") {
                result.blend = material::BlendMode::translucent;
            } else if (draw_state.blend == "premultiplied") {
                result.blend = material::BlendMode::premultiplied;
            } else if (draw_state.blend != "opaque") {
                warning("native_slot_draw_state_approximated",
                    "blend_and_depth",
                    "The preview uses opaque draw state for native scene composition");
            }
            if (result.blend) {
                result.depth = !draw_state.depth_test ? material::DepthMode::disabled
                    : draw_state.depth_write          ? material::DepthMode::read_write
                                                      : material::DepthMode::read_only;
                warning("native_slot_opacity_approximated",
                    "opacity",
                    "The preview retains the native blend mode with unit opacity and local lighting");
            }
        } else {
            warning("native_slot_draw_state_approximated",
                "blend_and_depth",
                "The native color pass state is unavailable; the preview uses opaque draw state");
        }
        if (depth) {
            result.paired_depth = paired;
            // 首层 R12 位于 R0 后 12 个纹理索引。C36.x bit28 令权重固定为一。
            // 世界请求 0 的裁剪程序由技术集 +8 位 5 区分，不能仅用 C0 位 7。
            const bool masked = world ? (fields.techset->header[8] & 0x20u) != 0 : (control[0] & 0x80u) != 0;
            if (masked && result.paired_depth) {
                std::array<std::uint32_t, 4> flags{};
                const auto *block = constant(36u);
                if (block && words(*block, flags, issue)) {
                    result.coverage = image(12u);
                    result.camera_coverage = result.coverage.has_value();
                    // 世界 bit24 的 PS 先二值化。其余已核实的 PS 直接以红通道乘顶点权重。
                    if (world && !(control[0] & (1u << 24u))) {
                        result.coverage_response = 3u;
                    }
                    if ((flags[0] & (1u << 28u)) == 0) {
                        result.read_vertex_inputs = read_vertex_inputs;
                    }
                }
                warning("native_slot_coverage_partial",
                    "depth_coverage",
                    "Only static first-layer coverage is available without environmental or temporal modulation");
            }
        }

        // 请求 14 可以复用其他请求的阶段声明，但按自己的状态选择投影。
        const auto prepare_sun = [&]() -> std::optional<asset::SunDepth> {
            const auto *sun = native_input.technique(14u);
            State depth;
            if (!sun || !state(*sun, depth, issue) || !depth.depth_write || depth.depth_function != 3 ||
                !depth.sun_bias || !fields.techset || fields.techset->header.size() < 10 || sun->shaders.size() != 4 ||
                !sun->shaders[0] || sun->shaders[0]->stage != "vs" || !sun->shaders[3] ||
                sun->shaders[3]->stage != "ps") {
                warning("native_sun_depth_unavailable", "sun_depth", "Missing directional depth stages or state");
                return {};
            }
            const auto &header = fields.techset->header;
            if (header[9] & 0x40u) {
                warning(
                    "native_sun_explicit_depth", "sun_depth", "Explicit fragment depth needs projection parameters");
                return {};
            }
            asset::SunDepth result_depth{depth.two_sided};
            if (!(header[8] & 0x20u)) {
                return result_depth;
            }
            if (control[0] & (1u << 29u)) {
                warning("native_sun_auxiliary", "sun_depth", "Auxiliary alpha modulation is unavailable");
                return {};
            }
            std::array<std::uint32_t, 4> flags{};
            const auto *block = constant(36u);
            const auto mask = image(12u);
            if (!mask || !block || !words(*block, flags, issue) || (header[8] & 2u) || (flags[0] & (1u << 20u))) {
                warning("native_sun_mask", "sun_depth", "Unverified shadow mask or vertex weight");
                return {};
            }
            result_depth.coverage = asset::SunCoverage::threshold;
            result_depth.vertex_weight = !(flags[0] & (1u << 28u));
            if (result_depth.vertex_weight) {
                result.read_vertex_inputs = read_vertex_inputs;
            }
            result.coverage = mask;
            return result_depth;
        };
        if (world && (control[0] & 0x40u)) {
            warning("native_world_emission", "emission", "FF24 world layer emission is not evaluated");
        }
        if (draw_state.blend == "opaque") {
            result.sun_depth = prepare_sun();
        }
        const auto *coefficients_block = constant(4u);
        std::array<std::uint32_t, 4> coefficients{};
        const bool has_coefficients = coefficients_block && words(*coefficients_block, coefficients, issue);
        // 紧凑纹理表在常量表后。32 和 37 项布局的同一 R38 分别落在 +656 和 +736。
        const auto diffusion = [&](std::uint8_t layer, std::uint32_t flags, std::uint32_t packed) {
            model::BasicMaterialInput::Diffusion profile;
            const auto gain = (packed >> 16u) & 255u;
            if (!result.blend && (flags & 0x2000u) && gain != 0u) {
                profile.image = image(static_cast<std::uint8_t>(38u + layer));
                profile.gain = 2.f * float(gain) / 255.f;
                profile.rgb = (flags & 0x200000u) != 0u;
                const auto *block = constant(static_cast<std::uint8_t>(8u + layer));
                std::array<std::uint32_t, 4> thickness{};
                if (profile.image && result.camera_coverage && (flags & 0x800u) && block &&
                    words(*block, thickness, issue)) {
                    const float scale = model::half_float(static_cast<std::uint16_t>((thickness[2] << 4u) & 32752u));
                    if (std::isfinite(scale) && scale > 0.f) {
                        profile.thickness_gain = scale;
                    }
                }
                if (!profile.image) {
                    warning("native_diffusion_unavailable", "diffusion", "Missing FF24 layer diffusion image");
                }
            }
            return profile;
        };
        result.normal_expected = (control[0] & packed_normal_enabled) != 0u;
        if (has_coefficients) {
            result.diffusion = diffusion(0, control[0], coefficients[2]);
            result.reflectance_word = coefficients[0];
            result.normal_word = coefficients[1];
            if (result.normal_expected) {
                result.normal = image(4u);
            }
        }
        if (const auto *tint = constant(12u)) {
            result.tint = squared_rgb(*tint);
        }

        // C36.x bit11 开启第二层。只组装直取主 UV、无高度或环境遮罩、完整线性混合的分支。
        const auto read_row = [&](std::uint8_t id, auto &row) {
            const auto *block = constant(id);
            return block && words(*block, row, issue);
        };
        std::array<std::uint32_t, 4> flags{};
        if (read_row(36u, flags)) {
            result.tint_distance = (flags[0] & 0x40u) != 0u;
            if (result.two_sided && result.diffusion.thickness_gain > 0.f) {
                result.backface_normal = decltype(result.backface_normal)::geometric;
            }
            for (std::uint8_t layer = 1; layer < 4; ++layer) {
                std::array<std::uint32_t, 4> later{};
                if (!(flags[0] & (1u << (10u + layer))) || !read_row(layer, later) || !(later[0] | later[1])) {
                    continue;
                }
                constexpr auto channels = 0x01c00000u | base_color_enabled | packed_normal_enabled;
                // bit13 和 bit21 只切换散射贡献与取样通道。
                constexpr auto allowed = channels | 0x00202800u;
                std::array<std::uint32_t, 4> response{}, tile{}, transform{};
                const auto color_image = image(1u), normal_image = image(5u);
                const auto *tint = constant(13u);
                if (!world && layer == 1 && result.normal && (flags[0] & 0x80u) == 0u &&
                    (later[0] & channels) == channels && (later[0] & ~allowed) == 0u && later[1] == 4u &&
                    later[2] == 0x001e03c0u && later[3] == 0u && read_row(5u, response) &&
                    (response[0] >> 16u) == 0x101u && read_row(17u, tile) && !(tile[1] >> 16u) && !tile[2] &&
                    tile[3] == 0x3c003c00u && read_row(25u, transform) && transform[2] == 0x3c003c00u && tint &&
                    color_image && normal_image) {
                    auto &detail = result.layers.emplace_back();
                    detail.diffusion = diffusion(layer, later[0], response[2]);
                    detail.color = color_image;
                    detail.normal = normal_image;
                    detail.reflectance_word = response[0];
                    detail.normal_word = response[1];
                    detail.tint = squared_rgb(*tint);
                    result.read_vertex_inputs = read_vertex_inputs;
                    continue;
                }
                warning("native_slot_layers_omitted",
                    "layer_composition",
                    "An active layer requires unsupported UV, mask or component mixing");
                break;
            }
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
        if (result.sun_depth && result.sun_depth->coverage != asset::SunCoverage::solid) {
            result.sun_depth.reset();
            if (!result.camera_coverage) {
                result.coverage.reset();
            }
            warning("native_sun_uv", "sun_depth", "No verified shadow coordinates");
        }
        warning("native_slot_uv_approximated",
            "uv",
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
    bool state(const MaterialTechnique &technique, State &operation_output, diagnostics::Failure &operation_failure) {
        const auto &header = technique.header;
        if (!technique.has_header()) {
            operation_failure = {"unsupported_layout",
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
                operation_failure = {"unsupported_layout",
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
            operation_failure = {"unsupported_layout",
                qcodex::localization::message(
                    "message.material-rule-inputs.native_cull_mode_exceeds_original_preview_states")};
            return false;
        }
        value.two_sided = mode == 1;
        value.depth_test = (raster & 0xe00) != 0;
        value.depth_write = (raster & 0x200) != 0;
        // 03732a3e–6c 从 +88h 取 bit 9 与 bit 10–11，090868a0 为 8/4/3/7。
        value.depth_function = (raster >> 10) & 3u;
        value.sun_bias = (raster & 0x30u) == 0x20u;
        operation_output = std::move(value);
        return true;
    }
    bool words(
        const Block &value, std::array<std::uint32_t, 4> &operation_output, diagnostics::Failure &operation_failure) {
        std::array<std::uint32_t, 4> words{};
        for (std::size_t i = 0; i < words.size(); ++i) {
            if (!u32(value, i * 4, words[i], operation_failure)) {
                return false;
            }
        }
        operation_output = words;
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
}
