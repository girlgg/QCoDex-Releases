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
        // 世界 VS 将低三字节送入 COLOR.yzw，高字节用于覆盖。预览保留 RGBA 顺序。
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
                values.push_back(
                    {colors[i - 3] / 255.f, colors[i - 2] / 255.f, colors[i - 1] / 255.f, colors[i] / 255.f});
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

        // 只传递当前算法所需槽的来源失败，不把可选槽缺失升级为错误。
        const auto missing_image = [&](std::uint8_t resource, asset::DataDiagnostic fallback) {
            const auto slot = binding_index(native_input.table28, resource);
            if (slot && *slot < source.texture_slots.size()) {
                const auto &binding = source.texture_slots[*slot];
                if (!binding.image && binding.diagnostic) {
                    return *binding.diagnostic;
                }
            }
            return fallback;
        };
        // FF24 人物主色与世界同用 22。24、26 可共享 VS，但 PS 不同，不能用它们补失败的状态。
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
        const bool single_hdr = world && color_state && draw_state.blend != "opaque";
        if (world) {
            // 外部技术集未解析时，无法判定请求是否缺失。保留来源索引或歧义诊断。
            if (!color) {
                if (fields.techset_diagnostic) {
                    const auto &dependency = *fields.techset_diagnostic;
                    diagnostic = {dependency.code, dependency.message};
                } else if (!fields.techset) {
                    diagnostic = {"missing_techset", "FF24 world material has no resolved technique set"};
                } else {
                    diagnostic = {"native_world_color_missing", "FF24 world technique set has no request 22"};
                }
                return {};
            }
            if (!color_state) {
                diagnostic = {issue.code, issue.message};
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
            // 请求 22 的天空网格只读 GE，不占预通道。普通视图取 C99.x 和 R74，R75 属于其它显示模式。
            if (!depth && !single_hdr && stages(*color) && std::ranges::equal(color->table_78, hdr) &&
                !draw_state.depth_write && draw_state.depth_function == 3 && draw_state.color_mask == 15 &&
                native_input.table38.size() == 1 && !native_input.table28.empty() &&
                (native_input.table28.front() & 255u) == 74u) {
                const auto *sky = constant(99u);
                const auto radiance = image(74u);
                std::array<std::uint32_t, 4> data{};
                if (sky && radiance && words(*sky, data, issue) && (data[1] & 1u)) {
                    const auto gain = std::bit_cast<float>(data[0]);
                    if (std::isfinite(gain) && gain >= 0.f) {
                        model::BasicMaterialInput sky_input;
                        sky_input.color = *radiance;
                        sky_input.sky_radiance = gain;
                        sky_input.depth = material::DepthMode::read_only;
                        sky_input.two_sided = draw_state.two_sided;
                        return sky_input;
                    }
                }
            }
            if (single_hdr) {
                // 两个源写同一个 HDR 附件。限定 RGB 和 Alpha 的因子，避免把其它混合误作消光。
                constexpr std::array<std::uint8_t, 5> target{0x18, 0x23, 0, 0, 0};
                std::uint64_t blend = 0;
                if (depth || !stages(*color) || !std::ranges::equal(color->table_78, target) ||
                    draw_state.depth_write || draw_state.depth_function != 3 || draw_state.color_mask != 15 ||
                    !u64(color->header, color->coordinates().blend, blend, issue) ||
                    ((blend & 0x3fffff) != 0x28050 && (blend & 0x3fffff) != 0x580b0)) {
                    diagnostic = {"native_world_blend", "Unsupported single HDR state or stage layout"};
                    return {};
                }
            } else if (!paired || !depth_targets(*depth) || !stages(*color) || !stages(*depth) ||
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
        // 紧凑世界程序的 R0/R4 位于 +164/+168，响应由 C83.zw 提供，不读取 C0/C4。
        constexpr std::array<std::uint8_t, 8> compact_constants{8, 36, 64, 78, 79, 81, 82, 83};
        constexpr std::array<std::uint8_t, 7> compact_images{0, 4, 8, 27, 28, 29, 50};
        const auto resource_id = [](std::uint16_t binding) {
            return binding & 255u;
        };
        const bool compact = world && paired && !base &&
            std::ranges::equal(native_input.table38, compact_constants, {}, resource_id) &&
            std::ranges::equal(native_input.table28, compact_images, {}, resource_id);
        if (!compact && (!base || !words(*base, control, issue))) {
            diagnostic = {"native_slot_unavailable", "Missing FF24 base layer control"};
            return {};
        }
        // 1816 的 5590、6364 PS 在 C0.x 位 4 清零时都直接使用白色和固定反射率。
        const bool constant_base = !compact && (control[0] & base_color_enabled) == 0u;
        if (constant_base && !(world && paired)) {
            diagnostic = {"native_slot_unavailable", "No enabled FF24 base colour input"};
            return {};
        }
        const auto base_color = image(0u);
        if (!constant_base && !base_color) {
            diagnostic = missing_image(0u, {"native_slot_unavailable", "No unique FF24 R0 base colour image"});
            return {};
        }

        model::BasicMaterialInput result;
        result.constant_base = constant_base;
        if (!constant_base) {
            result.color = *base_color;
        }
        // 1816 人物和世界不透明 PS 都从紧凑表读 C36.x，物理位置随层数改变。
        if (paired) {
            std::array<std::uint32_t, 4> response{};
            if (const auto *block = constant(36u); block && words(*block, response, issue)) {
                result.skip_local_lights = (response[0] & (1u << 29u)) != 0;
            }
        }
        const auto warning = [&](const char *code, const char *behavior, const char *message) {
            result.issues.push_back({material::IssueSeverity::warning, "algorithm", code, behavior, message});
        };
        // 接口来自同一请求的实际程序，光栅或混合状态无法表达时仍可独立核对。
        if (color) {
            std::string_view vs, ps;
            for (const auto &shader : color->shaders) {
                if (!shader || (shader->stage != "vs" && shader->stage != "ps")) {
                    continue;
                }
                const auto &read = shader->program;
                if (read.program) {
                    (shader->stage == "vs" ? vs : ps) = read.program->lighting_signature;
                } else if (read.diagnostic && read.diagnostic->code != "not_requested") {
                    result.issues.push_back({material::IssueSeverity::warning,
                        "shader",
                        read.diagnostic->code,
                        "irradiance_interface",
                        std::format("FF24 request {} {}: {}", color->kind, shader->stage, read.diagnostic->message)});
                }
            }
            result.irradiance_interface = iw_fastfile::irradiance_interface(vs, ps);
            if (!result.irradiance_interface && !vs.empty() && !ps.empty()) {
                warning("native_slot_lighting_mismatch",
                    "irradiance_interface",
                    "The selected vertex and pixel lighting interfaces differ");
            }
        }
        if (color_state) {
            result.two_sided = draw_state.two_sided;
            if (draw_state.blend == "additive") {
                result.blend = material::BlendMode::additive;
            } else if (draw_state.blend == "translucent") {
                result.blend = material::BlendMode::translucent;
            } else if (single_hdr || draw_state.blend == "premultiplied") {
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
                if (!single_hdr) {
                    warning("native_slot_opacity_approximated",
                        "opacity",
                        "The preview retains the native blend mode with unit opacity and local lighting");
                }
            }
        } else if (fields.techset_diagnostic) {
            const auto &dependency = *fields.techset_diagnostic;
            result.issues.push_back(
                {material::IssueSeverity::warning, "techset", dependency.code, "blend_and_depth", dependency.message});
        } else if (!color) {
            warning("native_slot_color_missing",
                "blend_and_depth",
                "FF24 material has no color request 22 or 24. The preview uses opaque draw state");
        } else {
            result.issues.push_back({material::IssueSeverity::warning,
                "algorithm",
                "native_slot_draw_state_approximated",
                "blend_and_depth",
                issue.message});
        }
        if (depth) {
            result.paired_depth = paired;
            // 首层 R12 位于 R0 后 12 个纹理索引。C36.x bit28 令权重固定为一。
            // 模型和世界的配对请求 0 均按技术集 +8 位 5 选择遮罩。
            // C0 位 7 也会出现在无采样深度程序中，仅凭它不能给预通道绑定 R12。
            const bool masked = (fields.techset->header[8] & 0x20u) != 0;
            if (masked && result.paired_depth) {
                std::array<std::uint32_t, 4> flags{};
                const auto *block = constant(36u);
                if (block && words(*block, flags, issue)) {
                    result.coverage = image(12u);
                    result.camera_coverage = result.coverage.has_value();
                    // 请求 0 的单遮罩组有连续红通道与先二值两种 PS。请求 14 独立执行含等值比较。
                    const bool single_mask = fields.techset && fields.techset->header.size() >= 10 &&
                        (fields.techset->header[8] & 0x2au) == 0x28u && !(control[0] & (1u << 29u));
                    const bool binary =
                        single_mask ? (control[0] & (1u << 20u)) != 0 : !world || (control[0] & (1u << 24u)) != 0;
                    result.coverage_response = binary ? 0u : 3u;
                    result.unit_coverage_weight = (flags[0] & (1u << 28u)) != 0;
                    if (!result.unit_coverage_weight) {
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
            // PS +72 是 C8.y 的三个压缩半浮点数。bit17 另需每帧增益，不能拿静态值代替。
            std::array<std::uint32_t, 4> light{};
            const auto *row = constant(8u);
            const auto emission = image(8u);
            if (row && emission && !(control[0] & (1u << 17u)) && words(*row, light, issue)) {
                const auto half = [](std::uint32_t v) {
                    return model::half_float(static_cast<std::uint16_t>(v));
                };
                result.emission_gain = {
                    half((light[1] << 4u) & 32752u), half((light[1] >> 7u) & 32752u), half((light[1] >> 22u) << 5u)};
                if (std::ranges::all_of(result.emission_gain, [](float value) {
                    return std::isfinite(value);
                })) {
                    result.emission = emission;
                }
            }
            if (!result.emission) {
                warning("native_world_emission", "emission", "Missing static emission inputs or dynamic gain required");
            }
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
            const auto gain = (flags & 0x2000u) ? (packed >> 16u) & 255u : 0u;
            // PS %1525–1535。C0 位 14 和位 13 独立，共用 R38 与 C4.z 的不同字节。
            const auto sheen = paired && (flags & 0x4000u) ? packed >> 24u : 0u;
            if (!result.blend && (gain || sheen)) {
                profile.image = image(static_cast<std::uint8_t>(38u + layer));
                profile.gain = 2.f * float(gain) / 255.f;
                profile.sheen_gain = float(sheen) / 255.f;
                profile.rgb = (flags & 0x200000u) != 0u;
                const auto *block = constant(static_cast<std::uint8_t>(8u + layer));
                std::array<std::uint32_t, 4> thickness{};
                if (gain && profile.image && result.camera_coverage && (flags & 0x800u) && block &&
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
        result.normal_expected = compact || (control[0] & packed_normal_enabled) != 0u;
        if (compact) {
            const auto *row = constant(83u);
            std::array<std::uint32_t, 4> response{};
            if (!row || !words(*row, response, issue) || !image(4u)) {
                diagnostic = {"native_slot_unavailable", "Missing compact world response or normal"};
                return {};
            }
            result.normal = image(4u);
            result.normal_word = response[3];
            result.reflectance_word = response[2];
            warning(
                "native_compact_world_partial", "surface", "Primary colour and normal without procedural modulation");
            return result;
        }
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
        if (single_hdr) {
            std::array<std::uint32_t, 4> optical{};
            if (!read_row(36u, flags) || !read_row(8u, optical)) {
                diagnostic = {"native_world_extinction", "Missing optical response or layer controls"};
                return {};
            }
            auto &extinction = result.extinction.emplace();
            using Mode = model::BasicMaterialInput::Extinction::Mode;
            if (draw_state.blend == "scene_composite") {
                extinction.mode = Mode::rgb;
            }
            // 参数表每项 8 字节。只解释像素阶段显式绑定到 t1 的图像，不能由双源状态推断折射。
            const auto &arguments = color->table_98;
            for (std::size_t at = 0; at + 8 <= arguments.size(); at += 8) {
                if (arguments[at] != 3 || arguments[at + 1] != 2 || arguments[at + 2] != 1 || arguments[at + 3] != 0) {
                    continue;
                }
                const auto resource = arguments[at + 4] | (arguments[at + 5] << 8);
                if (resource == 98 && extinction.mode == Mode::rgb) {
                    extinction.mode = Mode::resolved;
                    warning("native_world_refraction_partial",
                        "refraction",
                        "Resolved scene uses projected UV without the native distortion and mip chain");
                } else if (resource == 100 && extinction.mode == Mode::rgb) {
                    extinction.mode = Mode::reflected_history;
                } else if (resource == 153) {
                    warning("native_world_rtt_unavailable", "emission", "Runtime texture slot 2 is unavailable");
                } else {
                    warning("native_world_external_input", "lighting", "Unknown external image at pixel t1");
                }
            }
            // 请求 22 的 C0.x 位 7 启用 R12，位 20 选择严格阈值。短布局无 COLOR。
            result.unit_coverage_weight = (flags[0] & (1u << 28u)) != 0 || !constant(1u);
            if (!result.unit_coverage_weight) {
                result.read_vertex_inputs = read_vertex_inputs;
            }
            if (control[0] & 0x80u) {
                result.coverage = image(12u);
                result.camera_coverage = true;
                result.coverage_response = (control[0] & (1u << 20u)) ? 1u : 3u;
            }
            // C8.z 的两组压缩半精度数分别缩放 R38.a 距离与 R34.rgb 的负对数。
            if (control[0] & 0x400u) {
                extinction.absorption = image(34u);
                extinction.tint = squared_rgb(*constant(8u));
                extinction.density = model::half_float((optical[2] >> 7u) & 32752u);
                if (control[0] & 0x800u) {
                    extinction.thickness = image(38u);
                    extinction.thickness_scale = model::half_float((optical[2] << 4u) & 32752u);
                }
                if (!extinction.absorption || ((control[0] & 0x800u) && !extinction.thickness)) {
                    diagnostic = missing_image(!extinction.absorption ? 34u : 38u,
                        {"native_world_extinction", "Missing absorption or thickness binding"});
                    return {};
                }
            }
            if ((result.camera_coverage && !result.coverage) || !std::isfinite(extinction.density) ||
                !std::isfinite(extinction.thickness_scale)) {
                diagnostic = {"native_world_extinction", "Invalid optical inputs or missing coverage"};
                return {};
            }
            warning("native_world_blend_partial",
                "lighting",
                "Static layer extinction without dynamic modulation, additional layers or original lighting");
        }
        const auto set_uv = [](const std::array<std::uint32_t, 4> &row, auto &target) {
            const auto half = [](std::uint32_t value) {
                return model::half_float(static_cast<std::uint16_t>(value));
            };
            const asset::Vec2 scale{half((row[2] << 4u) & 32752u), half((row[2] >> 7u) & 32752u)};
            const asset::Vec2 offset{half(row[3]), half(row[3] >> 16u)};
            const auto angle = half((row[2] >> 22u) << 5u);
            if (std::isfinite(scale[0]) && std::isfinite(scale[1]) && scale[0] > 0.0f && scale[1] > 0.0f &&
                std::isfinite(offset[0]) && std::isfinite(offset[1]) && std::isfinite(angle)) {
                target.scale = scale;
                target.offset = offset;
                target.angle = angle;
                return true;
            }
            return false;
        };
        const bool world_layers = world && paired && !compact;
        result.split_reflectance = paired && !compact;
        if (read_row(36u, flags)) {
            result.tint_distance = (flags[0] & 0x40u) != 0u;
            if (result.two_sided && result.diffusion.thickness_gain > 0.f) {
                result.backface_normal = decltype(result.backface_normal)::geometric;
            }
            // 双目标 PS 的 C36.x bit7 选择共享权重，R50 只按原生绑定表寻址。
            const bool weighted = (flags[0] & 0x80u) != 0;
            const auto weights = weighted && world_layers ? image(50u) : std::nullopt;
            for (std::uint8_t layer = 1; layer < 4; ++layer) {
                std::array<std::uint32_t, 4> later{};
                if (!(flags[0] & (1u << (10u + layer))) || !read_row(layer, later) || !(later[0] | later[1])) {
                    continue;
                }
                constexpr auto channels = 0x01c00000u | packed_normal_enabled;
                // bit13、bit14 分别启用散射与掠射响应，bit21 决定共享纹理的通道。
                constexpr auto allowed = channels | base_color_enabled | 0x00206800u;
                std::array<std::uint32_t, 4> response{}, tile{}, transform{};
                const bool has_color = (later[0] & base_color_enabled) != 0;
                const auto color_image = has_color ? image(layer) : std::nullopt;
                const auto normal_image = image(4u + layer);
                const auto *tint = constant(12u + layer);
                // 纯 NOG 层的色图槽可能仍绑定占位图，不能参与颜色或反射率混合。
                const auto mode = later[0] & 15u;
                const bool supported = world_layers
                    ? (mode == 0u || mode == 6u)
                    : (!world && layer == 1 && !mode && later[2] == 0x001e03c0u && !later[3]);
                model::BasicMaterialInput::Layer detail;
                if (supported && result.normal && (!weighted || weights) &&
                    (has_color ? (tint && color_image) : (world_layers && mode == 6u)) &&
                    (later[0] & channels) == channels && !(later[0] & ~(allowed | 15u)) && later[1] == 4u &&
                    read_row(4u + layer, response) && (response[0] >> 16u) == 0x101u && read_row(16u + layer, tile) &&
                    !(tile[1] >> 16u) && !tile[2] && tile[3] == 0x3c003c00u && read_row(24u + layer, transform) &&
                    transform[2] == 0x3c003c00u && normal_image && set_uv(later, detail)) {
                    detail.channel = layer - 1u;
                    detail.color_mode = mode & 3u;
                    detail.normal_mode = mode >> 2u;
                    detail.diffusion = diffusion(layer, later[0], response[2]);
                    detail.color = color_image;
                    detail.normal = normal_image;
                    detail.reflectance_word = response[0];
                    detail.normal_word = response[1];
                    if (has_color) {
                        detail.tint = squared_rgb(*tint);
                    }
                    result.rgb_weight = weights;
                    result.layers.push_back(std::move(detail));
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
            words(*uv_block, uv, issue) && (uv[1] >> 16u) == 0u && uv[2] == 0u && uv[3] == 0x3c003c00u &&
            set_uv(control, result)) {
            return result;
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
