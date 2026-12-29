#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/asset_readers/model/material_preview.hpp>
#include <cmath>

namespace qcodex::asset_readers::model {
    static bool has_overlay_layers(const material::InstanceDesc &instance) {
        return instance.params.contains("l1_operations") || instance.params.contains("l2_operations") ||
            instance.params.contains("l3_operations");
    }

    bool uses_basic_normal(const material::InstanceDesc &instance) {
        return instance.textures.contains("normal") || instance.textures.contains("l1_normal") ||
            instance.textures.contains("l2_normal") || instance.textures.contains("l3_normal");
    }

    void disable_basic_normal(material::InstanceDesc &instance) {
        const std::vector<std::uint32_t> disabled{0u};
        instance.textures.erase("normal");
        instance.params.erase("normal_word");
        instance.params.erase("gloss_curve");
        instance.params["use_nog"] = disabled;
        instance.params["normal_enabled"] = disabled;
        for (const std::string prefix : {"l1_", "l2_", "l3_"}) {
            instance.textures.erase(prefix + "normal");
            instance.params.erase(prefix + "normal_word");
            instance.params["use_" + prefix + "normal"] = disabled;
            if (!instance.textures.contains(prefix + "color") && !instance.textures.contains(prefix + "diffusion") &&
                !instance.textures.contains(prefix + "emission")) {
                for (const auto name : {"mask", "weight", "transition", "detail_mask"}) {
                    instance.textures.erase(prefix + name);
                    instance.params["use_" + prefix + name] = disabled;
                }
                for (const auto name : {"transform",
                         "angle",
                         "operations",
                         "view_response",
                         "transition_curve",
                         "detail_transform",
                         "detail_angle",
                         "detail_curve"}) {
                    instance.params.erase(prefix + name);
                }
                instance.params["use_" + prefix + "active"] = disabled;
            }
        }
        if (!has_overlay_layers(instance)) {
            instance.textures.erase("rgb_weight");
            instance.params["use_rgb_weight"] = disabled;
        }
    }

    std::optional<asset::MaterialResolution> basic_material_preview(const BasicMaterialInput &input,
        const asset::MaterialData &source,
        std::span<const asset::MaterialImage> images,
        BasicImageInput mode) {
        const auto available = [&](std::uint32_t index) {
            if (index >= images.size() || images[index].description.dimension != asset::ImageDimension::d2) {
                return false;
            }
            const auto &image = images[index];
            if (mode == BasicImageInput::declarations) {
                return !image.diagnostic || image.diagnostic->code == "not_requested";
            }
            return !image.diagnostic && !image.description.native_payload().empty();
        };
        if (!input.stencil_only && !input.constant_base && !available(input.color)) {
            return {};
        }
        const auto finite = [](const auto &values) {
            return std::ranges::all_of(values, [](float value) {
                return std::isfinite(value);
            });
        };
        if (!finite(input.scale) || !finite(input.offset) || !finite(input.tint) || !std::isfinite(input.angle) ||
            input.scale[0] <= 0.0f || input.scale[1] <= 0.0f) {
            return {};
        }

        asset::MaterialResolution preview;
        preview.source_preparation = mode == BasicImageInput::payload ? asset::MaterialSourcePreparation::ready
                                                                      : asset::MaterialSourcePreparation::not_requested;
        preview.support.checked = true;
        preview.support.level = material::SupportLevel::partial_previewable;
        preview.support.issues = input.issues;
        auto &instance = preview.instance.emplace();
        instance.label = source.logical_key;
        if (input.stencil_only) {
            instance.algorithm = "builtin.position_stencil";
            instance.state = *input.stencil_only;
            return preview;
        }
        instance.state.two_sided = input.two_sided;
        if (input.transmission_filter) {
            if (!available(*input.transmission_filter)) {
                return {};
            }
            instance.algorithm = "builtin.paired_transmission";
            instance.state.blend = input.blend;
            instance.state.depth = input.depth;
            instance.textures = {{"primary", {input.color, material::TextureView::native, {}}},
                {"filter_map", {*input.transmission_filter, material::TextureView::native, {}}}};
            return preview;
        }
        if (input.atlas) {
            const auto &atlas = *input.atlas;
            if (!available(atlas.direction) || !available(atlas.reflectance) || !available(atlas.depth) ||
                (atlas.contour && !available(*atlas.contour))) {
                return {};
            }
            instance.algorithm = "builtin.view_atlas";
            instance.state.blend = material::BlendMode::masked;
            instance.state.alpha_cutoff = 128.0f / 255.0f;
            instance.params["extent"] = std::vector<float>(atlas.extent.begin(), atlas.extent.end());
            instance.params["center"] = std::vector<float>(atlas.center.begin(), atlas.center.end());
            instance.textures = {{"color", {input.color, material::TextureView::native, {}}},
                {"direction", {atlas.direction, material::TextureView::linear, {}}},
                {"reflectance", {atlas.reflectance, material::TextureView::linear, {}}},
                {"distance_field", {atlas.depth, material::TextureView::linear, {}}}};
            if (atlas.contour) {
                instance.textures.emplace(
                    "contour", material::TextureRef{*atlas.contour, material::TextureView::linear, {}});
            }
            preview.support.issues.push_back({material::IssueSeverity::warning,
                "algorithm",
                "native_atlas_geometry_depth",
                "depth",
                "View atlas uses contour depth without per-pixel depth writes"});
            return preview;
        }
        if (input.sky_radiance) {
            instance.algorithm = "builtin.sky_hemisphere";
            instance.state.depth = input.depth;
            instance.params["radiance"] = std::vector<float>{*input.sky_radiance};
            instance.textures.emplace("atlas", material::TextureRef{input.color, material::TextureView::native, {}});
            return preview;
        }
        instance.algorithm = basic_material_algorithm;
        instance.params["instance_response"] = std::vector<std::uint32_t>{input.instance_response};
        const bool emissive = input.emission && available(*input.emission);
        instance.params["use_emission"] = std::vector<std::uint32_t>{emissive};
        if (emissive) {
            instance.textures.emplace(
                "emission", material::TextureRef{*input.emission, material::TextureView::native, {}});
            instance.params["emission_gain"] =
                std::vector<float>(input.emission_gain.begin(), input.emission_gain.end());
        } else if (input.emission) {
            preview.support.issues.push_back({material::IssueSeverity::warning,
                "algorithm",
                "native_emission_unavailable",
                "emission",
                "Missing emission image payload"});
        }
        instance.params["irradiance_interface"] = std::vector<std::uint32_t>{input.irradiance_interface};
        instance.params["self_visibility_components"] = std::vector<std::uint32_t>{input.self_visibility_components};
        instance.params["short_fresnel"] = std::vector<std::uint32_t>{input.short_fresnel ? 1u : 0u};
        instance.state.blend = input.blend;
        instance.state.depth = input.depth;
        instance.params["use_base_color"] = std::vector<std::uint32_t>{!input.constant_base};
        if (!input.constant_base) {
            instance.textures.emplace("color", material::TextureRef{input.color, material::TextureView::native, {}});
        }
        const bool transition_available = !input.coverage_transition || available(input.coverage_transition->image);
        const bool bind_coverage = input.coverage && available(*input.coverage) && transition_available;
        const bool transition = bind_coverage && input.coverage_transition.has_value();
        instance.params["bind_coverage_transition"] = std::vector<std::uint32_t>{transition};
        if (transition) {
            const auto &mask = *input.coverage_transition;
            instance.textures.emplace(
                "coverage_transition", material::TextureRef{mask.image, material::TextureView::linear, {}});
            instance.params["coverage_plane"] = std::vector<float>(mask.plane.begin(), mask.plane.end());
            instance.params["coverage_curve"] = std::vector<float>(mask.curve.begin(), mask.curve.end());
            instance.params["coverage_mode"] = std::vector<std::uint32_t>{mask.object_space ? 1u
                    : mask.periodic                                                         ? 2u
                    : mask.pulse                                                            ? 3u
                                                                                            : 0u};
            instance.params["coverage_reverse"] = std::vector<std::uint32_t>{mask.reverse};
        }
        instance.params["bind_absorption"] =
            std::vector<std::uint32_t>{input.extinction && input.extinction->absorption ? 1u : 0u};
        instance.params["bind_optical_thickness"] =
            std::vector<std::uint32_t>{input.extinction && input.extinction->thickness ? 1u : 0u};
        if (input.extinction) {
            const auto &optical = *input.extinction;
            if ((input.camera_coverage && !bind_coverage) || (optical.absorption && !available(*optical.absorption)) ||
                (optical.thickness && !available(*optical.thickness))) {
                return {};
            }
            instance.params["extinction_mode"] = std::vector<std::uint32_t>{static_cast<std::uint32_t>(optical.mode)};
            if (optical.absorption) {
                instance.params["absorption_tint"] = std::vector<float>(optical.tint.begin(), optical.tint.end());
                instance.params["density"] = std::vector<float>{optical.density};
                instance.textures.emplace(
                    "absorption", material::TextureRef{*optical.absorption, material::TextureView::native, {}});
            }
            if (optical.thickness) {
                instance.params["optical_scale"] = std::vector<float>{optical.thickness_scale};
                instance.textures.emplace(
                    "optical_thickness", material::TextureRef{*optical.thickness, material::TextureView::linear, {}});
            }
        }
        const bool use_coverage = input.camera_coverage && bind_coverage;
        instance.params["bind_coverage"] = std::vector<std::uint32_t>{bind_coverage ? 1u : 0u};
        if (bind_coverage) {
            instance.textures.emplace(
                "coverage", material::TextureRef{*input.coverage, material::TextureView::linear, {}});
        }
        if (use_coverage) {
            instance.params["coverage_response"] = std::vector<std::uint32_t>{input.coverage_response};
            if (!input.blend) {
                instance.state.blend = material::BlendMode::masked;
                instance.state.alpha_cutoff = 128.0f / 255.0f;
            }
        }
        const auto coverage = !use_coverage ? 0u : !input.blend ? 1u : input.double_coverage ? 3u : 2u;
        instance.params["use_coverage"] = std::vector<std::uint32_t>{coverage};
        const bool use_normal = input.normal && available(*input.normal);
        if (use_normal) {
            instance.textures.emplace("normal", material::TextureRef{*input.normal, material::TextureView::linear, {}});
        }
        instance.params["backface_normal"] =
            std::vector<std::uint32_t>{static_cast<std::uint32_t>(input.backface_normal)};
        instance.params["folded_normal"] = std::vector<std::uint32_t>{input.folded_normal};
        instance.params["skip_local_lights"] = std::vector<std::uint32_t>{input.skip_local_lights};
        instance.params["split_reflectance"] = std::vector<std::uint32_t>{input.split_reflectance};
        instance.params["unit_coverage_weight"] = std::vector<std::uint32_t>{input.unit_coverage_weight};
        auto &issues = preview.support.issues;
        const auto bind_diffusion = [&](const std::string &prefix, const BasicMaterialInput::Diffusion &value) {
            const bool bound = value.image && available(*value.image);
            instance.params["use_" + prefix + "diffusion"] = std::vector<std::uint32_t>{unsigned(bound)};
            if (bound) {
                instance.textures.emplace(
                    prefix + "diffusion", material::TextureRef{*value.image, material::TextureView::linear, {}});
                instance.params[prefix + "diffusion_gain"] = std::vector<float>{value.gain};
                instance.params[prefix + "sheen_gain"] = std::vector<float>{value.sheen_gain};
                instance.params[prefix + "thickness_gain"] = std::vector<float>{value.thickness_gain};
                instance.params[prefix + "diffusion_rgb"] = std::vector<std::uint32_t>{unsigned(value.rgb)};
            } else if (value.image) {
                issues.push_back({material::IssueSeverity::warning,
                    "source",
                    "native_diffusion_unavailable",
                    "diffusion",
                    "Missing diffusion image payload"});
            }
        };
        instance.params["tint_distance"] = std::vector<std::uint32_t>{unsigned(input.tint_distance)};
        instance.params["diffusion_mis"] = std::vector<std::uint32_t>{unsigned(input.diffusion_mis)};
        bind_diffusion("", input.diffusion);
        const bool transmit = input.transmission && available(*input.transmission);
        instance.params["bind_transmission"] = std::vector<std::uint32_t>{transmit ? 1u : 0u};
        if (transmit) {
            instance.textures.emplace(
                "transmission", material::TextureRef{*input.transmission, material::TextureView::native, {}});
            instance.params["transmission_tint"] =
                std::vector<float>(input.transmission_tint.begin(), input.transmission_tint.end());
        } else if (input.transmission) {
            issues.push_back({material::IssueSeverity::warning,
                "source",
                "native_transmission_unavailable",
                "shadow_transmission",
                "The transmission texture has no readable 2D payload"});
        }
        bool complete = !input.rgb_weight || available(*input.rgb_weight);
        if (!complete) {
            issues.push_back({material::IssueSeverity::warning,
                "source",
                "native_layer_unavailable",
                "layer_composition",
                "The shared RGB weight texture is unavailable; overlay layers are disabled"});
        }
        for (std::size_t i = 0; i < 3; ++i) {
            const std::string prefix = "l" + std::to_string(i + 1) + "_";
            const auto select = [&](const char *name, bool enabled) {
                instance.params["use_" + prefix + name] = std::vector<std::uint32_t>{enabled};
            };
            const auto *layer = i < input.layers.size() && complete ? &input.layers[i] : nullptr;
            if (layer) {
                for (const auto image : {layer->color,
                         layer->normal,
                         layer->weight,
                         layer->mask,
                         layer->tint_mask,
                         layer->transition,
                         layer->detail_mask,
                         layer->emission}) {
                    if (image && !available(*image)) {
                        issues.push_back({material::IssueSeverity::warning,
                            "source",
                            "native_layer_unavailable",
                            "layer_composition",
                            "A required layer texture is unavailable; only the preceding layers are used"});
                        layer = nullptr;
                        complete = false;
                        break;
                    }
                }
            }
            select("active", layer);
            bind_diffusion(prefix, layer ? layer->diffusion : BasicMaterialInput::Diffusion{});
            const auto bind = [&](const char *name, std::optional<std::uint32_t> image, material::TextureView view) {
                select(name, image.has_value());
                if (image) {
                    instance.textures.emplace(prefix + name, material::TextureRef{*image, view, {}});
                }
            };
            bind("color", layer ? layer->color : std::nullopt, material::TextureView::native);
            bind("normal", layer ? layer->normal : std::nullopt, material::TextureView::linear);
            bind("weight", layer ? layer->weight : std::nullopt, material::TextureView::linear);
            bind("tint_mask", layer ? layer->tint_mask : std::nullopt, material::TextureView::linear);
            bind("mask", layer ? layer->mask : std::nullopt, material::TextureView::linear);
            bind("transition", layer ? layer->transition : std::nullopt, material::TextureView::linear);
            bind("detail_mask", layer ? layer->detail_mask : std::nullopt, material::TextureView::linear);
            bind("emission", layer ? layer->emission : std::nullopt, material::TextureView::native);
            if (!layer) {
                continue;
            }
            instance.params[prefix + "transform"] =
                std::vector<float>{layer->scale[0], layer->scale[1], layer->offset[0], layer->offset[1]};
            instance.params[prefix + "angle"] = std::vector<float>{layer->angle};
            const auto parameter = [&](const char *name, const auto &value) {
                instance.params[prefix + name] = std::vector<float>(value.begin(), value.end());
            };
            parameter("view_response", layer->view_response);
            if (layer->transition) {
                parameter("transition_curve", layer->transition_curve);
            }
            if (layer->detail_mask) {
                parameter("detail_transform", layer->detail_transform);
                parameter("detail_curve", layer->detail_curve);
                instance.params[prefix + "detail_angle"] = std::vector<float>{layer->detail_angle};
            }
            if (layer->emission) {
                parameter("emission_gain", layer->emission_gain);
            }
            // 预览内部的运算选择，独立于原生 FLAGS 和 EXEC 的布局。
            instance.params[prefix + "operations"] = std::vector<std::uint32_t>{layer->color_mode |
                (layer->normal_mode << 2u) | (layer->channels << 4u) | (layer->binary_mask ? 0x4000u : 0u) |
                (layer->channel << 8u) | (layer->secondary_uv ? 0x2000u : 0u) | (layer->packed_weight ? 0x8000u : 0u) |
                (layer->screen_weight ? 0x10000u : 0u) | (layer->pulse ? 0x20000u : 0u) |
                (layer->separate_detail_uv ? 0x40000u : 0u) | (layer->surface_uv << 19u) |
                (layer->multiply_detail ? 0x200000u : 0u) |
                (layer->remap                   ? 0x1000u
                        : layer->nonlinear_tint ? 0x800u
                                                : 0u)};
            if (layer->color) {
                instance.params[prefix + "tint_bias"] =
                    std::vector<float>(layer->tint_bias.begin(), layer->tint_bias.end());
                instance.params[prefix + "tint"] = std::vector<float>(layer->tint.begin(), layer->tint.end());
                instance.params[prefix + "reflectance_word"] = std::vector<std::uint32_t>{layer->reflectance_word};
            }
            if (layer->normal) {
                instance.params[prefix + "normal_word"] = std::vector<std::uint32_t>{layer->normal_word};
            }
        }
        const bool use_rgb_weight = input.rgb_weight && has_overlay_layers(instance);
        instance.params["use_rgb_weight"] = std::vector<std::uint32_t>{use_rgb_weight};
        if (use_rgb_weight) {
            instance.textures.emplace(
                "rgb_weight", material::TextureRef{*input.rgb_weight, material::TextureView::linear, {}});
        }
        const bool use_tint_mask = input.tint_mask && available(*input.tint_mask);
        if (use_tint_mask) {
            instance.textures.emplace(
                "tint_mask", material::TextureRef{*input.tint_mask, material::TextureView::linear, {}});
        }
        const bool missing_tint_mask = input.tint_mask_expected && !use_tint_mask;
        const auto &variation = input.instance_color;
        const bool palette = variation && !missing_tint_mask && available(variation->palette) &&
            (!variation->distribution.image || available(*variation->distribution.image));
        const bool grid = palette && variation->distribution.image.has_value();
        instance.params["use_instance_palette"] = std::vector<std::uint32_t>{palette};
        instance.params["use_instance_grid"] = std::vector<std::uint32_t>{grid};
        if (palette) {
            const auto bind_table = [&](const char *name, std::uint32_t index, material::TextureView view) {
                instance.textures.emplace(name,
                    material::TextureRef{index,
                        view,
                        {material::Address::clamp, material::Address::clamp, {}, material::Filter::linear}});
            };
            const auto &source_grid = variation->distribution;
            bind_table("instance_palette", variation->palette, material::TextureView::native);
            instance.params["instance_controls"] =
                std::vector<float>(variation->controls.begin(), variation->controls.end());
            instance.params["instance_center"] = std::vector<float>(variation->center.begin(), variation->center.end());
            instance.params["instance_gain"] = std::vector<float>(variation->gain.begin(), variation->gain.end());
            instance.params["instance_default"] = std::vector<float>{source_grid.value};
            if (grid) {
                bind_table("instance_grid", *source_grid.image, material::TextureView::linear);
                instance.params["instance_mapping"] =
                    std::vector<float>(source_grid.mapping.begin(), source_grid.mapping.end());
            }
        }
        const auto tint = missing_tint_mask ? asset::Vec3{1, 1, 1} : input.tint;
        instance.params["uv_scale"] = std::vector<float>(input.scale.begin(), input.scale.end());
        instance.params["uv_offset"] = std::vector<float>(input.offset.begin(), input.offset.end());
        instance.params["uv_angle"] = std::vector<float>{input.angle};
        instance.params["tint"] = std::vector<float>(tint.begin(), tint.end());
        if (input.remap && !missing_tint_mask) {
            instance.params["tint_bias"] = std::vector<float>(input.tint_bias.begin(), input.tint_bias.end());
            instance.params["nonlinear_tint"] = std::vector<std::uint32_t>{2u};
        } else if (input.nonlinear_tint && !missing_tint_mask) {
            instance.params["nonlinear_tint"] = std::vector<std::uint32_t>{1u};
        }
        instance.params["reflectance_word"] = std::vector<std::uint32_t>{input.reflectance_word};
        if (use_normal) {
            instance.params["normal_word"] = std::vector<std::uint32_t>{input.normal_word};
            instance.params["gloss_curve"] = std::vector<float>(input.gloss_curve.begin(), input.gloss_curve.end());
        }
        instance.params["use_nog"] = std::vector<std::uint32_t>{use_normal ? 1u : 0u};
        instance.params["use_tint_mask"] = std::vector<std::uint32_t>{use_tint_mask ? 1u : 0u};
        instance.params["normal_enabled"] = std::vector<std::uint32_t>{uses_basic_normal(instance) ? 1u : 0u};

        if (bind_coverage && input.sun_depth && input.sun_depth->coverage != asset::SunCoverage::solid) {
            preview.support.issues.push_back({material::IssueSeverity::warning,
                "algorithm",
                "native_sun_static_mask",
                "sun_depth",
                "Shadow mask uses preview controls without the original per-frame modulation inputs"});
        }
        if (input.coverage && !bind_coverage) {
            preview.support.issues.push_back({material::IssueSeverity::warning,
                "source",
                "native_coverage_unavailable",
                "depth_coverage",
                "A required coverage texture has no readable 2D payload"});
        }
        preview.support.issues.push_back({material::IssueSeverity::warning,
            "algorithm",
            "native_slot_preview",
            "basic_surface",
            mode == BasicImageInput::declarations
                ? "Native slot declarations only, images and geometry unchecked"
                : "Basic native-slot preview using the original local images and mesh UV"});
        if (input.normal_expected && !use_normal) {
            preview.support.issues.push_back({material::IssueSeverity::warning,
                "source",
                "normal_image_unavailable",
                "normal",
                "The preview uses the mesh normal while the native NOG image is unavailable"});
        }
        if (variation && !palette) {
            preview.support.issues.push_back({material::IssueSeverity::warning,
                "source",
                "instance_color_unavailable",
                "instance_color",
                "Missing palette, distribution or mask"});
        }
        if (input.tint_mask_expected && !use_tint_mask) {
            preview.support.issues.push_back({material::IssueSeverity::warning,
                "source",
                "tint_mask_unavailable",
                "tint",
                "The preview uses the original color without the unavailable tint mask"});
        }
        return preview;
    }

    std::optional<asset::MaterialVertexPreparation> basic_material_vertices(const asset::MeshData &mesh,
        std::uint32_t mesh_index,
        const material::InstanceDesc &instance,
        bool paired_depth,
        VertexInputsReader read_vertex_inputs,
        std::optional<asset::SunDepth> sun_depth) {
        if ((!mesh.primary_uvs() && instance.algorithm != "builtin.position_stencil" &&
                instance.algorithm != "builtin.sky_hemisphere") ||
            (uses_basic_normal(instance) && (!mesh.normals || !mesh.tangents))) {
            return {};
        }
        asset::MaterialVertexPreparation vertex;
        vertex.mesh_index = mesh_index;
        vertex.algorithm = instance.algorithm;
        vertex.program = instance.program;
        const bool has_layers = has_overlay_layers(instance);
        const bool has_mask = instance.textures.contains("coverage");
        if (sun_depth && sun_depth->coverage != asset::SunCoverage::solid && !has_mask) {
            sun_depth.reset();
        }
        const bool contour = instance.algorithm == "builtin.view_atlas";
        if (contour && !read_vertex_inputs) {
            return {};
        }
        const bool optical = instance.params.contains("extinction_mode");
        if (read_vertex_inputs && (has_mask || has_layers || contour || optical)) {
            auto inputs = std::make_shared<material::VertexMaterialInputs>();
            if (read_vertex_inputs(mesh, *inputs) &&
                (!contour || std::holds_alternative<std::vector<asset::Vec4>>(inputs->colors))) {
                vertex.inputs = std::move(inputs);
            } else if (optical || has_layers || instance.state.blend == material::BlendMode::masked) {
                return {};
            } else {
                // 仅太阳遮罩需要的通道损坏时，相机仍可使用原来的基础表面。
                sun_depth.reset();
            }
        }
        // 显式缺席的颜色流由原生读取器确认为单位权重。没有读取器时不能用默认颜色掩盖缺项。
        if (sun_depth && sun_depth->vertex_weight && !vertex.inputs) {
            sun_depth.reset();
        }
        if (!vertex.inputs) {
            vertex.inputs = material::default_vertex_inputs();
        }
        vertex.sun_depth = sun_depth;
        vertex.selected = true;
        if (paired_depth) {
            vertex.camera_depth_prepass = asset::CameraDepthPrepass{{}, instance.state.two_sided.value_or(false)};
        }
        return vertex;
    }

    bool reprepare_basic_material(const std::optional<BasicMaterialInput> &input,
        const asset::AppearanceData &appearance,
        std::uint32_t index,
        const material::InstanceDesc &authored,
        asset::MeshView meshes,
        const material::IProgramInputsResolver &programs,
        asset::MaterialPreview &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (!input || index >= appearance.materials.size()) {
            failure = {"required_input_missing", "Native surface slots unavailable"};
            return false;
        }
        const auto &source = appearance.materials[index];
        auto candidate = basic_material_preview(*input, source, appearance.images);
        if (!candidate || !candidate->instance || authored.algorithm != candidate->instance->algorithm ||
            authored.program != candidate->instance->program) {
            failure = {"source_changed", "Native surface no longer selects the edited program"};
            return false;
        }
        asset::MaterialPreview result{index, std::move(*candidate->instance), {}};
        auto &instance = result.instance;
        if (!input->atlas) {
            const auto flag = authored.params.find("normal_enabled");
            const auto *enabled =
                flag == authored.params.end() ? nullptr : std::get_if<std::vector<std::uint32_t>>(&flag->second);
            if (!enabled || enabled->size() != 1 || enabled->front() > 1) {
                failure = {"material_config_invalid", "Invalid normal control"};
                return false;
            }
            if (enabled->front() == 0) {
                disable_basic_normal(instance);
            } else if (!uses_basic_normal(instance)) {
                failure = {"required_input_missing", "Native normal image unavailable"};
                return false;
            }
            if (const auto tint = authored.params.find("tint"); tint != authored.params.end()) {
                instance.params["tint"] = tint->second;
            }
        }
        std::string variant;
        if (!programs.select_variant(instance, variant, failure)) {
            return false;
        }
        for (const auto &slot : appearance.model_slots) {
            if (slot.material != index) {
                continue;
            }
            for (std::uint32_t i = 0; i < meshes.size(); ++i) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (meshes.slot(i) != slot.slot) {
                    continue;
                }
                auto vertex = basic_material_vertices(
                    meshes[i], i, instance, input->paired_depth, input->read_vertex_inputs, input->sun_depth);
                if (!vertex) {
                    failure = {"required_input_missing", "Native UV or tangent frame unavailable"};
                    return false;
                }
                vertex->variant = variant;
                result.vertices.push_back(std::move(*vertex));
            }
        }
        output = std::move(result);
        return true;
    }
}
