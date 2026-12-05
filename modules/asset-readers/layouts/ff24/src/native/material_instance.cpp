#include <qcodex/localization/message.hpp>
// Provider-owned bindings prepare source parameters; vertex inputs, image residency and GPU compilation have separate
// consumers.
#include "material_instance.hpp"
#include "material_profiles.hpp"
#include "material_programs.hpp"
#include "material_program_inputs.hpp"
#include "material_vertices.hpp"
#include "model_geometry.hpp"
#include <qcodex/serialization/cbor.hpp>
#include <qcodex/image/pixels.hpp>
#include <qcodex/assets/image.hpp>
#include <algorithm>
#include <cmath>
#include <format>
#include <limits>
#include <type_traits>
#include <variant>
namespace qcodex::asset_readers::ff24::native {
    /// @brief 仅投影现有 kind24 颜色候选的离线身份，不包含程序正文或原生选择推断。
    struct ColourShaderIdentity {
        std::string stage, key, actual_sha256, state;
        std::optional<ShaderDiagnostic> diagnostic;
    };
    struct ColourCandidateIdentity {
        std::uint32_t technique = 24;
        std::string native_selection = "not_observed";
        std::vector<ColourShaderIdentity> shaders;
    };
    /// @brief 失败报告只保存实际准入上下文，不复制配置或依赖 wire 的按 form 序列化。
    struct AdmissionFailureContext {
        std::string state, detail, rule_id, gate, algorithm, program, mapping_id;
    };
    struct AdmissionFailureDetail {
        AdmissionFailureContext admission;
        std::optional<ColourCandidateIdentity> native_colour_candidate;
        std::optional<ShaderDiagnostic> source_diagnostic;
    };
    namespace {
        using namespace rules;
        using material::TextureView;
        struct Missing {
            std::string code, gate;
            localization::Text detail;
        };
        using BindingFailure = std::variant<diagnostics::Failure, Missing>;
        std::optional<ColourCandidateIdentity> colour_candidate_identity(const MaterialSnapshot &fields) {
            const Input native(fields);
            const auto *colour = native.technique(24);
            if (!colour) {
                return {};
            }
            ColourCandidateIdentity candidate;
            for (const auto &shader : colour->shaders) {
                if (!shader || (shader->stage != "vs" && shader->stage != "ps")) {
                    continue;
                }
                ColourShaderIdentity identity;
                identity.stage = shader->stage;
                if (const auto key = shader_native_key(*shader)) {
                    identity.key = std::format("{:016x}", key);
                }
                identity.diagnostic = shader->program.diagnostic;
                identity.state = identity.key.empty() ? "unavailable" : "available";
                if (shader->program.program) {
                    identity.actual_sha256 = shader->program.program->dxbc_sha256;
                }
                candidate.shaders.push_back(std::move(identity));
            }
            for (const auto stage : {"vs", "ps"}) {
                if (std::ranges::none_of(candidate.shaders, [&](const auto &shader) {
                    return shader.stage == stage;
                })) {
                    candidate.shaders.push_back({stage, {}, {}, "not_declared", {}});
                }
            }
            return candidate;
        }
        template<class T> bool describe_json(const T &value, std::string &output, diagnostics::Failure &failure) {
            std::string encoded;
            if (const auto error = glz::write<qcodex::serialization::JsonWriteOptions{}>(value, encoded)) {
                failure = {"invalid_content", glz::format_error(error, encoded)};
                return false;
            }
            output = std::move(encoded);
            return true;
        }
        /// @brief 本格式分别核验的参考请求能力，不作为原生 row、flag 或可编辑程序选择值。
        enum class ReferenceMaterialRequestKind {
            authored_layers,
            uninstanced_reference_defaults,
            uninstanced_reference_flags,
            workbench_shader_time,
            secondary_vertex_defaults,
            source_local_no_screen,
            source_local_no_external_materials
        };
        class Binding {
        public:
            Binding(const MaterialSnapshot &fields,
                const asset::MaterialData &source,
                std::span<const asset::MaterialImage> images,
                const MaterialConfiguration &config,
                const ModelMaterialSource *model,
                const MaterialNativeLightInputs *native_light)
                : fields(fields), source(source), images(images), config(config), model(model),
                  native_light(native_light) {}
            void initialize(const MaterialAdmission &admission, const source::FormatIdentity &identity) {
                instance.algorithm = admission.algorithm;
                instance.program = admission.program;
                instance.label = this->source.logical_key;
                material::MatchInfo match;
                match.adapter = "ff24.materials";
                match.profile = identity.format_version;
                match.rule_id = admission.rule_id;
                match.status = material::MatchStatus::approximate;
                instance.matched = std::move(match);
                instance.source_record = material::SourceRecord{{identity, "fastfile24-source-1"},
                    "ff24.material-fields",
                    1,
                    material::SourceStatus::validated,
                    {}};
            }

            bool eye(BindingFailure &operation_failure) {
                const auto *selected_configuration = std::get_if<MaterialEyeConfiguration>(&this->config);
                if (!selected_configuration) {
                    operation_failure = diagnostics::Failure{
                        "invalid_content", "Material configuration kind differs from its selected algorithm"};
                    return false;
                }
                const auto &source_config = *selected_configuration;

                const auto &color_field = source_config.color;
                if (!texture("color", color_field, TextureView::native, operation_failure)) {
                    return false;
                }

                const auto &normal_field = source_config.normal;
                if (!texture("normal", normal_field, TextureView::linear, operation_failure)) {
                    return false;
                }

                const auto &iris_field = source_config.iris;
                floats("iris", iris_field);

                const auto &controls_field = source_config.controls;
                floats("eye_controls", controls_field);

                const auto &tint_scale_field = source_config.tint_scale;
                floats("tint_scale", tint_scale_field);

                const auto &reflectance_field = source_config.reflectance;
                floats("reflectance", reflectance_field);

                const auto &normal_strength_field = source_config.normal_strength;
                const auto read_8 = static_cast<float>(normal_strength_field);
                scalar("normal_strength", read_8);
                instance.state.blend = material::BlendMode::opaque;
                instance.state.two_sided = false;
                if (instance.program == "world_d591_reference") {
                    return native_eye(operation_failure);
                }
                auto &info = *instance.matched;
                const auto &compact_field = source_config.compact;
                const auto read_10 = static_cast<bool>(compact_field);
                const bool compact = read_10;
                info.evidence = {qcodex::localization::message(
                                     "message.material-instance.native_color_ps_vs_complete_opaque_depth_ps_vs_matched",
                                     {compact ? eye_PS_COMPACT : eye_PS, compact ? eye_VS_COMPACT : eye_VS}),
                    compact
                        ? qcodex::localization::message(
                              "message.material-instance.6_constants_8_textures_164_byte_record_color_132_normal_136_r81_84")
                        : qcodex::localization::message(
                              "message.material-instance.8_constants_8_textures_196_byte_record_color_164_normal_168_r81_116"),
                    qcodex::localization::message(
                        "message.material-instance.native_radial_pupil_refraction_transforms_retain_separate_dual_uv_and_diffuse_specular_normals")};
                info.notes = {
                    qcodex::localization::message(
                        "message.material-instance.static_r82_x_default_pupil_dynamic_draw_pupil_and_instance_overrides_are_absent"),
                    qcodex::localization::message(
                        "message.material-instance.native_angular_fresnel_iris_cornea_brdf_ao_scattering_sh_lighting_lut_decals_and"),
                    qcodex::localization::message(
                        "message.material-instance.repeat_linear_approximates_native_samplers_7_9_filtering_anisotropy_and_lod_strategy_are")};
                if ((instance.program == "dual_uv_native" || instance.program == "dual_uv_compact_native") &&
                    !native_eye(operation_failure)) {
                    return false;
                }
                return true;
            }
            bool basic(BindingFailure &operation_failure) {
                if (std::holds_alternative<MaterialScopeConfiguration>(this->config)) {
                    return native_scope_colour(operation_failure);
                }
                const auto *selected_configuration = std::get_if<MaterialSurfaceConfiguration>(&this->config);
                if (!selected_configuration) {
                    operation_failure = diagnostics::Failure{
                        "invalid_content", "Material configuration kind differs from its selected algorithm"};
                    return false;
                }
                const auto &source_config = *selected_configuration;
                if (instance.program == "world_d2d_masked_reference") {
                    return native_worldd2d_masked_reference(operation_failure);
                }
                if (instance.program == "world_d2d_reference") {
                    return native_worldd2d_reference(operation_failure);
                }
                if (instance.program == "world_2b24_reference") {
                    return native_world2b24_reference(operation_failure);
                }
                if (instance.program == "world_432d_reference") {
                    return native_world432d_reference(operation_failure);
                }
                if (instance.program == "world8fc_reference") {
                    return native_world8fc_reference(operation_failure);
                }
                if (instance.program == "world_7df5_reference") {
                    return native_world7df5_reference(operation_failure);
                }
                if (instance.program == "world_7df5_layered_reference") {
                    return native_world7df5_layered_reference(operation_failure);
                }
                if (instance.program == "world_fe11_reference") {
                    return native_worldfe11_reference(operation_failure);
                }
                if (instance.program == "world_b167_reference") {
                    return native_worldb167_reference(operation_failure);
                }
                if (instance.program == "world_e7f5_reference") {
                    return native_worlde7f5_reference(operation_failure);
                }
                if (instance.program == "world_8c3a_reference") {
                    return native_world8c3a_reference(operation_failure);
                }
                if (instance.program == "world_f0df_reference") {
                    return native_worldf0df_reference(operation_failure);
                }
                if (instance.program == "world_d5bfc4_reference") {
                    return native_worldd5bfc4_reference(operation_failure);
                }
                if (instance.program == "world_f4a8_reference") {
                    return native_worldf4a8_reference(operation_failure);
                }
                if (instance.program == "world_4fc1_reference") {
                    return native_world4fc1_reference(operation_failure);
                }
                if (instance.program == "world_fa19_reference") {
                    return native_worldfa19_reference(operation_failure);
                }
                if (instance.program == "world_6bd6_reference") {
                    return native_world6bd6_reference(operation_failure);
                }
                if (instance.program == "world_cf85_reference") {
                    return native_worldcf85_reference(operation_failure);
                }
                if (instance.program == "world_803a_reference") {
                    return native_world803a_reference(operation_failure);
                }
                if (instance.program == "world_583b_reference") {
                    return native_world583b_reference(operation_failure);
                }
                if (instance.program == "world_976c_reference") {
                    return native_world976c_reference(operation_failure);
                }
                if (instance.program == "world_e137_reference") {
                    return native_worlde137_reference(operation_failure);
                }
                if (instance.program == "world_631c_reference") {
                    return native_world631c_reference(operation_failure);
                }
                if (instance.program == "world_6e49_reference") {
                    return native_world6e49_reference(operation_failure);
                }
                if (instance.program == "world_3511_reference") {
                    return native_world3511_reference(operation_failure);
                }
                if (instance.program == "world_7f9d_reference") {
                    return native_world7f9d_reference(operation_failure);
                }
                if (instance.program == "world_d0c9_reference") {
                    return native_worldd0c9_reference(operation_failure);
                }
                if (instance.program == "world_a02f_reference") {
                    return native_worlda02f_reference(operation_failure);
                }
                if (instance.program == "world_81445_reference") {
                    return native_world81445_reference(operation_failure);
                }
                if (instance.program == "world_b350_reference") {
                    return native_worldb350_reference(operation_failure);
                }
                if (instance.program == "world3fd_layered_reference") {
                    return native_world3fd_layered_reference(operation_failure);
                }
                if (instance.program == "world3fd_reference" || instance.program == "world3fd_intrinsic_reference") {
                    return native_world3fd_reference(operation_failure);
                }
                if (instance.program == "world95e_reference" || instance.program == "world95e_layered_reference" ||
                    instance.program == "world95e_intrinsic_reference") {
                    return native_world95e_reference(
                        operation_failure, instance.program == "world95e_layered_reference");
                }
                if (instance.program == "packed_weapon_pair_native" ||
                    instance.program == "packed_weapon_pair_anisotropic_native") {
                    return native_weapon_pair(operation_failure);
                }
                if (instance.program == "packed_weapon_scope_anisotropic_native") {
                    return native_scope_anisotropic(operation_failure);
                }
                if (instance.program == "packed_weapon_height_optical_native") {
                    return native_weapon_height_optical(operation_failure);
                }
                if (source_config.pixel_shader == r_PS_WATCH_RTT) {
                    operation_failure = Missing{"native_runtime_input_unavailable",
                        "code_image_152",
                        "FF24 watch_rtt requires the actual codeImages[152] RTT at PS t1, native s7 sampler state, per-draw packed instance colour/emission/gain, cb3[4].x exposure when resource36.y bit0 is enabled, and verified absence of native overlays. Static material images and engine fallback textures do not supply these frame inputs; no executable instance is published"};
                    return false;
                }
                if (source_config.pixel_shader == r_PS_CHANNEL_ATLAS && !reference_channels(operation_failure)) {
                    return false;
                }

                const auto &layers_field = source_config.layers;
                const auto &layers = layers_field;
                if (layers.has_value()) {
                    const auto &fields_field = layers->fields;
                    for (const auto &layer : fields_field) {
                        bool condition_read_5 = static_cast<bool>(layer.has_value());
                        if (condition_read_5) {
                            const auto &words_field = layer->words;
                            const auto &read_3 = words_field[0];
                            const auto read_4 = static_cast<std::uint32_t>(read_3);
                            condition_read_5 = static_cast<bool>(read_4 & 0x40000);
                        }
                        if (condition_read_5) {
                            if (!secondary_frame(operation_failure)) {
                                return false;
                            }
                        }
                    }
                }
                const auto &color_field = source_config.color;
                if (!texture("color", color_field, TextureView::native, operation_failure)) {
                    return false;
                }

                const auto &normal_field = source_config.normal;
                if (!texture("normal", normal_field, TextureView::linear, operation_failure)) {
                    return false;
                }

                const auto &opacity_field = source_config.opacity;
                if (!texture("opacity", opacity_field, TextureView::linear, operation_failure)) {
                    return false;
                }

                const auto &tint_mask_field = source_config.tint_mask;
                if (!texture("tint_mask", tint_mask_field, TextureView::linear, operation_failure)) {
                    return false;
                }

                const auto &emission_field = source_config.emission;
                if (!emission("", emission_field, operation_failure)) {
                    return false;
                }

                if (layers.has_value()) {
                    const auto &mask_field = layers->mask;
                    if (!texture("surface_mask", mask_field, TextureView::linear, operation_failure)) {
                        return false;
                    }

                    const auto &read_13 = layers->mask;
                    integer("surface_mask_enabled", read_13.has_value());
                    const auto &fields_field = layers->fields;
                    const auto &fields = fields_field;
                    for (std::size_t i = 0; i < fields.size(); ++i) {
                        const auto &field = fields[i];
                        if (!field.has_value()) {
                            continue;
                        }
                        const auto prefix = std::format("surface{}", i + 1);
                        const auto &layer_color_field = field->color;
                        if (!texture(prefix + "_color", layer_color_field, TextureView::native, operation_failure)) {
                            return false;
                        }

                        const auto &layer_normal_field = field->normal;
                        if (!texture(prefix + "_normal", layer_normal_field, TextureView::linear, operation_failure)) {
                            return false;
                        }

                        const auto &layer_opacity_field = field->opacity;
                        if (!texture(
                                prefix + "_opacity", layer_opacity_field, TextureView::linear, operation_failure)) {
                            return false;
                        }

                        const auto &layer_emission_field = field->emission;
                        if (!emission(prefix + "_", layer_emission_field, operation_failure)) {
                            return false;
                        }

                        const auto &read_19_words = field->words;
                        integers(prefix + "_" + "words", read_19_words);

                        const auto &read_19_uv_control = field->uv_control;
                        integers(prefix + "_" + "uv_control", read_19_uv_control);

                        const auto &read_20_coefficients = field->coefficients;
                        floats(prefix + "_" + "coefficients", read_20_coefficients);

                        const auto &read_20_normal_coefficients = field->normal_coefficients;
                        floats(prefix + "_" + "normal_coefficients", read_20_normal_coefficients);

                        const auto &read_20_tint = field->tint;
                        floats(prefix + "_" + "tint", read_20_tint);

                        const auto &transmission_field = field->transmission;
                        const auto &t = transmission_field;
                        if (t.has_value()) {
                            const auto &absorption_field = t->absorption;
                            if (!texture(
                                    prefix + "_absorption", absorption_field, TextureView::native, operation_failure)) {
                                return false;
                            }

                            const auto &thickness_field = t->thickness;
                            if (!texture(
                                    prefix + "_thickness", thickness_field, TextureView::native, operation_failure)) {
                                return false;
                            }

                            const auto &coefficients_field = t->coefficients;
                            floats(prefix + "_absorption_coefficients", coefficients_field);

                            const auto &thickness_factor_field = t->thickness_factor;
                            const auto read_26 = static_cast<float>(thickness_factor_field);
                            scalar(prefix + "_thickness_factor", read_26);
                        }
                    }
                }
                const auto &distortion_field = source_config.distortion;
                const auto &distortion = distortion_field;
                if (distortion.has_value()) {
                    const auto &image_field = distortion->image;
                    if (!texture("distortion", image_field, TextureView::linear, operation_failure)) {
                        return false;
                    }

                    const auto &control_field = distortion->control;
                    floats("distortion_control", control_field);

                    const auto &strength_field = distortion->strength;
                    floats("distortion_strength", strength_field);
                }
                const auto &height_weights_field = source_config.height_weights;
                const auto &height = height_weights_field;
                if (height.has_value()) {
                    const auto &image_field = height->image;
                    if (!texture("height_map", image_field, TextureView::linear, operation_failure)) {
                        return false;
                    }

                    if (instance.program == "packed_weapon_height_native") {
                        for (std::size_t i = 0; i < height->words.size(); ++i) {
                            integers(std::format("height{}_words", i), height->words[i]);
                            integers(std::format("height{}_coefficients", i), height->coefficients[i]);
                        }
                    } else if (instance.program == "packed_height_native" ||
                        instance.program == "packed_height_view_native" ||
                        instance.program == "packed_height_extended_native" ||
                        instance.program == "packed_height_variants_native" ||
                        instance.program == "packed_height_thinfilm_native" ||
                        instance.program == "packed_height_scatter_native" ||
                        instance.program == "packed_height_absorption_native") {
                        // 各独立 profile 只发布自己消费的原始曲线，不提供旧预览阈值或实例控制默认值。
                        integers("height2_words", height->words[2]);
                        integers("height2_coefficients", height->coefficients[2]);
                        if (instance.program == "packed_height_native" ||
                            instance.program == "packed_height_variants_native" ||
                            instance.program == "packed_height_thinfilm_native" ||
                            instance.program == "packed_height_scatter_native" ||
                            instance.program == "packed_height_absorption_native") {
                            integers("height1_words", height->words[1]);
                            integers("height1_coefficients", height->coefficients[1]);
                        }
                        if (instance.program == "packed_height_view_native" ||
                            instance.program == "packed_height_extended_native" ||
                            instance.program == "packed_height_scatter_native" ||
                            instance.program == "packed_height_absorption_native") {
                            if (instance.program == "packed_height_view_native" ||
                                instance.program == "packed_height_extended_native") {
                                integers("height2_control", height->controls[1]);
                            }
                            integers("height3_words", height->words[3]);
                            integers("height3_coefficients", height->coefficients[3]);
                            if (instance.program == "packed_height_view_native" ||
                                instance.program == "packed_height_extended_native") {
                                integers("height3_control", height->controls[2]);
                            }
                        }
                    } else {
                        const auto &height_prepass_field = source_config.height_prepass;
                        const auto read_34 = static_cast<bool>(height_prepass_field);
                        integer("height_prepass", read_34);
                        const auto &default_threshold_field = height->default_threshold;
                        const auto read_36 = static_cast<float>(default_threshold_field);
                        scalar("height_default_threshold", read_36);
                        const auto &view_weight_field = height->view_weight;
                        const auto read_38 = static_cast<bool>(view_weight_field);
                        integer("height_view_enabled", read_38);
                        for (std::size_t i = 0; i < 4; ++i) {
                            const auto prefix = std::format("height{}", i);
                            const auto &words_field = height->words;
                            const auto &read_40 = words_field[i];
                            integers(prefix + "_words", read_40);

                            const auto &coefficients_field = height->coefficients;
                            const auto &read_42 = coefficients_field[i];
                            integers(prefix + "_coefficients", read_42);

                            if (i) {
                                const auto &controls_field = height->controls;
                                const auto &read_44 = controls_field[i - 1];
                                integers(prefix + "_control", read_44);
                            }
                        }
                    }
                }
                const auto &tint_field = source_config.tint;
                floats("tint", tint_field);

                const auto &uv_words_field = source_config.uv_words;
                integers("surface0_words", uv_words_field);

                const auto &read_47_normal_strength = source_config.normal_strength;
                const auto read_48_normal_strength = static_cast<float>(read_47_normal_strength);
                scalar("normal_strength", read_48_normal_strength);

                const auto &read_47_smoothness_scale = source_config.smoothness_scale;
                const auto read_48_smoothness_scale = static_cast<float>(read_47_smoothness_scale);
                scalar("smoothness_scale", read_48_smoothness_scale);

                const auto &read_47_smoothness_bias = source_config.smoothness_bias;
                const auto read_48_smoothness_bias = static_cast<float>(read_47_smoothness_bias);
                scalar("smoothness_bias", read_48_smoothness_bias);

                const auto &read_47_reflectance_scale = source_config.reflectance_scale;
                const auto read_48_reflectance_scale = static_cast<float>(read_47_reflectance_scale);
                scalar("reflectance_scale", read_48_reflectance_scale);

                const auto &read_47_reflectance_bias = source_config.reflectance_bias;
                const auto read_48_reflectance_bias = static_cast<float>(read_47_reflectance_bias);
                scalar("reflectance_bias", read_48_reflectance_bias);

                const auto &pixel_shader_field = source_config.pixel_shader;
                const auto read_50 = static_cast<std::string>(pixel_shader_field);
                const auto &pixel = std::move(read_50);
                const auto &transparent_profile_field = source_config.transparent_profile;
                const auto &transparent = transparent_profile_field;
                bool condition_read_61 = static_cast<bool>(
                    pixel == r_PS_SH_TRANSMISSION || std::ranges::any_of(surfaces, [&](const auto &p) {
                    return p.pixel == pixel && p.face_oriented;
                }));
                if (!condition_read_61) {
                    bool condition_read_60 = static_cast<bool>(pixel == r_PS_SH);
                    if (!condition_read_60) {
                        bool condition_read_59 = static_cast<bool>(pixel == r_PS37_SH);
                        if (!condition_read_59) {
                            bool condition_read_58 = static_cast<bool>(pixel == r_PS_SH5E);
                            if (!condition_read_58) {
                                bool condition_read_57 = static_cast<bool>(pixel == r_PS_SH34);
                                if (!condition_read_57) {
                                    bool condition_read_56 = static_cast<bool>(pixel == r_PS_PREMULTIPLIED);
                                    if (!condition_read_56) {
                                        bool condition_read_55 = static_cast<bool>(pixel == r_PS_DISTORTED_SH);
                                        if (!condition_read_55) {
                                            bool condition_read_54 = static_cast<bool>(transparent.has_value());
                                            if (condition_read_54) {
                                                const auto &face_oriented_field = transparent->face_oriented;
                                                const auto read_53 = static_cast<bool>(face_oriented_field);
                                                condition_read_54 = static_cast<bool>(read_53);
                                            }
                                            condition_read_55 = static_cast<bool>(condition_read_54);
                                        }
                                        condition_read_56 = static_cast<bool>(condition_read_55);
                                    }
                                    condition_read_57 = static_cast<bool>(condition_read_56);
                                }
                                condition_read_58 = static_cast<bool>(condition_read_57);
                            }
                            condition_read_59 = static_cast<bool>(condition_read_58);
                        }
                        condition_read_60 = static_cast<bool>(condition_read_59);
                    }
                    condition_read_61 = static_cast<bool>(condition_read_60);
                }
                // PS57dc 自身 SV_IsFrontFace ->137 ->143..148 保留独立正反面法线选择。
                const bool face = condition_read_61 || instance.program == "packed_ga_native_emission_masked" ||
                    instance.program == "packed_blend_d307_native";
                const auto &premultiplied_field = source_config.premultiplied;
                const auto read_63 = static_cast<bool>(premultiplied_field);
                const bool premultiplied = read_63 || pixel == r_PS_DUAL_SOURCE_0246;
                const auto &read_64 = source_config.tint_mask;
                scalar("tint_mask_enabled", !read_64.has_value() ? 0.f : 1.f);
                scalar("face_oriented_normal", face ? 1.f : 0.f);
                scalar("premultiplied_coverage", premultiplied ? 1.f : 0.f);
                scalar("native_normal_projection", 1.f);
                const auto &read_65 = source_config.transmission;
                const auto &transmission = read_65;
                if (premultiplied) {
                    instance.state.blend = material::BlendMode::premultiplied;
                    instance.state.depth = material::DepthMode::read_only;
                } else if (transmission.has_value()) {
                    instance.state.blend = material::BlendMode::scene_composite;
                    instance.state.depth = material::DepthMode::read_only;
                } else {
                    if (source_config.opacity.has_value()) {
                        instance.state.blend = material::BlendMode::masked;
                        // Shader uses >= cutoff; native discard admits only values > 128/255.
                        instance.state.alpha_cutoff =
                            std::nextafter(128.f / 255.f, std::numeric_limits<float>::infinity());
                    } else {
                        instance.state.blend = material::BlendMode::opaque;
                    }
                }
                const auto &two_sided_field = source_config.two_sided;
                const auto read_68 = static_cast<bool>(two_sided_field);
                instance.state.two_sided = read_68;
                if (transmission.has_value()) {
                    if (!transmit(transmission, operation_failure)) {
                        return false;
                    }
                }
                if (!evidence(pixel, operation_failure)) {
                    return false;
                }
                if (instance.program == "packed_weapon_two_surface_lens_native") {
                    return native_weapon_two_surface(operation_failure);
                }
                if (instance.program == "packed_weapon_lens_native" ||
                    instance.program == "packed_weapon_lens_front_native" ||
                    instance.program == "packed_weapon_anisotropic_native") {
                    return native_weapon_optical(operation_failure);
                }
                if (instance.program == "packed_transmission_native") {
                    return native_layered_transmission(operation_failure);
                }
                if (instance.program == "packed_blend_f65c_native") {
                    return native_absorption_film(operation_failure);
                }
                if (instance.program == "packed_weapon_height_native" || instance.program == "packed_height_native" ||
                    instance.program == "packed_height_view_native" ||
                    instance.program == "packed_height_extended_native" ||
                    instance.program == "packed_height_variants_native" ||
                    instance.program == "packed_height_thinfilm_native" ||
                    instance.program == "packed_height_scatter_native" ||
                    instance.program == "packed_height_absorption_native" ||
                    instance.program == "packed_blend_native" || instance.program == "packed_blend_sh_native" ||
                    instance.program == "packed_blend_sh_pan_native" || instance.program == "packed_blend37_native" ||
                    instance.program == "packed_blend3678_native" ||
                    instance.program == "packed_blend_multichannel_native" ||
                    instance.program == "packed_blend_d307_native" || instance.program == "packed_blend_d886_native" ||
                    instance.program == "packed_distorted_native" ||
                    instance.program == "packed_distorted_variants_native" ||
                    instance.program == "packed_ga_native077" || instance.program == "packed_ga_native_basic" ||
                    instance.program == "packed_ga_variants_native" ||
                    instance.program == "packed_ga_plain_beer_native" ||
                    instance.program == "packed_ga_variants_scatter_native" ||
                    instance.program == "packed_ga_variants_emission_native" ||
                    instance.program == "packed_ga_variants_rgb_transparent_native" ||
                    instance.program == "packed_ga_variants_alpha_transparent_native" ||
                    instance.program == "packed_ga_variants_alpha_front_native" ||
                    instance.program == "packed_ga_variants_full_loss_native" ||
                    instance.program == "packed_ga_variants_absorption_native" ||
                    instance.program == "packed_ga_variants_anisotropic_absorption_native" ||
                    instance.program == "packed_ga_native_scatter" ||
                    instance.program == "packed_ga_native_premultiplied" ||
                    instance.program == "packed_ga_native_premultiplied_basic" ||
                    instance.program == "packed_ga_variants_premultiplied_native" ||
                    instance.program == "packed_ga_optical_emission_native" ||
                    instance.program == "packed_ga_native_transparent" ||
                    instance.program == "packed_ga_native_absorption" ||
                    instance.program == "packed_ga_native_sh_transparent" ||
                    instance.program == "packed_ga_native_rgb_transparent" ||
                    instance.program == "packed_ga_native_alpha_transparent" ||
                    instance.program == "packed_ga_native_emission" ||
                    instance.program == "packed_ga_native_emission_masked") {
                    return native_primary(operation_failure);
                }
                return true;
            }
            material::InstanceDesc instance;

        private:
            /// @brief 绑定各独立资格眼睛的 source80 / 原始系数；compact 另绑定自身活动发光输入。
            bool native_eye(BindingFailure &failure) {
                if (!native_light || native_light->eye_diagnostic || !native_light->eye_irradiance ||
                    *native_light->eye_irradiance >= images.size()) {
                    failure = Missing{native_light && native_light->eye_diagnostic ? native_light->eye_diagnostic->code
                                                                                   : "required_input_missing",
                        "code_image_80",
                        native_light && native_light->eye_diagnostic
                            ? native_light->eye_diagnostic->message
                            : "FF24 native eye requires its resolved codeImages[80] signed scattering volume"};
                    return false;
                }
                const auto index = *native_light->eye_irradiance;
                if (images[index].diagnostic) {
                    failure =
                        Missing{images[index].diagnostic->code, "code_image_80", images[index].diagnostic->message};
                    return false;
                }
                std::array<std::uint32_t, 4> tint_words;
                diagnostics::Failure declaration;
                const bool compact = instance.program == "dual_uv_compact_native";
                const bool world = instance.program == "world_d591_reference";
                if (world) {
                    NativeWorldD591Inputs inputs;
                    if (!native_worldd591_inputs(fields, inputs, declaration)) {
                        failure = declaration;
                        return false;
                    }
                    tint_words = inputs.tint_words;
                    integers("native_d591_emission_words", inputs.emission_words);
                    // texture()是emplace；原normal已绑定，显式保留本programme的原native view。
                    instance.textures.at("normal").view = TextureView::native;
                    if (!texture("native_d591_emission", inputs.images[2], TextureView::native, failure) ||
                        !texture("native_d591_preload27", inputs.images[3], TextureView::native, failure) ||
                        !texture("native_d591_preload29", inputs.images[4], TextureView::native, failure)) {
                        return false;
                    }
                    if (!native_light->source37_noise || native_light->source37_diagnostic ||
                        *native_light->source37_noise >= images.size()) {
                        failure = Missing{native_light->source37_diagnostic ? native_light->source37_diagnostic->code
                                                                            : "required_input_missing",
                            "code_image_37",
                            native_light->source37_diagnostic
                                ? native_light->source37_diagnostic->message
                                : localization::Text("D591 original eager Source37 input is not prepared")};
                        return false;
                    }
                    const auto noise_index = *native_light->source37_noise;
                    if (images[noise_index].diagnostic) {
                        failure = Missing{images[noise_index].diagnostic->code,
                            "code_image_37",
                            images[noise_index].diagnostic->message};
                        return false;
                    }
                    // Source37已由提供方准备为Appearance全局索引，不再按原material slot映射。
                    instance.textures.emplace(
                        "native_d591_noise_preload", material::TextureRef{noise_index, TextureView::linear});
                } else if (compact) {
                    NativeCompactEyeInputs inputs;
                    if (!native_compact_eye_primary_inputs(fields, inputs, declaration)) {
                        failure = declaration;
                        return false;
                    }
                    tint_words = inputs.tint_words;
                    integers("native_eye_emission_words", inputs.emission_words);
                    integers("native_eye_compact_controls", inputs.controls);
                    scalar("surface_emission_exposure", 1.f);
                    if (!texture("native_eye_emission", inputs.emission_image, TextureView::native, failure)) {
                        return false;
                    }
                } else if (!native_eye_tint_words(fields, tint_words, declaration)) {
                    failure = declaration;
                    return false;
                }
                integers("native_eye_tint_words", tint_words);
                material::SamplerOverride sampler;
                sampler.address_u = material::Address::clamp;
                sampler.address_v = material::Address::clamp;
                sampler.address_w = material::Address::clamp;
                sampler.filter = material::Filter::linear;
                instance.textures.emplace(
                    "ff24_eye_irradiance", material::TextureRef{index, TextureView::linear, sampler});
                auto &match = *instance.matched;
                if (world) {
                    match.evidence = {
                        "Own complete D591/0430 and7d205/e28f,8C/7T/192B, full43/10 argument tables and exact static file words are independently qualified; Source80 arg23 is the actual signed128x64x128 R16_FLOAT3D input with fixed s4 clamp/linear LOD0",
                        "Own static file pupil/local UV and actual R0/R4/R8, C8/R81/R82/R83 feed the response; original R27/R29 and Source37 eager inputs are prepared and retained, without claiming their excluded sensor/screen consumers execute",
                        "Own primary283 ordered nodes and raster roughness30 nodes match their explicit pure FF24 eye boundaries. The actual16 file poses and original packed vertex frames use separately prepared per-placement/per-vertex channels; no native t0/current row is generated"};
                    match.notes = {
                        "Explicit World file-pose reference only: old World v1/v2, Model2, standalone and native_fields do not grant this source. Original signedi32/4096 position, fouru16 and halfscale retain their full World/model/LOD/placement provenance",
                        "Reference raster and ray geometry use the same prepared Source31 positions and file placement matrix/BLAS. Raw vertex columns are decoded from actual10109 words and preserved through interpolation; no public VBO normalization or Gram-Schmidt supplies the own normal input",
                        "Actual World camera/light/SH/environment are workbench illumination. Native CB110..112, Source32 current publication/index/page selection, original primary radiance/shadow47, SG/reflection/noise phase and sensor outputs remain outside the file-local cut",
                        "C36.y bit0 is truly clear in this exact source, so its cb3[4].x emission arm is not selected; no default native exposure multiplier is supplied. Material s7/s9 SRV/filter/mip behavior remains partial; source80 own fixed sampler is separate",
                        "Own pre7d205/e28f identity is checked; workbench depth is asset-reference geometry, not execution of native aggregate draw state or sensor outputs. Source-level pure math equality does not claim current GPU packed-frame/pose values or full native lighting"};
                    return true;
                }
                match.evidence.push_back(compact
                        ? "FF24 compact PS8dd/VS03e independently qualifies its6/8/164B record, own opaque prepass,7/48 argumentgroups, source80 arg26 at t80 space2/s4 and original resource83 at116. Own545 file-optics,30 roughness and283 local-primary nodes retain exact source edges at their independently qualified inputs; this is not a wholePS alias"
                        : "FF24 PS224/VS756 independently qualified source80 at PS t80,space2, native signed 128x64x128 R16_FLOAT volume and original resource83 coefficient words");
                if (compact) {
                    match.evidence.push_back(
                        "Own compact resource8 image at140 is sampled at irisUV; source36.y bit0 optionally multiplies workbench exposure before the three packed resource8.y halfcoefficients, then source1346/47/48 subtract E*iris_weight from E and reach the final RGB accumulation. No nonexistent C8.x tint/C8.w gain or native instance row is substituted");
                }
                match.evidence.push_back(
                    "Own bit-sqrt DV, two exponential RGB Fresnel lobes, sclera polynomial and source80 directional scattering retain their original local primary-light expressions; native .75 lookup/Lambert mixture is distinct from the FF25 response");
                match.notes = {
                    "Static file pupil and workbench object axes retain the existing preview geometry scope; native per-draw eye population and transform overrides are not supplied",
                    "Local file colours feed the recovered directional response; native decals, thermal/scene colour replacements, primary shadow/radiance inputs, SH and later scene accumulation remain partial",
                    "Fixed native s4 min/mag/mip-linear UVW-clamp is equivalent at explicit LOD0 for this single-mip volume; material samplers and dynamic frame filtering retain their existing partial scope",
                    "Ray hits retain the source unfiltered roughness minimum; they do not fabricate the raster derivative footprint. The workbench light-measure adapter is not native frame normalization"};
                if (compact) {
                    match.notes.push_back(
                        "Compact source emission exposure is an explicit editable workbench multiplier, not observed cb3[4].x. Removed irradiance.w and different native perdraw/frame consumers remain outside this local response; source36/resource8 original words and actual emission pixels remain intact");
                }
                return true;
            }
            /** @brief 只消费实际作者参考模型请求；不把缺席的原生逐实例记录解释为 flags0。
             * @note 旧模型快照、独立材质与场景请求没有此策略。原始槽关联和完整私有快照均须有效。
             */
            bool reference_material_context(
                ReferenceMaterialRequestKind request, BindingFailure &failure, float *material_time = nullptr) {
                const auto unavailable = [&]() {
                    if (request == ReferenceMaterialRequestKind::secondary_vertex_defaults) {
                        failure = Missing{"native_runtime_input_unavailable",
                            "native_height_secondary_vertex_inputs",
                            "This original layer requires a separately frozen source-absent secondary UV/frame request in its model and every using surface, with all original extra streams absent. Existing colour-only or older snapshots do not supply that contract"};
                    } else if (request == ReferenceMaterialRequestKind::workbench_shader_time) {
                        failure = Missing{"native_runtime_input_unavailable",
                            "native_material_time_inputs",
                            "This native pan branch requires an independently explicit finite workbench shader-time request. Authored, vertex, screen and instance policies do not supply the native current clock or a default zero time"};
                    } else if (request == ReferenceMaterialRequestKind::uninstanced_reference_defaults) {
                        if (instance.program == "packed_distorted_variants_native") {
                            failure = Missing{"native_runtime_input_unavailable",
                                "native_distorted_instance_inputs",
                                "Own distorted authored-prefix selection requires its explicit uninstanced reference request; time and source fields do not supply the native per-instance override flags"};
                            return false;
                        }
                        const bool distorted = instance.program == "packed_distorted_native";
                        failure = Missing{"native_runtime_input_unavailable",
                            distorted ? "native_distorted_instance_inputs" : "native_height_instance_inputs",
                            distorted
                                ? "Native PS571 layer3 emission requires its own explicit uninstanced reference scalar request for row+124; authored, vertex, screen and workbench time policies do not supply that gain"
                                : "This native height branch requires an explicit uninstanced reference material default request. Existing authored, vertex, screen and external material policies do not supply the native instance height thresholds or emission gain"};
                    } else if (request == ReferenceMaterialRequestKind::uninstanced_reference_flags) {
                        failure = Missing{"native_runtime_input_unavailable",
                            "native_source9_initial_flags",
                            "This native branch needs an explicit weapon initial Source9 flags reference request. Older authored, height-scalar, vertex or screen policies do not supply +4 flags or current populated Camo records"};
                    } else if (request == ReferenceMaterialRequestKind::source_local_no_external_materials) {
                        failure = Missing{"native_runtime_input_unavailable",
                            "native_external_material_inputs",
                            "This native material branch requires an explicit source-local/no-external-material-overrides reference request. Existing authored tint/UV, vertex or screen policies do not supply the original per-draw flags or external material table"};
                    } else if (request == ReferenceMaterialRequestKind::source_local_no_screen) {
                        failure = Missing{"native_runtime_input_unavailable",
                            "native_screen_material_inputs",
                            "This native screen-material branch requires an explicit source-local/no-external-screen-materials reference request. Authored tint/UV or vertex defaults do not supply the original per-draw index or frame material grid"};
                    } else {
                        failure = Missing{"native_runtime_input_unavailable",
                            "layer_material_instance",
                            "Native layer tint and UV selectors require an explicitly requested authored reference model. Independent materials, legacy snapshots and runtime instances have no verified instance override selection"};
                    }
                    return false;
                };
                if (!model || model->model.payload.provider_id != "native" ||
                    model->model.payload.format != "ff24.model" || model->model.payload.version != 2) {
                    return unavailable();
                }
                const auto &payload = model->model.payload;
                constexpr glz::opts options{.format = glz::CBOR,
                    .error_on_unknown_keys = true,
                    .skip_null_members = false,
                    .error_on_missing_keys = true};
                model_geometry::ReferenceModelSnapshot snapshot;
                const auto error = glz::read<options>(snapshot, payload.bytes);
                if (error) {
                    failure = diagnostics::Failure{"invalid_content", glz::format_error(error, payload.bytes)};
                    return false;
                }
                if (error.count != payload.bytes.size() || snapshot.source.header.size() != 232 ||
                    snapshot.source.lods.size() != model->model.lods.size() * 72 || !snapshot.source.material_handles ||
                    snapshot.source.material_handles->size() != model->model.material_keys.size() * 8) {
                    failure = diagnostics::Failure{"invalid_content", "Invalid FF24 reference material model snapshot"};
                    return false;
                }
                if (snapshot.material_instance != "authored_no_instance_overrides") {
                    return unavailable();
                }
                if (request == ReferenceMaterialRequestKind::authored_layers &&
                    snapshot.vertex_material != "source_absent_colour_default") {
                    return unavailable();
                }
                if ((request == ReferenceMaterialRequestKind::source_local_no_screen ||
                        request == ReferenceMaterialRequestKind::source_local_no_external_materials) &&
                    snapshot.screen_material != "source_local_no_external_screen_materials") {
                    return unavailable();
                }
                if (request == ReferenceMaterialRequestKind::source_local_no_external_materials &&
                    snapshot.external_material != "authored_no_external_material_overrides") {
                    return unavailable();
                }
                if (request == ReferenceMaterialRequestKind::uninstanced_reference_defaults &&
                    (snapshot.instance_material != "native_uninstanced_reference_defaults" ||
                        snapshot.vertex_material != "source_absent_colour_default" ||
                        snapshot.screen_material != "source_local_no_external_screen_materials")) {
                    return unavailable();
                }
                if (request == ReferenceMaterialRequestKind::uninstanced_reference_flags &&
                    (snapshot.instance_material_flags != "ff24.qcodex.source9-initial-flags-reference/1" ||
                        snapshot.vertex_material != "source_absent_colour_default" ||
                        snapshot.screen_material != "source_local_no_external_screen_materials")) {
                    return unavailable();
                }
                if (request == ReferenceMaterialRequestKind::secondary_vertex_defaults &&
                    snapshot.secondary_vertex_material != "source_absent_secondary_uv_frame_default") {
                    return unavailable();
                }
                if (request == ReferenceMaterialRequestKind::workbench_shader_time) {
                    if (!snapshot.material_time) {
                        return unavailable();
                    }
                    if (!std::isfinite(*snapshot.material_time)) {
                        failure = diagnostics::Failure{"invalid_content", "FF24 workbench shader-time is not finite"};
                        return false;
                    }
                }
                std::uint64_t key;
                diagnostics::Failure read_failure;
                if (!u64(snapshot.source.header, 0, key, read_failure)) {
                    failure = read_failure;
                    return false;
                }
                if (model->model.logical_key != std::format("{:016x}", key)) {
                    failure = diagnostics::Failure{"invalid_content", "Reference material model source key differs"};
                    return false;
                }
                bool found = false;
                for (const auto &slot : model->slots) {
                    if (slot.material != model->material) {
                        continue;
                    }
                    if (slot.slot >= model->model.material_keys.size() ||
                        model->model.material_keys[slot.slot] != source.logical_key) {
                        failure = diagnostics::Failure{"invalid_content", "Reference material source slot differs"};
                        return false;
                    }
                    for (const auto &mesh : model->model.meshes) {
                        if (mesh.material_slot == slot.slot) {
                            if (request == ReferenceMaterialRequestKind::secondary_vertex_defaults) {
                                model_geometry::SurfaceSnapshot original;
                                std::optional<std::string> secondary;
                                diagnostics::Failure declaration;
                                if (!model_geometry::mesh_record(mesh, original, declaration, nullptr, &secondary)) {
                                    failure = declaration;
                                    return false;
                                }
                                if (secondary != "source_absent_secondary_uv_frame_default") {
                                    return unavailable();
                                }
                                for (const auto offset : {0x5cu, 0x60u, 0x64u, 0x68u}) {
                                    std::uint32_t stream;
                                    if (!u32(original.header, offset, stream, declaration)) {
                                        failure = declaration;
                                        return false;
                                    }
                                    if (stream != UINT32_MAX) {
                                        return unavailable();
                                    }
                                }
                            }
                            found = true;
                        }
                    }
                }
                if (!found) {
                    return unavailable();
                }
                if (material_time && request == ReferenceMaterialRequestKind::workbench_shader_time) {
                    *material_time = *snapshot.material_time;
                }
                return true;
            }
            /// @brief 从已核对完整模型 / 槽的显式请求发布工作台秒值；不把旧策略升级为时间输入。
            bool reference_shader_time(BindingFailure &failure) {
                float seconds;
                if (!reference_material_context(
                        ReferenceMaterialRequestKind::workbench_shader_time, failure, &seconds)) {
                    return false;
                }
                scalar("preview_material_time_seconds", seconds);
                return true;
            }
            /// @brief 保留已建立来源和单 mip 采样资格后绑定 source33；不复用于 source34 的多 mip 状态。
            bool native_energy_lut(BindingFailure &failure) {
                if (!native_light || native_light->diagnostic || !native_light->energy_lut ||
                    *native_light->energy_lut >= images.size()) {
                    failure = Missing{native_light && native_light->diagnostic ? native_light->diagnostic->code
                                                                               : "required_input_missing",
                        "code_image_33",
                        native_light && native_light->diagnostic
                            ? native_light->diagnostic->message
                            : "FF24 native primary-light profile requires its resolved codeImages[33] numerical LUT"};
                    return false;
                }
                const auto index = *native_light->energy_lut;
                const auto &image = images[index];
                if (image.diagnostic) {
                    failure = Missing{image.diagnostic->code, "code_image_33", image.diagnostic->message};
                    return false;
                }
                material::SamplerOverride sampler;
                // 已核 cod23 s2 为 min/mag linear、mip point、UVW clamp；单 mip 的显式 LOD0 与此覆盖一致。
                sampler.address_u = material::Address::clamp;
                sampler.address_v = material::Address::clamp;
                sampler.filter = material::Filter::linear;
                instance.textures.emplace(
                    "ff24_brdf_energy", material::TextureRef{index, TextureView::linear, sampler});
                return true;
            }
            /** @brief 保留真实 source34 缺失或原生采样状态诊断，不提供替代的 mip/SRV/s2。 */
            bool native_film_lut(BindingFailure &failure) {
                if (!native_light || !native_light->film_lut || *native_light->film_lut >= images.size() ||
                    native_light->film_diagnostic) {
                    failure = Missing{native_light && native_light->film_diagnostic
                            ? native_light->film_diagnostic->code
                            : "required_input_missing",
                        "native_thin_film_sampling_inputs",
                        native_light && native_light->film_diagnostic
                            ? native_light->film_diagnostic->message
                            : "Own native thin film requires its resolved source34 and original s2/SRV sampling inputs"};
                    return false;
                }
                return texture("ff24_thin_film", native_light->film_lut, TextureView::native, failure);
            }
            /** @brief 绑定 PSf65c 自身不透明吸收 / 薄膜来源；原采样状态缺失时不发布实例。 */
            bool native_absorption_film(BindingFailure &failure) {
                NativeAbsorptionFilmInputs inputs;
                diagnostics::Failure declaration;
                if (!native_absorption_film_inputs(fields, inputs, declaration)) {
                    failure =
                        Missing{"material_input_unsupported", "native_absorption_film_profile", declaration.message};
                    return false;
                }
                if (!reference_material_context(ReferenceMaterialRequestKind::authored_layers, failure) ||
                    !reference_material_context(ReferenceMaterialRequestKind::source_local_no_screen, failure) ||
                    !reference_material_context(
                        ReferenceMaterialRequestKind::source_local_no_external_materials, failure) ||
                    !native_energy_lut(failure)) {
                    return false;
                }
                if (inputs.film_sampling && !native_film_lut(failure)) {
                    return false;
                }
                const auto assign_words = [&](std::string name, const auto &words) {
                    instance.params.insert_or_assign(
                        std::move(name), std::vector<std::uint32_t>(words.begin(), words.end()));
                };
                for (std::size_t layer = 0; layer < 2; ++layer) {
                    assign_words(std::format("surface{}_words", layer), inputs.surfaces[layer]);
                    assign_words(std::format("native_absorption_film_optical{}", layer), inputs.optical[layer]);
                    assign_words(std::format("native_surface{}_tint_words", layer), inputs.tints[layer]);
                    assign_words(layer ? "surface1_uv_control" : "native_base_uv_control", inputs.uv_controls[layer]);
                    assign_words(
                        layer ? "native_surface1_coefficients" : "native_angular_words", inputs.coefficients[layer]);
                    if (!texture(layer ? "native_surface1_angular_mask" : "native_angular_mask",
                            inputs.angular_images[layer],
                            TextureView::linear,
                            failure)) {
                        return false;
                    }
                }
                if (!texture("surface1_absorption", inputs.absorption_image, TextureView::native, failure)) {
                    return false;
                }
                instance.matched->evidence.push_back(
                    "Own PSf65c/VSce2 qualifies30C/37T/664B, groups7/63 and opaque7d2058/c804. Raw base/normal4 first-layer film uses angular.B; only first-layer absorption is active. Original source33 B/A and seven source34 corrections were independently compared; no thickness-dependent transparent energy or alpha is substituted");
                return true;
            }
            /** @brief 绑定两个自身层传输程序的作者参考输入；source34 采样缺口不发布可执行实例。 */
            bool native_layered_transmission(BindingFailure &failure) {
                NativeLayeredTransmissionInputs inputs;
                diagnostics::Failure declaration;
                if (!native_layered_transmission_inputs(fields, inputs, declaration)) {
                    failure = Missing{
                        "material_input_unsupported", "native_layered_transmission_profile", declaration.message};
                    return false;
                }
                if (!reference_material_context(ReferenceMaterialRequestKind::authored_layers, failure) ||
                    !reference_material_context(ReferenceMaterialRequestKind::source_local_no_screen, failure) ||
                    !reference_material_context(
                        ReferenceMaterialRequestKind::source_local_no_external_materials, failure)) {
                    return false;
                }
                if (inputs.animated_uv) {
                    if (!reference_shader_time(failure)) {
                        return false;
                    }
                } else {
                    // 已核 1x1 序列和零速度使原本地 UV 不依赖时钟；这不是观测到原生时钟为零。
                    scalar("preview_material_time_seconds", 0.f);
                }
                if (!native_energy_lut(failure)) {
                    return false;
                }
                if (inputs.film_sampling) {
                    // 当前两个实际来源均启用 bit12；不把相同 PS 的关闭分支也标为缺采样输入。
                    if (!native_film_lut(failure)) {
                        return false;
                    }
                }
                const auto assign_words = [&](std::string name, const auto &words) {
                    instance.params.insert_or_assign(
                        std::move(name), std::vector<std::uint32_t>(words.begin(), words.end()));
                };
                for (std::size_t layer = 0; layer < 4; ++layer) {
                    assign_words(std::format("surface{}_words", layer), inputs.surfaces[layer]);
                    assign_words(std::format("native_transmission_optical{}", layer), inputs.optical[layer]);
                    assign_words(std::format("native_surface{}_tint_words", layer), inputs.tints[layer]);
                    assign_words(layer ? std::format("surface{}_uv_control", layer) : "native_base_uv_control",
                        inputs.uv_controls[layer]);
                    assign_words(layer ? std::format("native_surface{}_coefficients", layer) : "native_angular_words",
                        inputs.coefficients[layer]);
                    const auto angular_name = layer ? std::format("native_surface{}_angular_mask", layer)
                                                    : std::string{"native_angular_mask"};
                    const auto absorption_name =
                        layer ? std::format("surface{}_absorption", layer) : std::string{"absorption"};
                    if (!texture(angular_name, inputs.angular_images[layer], TextureView::linear, failure) ||
                        !texture(absorption_name, inputs.absorption_images[layer], TextureView::native, failure)) {
                        return false;
                    }
                }
                instance.state.blend = material::BlendMode::scene_composite;
                instance.state.depth = material::DepthMode::read_only;
                return true;
            }
            /** @brief 绑定已通过各自完整资格的 World 基础原字和原图；调用方拥有程序证据。 */
            bool bind_world_local_base(const NativeWorldLocalInputs &inputs, BindingFailure &failure) {
                if (!native_energy_lut(failure)) {
                    return false;
                }
                integers("surface0_words", inputs.surface);
                integers("native_angular_words", inputs.coefficients);
                integers("native_surface0_tint_words", inputs.tint);
                integers("native_base_uv_control", inputs.uv_control);
                if (!texture("color", inputs.images[0], TextureView::native, failure) ||
                    !texture("normal", inputs.images[1], TextureView::native, failure) ||
                    !texture("native_angular_mask", inputs.images[2], TextureView::native, failure) ||
                    !texture("native_colour_preload", inputs.colour_preload, TextureView::native, failure) ||
                    !texture("native_colour_tint_mask", inputs.colour_tint_mask, TextureView::native, failure) ||
                    !texture("native_alternate_preload", inputs.alternate_preload, TextureView::native, failure)) {
                    return false;
                }
                return true;
            }
            /** @brief 绑定已由各自程序核验的原 C8/R8；未启用分支不读取备用图像。 */
            bool bind_world_intrinsic_emission(const NativeWorldLocalInputs &inputs, BindingFailure &failure) {
                integers(
                    "native_intrinsic_emission_words", inputs.emission_words.value_or(std::array<std::uint32_t, 4>{}));
                const auto emission_image =
                    inputs.intrinsic_emission ? std::optional(inputs.intrinsic_emission->image) : std::nullopt;
                return texture("native_intrinsic_emission", emission_image, TextureView::native, failure);
            }
            /** @brief 绑定各自原预通道已声明的真实 Source37；缺源或像素诊断原样保留。 */
            bool native_noise_preload(BindingFailure &failure,
                std::string_view detail = "Masked D2D requires its original FF24 Source37 eager preload image") {
                if (!native_light || native_light->source37_diagnostic || !native_light->source37_noise ||
                    *native_light->source37_noise >= images.size()) {
                    failure = Missing{native_light && native_light->source37_diagnostic
                            ? native_light->source37_diagnostic->code
                            : "required_input_missing",
                        "code_image_37",
                        native_light && native_light->source37_diagnostic ? native_light->source37_diagnostic->message
                                                                          : std::string(detail)};
                    return false;
                }
                const auto index = *native_light->source37_noise;
                if (images[index].diagnostic) {
                    failure =
                        Missing{images[index].diagnostic->code, "code_image_37", images[index].diagnostic->message};
                    return false;
                }
                instance.textures.emplace("native_noise_preload", material::TextureRef{index, TextureView::native});
                return true;
            }
            /** @brief 用本次真实原 R12 单位像素核验 FE11 的相位无关参考深度保留域。 */
            bool worldfe11_unit_coverage(std::uint32_t slot, BindingFailure &failure) {
                const auto unavailable = [&]() {
                    failure = Missing{"required_input_missing",
                        "native_worldfe11_coverage_inputs",
                        "Own phase-invariant keep needs the current original R12 native1x1 single-mip RGBA8_SRGB tight4B plane allFF and separately qualified unit reference coverage; no white fallback, phase or selector is supplied"};
                    return false;
                };
                const auto declared = std::ranges::find(source.texture_slots, slot, &asset::MaterialTextureSlot::index);
                if (declared == source.texture_slots.end() || !declared->image || *declared->image >= images.size()) {
                    return unavailable();
                }
                const auto &image = images[*declared->image].description;
                const auto &pixels = image.native_payload();
                if (image.logical_key != "3c29eeff15212c37" || image.dimension != asset::ImageDimension::d2 ||
                    image.dxgi_format != 29 || !image.srgb || image.width != 1 || image.height != 1 ||
                    image.depth != 1 || image.array_layers != 1 || image.mip_count != 1 || image.selected_mip != 0 ||
                    pixels.size() != 4 || !std::ranges::all_of(pixels, [](std::uint8_t value) {
                    return value == 255;
                })) {
                    return unavailable();
                }
                return true;
            }
            /** @brief FE11 自身局部输入与真实前读；原随机阈值不以默认帧值改写。 */
            bool native_worldfe11_reference(BindingFailure &failure) {
                NativeWorldCoverageInputs inputs;
                diagnostics::Failure declaration;
                if (!native_worldfe11_inputs(fields, inputs, declaration)) {
                    failure =
                        Missing{"material_input_unsupported", "native_worldfe11_reference_inputs", declaration.message};
                    return false;
                }
                if (!bind_world_local_base(inputs.base, failure) ||
                    !bind_world_intrinsic_emission(inputs.base, failure) ||
                    !texture("opacity", inputs.coverage_image, TextureView::native, failure) ||
                    !worldfe11_unit_coverage(inputs.coverage_image, failure) ||
                    !native_noise_preload(
                        failure, "FE11 requires its own original FF24 Source37 eager prepass image")) {
                    return false;
                }
                instance.state.blend = material::BlendMode::opaque;
                instance.state.two_sided = false;
                instance.matched->evidence = {
                    "Own complete FE11/9d28 and d2e633/d1ee,30C32T644B, exact488B/112B arguments, colour6/55/61 and pre3/11/14 groups, own811/e11 states and original alpha0 are independently qualified; this is not the D2D fixed-threshold branch",
                    "Own actual colour/normal source bits select literalcolour1/F0inputbit3d11e05f/normalXY0/Gbit3eb33333/AO1 before image access. No R0/R4 or vertexRGB default is substituted. Own staticUV, nine primary groups and horizon match pure kernels; original C8.y/R8 intrinsic matches its12-node helper before sensor194, with both original exposure consumers source-disabled",
                    "This request really prepares and binds original R8/R38/R12, Source33 and Source37. Actual selected R12 is checked native1x1 single-mip RGBA8_SRGB tight4B allFF. Own absent-file-colour capability selects d1ee referenceUV.z1; actualC36x20/21clear closes fade while preserving complete Source31 and Source37 eager inputs",
                    "For originalfast-defined finitephase/Fptosi domain, Frc returns0<=q<1. With checked constant sample1 and qualified referencecoverage1, originalstrict1>select(cb30.w>0,q,f32bits3f008081) keeps either arm without choosing phase or selector. This proves this reference-depth domain only; no current nativephase or alpha1 is observed"};
                instance.matched->notes = {
                    "Only actual World v2 file-smodel-source and separate source-absent-colour capabilities authorize the full sameWorldRef/modelLOD/meta/32Brow/originalpackedN*8B source. The existing real source-buffer Load4/Load2 and orderedf32 provider positions feed raster, ray and BLAS. Old World v1/Model2/native_fields or missing/ambiguous rows remain blocked; no currentdrawID or row0 is generated",
                    "R12 and Source37 remain real prepared resources even though the proved keep needs neither a synthetic shader sample nor an unknown phase uniform. The constant-preserving explicit workbench sampling/geometry domain does not assert original native sampler/border/SRV equivalence. Nonfinite nativephase or out-of-range original Fptosi is outside the proof, not a supplied default",
                    "Own mainPS has no discard and writes alpha0 under opaque blend0. Workbench opaquecoverage1/reference-depth consume the proved keep, not original current UINTTRIID/oct-normal publication. Native sensor194 and cb3[18].x green-tail conversion, CodeBuffer79/Source56 and Source30/32 replacements, Source68, Source35/SH/probes, lampcap/width/order and full native frame remain partial",
                    "Only actualR8/R38 material samples are enabled. Own compiled C36.y field1 users mask1/2/4/8/16; y60 does not enable these consumers. Colour/normal constant producers, intrinsic RGB and explicit reference geometry are distinct from native varying/interpolation/current-pose and unknown environment services"};
                return true;
            }
            /** @brief 独立 D2D 文件 Source31 域；图像与真实每 mesh 缓冲缺一即不可执行。 */
            bool native_worldd2d_masked_reference(BindingFailure &failure) {
                NativeWorldD2DMaskedInputs inputs;
                diagnostics::Failure declaration;
                if (!native_worldd2d_masked_inputs(fields, inputs, declaration)) {
                    failure =
                        Missing{"material_input_unsupported", "native_worldd2d_masked_inputs", declaration.message};
                    return false;
                }
                if (!bind_world_local_base(inputs.base, failure) ||
                    !bind_world_intrinsic_emission(inputs.base, failure) ||
                    !texture("opacity", inputs.mask_image, TextureView::native, failure)) {
                    return false;
                }
                instance.textures.at("opacity").view = TextureView::native;
                if (!native_noise_preload(failure)) {
                    return false;
                }
                instance.state.blend = material::BlendMode::masked;
                instance.state.alpha_cutoff = .5f; // HLSL 已按原 strict cutoff 产生0/1，普通门只消费该结果。
                instance.state.two_sided = true;
                instance.matched->evidence = {
                    "Own D2D/e0aa and dd5edd/d1ee complete identities,30C32T644B, colour24 groups6/55/61 and pre0 groups3/11/14 are independently qualified. Exact C0=01f008b0 or01f008f0 with C36=(0c000040,20020,0,0) closes bit20/21 fade and stochastic threshold selection; other3 masked sources remain rejected",
                    "Every actual Surface retains the complete original WorldRef, model-header identity, all equivalent model-table/LOD/Surface metadata4B and identical Source31 32B row, plus the original N*8B packed position interval. The same25-node orderedf32 position reconstruction feeds prepared BLAS geometry and actual raster/ray source-buffer Load4/Load2 consumers; compact offset0 denotes the selected real file row, not native row0",
                    "Original R12@564 fixed-cutoff coverage, source33 numerical energy LUT and Source37 own256x256 RGBA8 eager image are mandatory. Source37 is really resolved/prepared/bound; no dead HLSL Load is invented after the exact fixed-threshold source cut. Source31 full32B is really prepared/uploaded/descriptor-bound and its first16B determine each actual vertex position. Exact01f008f0 additionally consumes original C8.y/R8 intrinsic RGB"};
                instance.matched->notes = {
                    "Only explicit World v2 file-smodel-source and source-absent-colour capabilities authorize this reference domain. Old World v1/Model2/native_fields and absent retained packed/row inputs remain blocked. No current aggregate drawID, Source31 native row index, uploaded frame value or zero row is generated",
                    "Own dd5 depth uses noncentred static UV, R12>=f32bits3f008081 binary selection and strict binary*reference-alpha>cutoff. Its d1ee absent-colour branch literal1 is explicitly selected only for original absent file colour stream; no native colour-base/currentalpha is observed. Reference depth keeps that recovered mask, not original UINT TRI-ID/oct-normal MRT publication",
                    "Original eager Source37 phase/cb3[30], Source68 sensor/array and full frame composition are not executed or supplied. Intrinsic emission is before sensor197 and is not an assertion that197 is false. Native light caps/SH/SRV/implicit sampler filtering remain partial; QCoDex semantic lights/environment use the existing independently matched D2D direct kernel"};
                return true;
            }
            /** @brief D2D 自身双面参考响应；只复用已核原字绑定，不复用其它 PS 资格。 */
            bool native_worldd2d_reference(BindingFailure &failure) {
                NativeWorldLocalInputs inputs;
                diagnostics::Failure declaration;
                if (!native_worldd2d_inputs(fields, inputs, declaration)) {
                    failure =
                        Missing{"material_input_unsupported", "native_worldd2d_reference_inputs", declaration.message};
                    return false;
                }
                if (!bind_world_local_base(inputs, failure) || !bind_world_intrinsic_emission(inputs, failure)) {
                    return false;
                }
                instance.state.blend = material::BlendMode::opaque;
                instance.state.two_sided = true;
                instance.matched->evidence = {
                    "Own PSd2d08b/ VSe0aa8a and actual resource-free pre26502c5f/VSe28f are independently verified:30C/32T/644B, colour24 groups6/55/61 withraster800 and pre0 groups2/8/10 withrastere00. The5 own masked-prepass sources are independently rejected, not treated as this prepass",
                    "Own eight C/S/normal/G/AO roots and two staticUV roots match the called pure kernels. Each qualified own source has all3 later control pairs zero andpresence1. Exact01e00870/y20010 additionally consumes originalC8.y/R8 intrinsicRGB, with C0.bit17 andC36.y.bit0 both clear; exact01c04830/y20000 consumes originalR38.red timesC4.z.byte3/255. Other basic sources keepE/angular/additional zero; RGBF0/Cd, own bit-sqrt DV, integer Fresnel, source33 B/A energy and horizon are independently matched at actual semantic boundaries",
                    "Actual R0@516/R4@532/R38@624 are mandatory; own intrinsic emission additionally requires actualC8@164/R8@548. Own C36.y20018 additionally requires actual C64@500 and R29@604 eager preload. Own SV_IsFrontFace flips only the normal column; the new shader applies its real frontsign to localZ before the reference N/T frame. Other local components are not flipped"};
                instance.matched->notes = {
                    "The existing ordinary World source-local/reference-geometry request and each actual Surface marker are mandatory. Only original static-model primaryUV, decoded N/T and asset reference placement are consumed; native page/half2 upload, draw flags, current instance frames and original VS/visibility publication are not reconstructed",
                    "Own C36.y bit17 is an observed exact source word; the original PS field1 users only mask1/2/4/8/16. It is not the native cb3[19].w sensor flag. R29/C64 remain real source declarations without an invented dead HLSL consumer; no native cb3[18] or alternate-output scalar is supplied",
                    "Original Source37 noise Load and Source68 conditional sensor sample/threshold feed the native frame/screen/array/output consumers. This file-local reference response does not execute that native whole-frame composition or assign flags, phase, noise pixels or threshold. Its intrinsicE is the actual RGB before native sensor197 conversion, not an assertion that197 is false; no cb3[4] exposure value is supplied. Native SH/probes, light caps/width and full implicit sampler/SRV publication remain partial; lighting uses explicit QCoDex semantic lights and workbench measure adaptation",
                    "Original colourPS outputs alpha0 with native opaque blend0; the workbench opaque reference surface uses coverage1 and actual double-sided facing. Resource-free pre26502 writes original TRI-ID and signed octahedral normals to UINT targets; reference-depth does not claim those native targets. Raster and ray consume the same recovered local response on the actual asset reference geometry"};
                return true;
            }
            /** @brief 绑定 2B24 自身固定阈值遮罩和三列同号参考法线；原生帧另保留边界。 */
            bool native_world2b24_reference(BindingFailure &failure) {
                NativeWorldCoverageInputs inputs;
                diagnostics::Failure declaration;
                if (!native_world2b24_inputs(fields, inputs, declaration)) {
                    failure =
                        Missing{"material_input_unsupported", "native_world2b24_reference_inputs", declaration.message};
                    return false;
                }
                if (!bind_world_local_base(inputs.base, failure) ||
                    !texture("opacity", inputs.coverage_image, TextureView::native, failure) ||
                    !native_noise_preload(failure,
                        "World2B24 requires its own eager Source37 noise image before the fixed reference-depth cut")) {
                    return false;
                }
                instance.textures.at("opacity").view = TextureView::native;
                instance.state.blend = material::BlendMode::masked;
                instance.state.alpha_cutoff = .5f; // 自身 shader 已按原阈值产生0/1，光栅与射线消费同一门。
                instance.state.two_sided = true;
                instance.matched->evidence = {
                    "Own complete2b24/1a7e colour24 and301bd/af78 pre0,9C/11T/224B,5/48/53 and3/10/13 complete arguments and800/e00 states are independently qualified. All9 original records remain exact; other sources or frame-dependent fade branches are rejected",
                    "Own colour/reflection, normal0/S/AO, centred staticUV, independent noncentred preUV, single bit-sqrt DV, RGBF0/Cd, Source33BA energy, horizon and specular components match the called pure kernels at explicit boundaries. Own normal654/655 retain identity dot2 before the full face sign; smoothness byte sum146 is within the downstream clamp identity domain",
                    "Own pre301bd samples actual R12@192.R and keeps red>=f32bits3f008081. Exact C36.x0c000040 clears bit20/21, so fade54=1 and threshold93 is the fixed literal without selecting cb3[30].w or supplying a phase. Raster and ray sample the same real mask at the independently matched prepassUV; no COLOR/vertex-alpha channel exists",
                    "Own PS74..93 multiplies all three original N/T/B columns by SV_IsFrontFace sign. The wrapper applies the same sign to localXY and localZ on the actual reference N/T frame. Original masked prepass instead signs its geometric normal and publishes native UINT TRI-ID/oct-normal targets, which are not reconstructed",
                    "Actual R0/R4/R12/R38, numerical Source33 and eager Source37 are all required and bound. Only original FFFF/single-primary-UV/no-extra World geometry with complete same-World identity is qualified; Surface/Model2, old missing policy and invented colours do not supply it"};
                instance.matched->notes = {
                    "This is the explicit file-local World/reference-geometry response. Native page tables, quantized Source45 vertex upload/current draw/matrices and original interpolation are not executed. The public reference P/N/T/UV and source identity are independently validated before vertex-material publication",
                    "The static UV cut uses the actual zero C16 velocities and1x1 sequence in a finite-clock domain without providing cb3[398].w. Native sensor198, ByteBuffer79/source56 replacements, coarse derivative projection, environment/SH/probes, light caps/width/order and later fog/output remain partial; no native selector or current frame constant is assigned0/1",
                    "Source37 is a real prepared descriptor, not a forced dead sample or invented phase. Fixed-mask workbench sampling uses its explicit sampler/view/selected mip contract; native implicit sampler/bias/SRV state and full native sample-frequency coverage remain independent. Original MRT0 alpha0 under opaque state is not used as geometric opacity; the workbench represents the recovered prepass mask",
                    "Shared primary power uses its existing explicit zero finite-preview endpoint; original native fptosi at exact zero is not claimed equivalent. Source/compile/upload/GPU/visual acceptance and complete native-frame equivalence remain separate"};
                return true;
            }
            /** @brief 仅绑定 432D 自身两层的八组原字、六张原图与真实 Source33。
             * @note 不发布缺席 C3、虚构层数或未启用权重图；两层各自使用实际主 UV。
             */
            bool native_world432d_reference(BindingFailure &failure) {
                NativeWorldLayeredInputs inputs;
                diagnostics::Failure declaration;
                if (!native_world432d_inputs(fields, inputs, declaration)) {
                    failure =
                        Missing{"material_input_unsupported", "native_world432d_reference_inputs", declaration.message};
                    return false;
                }
                const auto &layer = inputs.layers[0];
                if (!bind_world_local_base(inputs.base, failure) ||
                    !texture("surface1_color", layer.images[0], TextureView::native, failure) ||
                    !texture("surface1_normal", layer.images[1], TextureView::native, failure) ||
                    !texture("surface1_angular_mask", layer.images[2], TextureView::native, failure)) {
                    return false;
                }
                integers("surface1_words", layer.surface);
                integers("surface1_coefficients", layer.coefficients);
                integers("surface1_tint_words", layer.tint);
                integers("surface1_uv_control", layer.uv_control);
                instance.state.blend = material::BlendMode::opaque;
                instance.state.two_sided = false;
                instance.matched->evidence = {
                    "Own complete PS432d/VS1a7e and resource-free preCF511/VS862c are independently checked with16C18T364B, original5/52/57 and2/7/9 groups, full456/72 argument bytes and801/e01 opaque states. Same VS does not borrow8fc material qualification",
                    "Two own static UV pairs each consume the actual primary UV and independently match39-node functions. Both eight-lane colour/normal decodes, complete nine-lane colour0/normal0/angular fold, nine primary groups and nine-node horizon match the called pure helpers at their actual boundaries",
                    "Own two identity dot2 pairs are literal original PS operands; literal-one weight1232 is selected by actual C36.bit7clear. C1.y4 alone does not activate R50 pixels, vertex RGB, R13 mask, curve or missing NF defaults. Six real R0/R4/R38 and R1/R5/R39 images plus numerical Source33 are mandatory",
                    "Original C4/C5/C12/C13/C16/C17 words remain unchanged. Local emission, angular and additional producers are truly disabled by these exact own tuples. C4/C5.z luminance remap feeds the later native sensor-green field, not the selected ordinary local primary response"};
                instance.matched->notes = {
                    "Only actual same-source FFFF single-UV ff24.world_mesh reference geometry is qualified. Complete World source identity, original40B surface/128B UGB, zero52/68/72 declarations and bit-identical retained public primary UV are checked; old snapshots missing full source, Surface and Model2 do not supply this capability",
                    "No COLOR or extra normal-transform stream is consumed or supplied. Original VS page/draw/position/normal packing and placement uploads are not reconstructed; workbench file positions, decoded N/T and actual World placements are explicit reference geometry",
                    "Original Source56/CodeBuffer79 replacements, Source68 sensor selection, Source35/LMAP and Source37 later native-light output have real full-shader consumers. They remain outside this explicit source-local workbench light/environment output and are not assigned current values or declared globally unused",
                    "Own main alpha is literal0 under opaque blend0; reference coverage1 is a workbench opaque contract. Resource-free prePS has no alpha image or discard but writes original UINT visibility/TRIID and octahedral normals; reference-depth does not claim those current native targets. Raster and ray share actual reference geometry and the called local response; original cap/width, SH/probes, full sampler/SRV/mips and native frame remain partial"};
                return true;
            }
            /** @brief 绑定自身224字节 World 基础原字与 R0/R4/R38；不读取原生当前页、LMAP 或传感帧。 */
            bool native_world8fc_reference(BindingFailure &failure) {
                NativeWorldLocalInputs inputs;
                diagnostics::Failure declaration;
                if (!native_world8fc_inputs(fields, inputs, declaration)) {
                    failure =
                        Missing{"material_input_unsupported", "native_world8fc_reference_inputs", declaration.message};
                    return false;
                }
                if (!bind_world_local_base(inputs, failure) || !bind_world_intrinsic_emission(inputs, failure)) {
                    return false;
                }
                instance.state.blend = material::BlendMode::opaque;
                instance.state.two_sided = false;
                instance.matched->evidence = {
                    "Own PS8fc1af/VS1a7e5f and resource-free preCF5111/VS862c90 are independently verified:9C/11T/224B, own argument groups5/48/53 and2/7/9, opaque801/e01 states and actual source33 numerical LUT plus t39 material buffer",
                    "Own local colour/S/normal/G/AO, static UV, F0/Cd, native DV/Fresnel, energy, angular and horizon graphs match the called pure kernels at actual boundaries. Exact01e00930 keeps the same primary response;01e00a30 uses original R30 red as tint mask;01e00810/01e00890 choose original normalXY0/G0.35/AO1 before R4 access. Each has its own exact C36 word qualification withbit5clear/y0; no current scene-tint flag is supplied",
                    "Original C0@36/C4@52/C12@84/C16@100/C36@148, enabled R0@180/R4@184 and eager R38@216 remain source-owned. Own mask59392 includes bit11/13 and requires R38 even without angular/additional response. Bit9 additionally requires real R30@212; exact01e00870 requires original C8@68/R8@188 and its12-node intrinsic RGB graph withbit17clear. No arithmetic consumer is fabricated for preloads"};
                instance.matched->notes = {
                    "Only actual ff24.world_mesh reference geometry with original40B surface,128B UGB, complete float2 UV plane and independently frozen World source-local policy is qualified. Static-model Surface, Model2 and standalone sources do not gain this World VS capability",
                    "Reference position, decoded N/T and original primary float2 are consumed. Original page-table/draw-index publication, native camera/clip/TRIID, LMAP, current source buffers and packed GPU upload are not reconstructed. Source-local material eligibility and actual geometry preparation remain separate",
                    "Own C4.z low-byte luminance scalar remains in the original word; its post-local5820 consumer belongs to compound sensor selector188. The own C8/R8 intrinsic RGB is taken before selector188's channel/luminance conversion. This ordinary-colour response does not assign that selector, native exposure, debug, screen/weather or ordered scene state. Post-scene AO at the original horizon boundary is not assumed equal to local AO",
                    "Raster and ray share this recovered local response with explicit workbench lights/environment and measure adaptation. Native light width/cap, SH/probes, lightmaps, implicit sampler equivalence, original UINT visibility targets and complete native-frame output remain partial"};
                return true;
            }
            /** @brief 绑定 7DF5 自身单层原图和数值表；不把屏幕选择器当作原生常量。 */
            bool native_world7df5_reference(BindingFailure &failure) {
                NativeWorldLocalInputs inputs;
                diagnostics::Failure declaration;
                if (!native_world7df5_inputs(fields, inputs, declaration)) {
                    failure =
                        Missing{"material_input_unsupported", "native_world7df5_reference_inputs", declaration.message};
                    return false;
                }
                if (!bind_world_local_base(inputs, failure)) {
                    return false;
                }
                instance.state.blend = material::BlendMode::opaque;
                instance.state.two_sided = false;
                instance.matched->evidence = {
                    "Own PS7df547/VS9d28 and resource-free pre7d2058/VSe28f independently require30C/36T/660B,6/55/61 plus2/8/10 groups and actual801/e01 opaque one-sided states. Original alpha0 is not geometry transparency",
                    "Own C0=01e00c30/C36=0c000046 withy0 and all later words zero retain eight independently matched local roots, two static UV roots, nine primary groups and nine-node horizon. Original R0@516/R4@532 and eager R38@640 are required together with the actual source33 numerical LUT",
                    "Original VS9d28 file geometry capability is reused by exact complete vertex identity, while PS, packet, controls and all source qualifiers remain independent. Primary half2 UV and decoded reference N/T come from the retained static-model Surface with its real file placement"};
                instance.matched->notes = {
                    "Only actual retained static-model Surface geometry with the World caller's source-local/reference request and original buffer provenance is admitted; packed World page geometry, standalone and Model2 are not qualified. Original page/draw uploads, native transformed/interpolated normal normalization, irradiance/highlight varyings, visibility/TRIID targets and current frame values are not reconstructed",
                    "Own eager source56 sample166 feeds170 then5609/5888 native replacement selectors. Conditional source68 sample184 feeds sensor194, which changes later native colour/emission/environment/final output. This local response retains file material before those existing excluded screen/weather/external replacements; it does not assign170,194, source56/68 flags/pixels or cb3[254] threshold. Intrinsic emission is source-proved zero here, not a fabricated sensor state",
                    "Own source35 remains a native environment-radiance input outside the existing independent workbench environment. Native frame CVar, vertex irradiance/highlight and scene/probe population are not substituted. The actual single layer does not consume later-layer COLOR weights; their zero source controls are checked, not their runtime colours defaulted",
                    "Raster and ray share the bounded source-local primary response with workbench lights/environment and existing measure adaptation. Native per-light cap/width, ordered scene accumulation, SH/probes, full implicit material sampler/SRV state and complete native frame output remain partial. Actual later-layer sources require their own independent inputs and fold implementation"};
                return true;
            }
            /** @brief 核验本次原 LUT 的凸组合下界，限定已核文件局部 unit-coverage 光学输出。
             * @note 调用方各自证明覆盖与原字范围；不证明完整原生替换覆盖、RGB 或传感状态，缺像素不以历史记录授权。
             */
            bool world_optical_f0_bound(BindingFailure &failure,
                float source_f0_min,
                std::string_view operation = "native_world7f9d_visibility_inputs") {
                const auto unavailable = [&]() {
                    failure = Missing{"required_input_missing",
                        std::string(operation),
                        "Own ordinary discard requires unit vertex coverage and this request's actual source33 native single-mip UNORM LUT with a strictly positive optical bound; native final scene RGB is not supplied"};
                    return false;
                };
                if (!native_light || !native_light->energy_lut || *native_light->energy_lut >= images.size()) {
                    return unavailable();
                }
                const auto &image = images[*native_light->energy_lut].description;
                const auto &pixels = image.native_payload();
                if (image.logical_key != "7b69f2f477f6be11" || image.dxgi_format != 28 || image.srgb ||
                    image.width != 64 || image.height != 64 || image.depth != 1 || image.array_layers != 1 ||
                    image.mip_count != 1 || image.selected_mip != 0 || pixels.size() != 16384) {
                    return unavailable();
                }
                const double f0_min = source_f0_min;
                double bound = 1.0;
                for (std::size_t at = 0; at < pixels.size(); at += 4) {
                    bound = std::min(bound,
                        std::min((double(pixels[at]) * f0_min + pixels[at + 1]) / 255.0,
                            (double(pixels[at + 2]) * f0_min + pixels[at + 3]) / 255.0));
                }
                // 仅为有限原表达式的浮点误差上界，不改变 shader 数学或原生1/16384阈值。
                constexpr double error_bound = 128.0 / 8388608.0;
                if (!(bound - error_bound > 1.0 / 16384.0)) {
                    return unavailable();
                }
                return true;
            }
            /** @brief 保留既有光学 caller 的原九字节下界；不改变其已核资格或像素条件。 */
            bool world_optical_f0min9_bound(BindingFailure &failure) {
                constexpr float source_f0_min = std::bit_cast<float>(std::uint32_t{0x3b808080u}) * 9.0f;
                return world_optical_f0_bound(failure, source_f0_min);
            }
            /** @brief 以真实数值 LUT 和自身原字核对单位覆盖普通 loss 的严格正下界。
             * @note 该界只决定本次文件局部 ordinary discard；不是 GPU 吸收参数或原生当前帧值。
             */
            bool worldf0df_loss_bound(const NativeWorldOpticalInputs &inputs, BindingFailure &failure) {
                const auto unavailable = [&]() {
                    failure = Missing{"required_input_missing",
                        "native_worldf0df_local_loss_inputs",
                        "Own unit-coverage file-local loss requires this request's actual Source33 single-mip normalized payload and its independently proved optical lower bound; unknown final scene RGB is not supplied"};
                    return false;
                };
                if (!native_light || !native_light->energy_lut || *native_light->energy_lut >= images.size()) {
                    return unavailable();
                }
                const auto &image = images[*native_light->energy_lut].description;
                const auto &pixels = image.native_payload();
                if (image.logical_key != "7b69f2f477f6be11" || image.dxgi_format != 28 || image.srgb ||
                    image.width != 64 || image.height != 64 || image.depth != 1 || image.array_layers != 1 ||
                    image.mip_count != 1 || image.selected_mip != 0 || pixels.size() != 16384) {
                    return unavailable();
                }
                const float source_f0_min = float((inputs.base.coefficients[0] >> 8u) & 255u) *
                    std::bit_cast<float>(std::uint32_t{0x3b808080u});
                const double f0_min = source_f0_min;
                double minimum_energy = 1.0;
                for (std::size_t at = 0; at < pixels.size(); at += 4) {
                    if (unsigned(pixels[at]) + pixels[at + 1] > 255u ||
                        unsigned(pixels[at + 2]) + pixels[at + 3] > 255u) {
                        return unavailable();
                    }
                    minimum_energy = std::min(minimum_energy,
                        std::min((double(pixels[at]) * f0_min + pixels[at + 1]) / 255.0,
                            (double(pixels[at + 2]) * f0_min + pixels[at + 3]) / 255.0));
                }
                // 只有严格锁定的第二份原 C8 才使用此证明：UNORM R34、RGB tint≤222/255、factor1.25
                // 给出 sigma>0.346。取更弱的0.25界，不把它发布为材质或原生帧常量。
                const bool absorption_bound = (inputs.base.surface[0] & 64u) == 0u;
                const double transmittance_upper =
                    absorption_bound ? std::exp(-0.25 * double(std::bit_cast<float>(std::uint32_t{0x3b808081u}))) : 1.0;
                const double loss_lower = 1.0 - transmittance_upper * (1.0 - minimum_energy);
                constexpr double error_bound = 128.0 / 8388608.0;
                if (!(loss_lower - error_bound > 1.0 / 16384.0)) {
                    return unavailable();
                }
                return true;
            }
            /** @brief 绑定 B167 自身单层、吸收背光及 R8 局部发光；不供应原生帧。 */
            bool native_worldb167_reference(BindingFailure &failure) {
                NativeWorldOpticalInputs inputs;
                diagnostics::Failure declaration;
                if (!native_worldb167_inputs(fields, inputs, declaration)) {
                    failure =
                        Missing{"material_input_unsupported", "native_worldb167_reference_inputs", declaration.message};
                    return false;
                }
                if (!bind_world_local_base(inputs.base, failure) ||
                    !texture("absorption", inputs.absorption_image, TextureView::native, failure) ||
                    !texture("native_intrinsic_emission",
                        inputs.base.intrinsic_emission->image,
                        TextureView::native,
                        failure)) {
                    return false;
                }
                integers("native_absorption_words", inputs.absorption_words);
                instance.state.blend = material::BlendMode::opaque;
                instance.state.two_sided = false;
                instance.matched->evidence = {
                    "OwnB167/59DE and resource-free prePS7d2058 with ownVSe28f identity, ten passes,30C36T660B, exact61 colour/10pre arguments,6/55/61 and2/8/10 groups,801/0 ande01/ffffffee00000000 states are independently qualified. Original singleMRT alpha0 is ignored by actual opaque blend, not interpreted as transparent geometry",
                    "Own8local roots, staticUV2, RGBF0/Cd,29DV/16Fresnel/Source33BA energy/horizon9 and true negativeNL Beer/backDV reach the actual mainRGB sinks. Native-scene/environment replacements remain separate from this file-local response",
                    "OriginalR0@516/R4@532/R8@548/R29@604/R34@624/R38@640 and actual numericalSource33 are prepared/bound by native source slots. C8 supplies both independent absorption/thickness and actual intrinsic E coefficients",
                    "ActualC0.bit17 andC36.y.bit0 are clear, disabling both originalcb3[4].x E consumers by source selectors. No exposure1, current frame multiplier or material layer default is invented; actual C1/C2/C3 are disabled"};
                instance.matched->notes = {
                    "Only own file Surface geometry with matching complete WorldRef, BufferSource, primaryUV and referenceN/T is qualified. Active single-layer math does not consume COLOR; unused public default colours are not reconstructed native stream observations. Secondary columns use own actual bit18-clear literal branch",
                    "Own main backroughness is8407 using original1-G8177; coverage-roundtrip8181 belongs to native environment8186. Pure absorption-back kernel retains original operations and ordinaryFresnel, not thicknessFresnel or a destination-loss model",
                    "C64 positive file arm plus eagerR29 produces its native sensor-green scalar; it remains a real required bound input but is not forced into unrelated localRGB via fake finite arithmetic. Sensor68/currentcb19,Source47 screenAO,Source56/79,source30/32 andcb407 replacements are not defaulted",
                    "Source35/SH/probes, native light lists/width/shadows/noise and full native-frame radiance are outside independent workbench light/environment outputs. No normal source, compilation or GPU acceptance is inferred from qualification"};
                return true;
            }
            /** @brief 绑定 E7F5 自身 opaque 主灯/吸收背光、真实 R34 和已启用 R29 前读。 */
            bool native_worlde7f5_reference(BindingFailure &failure) {
                NativeWorldOpticalInputs inputs;
                diagnostics::Failure declaration;
                if (!native_worlde7f5_inputs(fields, inputs, declaration)) {
                    failure =
                        Missing{"material_input_unsupported", "native_worlde7f5_reference_inputs", declaration.message};
                    return false;
                }
                if (!bind_world_local_base(inputs.base, failure) ||
                    !texture("absorption", inputs.absorption_image, TextureView::native, failure)) {
                    return false;
                }
                integers("native_absorption_words", inputs.absorption_words);
                instance.state.blend = material::BlendMode::opaque;
                instance.state.two_sided = false;
                instance.matched->evidence = {
                    "Own full PSE7F5/VS76242 and pre7d2058/e28f,32C36T692B, exact488B colour and80B prepass arguments,6/55/61 and2/8/10 groups, and opaque801/e01 states are independently qualified; no same-record/VS shader alias is used",
                    "Own local8 lanes, staticUV, RGB F0/Cd, single29-node bit-sqrt DV, ordinary16-node Fresnel, numerical Source33BA energy and9-node horizon independently match the called pure kernels. Own oppositeN/reflected-half Beerback reaches mainRGB; thin thicknessFresnel or destination loss is not substituted",
                    "Own C36 layer/R50 gates are clear. Matched active L0 lanes consume only R0/R4 and C4/C12, so COLOR RGB and missing-colour defaults are not supplied or used. Actual E/scatterRGB/angular/additional producers are literal0; no unknown native gain is filled",
                    "Original R0/R4/R34/R38, enabled R29@636 and actual Source33 numerical LUT are mandatory. Original R34 key4d4d904c0e2c4a49 is normally resolved and prepared even when retained metadata is only8B; no format, pixels or ambiguity is inferred from that import alone"};
                instance.matched->notes = {
                    "Only exact own World file Surface geometry with complete sameWorldRef, original BufferSource and reference N/T/primaryUV is qualified. Original page/draw/current Source31/pose publication is not reconstructed. Unused public colour carrier is not a reconstructed native stream; no whiteRGB is generated to simulate a consumer",
                    "Own VS C78/C79 plus cb2[7] produce OBJECT_POSITION.w; PS46 and cb3[6] reach native environment initialization only. The existing explicit workbench environment is a separate service, not current W or frameCB defaults. Own y18 chooses positive fileC64.x+C64.y*R29.red only for post-local sensor-green, while its real eager source is retained without fake arithmetic",
                    "Native CodeBuffer79/Source56 and Source30/32 replacements, Source68 sensor, Source47 screenAO, Source37 phase/shadow filtering, Source35/SH/probes and full native-frame radiance remain outside this source-local light/environment response; their selectors and pixels are not assigned false or zero",
                    "Own main alpha is literal0 under opaque blend0 and main/prePS have no discard. Workbench opaque coverage1 and reference depth are renderer contracts, not observed native alpha1 or original UINTTRIID/oct-normal publication. Raster and ray use the same local opaque front/back core and actual reference geometry; native lampcap/width, ordered scene, implicit sampler/SRV and exact native interpolation remain partial"};
                return true;
            }
            /** @brief 绑定自身 8C3A 的原光学图与真实前读，在当前 Source33 像素上证明局部 RGB loss 保留。
             * @note 前缀传感器消费者和原生环境 varying 不在本参考输出执行；不伪造其采样或当前帧值。
             */
            bool native_world8c3a_reference(BindingFailure &failure) {
                NativeWorldOpticalInputs inputs;
                diagnostics::Failure declaration;
                if (!native_world8c3a_inputs(fields, inputs, declaration)) {
                    failure =
                        Missing{"material_input_unsupported", "native_world8c3a_reference_inputs", declaration.message};
                    return false;
                }
                const float source_f0_min = float((inputs.base.coefficients[0] >> 8u) & 255u) *
                    std::bit_cast<float>(std::uint32_t{0x3b808080u});
                if (!bind_world_local_base(inputs.base, failure) ||
                    !texture("absorption", inputs.absorption_image, TextureView::native, failure) ||
                    !texture("native_sensor_preload", inputs.sensor_preload, TextureView::native, failure) ||
                    !world_optical_f0_bound(failure, source_f0_min, "native_world8c3a_visibility_inputs")) {
                    return false;
                }
                integers("native_absorption_words", inputs.absorption_words);
                instance.state.blend = material::BlendMode::scene_composite;
                instance.state.depth = material::DepthMode::read_only;
                instance.state.two_sided = false;
                instance.matched->evidence = {
                    "Own complete PS8C3A/VS1A923,32C36T692B, full592B colour24 arguments,5/69/74 groups, no pre0 and c01/580b0 are independently qualified. Original MRT0/1 alpha are both literal0; destination is RGB loss under ONE/INV_SRC1_COLOR/ADD",
                    "Own eight local lanes, two static primaryUV roots, RGB F0/Cd, bit-sqrt singleDV, thickness bit Fresnel, source33 RG/BA energy and nine-node horizon independently match the called kernels. Actual C36 layer gates are clear and local E/scatter/angular/additional producers are literal0",
                    "Own negativeNL/reflected-half-vector singleDV Beerback is real. Direct/back roughness uses1-G; the separate coverage roundtrip only belongs to native environment. View loss first multiplies coverage8133 then coverage10641 before negation, so the programme keeps sequential RGB destination rather than scalar alpha",
                    "Original R0/R4/R34/R38 and enabled C36.y1A R27@628/R29@636 are really prepared and bound at native views. Prefix sensor consumers are outside the local output, but their eager source requirements are retained without fake HLSL consumers. Actual single-mip normalized Source33 pixels are rechecked for a positive local loss bound"};
                instance.matched->notes = {
                    "Only same-World fullRef file Surface geometry, actual buffer provenance and independent source-absent-colour capability are qualified. Own VS missing-stream branch supplies unit coverage only for original header58=ffffffff and empty colour stream. Present or unavailable colours are not replaced",
                    "Own VS C78/C79 with cb2[7] forms OBJECT_POSITION.w1573; PS65 plus cb3[6] reaches only native view/environment initialization, not intrinsic F0/Cd/front/back/optical-loss roots. Existing explicit workbench environment replaces that service, without assigning native W, CB values or current planes",
                    "Own y1A R27 raw-primaryUV preload reaches the native force-Cd/sensor branch. Positive file C64.x and C64.y times R29 red reach only post-local sensor-green output. They are not exposure controls, globally unused images or assumed false selectors; complete sampler/SRV/implicit sampling equivalence remains partial",
                    "Native ordinary discard compares finalRGB with RGB loss. Unit coverage, original normalized optical formats/nonnegative Sigma and this request's actual Source33 lower bound prove keep for this finite local output only. Native replacement coverage, final sensor RGB, Source55/56/79 and Source30/32 current outputs are not supplied",
                    "Raster and ray share actual asset reference positions/N/T/UV/placements and the recovered local optical response under explicit workbench lights/environment. Native page/pose/visibility uploads, Source35 radiance, Source37 shadow phase, light width/cap, SH/probes and full native-frame composition remain partial"};
                return true;
            }
            /** @brief 绑定 F0DF 自身正向薄层与 separately-squared RGB loss，真实准备原 C8/R8/光学图。
             * @note 原生负向 Beer、plain-back 与 scatter direct producer 均未进入此独立文件域。
             */
            bool native_worldf0df_reference(BindingFailure &failure) {
                NativeWorldOpticalInputs inputs;
                diagnostics::Failure declaration;
                if (!native_worldf0df_inputs(fields, inputs, declaration)) {
                    failure =
                        Missing{"material_input_unsupported", "native_worldf0df_reference_inputs", declaration.message};
                    return false;
                }
                const auto emission_image = inputs.base.intrinsic_emission
                    ? std::optional(inputs.base.intrinsic_emission->image)
                    : std::nullopt;
                if (!bind_world_local_base(inputs.base, failure) ||
                    !texture("absorption", inputs.absorption_image, TextureView::native, failure) ||
                    !texture("native_intrinsic_emission", emission_image, TextureView::native, failure) ||
                    !worldf0df_loss_bound(inputs, failure)) {
                    return false;
                }
                integers("native_absorption_words", inputs.absorption_words);
                instance.state.blend = material::BlendMode::scene_composite;
                instance.state.depth = material::DepthMode::read_only;
                instance.state.two_sided = false;
                instance.matched->evidence = {
                    "Own complete PSf0df/VS2eab,30C36T660B,5/69/74 groups, absent pre0 and c01/580b0 are independently qualified. Ordinary MRT0 alpha0 and MRT1 RGB loss are distinct from unit file vertex coverage",
                    "Own static primary UV and eight colour/normal roots, RGB F0/Cd, single bit-sqrt DV, thickness-controlled bit Fresnel, source33 RG/BA energy and main horizon are independently matched. All three actual C36.x layer gates are clear; no Source9 flags or unprepared secondary stream selects this domain",
                    "Own Sigma has only view-Beer consumers. Main and point direct NL use saturate-NL horizon; no negative-NL/plainback/Beerback kernel is added. Angular gain is own0 or61/255 and the source-local additional/wrap producer is literal0",
                    "Own real native R0/R4/R34/R38 are mandatory. The enabled351 R8 samples intrinsic RGB using the same original C8.y whose x/z lanes also own absorption/thickness. C0.bit17 and C36.y.bit0 are clear; no E-only frame gain is supplied",
                    "Source-absent colour is independently checked against this own VS and real Surface header/empty stream. Actual Source33 normalized pixels are rechecked for positive ordinary-loss bound; normalized optical formats and original C8 tint/factor give the second domain's Beer bound without changing shader values"};
                instance.matched->notes = {
                    "The explicit World source-local reference response precedes native Source30/32 and cb3[407].y replacements, weather/screen/sensor processing and final native scene composition. Their selectors are not assigned false. Own351 C36.y10/C64 scalar reaches only the sensor-green tail, not local ordinary E",
                    "Original eager Source55 uint depth, CodeBuffer79 flags and Source56 sample enter native screen/weather output after or outside this material/light cut. Source37 phase controls native light-shadow filtering; Source35/SH/probes, populated replacements, original cap/width and full native radiance remain outside the independently supplied workbench light/environment service",
                    "Native discard compares finalRGB and RGB loss. The checked file-local unit coverage and real LUT/optical lower bound prove keep for this reference output only; this is not equivalence under native replacement coverage, current sensor or unknown finalRGB",
                    "Asset reference positions/N/T/primary UV and actual World placements are used. Native UGB page tables, Source31/source32 current pose, complete original sampler/SRV/mips and interpolation remain partial; ray straight-delta/background transport is the explicit workbench policy"};
                return true;
            }
            /** @brief 经原材质槽映射核验本次 R12 的完整选定平面，不把旧 resident 摘要当成覆盖权限。
             * @param[in] slot 原材质声明槽；不得直接作为共享 Appearance 图像索引。
             */
            bool worldd5bfc4_coverage_one(std::uint32_t slot, BindingFailure &failure) {
                const auto unavailable = [&]() {
                    failure = Missing{"required_input_missing",
                        "native_worldd5bfc4_local_coverage_inputs",
                        "Own file-local R12 coverage needs this request's selected native4x4 BC4 mip, a complete tight8B plane and all16 decoded R bytes255; no native current sampler or external coverage replacement is supplied"};
                    return false;
                };
                const auto declared = std::ranges::find(source.texture_slots, slot, &asset::MaterialTextureSlot::index);
                if (declared == source.texture_slots.end() || !declared->image || *declared->image >= images.size()) {
                    return unavailable();
                }
                const auto &description = images[*declared->image].description;
                const auto &bytes = description.native_payload();
                if (description.dxgi_format != 80 || description.srgb || description.width != 4 ||
                    description.height != 4 || description.depth != 1 || description.array_layers != 1 ||
                    description.mip_count != 1 || description.selected_mip != 0 || bytes.size() != 8) {
                    return unavailable();
                }
                image::PixelBuffer decoded;
                diagnostics::Failure decode_failure;
                if (!image::decode_surface({4, 4, 80, bytes}, decoded, decode_failure)) {
                    failure = std::move(decode_failure);
                    return false;
                }
                if (decoded.width != 4 || decoded.height != 4 || decoded.dxgi_format != 61 ||
                    decoded.bytes.size() != 16 || !std::ranges::all_of(decoded.bytes, [](std::uint8_t value) {
                    return value == 255;
                })) {
                    return unavailable();
                }
                return true;
            }
            /** @brief 绑定 D5BFC4 自身局部薄层与 RGB loss，独立证明 R12 和数值 LUT 的实际像素。 */
            bool native_worldd5bfc4_reference(BindingFailure &failure) {
                NativeWorldOpticalInputs inputs;
                diagnostics::Failure declaration;
                if (!native_worldd5bfc4_inputs(fields, inputs, declaration)) {
                    failure = Missing{
                        "material_input_unsupported", "native_worldd5bfc4_reference_inputs", declaration.message};
                    return false;
                }
                if (!inputs.coverage_image) {
                    failure = Missing{"required_input_missing",
                        "native_worldd5bfc4_local_coverage_inputs",
                        "Own D5BFC4 coverage declaration was not prepared"};
                    return false;
                }
                if (!bind_world_local_base(inputs.base, failure) ||
                    !texture("absorption", inputs.absorption_image, TextureView::native, failure) ||
                    !texture("coverage", *inputs.coverage_image, TextureView::native, failure) ||
                    !worldd5bfc4_coverage_one(*inputs.coverage_image, failure)) {
                    return false;
                }
                if (!world_optical_f0min9_bound(failure)) {
                    if (auto *missing = std::get_if<Missing>(&failure)) {
                        missing->gate = "native_worldd5bfc4_local_loss_inputs";
                        missing->detail =
                            "This explicitly requested file-local optical output needs the actual Source33 native single-mip payload and positive loss bound at independently proved local coverage1. It does not prove original5727/6464 or full-native discard under external replacements";
                    }
                    return false;
                }
                integers("native_absorption_words", inputs.absorption_words);
                instance.state.blend = material::BlendMode::scene_composite;
                instance.state.depth = material::DepthMode::read_only;
                instance.state.two_sided = false;
                instance.matched->evidence = {
                    "Own complete PSd5bfc4/VS50d4,30C36T660B, groups5/69/74, absent pre0 and native0xc01/0x580b0 are independently qualified. Ordinary native MRT0 alpha0 and MRT1 RGB loss remain distinct from geometry coverage",
                    "Own original C0=01e00cb0/C36=0c000040,y0 and zero later-layer controls retain matched local8/staticUV2/front thickness-Fresnel/RGBA energy/bit-sqrt DV and negative-NL Beer/back response. R0/R4/R12/R34/R38 and numerical Source33 remain real required images",
                    "Own file-local coverage1368 is original R12.R times COLOR.x. Actual selected R12 BC4 payload is bound, fully decoded and checked constant1 on every preparation; the shader still samples it. Separate World missing-colour request selects the original file-absent stream branch only. Source33 actual pixels are rechecked for the local loss lower bound; no metadata or historical SHA grants coverage"};
                instance.matched->notes = {
                    "This file-local response is before original native t30,space1 row24+20 bit16 and cb3[407].y-sign replacements. Neither selector is assigned0. Local coverage1 is not a claim that complete native5727/6464, original ordinary discard or full-native MRT output is equivalent",
                    "Source55 depth199 reaches native RGB/postprocessing after the original ordinary loss10589/91/93 is computed; Source35/SH, screen56/68, Source30/32, irradiance, sensor and native environment tails are outside the existing independent workbench light/environment output. Its local ordinary-loss bound is not applied to unknown native replacement coverage",
                    "Own s10 is not static s2. Constant decoded R12 remains1 in the explicit workbench linear repeat/clamp-to-edge/mirror sampling domain, without restoring the current native sampler descriptor/border/bias. Exact native interpolation/page/pose/draw publication, per-light cap/width, full material sampler/SRV state, SH/probes and ordered native scene remain partial"};
                return true;
            }
            /** @brief 从本次实际上传的 R12 各原生 mip 证明文件局部普通 alpha 的严格正界。
             * @param[in] slot 原材质槽；先核本次槽到 Appearance 图像，再解码全部实际采样 mip。
             * @param[in] gate 调用方自身的可见性诊断标识，不参与像素或数值选择。
             * @note 不使用 RGBA 显示副本或历史最小值；不证明原生外部替换后的覆盖、传感器和最终 RGB。
             */
            bool world_bc4_coverage_bound(std::uint32_t slot, const char *gate, BindingFailure &failure) {
                const auto unavailable = [&]() {
                    failure = Missing{"required_input_missing",
                        gate,
                        "Own file-local ordinary discard needs this request's actual R12 BC4 native planes with a strict coverage-squared bound above1/16384; zero pixels are valid source values, not a missing stream, and native finalRGB is not supplied"};
                    return false;
                };
                const auto declared = std::ranges::find(source.texture_slots, slot, &asset::MaterialTextureSlot::index);
                if (declared == source.texture_slots.end() || !declared->image || *declared->image >= images.size()) {
                    return unavailable();
                }
                const auto &description = images[*declared->image].description;
                if (description.dxgi_format != 80 || description.internal_format != 42 || description.srgb ||
                    description.dimension != asset::ImageDimension::d2 || description.depth != 1 ||
                    description.array_layers != 1 || !assets::native_payload_complete(description)) {
                    return unavailable();
                }
                const auto first = *description.selected_mip;
                const auto base_width = std::max(description.width >> first, 1u);
                const auto base_height = std::max(description.height >> first, 1u);
                if (base_width > UINT32_MAX - 3u || base_height > UINT32_MAX - 3u) {
                    return unavailable();
                }
                // image_upload 将 BC4 首平面对齐到4；核所有实际物理 texel，而非只核逻辑裁剪后的显示平面。
                const auto physical_width = (base_width + 3u) & ~3u;
                const auto physical_height = (base_height + 3u) & ~3u;
                std::uint8_t minimum = 255u;
                const auto decode = [&](std::uint32_t level, std::span<const std::uint8_t> bytes) {
                    const auto shift = level - first;
                    const auto width = std::max(physical_width >> shift, 1u);
                    const auto height = std::max(physical_height >> shift, 1u);
                    std::size_t uploaded_bytes;
                    diagnostics::Failure layout_failure;
                    if (!image::encoded_size(width, height, 80, uploaded_bytes, layout_failure)) {
                        failure = std::move(layout_failure);
                        return false;
                    }
                    // 额外零块不能借原逻辑范围的正值授权；本域只接原载荷完整覆盖的物理 mip。
                    if (uploaded_bytes != bytes.size()) {
                        return unavailable();
                    }
                    image::PixelBuffer decoded;
                    diagnostics::Failure decode_failure;
                    if (!image::decode_surface({width, height, 80, bytes}, decoded, decode_failure)) {
                        failure = std::move(decode_failure);
                        return false;
                    }
                    if (decoded.width != width || decoded.height != height || decoded.dxgi_format != 61 ||
                        decoded.bytes.empty() || decoded.bytes.size() != std::uint64_t(width) * height) {
                        return unavailable();
                    }
                    minimum = std::min(minimum, *std::ranges::min_element(decoded.bytes));
                    return true;
                };
                if (description.native_mips().empty()) {
                    if (!decode(first, description.native_payload())) {
                        return false;
                    }
                } else {
                    for (const auto &mip : description.native_mips()) {
                        if (!decode(mip.level, mip.bytes)) {
                            return false;
                        }
                    }
                }
                // BC4 的 R8 生产解码有整数舍入；再减一个原始 UNORM 字节，保守覆盖上传后的 BC4 插值值。
                const float coverage_min = std::max(static_cast<float>(minimum) - 1.f, 0.f) / 255.f;
                // 同时覆盖原四节点 alpha 和直接 square 的保守舍入余量；只用于准备，不改变各 shader 或原阈值。
                if (coverage_min * coverage_min - 128.f * 0x1p-23f <= 1.f / 16384.f) {
                    return unavailable();
                }
                return true;
            }
            /** @brief 绑定 F4A8 自身单 MRT 文件局部响应；所有实际 R12 mip 必须给出独立正界。 */
            bool native_worldf4a8_reference(BindingFailure &failure) {
                NativeWorldCoverageInputs inputs;
                diagnostics::Failure declaration;
                if (!native_worldf4a8_inputs(fields, inputs, declaration)) {
                    failure =
                        Missing{"material_input_unsupported", "native_worldf4a8_reference_inputs", declaration.message};
                    return false;
                }
                if (!bind_world_local_base(inputs.base, failure) ||
                    !bind_world_intrinsic_emission(inputs.base, failure) ||
                    !texture("opacity", inputs.coverage_image, TextureView::native, failure) ||
                    !world_bc4_coverage_bound(
                        inputs.coverage_image, "native_worldf4a8_local_visibility_inputs", failure)) {
                    return false;
                }
                scalar("surface_emission_exposure", 1.f);
                instance.state.blend = material::BlendMode::premultiplied;
                instance.state.depth = material::DepthMode::read_only;
                instance.state.two_sided = false;
                instance.matched->evidence = {
                    "Own complete F4A8/1E96 colour24, absentpre0, six22..27 original pass identities/states and9C/11T/224B are independently qualified. Ordinary output is one MRT0 RGBA, c01/28050 ONE/INV_SRC_ALPHA/ADD; no native MRT1 or dual-source RGB loss is invented",
                    "Own R0@180/R8@188/R12@192/R38@216 and numerical Source33 remain required. Original R4 branch is closed and publishes original normalxy0, smoothness0.35 andAO1; no inactive normal image or COLOR channel is fabricated. Original eager R38 stays declared/needed/bound without adding a finite-use or claiming its sample survives compilation",
                    "Own colour/staticUV/intrinsicE, RGBF0/Cd/single29nodeDV/16nodeFresnel/Source33BA/angular/horizon are checked at their own producers. Direct RGB and emission each multiply file-local coverage once; opacity keeps square,1-minus,dot(original1/3),1-minus without reassociation",
                    "Actual R12 slot maps to the current Appearance ImageData. Production decode checks every uploaded BC4 physical mip and derives a conservative alpha lower bound above original1/16384; zero texels are valid but do not grant this bounded ordinary-keep domain"};
                instance.matched->notes = {
                    "Own C36.y.bit0 applies cb3[4].x only to intrinsic E. Required editable surface_emission_exposure is an explicit dimensionless workbench E multiplier, initially1, not an observation or default of the native current constant. It does not multiply Cd/F0, RGB lighting or coverage",
                    "Only complete same-source World file reference geometry/N/T/float2 UV is supplied. Own native Source23 draw-indexed quaternion/scale/translation publication is not recovered; identity World file placement is not a fabricated native row. The original VS and PS have no COLOR channel",
                    "The retained file-local coverage precedes external material/weather/screen replacements. Source55/56/79, native sensor and later screen/SH/environment/scene/fog outputs keep their real full-PS users but are outside independently requested workbench lights/environment and source-local output; no selector, depth or sensor constant is assigned0/1",
                    "The ordinary positive-alpha proof belongs to this explicit file-local output, not unknown native post-replacement2309, full7139 or complete native finalRGB/discard. Native lamp width/cap, sampler/SRV/bias, complete vertex transforms and full-frame execution remain partial; normal source, compilation and GPU acceptance are separate"};
                return true;
            }
            /** @brief 绑定 4FC1 自身 RGB 双源文件响应；单位覆盖与本次 LUT 正界分别核验。 */
            bool native_world4fc1_reference(BindingFailure &failure) {
                NativeWorldOpticalInputs inputs;
                diagnostics::Failure declaration;
                if (!native_world4fc1_inputs(fields, inputs, declaration)) {
                    failure =
                        Missing{"material_input_unsupported", "native_world4fc1_reference_inputs", declaration.message};
                    return false;
                }
                if (!bind_world_local_base(inputs.base, failure) ||
                    !texture("absorption", inputs.absorption_image, TextureView::native, failure)) {
                    return false;
                }
                constexpr float normalize_byte = std::bit_cast<float>(std::uint32_t{0x3b808080u});
                const float minimum_s = static_cast<float>((inputs.base.coefficients[0] >> 8u) & 255u) * normalize_byte;
                if (!world_optical_f0_bound(failure, std::min(minimum_s, 0.1f))) {
                    if (auto *missing = std::get_if<Missing>(&failure)) {
                        missing->gate = "native_world4fc1_local_loss_inputs";
                        missing->detail =
                            "The explicitly requested file-local unit-coverage response needs this actual Source33 payload's positive RGB loss bound; unknown native external replacements, full finalRGB/discard and sensor state are not supplied";
                    }
                    return false;
                }
                integers("native_absorption_words", inputs.absorption_words);
                instance.state.blend = material::BlendMode::scene_composite;
                instance.state.two_sided = false;
                instance.state.depth = material::DepthMode::read_only;
                instance.matched->evidence = {
                    "Own4FC1/24B5, sixpass22..27/no pre0,30C/36T/660B,colour6/69/75 andc01/580b0 are independently qualified. NativeMRT0alpha0/MRT1alpha0 do not define geometric transparency; ordinary MRT1 is RGB loss under ONE/INV_SRC1_COLOR/ADD",
                    "Own8local/2staticUV/9primary/horizon roots, thicknessFresnel and RGBAenergy are independently matched. TrueR0@516/R4@532/R34@624/R38@640/R29@604 plus actual numericalSource33 are prepared and bound; primaryframe dot2 operations remain explicit",
                    "Own viewBeer uses original Sigma/thickness and viewangle; destination loss preserves coverage square before RGB delta multiplication, then negation. Main light is independently proved front-only; no back DV or scalar-alpha averaging is added",
                    "OwnC4.S constant byte6 gives a source-independent F0 floor under the checked normalized image domain. Each preparation rechecks the actual Source33 native payload and its conservative strict1/16384 bound for the requested file-local ordinary keep domain"};
                instance.matched->notes = {
                    "Only same-source World file Surface/primaryUV/referenceN/T and actual placement are qualified. Originalheader58FFFFFFFF/emptycolour plus independently requested absent-colour capability select ownVS95=-1 reference branch; COLOR.x is byte3/canonical.a. Native currentcolourbase and source32row are not observed or synthesized",
                    "OwnC36.y18 preserves eagerR29 and positiveC64 filearm; this derived scalar has native sensor-only users, not ordinary RGB loss/coverage. OwnC0.bit7off means R12 is not demanded as a fictitious opacity input; intrinsicE/additional/secondary/Gremap are disabled only by actual file selectors",
                    "The explicit World file-local response precedes two real external material/weather/screen replacements. NativeSource56/79, space1Source32rowflags,cb407 and sensor68 may alter full-native material/loss; none is assigned0/1. Source55 has postRGB/discard users but no ordinary RGB-loss data edge",
                    "Source35/SH/probe native environment, shadow/noise/current lamps, exact native sampler/SRV/filter, currentdraw/pose and fullframe transport remain outside independent workbench lights/environment. Positive local loss is not fullnative6188/finalRGB/discard equivalence. No normal source, compilation or GPU acceptance is inferred from this declaration"};
                return true;
            }
            /** @brief 由 FA19 自身单位覆盖闭合普通 loss1；真实图像与完整 Surface 来源仍独立核验。 */
            bool native_worldfa19_reference(BindingFailure &failure) {
                NativeWorldLocalInputs inputs;
                diagnostics::Failure declaration;
                if (!native_worldfa19_inputs(fields, inputs, declaration)) {
                    failure =
                        Missing{"material_input_unsupported", "native_worldfa19_reference_inputs", declaration.message};
                    return false;
                }
                if (!bind_world_local_base(inputs, failure)) {
                    return false;
                }
                instance.state.blend = material::BlendMode::opaque;
                instance.state.depth = material::DepthMode::read_only;
                instance.state.two_sided = false;
                instance.matched->evidence = {
                    "Own complete PSFA19/VS2EAB, all sixpass22..27 PS/VS/argument words, absentpre0,30C/32T/644B and c01/580b0 are independently qualified. Ordinary native MRT0alpha0/MRT1alpha0 remain separate from MRT1RGB=min(coverage squared,32255), with ONE/INV_SRC1_COLOR/ADD",
                    "Own coverage87-to420-to752-to819-to843-to1268 is exactly1 only in the authenticated missing-colour World reference domain. Original C0bit7clear excludes R12 sample; no white image, coverage pixel or current native alpha is substituted. Unit squared gives actual lossRGB1/destination0 and independently proves strict ordinary max(finalRGB,loss)>1/16384",
                    "Own full8906-definition prefix and every referenced global/type/intrinsic/attribute match the separately proved numerical implementation after only explicit same-block parallel-PHI bijection. Local8/UV/primary/horizon and coverage-weighted ordinaryRGB therefore use their real pure kernels; this does not borrow another source profile or MRT output. Actual R0@516/R4@532/R38@624 and Source33 remain required"};
                instance.matched->notes = {
                    "Only complete same-source World/Surface BufferSource, original primaryUV/referenceN/T and independent absent-colour capability select ownVS primary word=-1/byte3 reference1. Real file placements are retained; Model2/standalone/native-fields, present colour streams and unknown draw/currentpage indices do not gain this domain",
                    "Native dual-target alpha0 is not geometry opacity. The file-local unit loss1 is represented by opaque single-HDR reference composition and unit material coverage; native MRT layouts/alpha buffers are not reproduced. Source33 loss positivity or R12 pixel bounds are not needed for this unit-domain proof",
                    "Own C0bit6clear excludes intrinsicE and all later layer controls are source-zero. File angular/additional0 close their original directional branches; finite negativeNL gives zero only through own horizon. Native SH/SG/environment, cap/order/width and sampler/SRV/filter/bias remain separate from explicit workbench lights/environment",
                    "Source32row+20.bit16/C36bit30 and cb407 replacements remain outside the explicitly requested source-local cut, without assigning selectors or fake rows. Source55/79/56/37 still have real eager frame/screen/light users; no native phase or clock is set. C36bit5clear excludes its CB284 flash arm. Native finalRGB sensor/fog/clamp and complete currentVS/output are documented partial boundaries"};
                return true;
            }
            /** @brief 绑定 6BD6 自身文件响应和真实覆盖像素；不补 native frame 或当前 draw。 */
            bool native_world6bd6_reference(BindingFailure &failure) {
                NativeWorldCoverageInputs inputs;
                diagnostics::Failure declaration;
                if (!native_world6bd6_inputs(fields, inputs, declaration)) {
                    failure =
                        Missing{"material_input_unsupported", "native_world6bd6_reference_inputs", declaration.message};
                    return false;
                }
                if (!bind_world_local_base(inputs.base, failure) ||
                    !texture("opacity", inputs.coverage_image, TextureView::native, failure) ||
                    !world_bc4_coverage_bound(
                        inputs.coverage_image, "native_world6bd6_local_visibility_inputs", failure)) {
                    return false;
                }
                instance.state.blend = material::BlendMode::premultiplied;
                instance.state.depth = material::DepthMode::read_only;
                instance.state.two_sided = false;
                instance.matched->evidence = {
                    "Own complete PS6BD6/VS2EAB, sixpass22..27 with all original argument words, absentpre0,30C/32T/644B and ordinaryc01/28050 are independently qualified. Native output is singleMRT0RGBA under ONE/INV_SRC_ALPHA/ADD; no dual-source RGB loss or thickness-Fresnel model is substituted",
                    "Own8local lanes,2staticUV,RGBF0/Cd/single29nodeDV/ordinary16nodeFresnel/Source33BA/angular and9nodehorizon independently match the consumed pure kernels. Original normal dot2 identity operations remain in the own wrapper. R0@516/R4@532/R12@564/R38@624 and actualSource33 are prepared from their true declared sources",
                    "Own ordinary alpha preserves coverage-square,1-minus,dot(original rounded one-third),1-minus. Native diffuse/specular accumulators and intrinsicE multiply actual coverage once; original C0bit6clear excludes E here. This request production-decodes all actual uploaded BC4 mip payloads and requires the conservative ordinary-alpha bound above1/16384"};
                instance.matched->notes = {
                    "Only actual full-World/Surface BufferSource, original primaryUV and file referenceN/T are accepted. OwnVS2EAB missing primarycolour=-1 selects byte3 coverage1 under the independent explicit missing-stream World capability; present streams are not generalized. Native current table/Source31/draw selector and the complete vertex/frame environment scalar remain unobserved",
                    "Own file angular/additional4310/4311 are0 before external replacements. All5704 users and7091 branches are independently enumerated; finite negative NL makes the actual primary horizon0, not a guessed absence of Sigma/Beer. Native SH/SG/environment and representative light cap/order/width are outside the separately supplied workbench lights/environment",
                    "The requested source-local material precedes actual Source32row+20.bit16/C36.bit30 and cb407 weather/external replacements; none of their current selectors or rows is assigned0. Original eager Source55/79/56/37 screen/light-tail reads remain documented, not declared unread or physically absent. Source30high16 is gated by actual C0bit25clear in this file domain",
                    "Own Source33 sampler is native s2 at explicit LOD0. Its actual source image/view is required, but the fixed workbench sampler does not recover native SRV/filter/bias/anisotropy. Positive file-local alpha proves only this finite local keep domain, not complete native sensor/finalRGB/replacement coverage. Original staticUV zero velocities do not supply a native clock or a new gain"};
                return true;
            }
            /** @brief 绑定 CF85 自身单 MRT 文件响应；真实 R12 全上传 mip 正界另核。 */
            bool native_worldcf85_reference(BindingFailure &failure) {
                NativeWorldCoverageInputs inputs;
                diagnostics::Failure declaration;
                if (!native_worldcf85_inputs(fields, inputs, declaration)) {
                    failure =
                        Missing{"material_input_unsupported", "native_worldcf85_reference_inputs", declaration.message};
                    return false;
                }
                if (!bind_world_local_base(inputs.base, failure) ||
                    !texture("opacity", inputs.coverage_image, TextureView::native, failure) ||
                    !world_bc4_coverage_bound(
                        inputs.coverage_image, "native_worldcf85_local_visibility_inputs", failure)) {
                    return false;
                }
                // 原 MRT0.A 为0；MRT1.RGB 的直接覆盖平方作为独立目的系数，不能当几何 alpha0。
                instance.state.blend = material::BlendMode::premultiplied;
                instance.state.depth = material::DepthMode::read_only;
                instance.state.two_sided = false;
                instance.matched->evidence = {
                    "Own complete PScf85/VS34db, sixpass22..27, absentpre0,32C/32T/676B,colour6/69/75 andc01/28050 are independently qualified. Ordinary native output is singleMRT0RGBA and ONE/INV_SRC_ALPHA/ADD; no dual-source MRT1 or Beer/thickness loss is substituted",
                    "Own8local/2staticUV/9primarykernel and9nodehorizon expressions are independently matched. True R0@548/R4@564/R12@596/R38@656/R29@636 plus numericalSource33 are required. Original primary-normal selectorbit18clear yields its explicit literal1/0 dot2 matrix; the wrapper retains these two dot operations instead of silently dropping them",
                    "Own ordinary alpha keeps square→1-minus→dot(original1/3)→1-minus. Native mainRGB multiplies own file-local coverage once; existing premultiplied pure model is shared only after independent producer/consumer qualification. No whole-light C4 gain or inactive emission input is added",
                    "Each preparation maps originalR12 slot to its actual Appearance ImageData and production-decodes all uploaded physical BC4mips. A conservative alpha lower bound must exceed original1/16384; no historicalmip0 minimum, missing-stream label, shader epsilon or changed cutoff is used"};
                instance.matched->notes = {
                    "Only full same-source World/Surface buffer provenance and actual primaryUV/referenceN/T are qualified. Originalheader58FFFFFFFF and empty colours plus separate explicitWorld absent-colour capability select the ownVS95=-1 reference branch. Native currentcolour-base83 is not observed; ownVS2026 COLOR.x byte3 is canonical.a, and originalC36.bit28clear is independently checked",
                    "R29 eager pre-read and original positiveC64 filearm are retained; their4382 scalar only has native sensor-output users and no ordinaryalpha/RGB/discard data path. C78/C79 are original declarations, not values fornativecb3[7]. OwnVS OBJECT_POSITION.w→PS65 has real nativeenvironment/combinedRGB/discard users but no retained primary or ordinaryalpha edge; P is not assigned0/1",
                    "The explicit World file-local response precedes external material/weather/screen replacements. Source56/79 may alter full-native F0/N/G/AO; Source55 reaches postRGB/discard. Source35/SH/probe/scene environment is outside independentworkbench lights/environment. These selectors, screen values andnativecb18 are neither defaulted nor declared physically missing",
                    "Positivefilealpha only establishes this requested source-local ordinary keep domain, not unknown native5705/11698 or complete original finalRGB/discard. Full nativeVS/currentdraw, secondarystreams, sampler/SRV/bias, lightcap/width and completeframe remain partial; normal preparation, compilation and GPU acceptance are separately reported"};
                return true;
            }
            /** @brief 绑定 803A 自身普通 scalar 双源响应；覆盖与本次原生 BC4 像素每次核验。 */
            bool native_world803a_reference(BindingFailure &failure) {
                NativeWorldCoverageInputs inputs;
                diagnostics::Failure declaration;
                if (!native_world803a_inputs(fields, inputs, declaration)) {
                    failure =
                        Missing{"material_input_unsupported", "native_world803a_reference_inputs", declaration.message};
                    return false;
                }
                if (!bind_world_local_base(inputs.base, failure) ||
                    !texture("opacity", inputs.coverage_image, TextureView::native, failure) ||
                    !world_bc4_coverage_bound(
                        inputs.coverage_image, "native_world803a_local_visibility_inputs", failure)) {
                    return false;
                }
                // 原 MRT0.A 为0；MRT1.RGB 的直接覆盖平方作为独立目的系数，不能当几何 alpha0。
                instance.state.blend = material::BlendMode::premultiplied;
                instance.state.depth = material::DepthMode::read_only;
                instance.state.two_sided = false;
                instance.matched->evidence = {
                    "Own complete PS803a/VS2eab, absent pre0,30C/32T/644B,5/69/74 arguments and nativec01/580b0 are independently qualified. Native ordinary MRT0.A0/MRT1.A0 are separate from MRT1.RGB coverage-square loss; ONE/INV_SRC1_COLOR is represented by the same scalar destination1-square in the workbench premultiplied output",
                    "Own local8/staticUV2, RGBF0/Cd, single29-node bit-sqrt DV, ordinary16-node Fresnel, Source33BA diffuse energy, angular and9-node horizon are independently matched at actual boundaries. Own R0@516/R4@532/R12@564/R38@624 and numerical Source33 remain real required images; no R29 or inactive emission texture is invented",
                    "Actual source slot is resolved to this Appearance ImageData. Production decode_surface checks every uploaded BC4 native mip and its physical layout for a strict local coverage-squared bound. The shader still samples R12.R times original byte3 coverage, squares it directly for destination loss and multiplies direct RGB by coverage once; it does not call the other programme's four-node alpha"};
                instance.matched->notes = {
                    "Only explicit World file-local/reference-geometry output and actual Surface primaryUV/N/T are qualified. Own VS missing-colour branch or original unit byte3 is supplied by its separate requested file-colour contract, not native current draw/row observation",
                    "This response substitutes no native selector. File-local coverage precedes native material/weather/screen replacements; the local positive square bound is not applied to unknown full-native5709, finalRGB, sensor242 or original full-frame discard. Source55 depth202 reaches native post-RGB/discard but not the ordinary alpha-square expression",
                    "Source35/SH/probe/irradiance, screen56/68, buffers30/32 and later scene/fog/sensor outputs stay outside independent workbench lights/environment. Original C64/cb3[18] sensor scalar, current native constants and sampler s10/border/bias are not assigned defaults; the actual decoded bound covers the explicit workbench linear repeat/clamp-to-edge/mirror domain",
                    "Full native vertex/page/interpolation publication, light cap/width, material sampler/SRV state and complete native frame output remain partial. Candidate/source preparation, shader compilation and GPU execution are separately reported"};
                return true;
            }
            /** @brief 绑定 583B 自身普通单层响应；真实遮罩仍由 raster/ray 共同采样。 */
            bool native_world583b_reference(BindingFailure &failure) {
                NativeWorldCoverageInputs inputs;
                diagnostics::Failure declaration;
                if (!native_world583b_inputs(fields, inputs, declaration)) {
                    failure =
                        Missing{"material_input_unsupported", "native_world583b_reference_inputs", declaration.message};
                    return false;
                }
                if (!bind_world_local_base(inputs.base, failure) ||
                    !texture("opacity", inputs.coverage_image, TextureView::native, failure) ||
                    !world_bc4_coverage_bound(
                        inputs.coverage_image, "native_world583b_local_visibility_inputs", failure)) {
                    return false;
                }
                instance.state.blend = material::BlendMode::premultiplied;
                instance.state.depth = material::DepthMode::read_only;
                instance.state.two_sided = false;
                instance.matched->evidence = {
                    "Own complete PS583b/VS2eab, no pre0,30C/32T/644B,5/69/74 arguments and originalc01/28050 state are independently qualified. Only MRT0RGBA is written; ONE/INV_SRC_ALPHA uses the original four-node coverage-square alpha, not Beer or thickness-Fresnel loss",
                    "Eight local roots, own staticUV, RGBF0/Cd, single29-node bit-sqrt DV, ordinary16-node Fresnel, Source33BA diffuse energy, angular and horizon match at their actual boundaries. Own R0@516/R4@532/R12@564/R38@624 and source33 remain required; real R29@604 is retained as its sensor-tail preload",
                    "Actual source slot maps to this Appearance ImageData. Every actually uploaded BC4 mip is fully decoded by production decode_surface and rechecked for a strict local alpha bound. The shader still samples R12.R times original COLOR.x, applies square/1-minus/dot/1-minus and multiplies direct RGB by coverage once; no historical mip0 minimum or epsilon changes execution"};
                instance.matched->notes = {
                    "Only original file Surface N/T/primaryUV with complete World source/reference policy and actual buffer provenance is qualified. Separate requested absent-colour branch or original unit byte3 supplies coverage; this is not current native row/selector observation or complete VS interpolation",
                    "This explicit file-local response is before native scene/screen/weather material replacements. Source55 depth202 has post-RGB/discard users but no ordinary alpha9344 data edge. Its positive local alpha proof is not applied to unknown native replacement coverage, sensor242 or full-native finalRGB/discard",
                    "C64.x/y use the original positive file arm and real R29 preload; its scalar4377 only feeds native sensor outputs, not the retained ordinary alpha/RGB. No cb3[18], sensor or screen defaults are assigned. Source35/SH/probe/native environment tails remain outside independent workbench lights/environment",
                    "Original s10 state/border/bias is not reconstructed. Fully decoded min bounds the explicit workbench repeat/clamp-to-edge/mirror linear sampling domain and all uploaded mips. Native light cap/width, ordered scene/visibility targets, material sampler/SRV state, current frame and complete native output remain partial"};
                return true;
            }
            /** @brief 在本次实际 R38 图像上核有限 UNORM 域；不从原8B导入猜格式或补白像素。
             * @param[in] slot 原材质槽；实际 Appearance 图像须经来源解析和 lease 核验。
             * @note 标准 UNORM 与 sRGB 格式的 Alpha 都是有限归一化值；原始采样仍由 HLSL 执行。
             */
            bool worlde137_mask_domain(std::uint32_t slot, BindingFailure &failure) {
                const auto selected = std::ranges::find(source.texture_slots, slot, &asset::MaterialTextureSlot::index);
                if (selected == source.texture_slots.end() || !selected->image || *selected->image >= images.size()) {
                    failure = Missing{"required_input_missing",
                        "native_worlde137_mask_inputs",
                        "Original R38 slot has no actual source-prepared ImageData"};
                    return false;
                }
                const auto &data = images[*selected->image].description;
                if (data.dimension != asset::ImageDimension::d2 || data.depth != 1 || data.array_layers != 1 ||
                    !assets::native_payload_complete(data)) {
                    failure = Missing{"required_input_missing",
                        "native_worlde137_mask_inputs",
                        "Actual R38 requires its complete native selected mip or mip suffix and original two-dimensional topology; metadata and resident padding do not supply sampling pixels"};
                    return false;
                }
                switch (data.dxgi_format) {
                case 11:
                case 24:
                case 28:
                case 29:
                case 35:
                case 49:
                case 56:
                case 61:
                case 65:
                case 71:
                case 72:
                case 74:
                case 75:
                case 77:
                case 78:
                case 80:
                case 83:
                case 85:
                case 86:
                case 87:
                case 88:
                case 91:
                case 93:
                case 98:
                case 99:
                case 115: {
                    return true;
                }
                default: {
                    failure = Missing{"material_input_unsupported",
                        "native_worlde137_mask_domain_inputs",
                        "The actual resolved R38 format is outside the independently proved finite UNORM domain; no import format or alpha value is defaulted"};
                    return false;
                }
                }
            }
            /** @brief 准备 E137 自身双面 RGB 双源响应；原生帧替换与传感尾部保持独立边界。 */
            bool native_worlde137_reference(BindingFailure &failure) {
                NativeWorldOpticalInputs inputs;
                diagnostics::Failure declaration;
                if (!native_worlde137_inputs(fields, inputs, declaration)) {
                    failure =
                        Missing{"material_input_unsupported", "native_worlde137_reference_inputs", declaration.message};
                    return false;
                }
                if (!bind_world_local_base(inputs.base, failure) ||
                    !texture("absorption", inputs.absorption_image, TextureView::native, failure)) {
                    return false;
                }
                if (!inputs.base.images[2] || !worlde137_mask_domain(*inputs.base.images[2], failure)) {
                    return false;
                }
                constexpr float inverse_byte = std::bit_cast<float>(std::uint32_t{0x3b808080u});
                const float source_s_min =
                    static_cast<float>((inputs.base.coefficients[0] >> 8u) & 255u) * inverse_byte;
                if (!world_optical_f0_bound(
                        failure, std::min(source_s_min, 0.1f), "native_worlde137_local_loss_inputs")) {
                    return false;
                }
                integers("native_absorption_words", inputs.absorption_words);
                instance.state.blend = material::BlendMode::scene_composite;
                instance.state.depth = material::DepthMode::read_only;
                instance.state.two_sided = true;
                instance.matched->evidence = {
                    "Own complete PSE137/VS50D4,30C36T660B,no pre0,5/69/74 groups, full592B arguments and c00/580b0 are independently qualified. Original MRT0/MRT1 alpha0 are not geometry transparency; ONE/INV_SRC1_COLOR retains RGB destination loss",
                    "Own eight local roots,39-node static UV,RGB F0/Cd, thickness Fresnel,RGBA energy,bit-sqrt front/back DV,Beer and9-node horizon independently match at their own boundaries. Main back roughness uses1-G; coverage roundtrip belongs only to native environment back",
                    "PS65 is real SV_IsFrontFace. Own sign selects+1/-1 only on the normal column; tangent and bitangent remain unchanged. Generic two-sided state only permits both faces, while the own shader places the sign explicitly in local normal.z",
                    "Original R0@516/R4@532/R34@624/R38@640 and real Source33 are mandatory. R38 retains original8B highbit import; normal resolver and lease prepare actual ImageData, then complete native mip data and its actual finite UNORM format are checked. No white pixel or inferred import format is supplied",
                    "Original constant S byte17 and this request actual Source33 native payload provide the bounded unit file-coverage ordinary loss proof. Original two coverage products, RGB loss and complementary destination remain unchanged; complete native replacement6479/finalRGB/discard equivalence is not asserted"};
                instance.matched->notes = {
                    "Only explicit World source-local/reference Surface with complete matching WorldRef, original BufferSource/N/T/primaryUV and own unit byte3 or independently requested missing-colour reference is admitted. Native GPU page/draw/pose/selector, exact native bit-rsqrt/interpolation and current view matrix are not reconstructed",
                    "C36.y bit17 has no consumer in this own direct-field chain; only low masks1/2/4/8/16 are read and all are clear. R29 is not enabled or prepared. Actual eager cb3[18].x4939 only reaches sensor green, not ordinary RGB loss/discard; it is not assigned a reference value",
                    "Own Source55 depth205 has real post-RGB/discard users but no ordinary RGB-loss edge. Source56/CodeBuffer79, t32space1 and cb407 may replace full native material/coverage/loss. This explicit file-local output precedes those declared external replacements without assigning their selectors",
                    "Source37 PCF/noise, Source68 sensor, Source35 native environment/SH/probes, native per-light cap/width/order, implicit material sampler/SRV/bias and complete frame output remain partial. Existing workbench lights/environment and raster/ray straight-delta measure policy are independent"};
                return true;
            }
            /** @brief 核验 631C / 976C 各自零常量 S 来源的本次 R0 全部物理采样 mip alpha。
             * @param[in] slot 原材质槽；须先映射到本次 Appearance 图像，不能直接当作图像索引。
             * @note 原 BC1 透明 texel 是合法像素；不满足本域时保留局部 loss / 最终 RGB 可见性限制。
             */
            bool world_bc1_colour_alpha_one(std::uint32_t slot,
                BindingFailure &failure,
                std::string_view input_operation,
                std::string_view visibility_operation) {
                const auto unavailable = [&]() {
                    failure = Missing{"required_input_missing",
                        std::string(input_operation),
                        "Own zero-offset S requires the actual original R0 BC1_SRGB source and every uploaded native physical mip; historical alpha or unrequested metadata cannot supply the local RGB loss bound"};
                    return false;
                };
                const auto declared = std::ranges::find(source.texture_slots, slot, &asset::MaterialTextureSlot::index);
                if (declared == source.texture_slots.end() || !declared->image || *declared->image >= images.size()) {
                    return unavailable();
                }
                const auto &description = images[*declared->image].description;
                if (description.dxgi_format != 72 || description.internal_format != 37 || !description.srgb ||
                    description.dimension != asset::ImageDimension::d2 || description.depth != 1 ||
                    description.array_layers != 1 || !assets::native_payload_complete(description)) {
                    return unavailable();
                }
                const auto first = *description.selected_mip;
                const auto width = std::max(description.width >> first, 1u);
                const auto height = std::max(description.height >> first, 1u);
                if (width > UINT32_MAX - 3u || height > UINT32_MAX - 3u) {
                    return unavailable();
                }
                const auto physical_width = (width + 3u) & ~3u;
                const auto physical_height = (height + 3u) & ~3u;
                const auto decode = [&](std::uint32_t level, std::span<const std::uint8_t> bytes) {
                    const auto shift = level - first;
                    const auto w = std::max(physical_width >> shift, 1u);
                    const auto h = std::max(physical_height >> shift, 1u);
                    std::size_t physical_bytes;
                    diagnostics::Failure layout_failure;
                    if (!image::encoded_size(w, h, 72, physical_bytes, layout_failure)) {
                        failure = std::move(layout_failure);
                        return false;
                    }
                    if (physical_bytes != bytes.size()) {
                        return unavailable();
                    }
                    image::PixelBuffer decoded;
                    diagnostics::Failure decode_failure;
                    if (!image::decode_surface({w, h, 72, bytes}, decoded, decode_failure)) {
                        failure = std::move(decode_failure);
                        return false;
                    }
                    if (decoded.width != w || decoded.height != h || decoded.dxgi_format != 29 ||
                        decoded.bytes.size() != std::uint64_t(w) * h * 4u) {
                        return unavailable();
                    }
                    for (std::size_t at = 3; at < decoded.bytes.size(); at += 4) {
                        if (decoded.bytes[at] != 255u) {
                            failure = Missing{"native_runtime_input_unavailable",
                                std::string(visibility_operation),
                                "The actual original R0 contains non-opaque alpha; valid transparent texels do not give this source a uniform RGB loss bound, and full finalRGB-dependent native visibility is not supplied by the bounded reference output"};
                            return false;
                        }
                    }
                    return true;
                };
                if (description.native_mips().empty()) {
                    return decode(first, description.native_payload());
                }
                for (const auto &mip : description.native_mips()) {
                    if (!decode(mip.level, mip.bytes)) {
                        return false;
                    }
                }
                return true;
            }
            /** @brief 绑定 976C 自身原字及当前真像素，保留独立 diffuse/specular 和 RGB 两段覆盖。
             * @note 缺色参考 / 原 byte3 单位域在每 mesh 另核；原生 area-cap、frame 与完整最终输出不由此请求提供。
             */
            bool native_world976c_reference(BindingFailure &failure) {
                NativeWorldOpticalInputs inputs;
                diagnostics::Failure declaration;
                if (!native_world976c_inputs(fields, inputs, declaration)) {
                    failure =
                        Missing{"material_input_unsupported", "native_world976c_reference_inputs", declaration.message};
                    return false;
                }
                if (!bind_world_local_base(inputs.base, failure) ||
                    !texture("absorption", inputs.absorption_image, TextureView::native, failure)) {
                    return false;
                }
                if (!inputs.base.images[0] ||
                    !world_bc1_colour_alpha_one(*inputs.base.images[0],
                        failure,
                        "native_world976c_colour_alpha_inputs",
                        "native_world976c_local_visibility_inputs")) {
                    return false;
                }
                constexpr float normalize_byte = std::bit_cast<float>(std::uint32_t{0x3b808080u});
                const float source_s_min = static_cast<float>((inputs.base.coefficients[0] & 255u) +
                                               ((inputs.base.coefficients[0] >> 8u) & 255u)) *
                    normalize_byte;
                if (!world_optical_f0_bound(
                        failure, std::min(source_s_min, 0.1f), "native_world976c_local_loss_inputs")) {
                    return false;
                }
                integers("native_absorption_words", inputs.absorption_words);
                integers("native_world_controls", inputs.base.controls);
                instance.state.blend = material::BlendMode::scene_composite;
                instance.state.depth = material::DepthMode::read_only;
                instance.state.two_sided = false;
                instance.matched->evidence = {
                    "Own complete PS976c/VS59de,30C/36T/660B, absent pre0, six original pass identities/state and all colour24 arguments are qualified independently. Original ONE/INV_SRC1_COLOR carries RGB loss; both raw MRT alpha values are0 and are not geometry opacity",
                    "Own static UV, colour/reflectance, normal/S/AO, R34 absorption, thickness, F0/Cd, RGBA optical energy, thickness Fresnel, directional DV/horizon/angular components and complete Beer back are independently compared. Native FMin(1,qNaN) retains the numeric1 DXIL meaning; it is not a native frame default",
                    "Original directional diffuse weights retain horizon*lightRGB then energy; specular retains(specular*horizon+back)*lightRGB. Coverage applies separately to the two accumulations and Cd is consumed only in final diffuse. The dedicated model shares primary numerical cores without moving Cd into that light sum",
                    "Actual original R0@516 BC1_SRGB, R4@532 BC7_UNORM, private R34@624 BC1_SRGB and R38@640 RGBA8_SRGB plus Source33 are mandatory. Every uploaded R0 physical mip is decoded to require alpha255; its original range byte10 gives the own constant-plus-range S lower bound, verified against this request's real Source33 pixels",
                    "Own RGB destination uses Beer*energy minus1, delta*coverage, coverage*partial, then negative loss and complementary workbench background. No dot-mean, literal-one loss or squared-coverage reassociation is used; actual unit reference vertex coverage and the positive LUT loss bound are separately checked"};
                instance.matched->notes = {
                    "Only the explicit complete World file-reference caller and original Surface P/N/T/primaryUV with matching source/buffer provenance are admitted. Original byte3 maps to canonical alpha; an absent stream needs the independently frozen source-absent-colour reference. This selects the own reference branch, not an observation of native GPU colour-base0 or current VS/page/draw equivalence",
                    "C0.bit12/13/17/18/25/26/27 and later C1..3 controls are closed by original words. C36.x.bit6 remains active and its Cd/scatter bit-reciprocal consumer is preserved; its source scatter is independently zero under C0.bit13off. File-static UV uses the proved inactive pan/spin cut, never a supplied native clock",
                    "Native Source55/37/68, cb19/254 sensor, topdown57/58/59, Source56/79 replacement and full finalRGB/discard/native frame remain separate consumers. The positive file-local ordinary loss bound does not reconstruct those selectors, finalRGB or all possible replacement coverage",
                    "The distinct native cluster area/cap response has a real lightrow+44/bit-power/reciprocal chain and is not aliased to directional DV. Workbench lights/environment and raster/ray measure/straight-delta transport are independent; SH/probe population, exact native sampler/LOD/derivative scale, ordered native whole-frame accumulation and post/MRT services remain partial"};
                return true;
            }
            /** @brief 绑定 631C 自身 RGB 双源文件响应；单位覆盖与实际像素正界独立核验。 */
            bool native_world631c_reference(BindingFailure &failure) {
                NativeWorldOpticalInputs inputs;
                diagnostics::Failure declaration;
                if (!native_world631c_inputs(fields, inputs, declaration)) {
                    failure =
                        Missing{"material_input_unsupported", "native_world631c_reference_inputs", declaration.message};
                    return false;
                }
                if (!bind_world_local_base(inputs.base, failure) ||
                    !texture("absorption", inputs.absorption_image, TextureView::native, failure)) {
                    return false;
                }
                const auto lower_byte = (inputs.base.coefficients[0] >> 8u) & 255u;
                const auto range_byte = inputs.base.coefficients[0] & 255u;
                if (!lower_byte &&
                    (!inputs.base.images[0] ||
                        !world_bc1_colour_alpha_one(*inputs.base.images[0],
                            failure,
                            "native_world631c_colour_alpha_inputs",
                            "native_world631c_local_visibility_inputs"))) {
                    return false;
                }
                constexpr float normalize_byte = std::bit_cast<float>(std::uint32_t{0x3b808080u});
                const float lower_s = static_cast<float>(lower_byte ? lower_byte : range_byte) * normalize_byte;
                if (!world_optical_f0_bound(failure, std::min(lower_s, 0.1f))) {
                    if (auto *missing = std::get_if<Missing>(&failure)) {
                        missing->gate = "native_world631c_local_loss_inputs";
                        missing->detail =
                            "This selected file-local unit-coverage RGB response requires its actual Source33 positive loss bound. Native external replacement coverage, full finalRGB and complete original ordinary discard are not defaulted or declared equivalent";
                    }
                    return false;
                }
                integers("native_absorption_words", inputs.absorption_words);
                instance.state.blend = material::BlendMode::scene_composite;
                instance.state.depth = material::DepthMode::read_only;
                instance.state.two_sided = false;
                instance.matched->evidence = {
                    "Own complete PS631c/VS1a923,32C/36T/692B, absent pre0,5/69/74 arguments and c01/580b0 are independently qualified. Ordinary MRT0alpha0/MRT1alpha0 are not geometry opacity; original ONE/INV_SRC1_COLOR uses per-channel RGB loss",
                    "Own eight local roots/staticUV2/front thickness-Fresnel/RGBA energy/bit-sqrt DV/horizon and negative-NL Beer/back kernels match at actual boundaries. Mainback uses original1-G; environmentback coverage roundtrip is a distinct native-tail consumer. RealR0@548/R4@564/R29@636/R34@656/R38@672 and numerical Source33 are required",
                    "RGB loss keeps the original delta=(Beer*energy-1), firstcoverage product, secondcoverage product then negation into MRT1. Workbench scene composition uses its RGB complement; no literal-one loss, opaque or scalar transport substitution. The scalar opacity metadata of the existing renderer model is not native MRT0alpha",
                    "Own constant-S source has its actual positive floor. Own zero-offset-S source must additionally production-decode every actual uploaded R0 physical mip and requirealpha255, using exact material-slot mapping. Both recheck this request's actual Source33 native pixels and independent unit file coverage for the local ordinary keep bound"};
                instance.matched->notes = {
                    "Only actual file Surface with full World source/reference policy, original buffer and N/T/primaryUV plus separate absent-colour request or unit original byte3 is qualified. Complete native VS/page/draw/pose/interpolation and current colour selectors are not reconstructed",
                    "C78/C79 are checked as original declarations, never interpreted as nativecb3[7] values. Own VSOBJECT_POSITION.w→PS65 has a complete real environment/combinedRGB/discard user chain but not the retained primary kernels or ordinary RGB loss. Native Source35 environment/SH/probes remain outside independent workbench lights/environment; P is not assigned0/1",
                    "Own Source55 depth200 has postRGB/discard users, not ordinary RGB loss. Source56/79, t32row24+20 andcb407 may replace full native F0/N/G/AO/coverage/loss; this source-local response is before those declared external replacements, without assigning their selectors. Positive local loss does not prove complete native replacement coverage or fullframe discard equivalence",
                    "PositiveC64 filearm and actualR29 preload are retained; its scalar4965 only reaches native sensor outputs, not ordinary RGB loss or ordinary discard. Native Source37 stochastic PCF, per-light shadow/cap/width/order, sampler/SRV/bias and frame tone/sensor remain partial. Raster/ray share the bounded material response and existing renderer light/environment/straight-delta measure adaptation"};
                return true;
            }
            /** @brief 核验本次 R0 的原生 alpha 平面；只供 6E49 零常量 S 下界的真实来源。
             * @param[in] slot 原材质槽，须先映射到本次 Appearance 图像索引。
             */
            bool world6e49_colour_alpha_one(std::uint32_t slot, BindingFailure &failure) {
                const auto unavailable = [&]() {
                    failure = Missing{"required_input_missing",
                        "native_world6e49_colour_alpha_inputs",
                        "Own zero-offset S needs the actual selected R0 1x1 RGBA8_SRGB mip and decoded alpha255; original resident metadata does not authorize the local visibility bound"};
                    return false;
                };
                const auto declared = std::ranges::find(source.texture_slots, slot, &asset::MaterialTextureSlot::index);
                if (declared == source.texture_slots.end() || !declared->image || *declared->image >= images.size()) {
                    return unavailable();
                }
                const auto &description = images[*declared->image].description;
                const auto &bytes = description.native_payload();
                if (description.dxgi_format != 29 || !description.srgb || description.width != 1 ||
                    description.height != 1 || description.depth != 1 || description.array_layers != 1 ||
                    description.mip_count != 1 || description.selected_mip != 0 || bytes.size() != 4) {
                    return unavailable();
                }
                image::PixelBuffer decoded;
                diagnostics::Failure decode_failure;
                if (!image::decode_surface({1, 1, 29, bytes}, decoded, decode_failure)) {
                    failure = std::move(decode_failure);
                    return false;
                }
                if (decoded.width != 1 || decoded.height != 1 || decoded.dxgi_format != 29 ||
                    decoded.bytes.size() != 4 || decoded.bytes[3] != 255u) {
                    return unavailable();
                }
                return true;
            }
            /** @brief 绑定 6E49 自身单层标量透明响应；实际原图与局部 alpha 下界每次重新核验。 */
            bool native_world6e49_reference(BindingFailure &failure) {
                NativeWorldOpticalInputs inputs;
                diagnostics::Failure declaration;
                if (!native_world6e49_inputs(fields, inputs, declaration)) {
                    failure =
                        Missing{"material_input_unsupported", "native_world6e49_reference_inputs", declaration.message};
                    return false;
                }
                if (!bind_world_local_base(inputs.base, failure) ||
                    !texture("absorption", inputs.absorption_image, TextureView::native, failure)) {
                    return false;
                }
                const auto lower_byte = (inputs.base.coefficients[0] >> 8u) & 255u;
                const auto range_byte = inputs.base.coefficients[0] & 255u;
                if (!lower_byte &&
                    (!inputs.base.images[0] || !world6e49_colour_alpha_one(*inputs.base.images[0], failure))) {
                    return false;
                }
                constexpr float normalize_byte = std::bit_cast<float>(std::uint32_t{0x3b808080u});
                const float source_s_min = static_cast<float>(lower_byte ? lower_byte : range_byte) * normalize_byte;
                if (!world_optical_f0_bound(failure, std::min(source_s_min, 0.1f))) {
                    if (auto *missing = std::get_if<Missing>(&failure)) {
                        missing->gate = "native_world6e49_local_visibility_inputs";
                        missing->detail =
                            "The explicitly requested file-local response needs unit original vertex coverage and this actual Source33 native payload's positive scalar alpha bound; native final RGB, external coverage replacements and sensor state are not supplied";
                    }
                    return false;
                }
                integers("native_absorption_words", inputs.absorption_words);
                instance.state.blend = material::BlendMode::scene_composite;
                instance.state.two_sided = false;
                instance.state.depth = material::DepthMode::read_only;
                instance.matched->evidence = {
                    "Own6E49/50D4, no pre0,30C/36T/660B,5/69/74 groups and rasterc01/blend28050 are independently checked. The shader writes only MRT0RGBA; ordinary alpha10605 is the original scalar loss and INV_SRC_ALPHA uses its complement",
                    "Eight local and two staticUV roots, RGBF0/Cd, thickness Fresnel, RGBA energy, front/back DV, Beer and horizon match independently at their true boundaries. RequiredR0@516/R4@532/R34@624/R38@640 and numerical Source33 are bound; R38.a retains the actual thickness operation",
                    "Original sequential coverage products then +1/dot/1-minus are retained. Actual file unit coverage and this request LUT pixel bound prove ordinary local keep. The zero-offset S source additionally requires its actual R0 alpha plane255 via production decode_surface and exact material-slot mapping"};
                instance.matched->notes = {
                    "Only actual file Surface with full World source-local policy/buffer provenance and the independently requested absent-colour branch or original unit-alpha stream is qualified. Native current draw/colour selectors, packed pages and full VS interpolation are not reconstructed",
                    "Source55 depth199 has real post-RGB/discard consumers but no ordinary alpha10605 data path. Native t32 row24+20, cb407, Source56/79 and sensor68 may replace full native material/alpha. This selected file-local output does not assign those values or claim full shader/discard equivalence",
                    "Native Source35 environment, SH/probes, scene/light ordering, caps/width, frame tone/sensor, implicit material sampler state and exact native normal interpolation remain partial. The independent workbench lights/environment and renderer measure adaptation are unchanged"};
                return true;
            }
            /** @brief 绑定 3511 文件局部薄层和本次真实 LUT；保留原顺序双覆盖普通 alpha。 */
            bool native_world3511_reference(BindingFailure &failure) {
                NativeWorldOpticalInputs inputs;
                diagnostics::Failure declaration;
                if (!native_world3511_inputs(fields, inputs, declaration)) {
                    failure =
                        Missing{"material_input_unsupported", "native_world3511_reference_inputs", declaration.message};
                    return false;
                }
                const float minimum_s = float((inputs.base.coefficients[0] >> 8u) & 255u) *
                    std::bit_cast<float>(std::uint32_t{0x3b808080u});
                if (!bind_world_local_base(inputs.base, failure) ||
                    !texture("absorption", inputs.absorption_image, TextureView::native, failure) ||
                    !world_optical_f0_bound(failure, std::min(minimum_s, 0.1f), "native_world3511_visibility_inputs")) {
                    return false;
                }
                integers("native_absorption_words", inputs.absorption_words);
                instance.state.blend = material::BlendMode::scene_composite;
                instance.state.depth = material::DepthMode::read_only;
                instance.state.two_sided = false;
                instance.matched->evidence = {
                    "OwnPS35116244/VS50d404, six full passes22..27/no-pre0,30C36T660B and exact74 colour arguments are independently checked. Actualc01/28050 is ONE/INV_SRC_ALPHA/ADD; ordinaryMRT0 alpha10595 is scalar optical loss, not opaque alpha0 or an MRT1 value",
                    "Own8 local roots/2 static UV roots, RGBF0/Cd,29DV,12-node thicknessFresnel,RGBA Source33 energy,9-node horizon and actual negativeNL Beer/backDV reach own primaryRGB. Real R0@516/R4@532/R34@624/R38@640 and Source33 are prepared and bound",
                    "Own COLOR.x comes from original VS byte3 with bit28clear; requested missing-stream reference or actual original unit byte3 supplies only file-local coverage1368. This preparation's actual native Source33 single-mip pixels must prove the local scalar-loss bound above1/16384"};
                instance.matched->notes = {
                    "Only complete sameWorldRef/BufferSource file Surface with original primaryUV and referenceN/T is qualified. Native page/currentdraw/Source32 transform/colour selector and exact original interpolation are not reconstructed",
                    "Own main backroughness9664 uses direct inverse smoothness8137; distinct coverage roundtrip8138..8141 feeds only native environment8145. Both real operations remain separate; the shared thin model is unchanged",
                    "Original Source55 depth184,Source56/79 and68 selectors,source30/32 row replacements,Source35/SH and frame/sensor/postRGB are retained in the original graph outside the explicit file-local light/environment output. No selector, pixel, CB or full native coverage6464 is assigned0/1",
                    "Original ordinary discard12549 depends on max(finalRGB,10595)>1/16384. Actual unit file coverage, normalized finite optical inputs and this request's LUT bound prove keep only for the selected file-local response; native scene/sensor replacements and full-frame discard are not claimed equivalent. Non-unit coverage or absent/insufficient current LUT retains a precise input gate",
                    "Raster/ray share the bounded local response, complementary scalar destination and workbench light/environment policy. Native full-frame radiance, shadows/caps/width, sensor and implicit material sampler/SRV state remain partial"};
                return true;
            }
            /** @brief 绑定 7F9D 自身薄层局部响应；工作台场景合成保留真实目的标量。 */
            bool native_world7f9d_reference(BindingFailure &failure) {
                NativeWorldOpticalInputs inputs;
                diagnostics::Failure declaration;
                if (!native_world7f9d_inputs(fields, inputs, declaration)) {
                    failure =
                        Missing{"material_input_unsupported", "native_world7f9d_reference_inputs", declaration.message};
                    return false;
                }
                if (!bind_world_local_base(inputs.base, failure) ||
                    !texture("absorption", inputs.absorption_image, TextureView::native, failure) ||
                    !world_optical_f0min9_bound(failure)) {
                    return false;
                }
                integers("native_absorption_words", inputs.absorption_words);
                instance.state.blend = material::BlendMode::scene_composite;
                instance.state.depth = material::DepthMode::read_only;
                instance.state.two_sided = false;
                instance.matched->evidence = {
                    "Own PS7F9D/VS1a9239,32C/36T/692B,5/69/74 argument groups and no pre0 are independently checked. Originalc01/28050 is one-sided depth-readonly ONE/INV_SRC_ALPHA/ADD. Own MRT0 alpha10648 is optical scalar loss, not opaque alpha0 or an MRT1 value",
                    "Own single-layer C0/C4/C8/C36 and static primary UV retain colour/normal/reflectance/gloss/AO, absorption R34, thickness R38.a, source33 RGBA energy, thickness Fresnel, front/back DV and native sequential coverage products. All actual images and the numerical source33 payload are mandatory",
                    "The original VS95 missing-colour branch yields FFFFFFFF; own bit28clear keeps byte3 as COLOR.x. Only the independently requested file-reference missing stream, or actual original unit-alpha colours, supplies the unit-coverage proof. This request's actual single-mip source33 pixels are checked for the optical lower bound above the native ordinary discard threshold"};
                instance.matched->notes = {
                    "Only file Surface geometry with explicit World source-local/reference geometry is qualified. Native page/draw/transform uploads, current colour selector and full native interpolation are not reconstructed. Own primary back roughness9715..9717 uses direct inverse smoothness8190, while the separate coverage roundtrip8191..8194 feeds only native environment roughness8199..8205; it is not supplied to the local primary kernel",
                    "VS1573 uses original C78/C79 and cb3[7] for linear OBJECT_POSITION.w; PS65 reaches only native environment RGB8094..8189, then final RGB and sensor-only alpha. Ordinary alpha10648 is independent. Native sensor, environment tail, source55/56/68 screen/frame replacements and post colour are outside the existing workbench-local output; no plane, selector, screen pixel or CB value is assigned",
                    "The original ordinary discard12601 is max(finalRGB,10648)>1/16384. Under actual unit coverage, finite normalized optical input and the checked real LUT lower bound, alpha alone proves keep independent of unobserved finalRGB. Other colour coverage or insufficient/missing LUT data retains an exact input gate; the native predicate and sensor-alpha branch remain documented rather than defaulted",
                    "Raster/ray share the bounded local thin response and actual scalar complementary destination under workbench lights/environment. Native source35 radiance, per-light caps/width, SH/probes, frame tone/sensor and complete scene execution, implicit material sampler/SRV state and exact interpolated native normal normalization remain partial"};
                return true;
            }
            /** @brief 绑定 D0C9 自身原图与双面局部响应；环境 varying 不伪造成材质参数。 */
            bool native_worldd0c9_reference(BindingFailure &failure) {
                NativeWorldLocalInputs inputs;
                diagnostics::Failure declaration;
                if (!native_worldd0c9_inputs(fields, inputs, declaration)) {
                    failure =
                        Missing{"material_input_unsupported", "native_worldd0c9_reference_inputs", declaration.message};
                    return false;
                }
                if (!bind_world_local_base(inputs, failure)) {
                    return false;
                }
                instance.state.blend = material::BlendMode::opaque;
                instance.state.two_sided = true;
                instance.matched->evidence = {
                    "Own D0C9/VS1568, resource-free pre26502/VSe28f,32C/32T/676B and6/55/61 plus2/8/10 groups are independently checked. Actual800/e00 states are double-sided and opaque; source alpha0 is not geometric transparency",
                    "Own static C0=01e00830 and C36=0c000040/00020000 with all later words zero retain independently matched eight local roots, two static UV roots, nine primary groups and horizon. Original R0@548/R4@564 and eager R38@656 are mandatory; source33 uses its actual numerical LUT identity, payload and explicit linear data view",
                    "Own front-face47 selects sign99 and changes only the normal column105/107/109; tangent and signed bitangent remain unchanged. The reference surface uses decoded file N/T and half2 UV with the actual scene instance placement"};
                instance.matched->notes = {
                    "Only retained static-model Surface geometry with the independently frozen World source-local policy and original buffer provenance is qualified. Native draw/page/transform uploads, clip/TRIID and original UINT visibility outputs are not reconstructed",
                    "C78/C79 and cb3[7] produce VS1573, linearly interpolated OBJECT_POSITION.w. Its PS48 has119 descendants only into native final RGB environment composition; the original material angular5377 and later light consumers7595/8001 remain independent. This explicit local response uses workbench lights/environment and never assigns that varying or native cb3[7]/[6] defaults, nor substitutes environment-modified7403 for material angular",
                    "Own source35 is retained in the original technique as the native environment-array sample7177. It does not feed the recovered material or primary-light roots and is not executed by the existing independent workbench environment; no source35 pixels or current state are invented. Native SH/probes, per-light caps/width, scene ordering, full frame/MRT output, implicit samplers and exact native interpolated normal normalization remain partial",
                    "Raster and ray share the same bounded local response and workbench measure adaptation. Original file fields remain unchanged; other angular, active-layer and masked D0C9 sources keep their own unsupported input reason"};
                return true;
            }
            /** @brief PS3fd 自身准备；仅在独立完整来源资格通过后复用已证基础数值核。 */
            bool native_world3fd_reference(BindingFailure &failure) {
                NativeWorldLocalInputs inputs;
                diagnostics::Failure declaration;
                if (!native_world3fd_inputs(fields, inputs, declaration)) {
                    failure =
                        Missing{"material_input_unsupported", "native_world3fd_reference_inputs", declaration.message};
                    return false;
                }
                if (!bind_world_local_base(inputs, failure) ||
                    (inputs.intrinsic_emission && !bind_world_intrinsic_emission(inputs, failure))) {
                    return false;
                }
                instance.state.blend = material::BlendMode::opaque;
                instance.state.two_sided = false;
                instance.matched->evidence = {
                    "Own PS3fd0168/VS11263e and actual resource-free pre7d2058/VSe28f are independently verified. The native record is32C/32T/676B; colour24 groups6/55/61 and pre0 groups2/8/10 retain their original opaque states and source33 numerical LUT declaration",
                    "Own C0/C4/C12/C16 primary roots and static UV are independently matched against the called pure helpers. Ordered F0/Cd,29-node DV at own smoothness/angle boundaries, integer-bit Fresnel, LUT B/A energy, angular consumer and9-node horizon are source-proved; shared code does not supply programme identity",
                    "Own static base C0 with only bit13/14/21 variants and all later control pairs zero is qualified. The97 independently traced base records retain the same eight primary roots and zero emission/additional output; bit14 uses own C4.z byte gain and bit21 selects the original constant or R38.red. Both angular expressions match the called pure function. Original R0@548/R4@564/R38@656 remain mandatory; C36.bit7 requires real R50@672 and y18 requires original C64@500/R29@636. Main coverage is independent literal1, not alternate coefficient3984"};
                if (inputs.intrinsic_emission) {
                    instance.matched->evidence.push_back(
                        "Own C0=01e00870 with exact C36.x/y0c000040/0 or0c000042/18 consumes real R8@580 and original C8.y. Intrinsic RGB roots848..850 independently match the called12-node pure helper. C0.bit17 and C36.y.bit0 are clear, so neither original exposure branch is selected; SSA196 sensor conversion is outside this explicit source-local output cut, not assigned false");
                } else if (inputs.surface[0] == 0x01e048b0u) {
                    instance.matched->evidence.push_back(
                        "Own observed C0=01e048b0/C36.x0c000042/y18 is opaque. All nine C0 loads and14 direct uses in the complete own PS have no bit7 consumer; coverage is independent literal1 on its actual nonzero base arm. Its exact resource-free7d2058/e28f prepass has no alpha sample or discard. No masked policy, Source31 input or invented alpha is used");
                }
                instance.matched->notes = {
                    "The actual World caller freezes ff24.qcodex.world-source-local-reference/1. This programme currently consumes retained original static-model surface geometry, primary half2 UV and decoded reference N/T with the asset instance transform. It does not infer native draw indices, World pages, packed upload buffers or current C78/C79 transforms",
                    "Own C36.y0/18 retains the existing source-local scope; exact y10 additionally reads original positive C64@500 while its R27/R28/R29 and exposure sample branches are disabled by the actual control bits. C64 flows only through the11-node source4049-to5378 carry and own SSA196 alternate output; no native cb3[18] value is assigned. R29 remains genuinely prepared/bound only for y18. No fake dead sample, native cb3[19], Source30/32 flag, clock or screen state is supplied. y19 exposure, y1a live R27 and other layered domains remain independently blocked",
                    "Own prePS is resource-free and writes TRIID/oct-normal UINT targets, while its VS needs actual native draw/page/transform data. The workbench reference-depth path does not execute these visibility targets or assert original depth publication",
                    "Raster and ray use the same source-local response and explicit workbench lights/environment with the existing /PI measure adaptation. Native per-light cap/width, ordered scene accumulation, SH/probes, lightmaps, weather, implicit material sampler equivalence, MRT and complete native frame output remain partial"};
                return true;
            }
            /** @brief 仅转发一个已核 World 层的原字与实际图像；模式、形状 word 和几何权限仍由自身调用方解释。 */
            bool bind_world_local_layer(
                const NativeWorldLayeredInputs &layers, std::size_t index, BindingFailure &failure) {
                const auto prefix = std::format("surface{}", index + 1);
                const auto &layer = layers.layers[index];
                integers(prefix + "_words", layer.surface);
                integers(prefix + "_coefficients", layer.coefficients);
                integers(prefix + "_tint_words", layer.tint);
                integers(prefix + "_uv_control", layer.uv_control);
                if (index + 1 < layers.layer_count &&
                    (!texture(prefix + "_color", layer.images[0], TextureView::native, failure) ||
                        !texture(prefix + "_normal", layer.images[1], TextureView::native, failure) ||
                        !texture(prefix + "_angular_mask", layer.images[2], TextureView::native, failure))) {
                    return false;
                }
                if (index < 2 && index + 1 < layers.layer_count &&
                    (!texture(prefix + "_weight_curve", layer.weight_curve, TextureView::native, failure) ||
                        !texture(prefix + "_weight_mask", layer.weight_mask, TextureView::native, failure))) {
                    return false;
                }
                return true;
            }
            /** @brief 绑定已由各自 World 程序资格核验的局部层值，不解释原生 packet 或补缺失图像。 */
            bool bind_world_local_layers(const NativeWorldLayeredInputs &layers, BindingFailure &failure) {
                integers("native_world_controls", layers.base.controls);
                instance.params.insert_or_assign("native_layer_count", std::vector<std::uint32_t>{layers.layer_count});
                for (std::size_t index = 0; index < 3; ++index) {
                    if (!bind_world_local_layer(layers, index, failure)) {
                        return false;
                    }
                }
                return true;
            }
            /** @brief A02F 自身两层的原图与 literal1×R13；不发布 COLOR、缺席层或运行期值。 */
            bool native_worlda02f_reference(BindingFailure &failure) {
                NativeWorldLayeredInputs layers;
                diagnostics::Failure declaration;
                if (!native_worlda02f_inputs(fields, layers, declaration)) {
                    failure =
                        Missing{"material_input_unsupported", "native_worlda02f_reference_inputs", declaration.message};
                    return false;
                }
                if (!bind_world_local_base(layers.base, failure) || !bind_world_local_layer(layers, 0, failure)) {
                    return false;
                }
                instance.state.blend = material::BlendMode::opaque;
                instance.state.two_sided = false;
                instance.matched->evidence = {
                    "Own complete PSa02f3655/VS6446f974, actual resource-free preCF511/4fdb,16C17T360B, colour24 groups5/52/57 and pre0 groups2/7/9 are independently checked. All seven actual R0/R4/R38/R1/R5/R39/R13 declarations and the required numerical Source33 remain mandatory",
                    "Own VS/PS have no COLOR output/input. Initial1115/1182 is original literal1, then own R13.red multiplies it before unordered1/255 skip1207. This is not a white vertex stream or B350 weight. Own21/22 colour0-normal0 and23 colour0-normal4 decoded48 local and24 complete-fold roots match the called pure helpers; real NF68 dot2 occurs before the fold",
                    "Both own static UV pairs independently match37-node functions at actual file controls. Own F0/Cd,29-node bit-Sqrt DV, integer-bit Fresnel, Source33 B/A energy, angular response and9-node main horizon are independently matched; original finite workbench measures are reused without borrowing programme identity"};
                instance.matched->notes = {
                    "Actual World source-local reference and full frozen World identity are required. Own sourceClass DWORD FFFF meshes retain original two float2 UV planes and present packed normal-transform68, with original colour52 offset0. No absent-colour request, Model2/v6 permission, white weight or identity frame is supplied; old snapshots missing the true planes are rejected",
                    "Raster and ray share actual prepared UV/frame channels and bounded local material response. Original current page/draw/transform uploads, LMAP and UINT visibility/TRIID prepass outputs are not reconstructed. Own complete resource-free prePS has no alpha sample or discard; reference depth does not assert native visibility publication",
                    "Original zero UV velocities and unit atlas select finite static reference UV without assigning native398 clock. Native per-light width/cap, ordered scene light accumulation, SH/probes, weather/sensor/alternate frame output and current resources remain outside this local workbench response. Source33 is real single-mip data; full implicit native sampler/SRV equivalence remains partial"};
                return true;
            }
            /** @brief 仅绑定 81445E 的 C0/C1/C2、真图及三层输入；不发布缺席 C3 或 native frame 值。 */
            bool native_world81445_reference(BindingFailure &failure) {
                NativeWorldLayeredInputs inputs;
                diagnostics::Failure declaration;
                if (!native_world81445_inputs(fields, inputs, declaration)) {
                    failure = Missing{
                        "material_input_unsupported", "native_world81445_reference_inputs", declaration.message};
                    return false;
                }
                if (!bind_world_local_base(inputs.base, failure) || !bind_world_local_layer(inputs, 0, failure) ||
                    !bind_world_local_layer(inputs, 1, failure)) {
                    return false;
                }
                for (std::size_t index = 0; index < 2; ++index) {
                    const auto key = std::format("surface{}_intrinsic_emission", index + 1);
                    const auto &emission = inputs.layers[index].intrinsic_emission;
                    integers(key + "_words", emission ? emission->words : std::array<std::uint32_t, 4>{});
                    if (emission && !texture(key, emission->image, TextureView::native, failure)) {
                        return false;
                    }
                }
                instance.state.blend = material::BlendMode::opaque;
                instance.state.two_sided = false;
                instance.matched->evidence = {
                    "Own complete PS81445E/VS0610, preCF511/862c,23C24T500B and exact colour5/52/57-pre2/7/9 arguments are independently qualified. Actual C0/C1/C2 and enabled original R0..2/R4..6/R38..40, heightR17/18 and continuousmaskR13/14 are prepared. The colour0 emissive layers additionally consume original C9/C10 and R9/R10; no C3 is declared",
                    "Own three static UV pairs and three local eight-root decoders match shared pure kernels at actual source boundaries. Both own height26 and colour0/1-normal0/4 folds retain filebyte weights, original finite bit-power shape, continuousmask then unordered1/255 cutoff. Source37 firstlayer colour1-normal4 and source40 secondlayer colour1-normal0 remain independent combinations",
                    "Own COLOR.y/z come from original byte1/2, not white values or B350 zeroz. Present fileNF68/72 fourbyte decode feeds actual separate dot2 operations. Original gloss coefficients keep G in[0,1], normal4 rational denominator>0.3308. Own F0/Cd,29-node DV, ordinary integer Fresnel, source33 B/A energy and main horizon are independently matched"};
                instance.matched->notes = {
                    "Only the explicit World source-local/reference-geometry request and frozen full World identity authorize these same-zone FFFF three-layer file inputs. All3 UV and present colour52/NF68/NF72 bytes are required; old or missing snapshots do not supply defaults. Original bytes and references remain unchanged; native current page/draw/visibility uploads are not reconstructed",
                    "Source56/79 original later material replacements, Source68 sensor selection and Source35/LMAP/Source37 late RGB have real consumers retained in the source. They are outside this explicitly requested local workbench light/environment output, not globally unused or assigned current values. LocalE/angular/additional are own source-disabled branches, not native frame defaults",
                    "Own colourPS has no discard, MRT1 or UAV and writes target0alpha literal0. Workbench opaque/reference depth does not reinterpret alpha0 as geometry transparency or claim native UINT visibility/TRIID prepass equivalence. Raster and ray share the local response; native lamp width/cap, ordered scene accumulation, SH/probes, complete sampler/SRV state and full frame output remain partial",
                    "Original zero velocities/1x1 atlas permit finite static reference UV without assigning native398 clock. Original eager R38/39/40 remains prepared and bound; preparation does not claim a compiler-dead sample executes, and no artificial finite consumer is introduced"};
                return true;
            }
            /** @brief B350 自身两层的原图与原字；不发布不存在的 C2/C3 或运行期控制。 */
            bool native_worldb350_reference(BindingFailure &failure) {
                NativeWorldB350Inputs inputs;
                diagnostics::Failure declaration;
                if (!native_worldb350_inputs(fields, inputs, declaration)) {
                    failure =
                        Missing{"material_input_unsupported", "native_worldb350_reference_inputs", declaration.message};
                    return false;
                }
                if (!bind_world_local_base(inputs.layers.base, failure) ||
                    !bind_world_local_layer(inputs.layers, 0, failure) ||
                    !texture("surface1_colour_tint_mask", inputs.layer_tint_mask, TextureView::native, failure)) {
                    return false;
                }
                instance.state.blend = material::BlendMode::opaque;
                instance.state.two_sided = false;
                instance.matched->evidence = {
                    "Own complete PSb3505309/VS6870329e, actual resource-free preCF511/862c,16C17T360B, colour24 groups5/52/57 and pre0 groups2/7/9 are qualified independently. Original opaque states and numerical source33 LUT declaration remain mandatory",
                    "Both own UV0/UV1 roots independently match the called37-node static function. Original zero velocities and unit-atlas declarations select no native398 time value. Actual two layers have128 independently matched colour/normal decode roots, including true R31 tint; complete64 fold roots match own colour0/normal0 or original normal4 on its exact source domain",
                    "Initial layer weight is actual World COLOR.y, R17 uses original C5.w in the independently matched35-node height/bit-power function, then R13 multiplies it before the original1/255 skip/fold threshold. C1.bit10 is clear, so native361/363 and runtime layer replacement are not selected. R38/R39 preloads and every active R13/R17/R31 image are genuinely prepared",
                    "Own F0, Cd, ordered29-node single DV, integer-bit Fresnel, source33 B/A energy, angular helper boundaries and9-node main horizon are independently source-matched. Existing native077 code supplies finite workbench light mathematics, not shader identity"};
                instance.matched->notes = {
                    "This programme requires actual World source-local reference geometry and the frozen full World identity. Provider preparation must supply original present colour52, normal-transform68 and both file float2 UV planes from the same original row/zone. Missing old snapshot fields or an actual absent/present-but-unprepared stream are rejected; no white colour or identity normal frame is supplied",
                    "Layer1 normal uses its original four byte-decoded affine coefficients, with no normalization, before the actual colour/normal/AO/smoothness fold. Raster and ray consume the same prepared channels and local response; native current draw indices, page tables and packed runtime uploads are not declared restored",
                    "Native lightmaps, weather/sensor/alternate output, ordered scene light accumulation, SH/probes, width/cap and current frame resources remain outside the explicit source-local workbench response. The source33 single-mip image is real and required; implicit original sampler equivalence remains partial",
                    "The exact resource-free prepass writes native TRIID/oct-normal UINT targets and uses original page/draw transforms. Workbench reference depth does not execute those visibility targets or claim native depth publication. Local surface coverage is original literal1; original final HDR alpha/MRT and complete native frame output are not reconstructed"};
                return true;
            }
            /** @brief 绑定 7DF5 自身静态双层、原 R50 权重和三套真实图像，不制造顶点颜色或帧状态。 */
            bool native_world7df5_layered_reference(BindingFailure &failure) {
                NativeWorldLayeredInputs layers;
                diagnostics::Failure declaration;
                if (!native_world7df5_layered_inputs(fields, layers, declaration)) {
                    failure =
                        Missing{"material_input_unsupported", "native_world7df5_layer_inputs", declaration.message};
                    return false;
                }
                if (!bind_world_local_base(layers.base, failure) || !bind_world_local_layers(layers, failure)) {
                    return false;
                }
                instance.state.blend = material::BlendMode::opaque;
                instance.state.two_sided = false;
                instance.matched->evidence = {
                    "Own full PS7DF5/VS9d28 and resource-free pre7d20/VSe28f,30C36T660B,6/55/61 plus2/8/10 groups and801/e01 opaque states are independently checked. Original alpha0 is not geometry transparency",
                    "Exact C0=01e00830, C36=(0c0018c1,0,0,0), layer1=01e00830/y4 and layer2=01e00c30/y4 execute own ordered colour0/normal0 folds. Three independently matched decoded8-field groups, both8-field folds and all three static UV pairs use original controls/coefficient/tint words",
                    "Actual R50@656 is sampled at untransformed primary UV and multiplied by own COLOR.yzw before layer mask selection. The separate World absent-colour request supplies the own VS missing-file-colour branch only; it does not observe a native colour row. Required R0/1/2,R4/5/6,R38/39/40 and numerical Source33 retain complete source/lease and native views; eager masks are not replaced with a unit sample"};
                instance.matched->notes = {
                    "Only actual static-model Surface geometry with frozen World policy, original buffer provenance and independently requested absent file colours is qualified. Native draw/page/pose uploads and the current colour selector are not reconstructed. No Source31 request is used to supply secondary UV or normal planes",
                    "All three own bit18 selectors are false and select the original primary UV/identity normal-plane branch. Original velocity words are zero and atlas1x1; no clock value is supplied. Source weights are finite UNORM R50 times the explicit reference colour, with the own1/255 cutoff and same selected-field order. Intrinsic E/angular/additional are source-proved zero before later screen/weather/sensor replacements, not native frame defaults",
                    "This independent programme shares only already matched layered mathematics, not World95e/3fd qualification. Native Source56/68/35, Source30/32 replacement, irradiance/highlight and frame output remain outside the existing independent workbench light/environment response. Exact native projected/interpolated normal normalization, full material sampler/SRV state, native per-light caps/width, SH/probes and scene order remain partial. Other own7DF masked/secondary and active-layer profiles keep their actual missing inputs"};
                return true;
            }
            /** @brief 3fd 自身 colour2/normal4 两层响应；真实权重图与参考颜色由各自准备链供应。 */
            bool native_world3fd_layered_reference(BindingFailure &failure) {
                NativeWorldLayeredInputs layers;
                diagnostics::Failure declaration;
                if (!native_world3fd_layered_inputs(fields, layers, declaration)) {
                    failure =
                        Missing{"material_input_unsupported", "native_world3fd_layer_inputs", declaration.message};
                    return false;
                }
                if (!bind_world_local_base(layers.base, failure) || !bind_world_local_layers(layers, failure)) {
                    return false;
                }
                instance.state.blend = material::BlendMode::opaque;
                instance.state.two_sided = false;
                instance.matched->evidence = {
                    "Own complete PS3fd0168/VS11263e and resource-free pre7d2058/VSe28f,32C32T676B, colour24groups6/55/61 and pre0groups2/8/10 retain their exact opaque states and source33 numerical LUT declaration; no other World shader supplies their identity",
                    "Exact C0=01e04830 and C36=(0c0008c2,0,0,0) execute only layer1=01c00036/y4. Own base and layer1 decoded C/S/N/G/AO producers, static UV, all colour2/normal4 masks and aggregate PHIs are independently verified. The58-node fold and37-node layerUV match the actual called pure helpers; E/additional are zero and base angular gain carries through the layer",
                    "Original R50@672 red at primary UV multiplies actual COLOR.g before the1/255 threshold and before R1@552/R5@568 samples. R0@548/R4@564/R38@656/R50/R1/R5 are genuinely prepared/bound. Own VS11263 packed-colour absent branchFFFFFFFF gives A/R/G/B1 only under the separate explicit World missing-colour reference policy and an actually absent file stream"};
                instance.matched->notes = {
                    "This own static Surface domain uses original asset reference geometry, primary half2 UV, decoded N/T and the asset instance transform. The provider rejects present/unprepared colour streams and missing World capability; no native colour-base0, draw index, UGB page, C78/C79 transform, source9 flag or clock value is inferred",
                    "Both layers retain their original fields and true R50 weight; missing-colour referenceG1 does not replace the weight image or remove the fold. Only static primary-UV/identity-normal-frame/unit-atlas paths are qualified. Later layers, curve/mask images, secondary frames and all native current frame modes remain outside this exact programme",
                    "Raster and ray share the same folded source-local fields and explicit workbench lights/environment with the existing /PI measure adaptation. Native source30/32 weather and alternate output, sensor, native light caps/width, ordered SH/probes, lightmaps, sampler/SRV equivalence and complete frame composition remain partial",
                    "Own prePS is resource-free and writes TRIID/oct-normal UINT targets. The workbench reference-depth path does not execute the native page/draw/instance-driven preVS or publish those visibility targets; literal main coverage1 is independently source-proved and is not a masked-alpha default"};
                return true;
            }
            /** @brief 仅绑定 World95e 文件基础层与真实 source33；不制造运行期 World 标志或材质行。 */
            bool native_world95e_reference(BindingFailure &failure, bool layered = false) {
                NativeWorldLocalInputs inputs;
                NativeWorldLayeredInputs layers;
                diagnostics::Failure declaration;
                const bool intrinsic = instance.program == "world95e_intrinsic_reference";
                const bool world5a37 = instance.matched->rule_id == "ff24.world5a37-source-local-reference";
                const bool available = layered ? native_world95e_layered_inputs(fields, layers, declaration)
                    : intrinsic                ? native_world95e_intrinsic_inputs(fields, inputs, declaration)
                                               : native_world95e_inputs(fields, inputs, declaration);
                if (layered && available) {
                    inputs = layers.base;
                }
                if (!available) {
                    failure =
                        Missing{"material_input_unsupported", "native_world95e_reference_inputs", declaration.message};
                    return false;
                }
                if (!bind_world_local_base(inputs, failure)) {
                    return false;
                }
                if (intrinsic && !bind_world_intrinsic_emission(inputs, failure)) {
                    return false;
                }
                if (layered && !bind_world_local_layers(layers, failure)) {
                    return false;
                }
                if (!world5a37) {
                    integer("source_vertex_sky_irradiance", true);
                }
                instance.state.blend = material::BlendMode::opaque;
                instance.state.two_sided = false;
                instance.matched->evidence = {
                    "Own World PS95e/VS9d28 and resource-free pre7d2058/VSe28f are independently required. The record is30C/32T/644B, colour24 groups6/55 and pre0 groups2/8; source33 is the actual t33,space2/s2 numerical LUT",
                    "Own static C0/C4/C12/C16 producers retain byte tint squared, colour-alpha reflectance, normal-GA diamond reconstruction, normal-R smoothness, normal-B occlusion and z=1-.6*dot(xy,xy). RGB F0/Cd, the29-node bit-Sqrt DV, integer-bit Fresnel and LUT B/A energy match the existing FF24 pure kernels at explicit semantic boundaries",
                    "All three later raw control pairs must be zero. The independently traced base C0 words are01e00830 with base-only bit13/14/21 variants, exact01e00a30 withC36x0c000040/y0 for the own tint-mask records, or exact01e00800/01e00810 withC36x0c000040/y18 for the independently proven colour/normal-disabled base branches. Static UV velocities and1x1 atlas are independently checked. Actual bit9 requires original materialR30@608 and its real red sample, while bit9clear keeps literal1; this is not runtimeSource30. C36.bit7 retains real R50 when enabled, and R38 remains the original local eager preload even without angular gain"};
                if (world5a37) {
                    instance.matched->evidence.front() =
                        "World5A37 colour24 PS5a373f7523845553/VS3bd9ef64894d92d6 uses groups6/51, with the original groups2/8 prepass. The 30C/32T/644B record supplies the same ordered local roots, C0/C4/C12/C16 and actual Source33 t33,space2/s2";
                }
                instance.matched->notes = {
                    "The explicit ff24.qcodex.world-source-local-reference/1 request is created only by the ordinary World geometry-preview caller. It selects the World file float2 UV or the static-model decoder's original half2 UV, decoded reference N/T, file-local material and no external material/weather/screen replacement. It does not assign Source30/32 flags, native draw IDs, page tables or current frame values",
                    "Native World VS half2/page uploads, irradiance/highlight varyings, lightmaps, per-light caps/width, SH/probe population, weather, screen/MRT composition and native visibility publication remain unimplemented. The ordinary opaque reference-depth path is used; source PS alpha0 is not claimed as a restored native MRT ABI",
                    "Own prePS7d2058 has no resource bindings, texture sampling, discard or dither; it writes original TRIID and octahedral normal words to two UINT targets. Own preVSe28f still consumes native t0/t1 draw data, t24/t25 pages, t57/t58/t31/t32 and cb2 transforms. Their current indices, publication and original visibility targets are not executed or reconstructed by the workbench reference-depth path",
                    "Raster and ray share the source-local response on the asset reference geometry. Workbench lights, environment and /PI measure adaptation are explicit. Original implicit material sampler filtering/LOD and complete native SRV publication remain partial; preload preparation does not assert that a dead sample executes"};
                instance.matched->notes.push_back(
                    "Own base01e00800 does not read R0 or R4;01e00810 reads only R0. The source bit4/bit5 branches are taken before image access and the called pure optional decode returns original colour1/S0x3d11e05f when colour is off and normalXY0/G.35/AO1 when normal is off. No placeholder texture is sampled to manufacture these constants. R38 and the enabled C36.y18 R29/C64 preloads remain mandatory; active image dependency failures are not waived");
                if (intrinsic) {
                    instance.matched->evidence = {
                        "Own complete PS95e/VS9d28, resource-free7d2058/e28f pre,30C/32T/644B and opaque state/argument declarations are independently required. Exact C0=01e00870/C36=(0c000040,0,0,0) retains original C8@164/R8@548, active R0/R4, eager R38@624 and real Source33.",
                        "Own ordered intrinsic roots846/847/848 match the actual called12-node C8.y half-decode/sampleRGB multiply helper. Both actual C0.bit17 and C36.y.bit0 are clear, so original CB3[4].x multipliers850/4053 are not selected. Own static UV, primary local RGB/S/G/normal/AO and later-off roots retain the existing independently verified95e pure response."};
                    instance.matched->notes = {
                        "This independent World Surface reference requires complete same-World buffer/row source and separately frozen absent-colour authority. It consumes ordinary file intrinsic RGB before the native194 sensor/luma conversion; native sensor is not assigned false. No new gain, exposure or clock default is supplied",
                        "Own prePS7d2058 has no resources, sampling or discard and writes normal/ID UINT outputs. Native preVSe28f still reads draw/page/Source31/32 inputs; the workbench uses asset-reference geometry and real file placements, without claiming those native descriptors, MRT targets or current draw indices",
                        "The original VS9d28 CTSkyLight and baked-volume varyings feed front diffuse in forward Lit. "
                        "Ordinary static octahedral probes use the material's Source33 energy and the vertex irradiance cap. "
                        "Source37 noise and temporal phase, Source30/32 weather/frame alternatives, screen and underwater reflection, "
                        "light widths and complete implicit material sampling remain partial. R8 pixels/native view, "
                        "R38 preload and Source33 retain their own preparation."};
                    return true;
                }
                if (!world5a37) {
                    instance.matched->notes[1] =
                        "VS9d28 selects the reconstructed per-vertex CTSkyLight and baked-volume irradiance for "
                        "native forward Lit map draws with the original World inputs. Front diffuse and ordinary static "
                        "octahedral probe radiance use the verified material energy table. Ambient occlusion compensation, "
                        "native clustered candidate and screen blending, underwater receiver response, lightmaps, per-light "
                        "caps/width, weather and MRT output remain partial. The ordinary opaque reference-depth path is used.";
                }
                if (!layered && !world5a37) {
                    instance.matched->notes.push_back(
                        "Own158 base records independently retain the same eight primary roots, literal1 main coverage and zero emission/additional output. The14 bit13/14/21 variants add only own899 angular gain or literal0: bit14 enables original C4.z high-byte gain and bit21 selects the original1/255 constant or R38.red sample. Both ordered expressions match the actual called pure helper. This base-only qualification does not grant new angular combinations to layered sources; R38 remains mandatory in both branches");
                }
                if (world5a37 && inputs.controls[1] == 4u) {
                    instance.matched->notes.push_back(
                        "C36.y4 eagerly samples the declared R28@600 red channel on primary UV. Its local and weather/decal merges feed %5367, which is consumed by the %184-selected alternate output branch. The ordinary colour reference prepares the real image and leaves the native alternate output, screen mask and frame selectors outside its execution domain");
                } else {
                    instance.matched->notes.push_back(
                        "Own C36.y0/18 is separately qualified: y.bit4 reads original C64@500.xy and y.bit3 preloads R29@604 with original sampler-range0 index10 (s10)/primary UV before output selection. R29 is prepared and bound from its actual source when enabled; no artificial HLSL consumer is added. C64 and cb3[18] scalars flow only through Source30/32 overrides and the original alternate-output selector. This ordinary-colour/source-local reference leaves the native sensor/alternate output, cb3[19].w, cb3[18] and screen-mask values outside its execution domain");
                }
                if (layered) {
                    instance.matched->evidence.back() =
                        "Own executed layers require exact01e00830/y4 basic folds,00600820/00600827/y4 normal-only folds, or the exact C36x0c001842 basic then01c00036/y4 colour2/normal4 sequence. Original colour is bound only when its own mask0x10 is set; normal and own-mask59392 eager angular preloads are independently required. Static UV/unit atlas, primary frame and all original per-layer producers are checked. The exact second-stage colour2/normal4's eight decoded output roots match the actual called pure helper. Separately, C0=01e00830/C36x0c0038c0 requires all3 executed01c00026/y4 layers: original colour image paths are OFF but all3 normal/G/AO folds and actual R50 weights remain active. Each stage's eight roots matches the called pure helper; its finite unit-G rational denominator is positive. Independently, the C0=01e00a30/C36x0c0038c0 sequence requires0de00834/y4 twice then01c00026/y4: original palette colour/S and half-controlled G remaps run before each colour0/normal4 fold";
                    instance.matched->notes.push_back(
                        "Own C36x0c003840 requires00e009b0/y4 twice then00e00830/y4. L1/L2 first sample material R17@584/R18@588 red at their transformed UV and apply the source-proved bit-power curve using actual C5/C6.z=000030c1. Original R13@568/R14@572 red then multiply the curve before the1/255 threshold and local colour/normal/angular samples. C21/C22 file records are independently checked; y4 closes inversion, bit20 is clear for continuous masks and bit9 is clear for both tint masks. No R31/R32, clock, native current row or guessed frame scalar is supplied");
                    instance.matched->notes.push_back(
                        "Own0de00834 stages use source byte palettes, three half gains and the original0x5f375a86 integer estimate/Newton sequence before saturate-square colour remap; S uses palette alpha offsets. G gain/centre are the low/high half of C17/C18.x and offset is C17/C18.y LOW. These are file operands, not native clock values. Original time velocities remain independently zero; actual R30/R50 and enabled colour/normal/eager angular images remain mandatory, while later R31/R32 are not sampled because their own bit9 is clear");
                    instance.matched->notes.push_back(
                        "The exact C0=01e00a30/C36x0c0008c0,y18 two-layer path additionally requires original material texture R30@608. Its red sample at transformed base UV drives1+(byteTintSquared-1)*mask before multiplying original base colour. R30 is distinct from native runtime Source30; no runtime buffer, clock or alternate-output scalar is substituted. Qualified C0.bit9-clear source patterns retain the original literal-one tint path");
                    instance.matched->notes.push_back(
                        "Own C36.x bit7 samples the original R50@640 image at unmodified primary UV, multiplies its RGB by COLOR.gba and then selects each product or literal1 using that layer's y&4. This ordered weight feeds the existing own layer threshold/fold in raster and ray; bit7 clear retains the original COLOR.gba. R50 is independently marked for source reading and bound with its native view; full implicit native sampler equivalence remains partial");
                    instance.matched->notes.push_back(
                        "The actual World caller separately freezes ff24.qcodex.world-source-absent-colour-reference/1. Only an original static surface with header+58=FFFFFFFF and empty retained colour bytes selects own VS9d28 literal missing-stream RGBA1. Raster and ray receive those actual vertex channels; current native colour-base/page state is not observed. Old base-only World, Model2/v6 and present/unprepared colour streams do not acquire this capability");
                }
                return true;
            }
            /** @brief 两独立武器双组来源的完整准备；作者、外部切口和初始 flags 权限分别核验。 */
            bool native_weapon_pair(BindingFailure &failure) {
                NativeWeaponPairInputs inputs;
                diagnostics::Failure declaration;
                if (!native_weapon_pair_inputs(fields, inputs, declaration)) {
                    failure = Missing{"material_input_unsupported", "native_weapon_pair_inputs", declaration.message};
                    return false;
                }
                if (!reference_material_context(ReferenceMaterialRequestKind::authored_layers, failure) ||
                    !reference_material_context(ReferenceMaterialRequestKind::source_local_no_screen, failure) ||
                    !reference_material_context(
                        ReferenceMaterialRequestKind::source_local_no_external_materials, failure) ||
                    !reference_material_context(ReferenceMaterialRequestKind::uninstanced_reference_flags, failure) ||
                    !native_energy_lut(failure)) {
                    return false;
                }
                integers("surface0_words", inputs.surfaces[0]);
                integers("native_angular_words", inputs.coefficients[0]);
                integers("native_pair_optical0", inputs.optical[0]);
                integers("native_surface0_tint_words", inputs.tints[0]);
                integers("native_base_uv_control", inputs.uv_controls[0]);
                integers("surface3_words", inputs.surfaces[1]);
                integers("native_surface3_coefficients", inputs.coefficients[1]);
                integers("native_pair_optical3", inputs.optical[1]);
                integers("native_surface3_tint_words", inputs.tints[1]);
                integers("surface3_uv_control", inputs.uv_controls[1]);
                const std::array<std::string_view, 9> names{"color",
                    "normal",
                    "native_angular_mask",
                    "surface3_normal",
                    "surface3_mask",
                    "surface3_absorption",
                    "native_surface3_angular_mask",
                    "native_pair_weights",
                    "native_pair_sensor_preload"};
                for (std::size_t i = 0; i < names.size(); ++i) {
                    const auto view = i == 1 || i == 3 ? TextureView::linear : TextureView::native;
                    if (!texture(std::string(names[i]), inputs.images[i], view, failure)) {
                        return false;
                    }
                }
                if (inputs.direction_image) {
                    integers("native_anisotropy_words", inputs.anisotropy);
                    if (!texture("native_anisotropy_map", inputs.direction_image, TextureView::native, failure)) {
                        return false;
                    }
                }
                if (inputs.screen_preload &&
                    !texture("native_screen_mask", inputs.screen_preload, TextureView::native, failure)) {
                    return false;
                }
                if (inputs.film_sampling && !native_film_lut(failure)) {
                    return false;
                }
                instance.state.blend = material::BlendMode::opaque;
                instance.state.two_sided = false;
                auto &match = *instance.matched;
                match.evidence.push_back(
                    "Own full PS0b799/VSc61d and PSe7a/VSc61d independently retain30C37T664B or31C38T684B, native colour24groups7/65 and17df/c804 opaque prepass0groups4/9, source9 stage2/source33/source34 and packet39 stage3 declarations. Raw words, image slots, source references and original bytes are not replaced");
                match.evidence.push_back(
                    "Explicit authored source-local/no-screen/no-external-material policies select the retained file inputs. Source9+4 initial flags0 is separately authorized by instance_material_flags ff24.qcodex.source9-initial-flags-reference/1; it closes both C36.bit14/15 populated R1/R2 paths and does not synthesize160B rows, current indices or populated Camo. C36.bit16clear independently excludes the third remap. R3 selector3 directly publishes unweighted fields and separate map.B*originalCOLOR.w*R-mask coverage");
                match.evidence.push_back(
                    "Two own local materials retain separate normal/Cd/RGBF0/smoothness/AO/film, native integer sqrt DV and source33 BA energy. Their same-light sum retains upper Beer and squared per-RGB down-transfer on the lower diffuse/specular terms. e7a additionally keeps its own zero-axis upper denominator and true R52/C37 lower anisotropic DV;0b799 uses two independently verified isotropic DV expressions");
                match.notes.push_back(
                    "Workbench semantic lights and separate environment approximation are not the native whole-frame SH/SG/view, cap/width, weather, thermal or scene replacements. Original R29 sensor preload and conditional R61 are prepared from their true source images but their excluded sensor/external consumers are not faked by an unused HLSL read. Native sampler8/10/2 complete state remains partial; enabled film retains the existing strict source34 SRV/sampler gate. Raster and ray use the same intrinsic pair core; native MRT0 alpha0 is not ray transparency");
                match.notes.push_back(
                    "The explicit source-model view displays asset reference geometry. Original17df prepass has no material colour/UV/texture dependency, but its native draw index may select160B source9 row+12 and screen-stochastic discard; that depth dispatch, index and dither threshold are not reconstructed or assumed zero. The separate +4 initial-flags marker does not grant +12. Shared bit-pow5 retains the explicit finite workbench endpoint where native nonpositive fptosi conversion is undefined");
                return true;
            }
            /** @brief 绑定各自武器光学来源；未观察的全局帧权重与采样状态不发布为可执行实例。 */
            /** @brief PS95eb 的原图与执行合同；原帧与眼距 varying 缺席时不发布任何实例。 */
            bool native_scope_colour(BindingFailure &failure) {
                MaterialScopeConfiguration inputs;
                diagnostics::Failure declaration;
                if (!native_scope_colour_inputs(fields, inputs, declaration)) {
                    failure = Missing{
                        "material_input_unsupported", "native_weapon_scope_colour_profile", declaration.message};
                    return false;
                }
                if (inputs != std::get<MaterialScopeConfiguration>(config)) {
                    failure = diagnostics::Failure{"invalid_content",
                        "Scope colour configuration differs from its original shader and image declarations"};
                    return false;
                }
                if (!texture("scope_primary", inputs.scope_primary_image, TextureView::native, failure) ||
                    !texture("scope_relief", inputs.scope_relief_image, TextureView::native, failure)) {
                    return false;
                }
                failure = Missing{"native_runtime_input_unavailable",
                    "native_weapon_scope_frame_inputs",
                    "Own PS95eb/VS855 requires original cb3[252].rgb gain, eye-relief varying from cb3[258].xyz plus native instance/vertex projections, cb3[19].w sensor selector and original s7 sampling. When selector bits enable screen selection, original codeImage68/s2, cb2[6].zw/cb2[7].x and cb3[254].x are also required. Reference model requests do not provide these frame inputs. R85 and R86 retain separate UV domains; no same-UV or white-gain instance is published. Native ZERO/SRC_COLOR/ADD multiplies destination RGB"};
                return false;
            }
            /** @brief PS538 自身原位表面与双方向载荷；帧权重和 VS 分支保持独立缺失。 */
            bool native_scope_anisotropic(BindingFailure &failure) {
                NativeScopeAnisotropicInputs inputs;
                diagnostics::Failure declaration;
                if (!native_scope_anisotropic_inputs(fields, inputs, declaration)) {
                    failure = Missing{
                        "material_input_unsupported", "native_weapon_scope_anisotropic_profile", declaration.message};
                    return false;
                }
                if (!reference_material_context(ReferenceMaterialRequestKind::authored_layers, failure) ||
                    !reference_material_context(ReferenceMaterialRequestKind::source_local_no_screen, failure) ||
                    !reference_material_context(
                        ReferenceMaterialRequestKind::source_local_no_external_materials, failure) ||
                    !reference_shader_time(failure) || !native_energy_lut(failure)) {
                    return false;
                }
                integers("surface0_words", inputs.surface);
                integers("native_angular_words", inputs.coefficients);
                integers("native_ga_optical_words", inputs.optical);
                integers("native_surface0_tint_words", inputs.tint);
                integers("native_base_uv_control", inputs.uv_control);
                integers("native_optical_controls", inputs.controls);
                integers("native_anisotropy_words", inputs.anisotropy[0]);
                integers("native_anisotropy_colour_words", inputs.anisotropy[1]);
                scalar("face_oriented_normal", 0.f);
                // 当前原 C0/C36 没有发光消费者；此仅满足共享作者输入函数的未启用工作台字段。
                scalar("surface_emission_exposure", 1.f);
                if (!texture("color", inputs.colour_image, TextureView::native, failure) ||
                    !texture("normal", inputs.normal_image, TextureView::linear, failure) ||
                    !texture("opacity", inputs.opacity_image, TextureView::native, failure) ||
                    !texture("native_angular_mask", inputs.angular_image, TextureView::native, failure) ||
                    !texture("native_anisotropy_map", inputs.direction_image, TextureView::native, failure)) {
                    return false;
                }
                failure = Missing{"native_runtime_input_unavailable",
                    "native_weapon_scope_anisotropic_frame_inputs",
                    "Own PS538 and VS92e both consume observed global cb3[255].y: the vertex zero/nonzero branch and final RGB/MRT1 loss cannot be replaced by a reference constant. Original C78/C79 also feed the native cb3[7] vertex path, and final native foreground uses cb3[22].x photometric gain. Ordinary Fresnel, source33 BA energy, two anisotropic DV lobes/R52 and original R12-R coverage remain distinct from thickness-RGBA/Beer models. Current frame/sensor/scene producers and complete native vertex state are not supplied; no executable or white/zero-weight instance is published"};
                return false;
            }
            /** @brief 绑定 PSdafc 自身高度光学输入；分别核验作者、外部覆盖、零号参考与秒值请求。
             * @note 只发布已证 row+16..28、row+4、row+124 三类独立标量，不制造 160B 记录或当前 draw。
             */
            bool native_weapon_height_optical(BindingFailure &failure) {
                NativeWeaponHeightOpticalInputs inputs;
                diagnostics::Failure declaration;
                if (!native_weapon_height_optical_inputs(fields, inputs, declaration)) {
                    failure = Missing{
                        "material_input_unsupported", "native_weapon_height_optical_profile", declaration.message};
                    return false;
                }
                if (!reference_material_context(ReferenceMaterialRequestKind::authored_layers, failure) ||
                    !reference_material_context(ReferenceMaterialRequestKind::source_local_no_screen, failure) ||
                    !reference_material_context(
                        ReferenceMaterialRequestKind::source_local_no_external_materials, failure) ||
                    !reference_material_context(
                        ReferenceMaterialRequestKind::uninstanced_reference_defaults, failure) ||
                    !reference_material_context(ReferenceMaterialRequestKind::uninstanced_reference_flags, failure) ||
                    !reference_shader_time(failure) || !native_energy_lut(failure)) {
                    return false;
                }
                integers("surface0_words", inputs.surfaces[0]);
                integers("native_angular_words", inputs.coefficients[0]);
                integers("native_ga_optical_words", inputs.optical[0]);
                integers("native_surface0_tint_words", inputs.tints[0]);
                integers("native_base_uv_control", inputs.uv_controls[0]);
                integers("native_optical_controls", inputs.controls);
                for (std::size_t layer = 0; layer < 4; ++layer) {
                    integers(std::format("height{}_words", layer), inputs.surfaces[layer]);
                    integers(std::format("height{}_coefficients", layer), inputs.coefficients[layer]);
                }
                integers("surface3_words", inputs.surfaces[3]);
                integers("native_surface3_optical_words", inputs.optical[3]);
                integers("surface3_uv_control", inputs.uv_controls[3]);
                // 以上独立参考请求逐项核验成功后，才选择原生零号初始化已证的三个独立参考量。
                floats("native_height_reference_thresholds", std::array<float, 4>{0.f, 0.f, 0.f, 0.f});
                integers("native_weapon_reference_instance_flags", std::array<std::uint32_t, 1>{0});
                scalar("native_weapon_reference_emission_gain", 0.f);
                scalar("face_oriented_normal", 0.f);
                scalar("surface_emission_exposure", 1.f);
                if (!texture("color", inputs.colour_image, TextureView::native, failure) ||
                    !texture("normal", inputs.normal_image, TextureView::linear, failure) ||
                    !texture("absorption", inputs.absorption_image, TextureView::native, failure) ||
                    !texture("native_angular_mask", inputs.angular_image, TextureView::native, failure) ||
                    !texture("native_height_weights", inputs.height_image, TextureView::linear, failure) ||
                    !texture(
                        "native_surface3_angular_mask", inputs.layer_angular_image, TextureView::native, failure) ||
                    !texture("surface3_emission", inputs.layer_emission_image, TextureView::native, failure)) {
                    return false;
                }
                instance.state.blend = material::BlendMode::opaque;
                instance.state.depth = material::DepthMode::read_only;
                instance.state.two_sided = false;
                auto &match = *instance.matched;
                match.evidence.push_back(
                    "Own PSdafc/VS1a887 independently qualifies 30C/38T/668B, absent technique0, groups8/81, source9/source33/material-table39 and native0xc01/0x580b0. Original R51 at660 is required even when the current height fold rejects the third layer; R34/R38/R41/R11 retain their own source declarations and pixels");
                match.evidence.push_back(
                    "Four original 26-node height curves retain ordered bit exponent conversion, dot4 total and unordered-less cutoff1/255. The half-power zero-ramp endpoint remains bits0x1fbf8940, not zero. Third-layer weight is saturated dot4 times original COLOR.w, canonical material colour.b; primary RGB coverage uses COLOR.x, canonical colour.a, separately");
                match.evidence.push_back(
                    "The explicitly frozen native_uninstanced_reference_defaults request supplies thresholds row+16/20/24/28=0 and row+124 emission gain0; row+4 flags0 separately requires the new instance_material_flags marker ff24.qcodex.source9-initial-flags-reference/1. Existing authored/no-screen/defaults and older weapon contexts do not grant that flag capability; no native row or draw index is synthesized. Third-layer emission and thickness mode0 folds remain after the exact cutoff, with final C36.y.bit0 exposure applied once after the emission fold");
                match.notes.push_back(
                    "Source-local author reference uses explicit workbench shader-time and surface_emission_exposure. Full native VS/draw deformation, scene/weather/thermal/material replacements, SH and lamp cap/width remain partial. Ordinary native output has MRT0.alpha0/MRT1.RGB1 and destination0; special scene-selected output branches remain unobserved and are not claimed as constant");
                return true;
            }
            /** @brief 绑定 PS77c 自身两表面；缺 source34 采样或原帧时严格不发布实例。 */
            bool native_weapon_two_surface(BindingFailure &failure) {
                NativeWeaponTwoSurfaceInputs inputs;
                diagnostics::Failure declaration;
                if (!native_weapon_two_surface_inputs(fields, inputs, declaration)) {
                    failure =
                        Missing{"material_input_unsupported", "native_weapon_two_surface_profile", declaration.message};
                    return false;
                }
                if (!reference_material_context(ReferenceMaterialRequestKind::authored_layers, failure) ||
                    !reference_material_context(ReferenceMaterialRequestKind::source_local_no_screen, failure) ||
                    !reference_material_context(
                        ReferenceMaterialRequestKind::source_local_no_external_materials, failure) ||
                    !reference_material_context(
                        ReferenceMaterialRequestKind::uninstanced_reference_defaults, failure) ||
                    !reference_shader_time(failure) || !native_energy_lut(failure)) {
                    return false;
                }
                integers("surface0_words", inputs.surfaces[0]);
                integers("native_angular_words", inputs.coefficients[0]);
                integers("native_ga_optical_words", inputs.optical[0]);
                integers("native_surface0_tint_words", inputs.tints[0]);
                integers("native_base_uv_control", inputs.uv_controls[0]);
                integers("surface1_words", inputs.surfaces[1]);
                integers("native_surface1_coefficients", inputs.coefficients[1]);
                integers("native_surface1_optical_words", inputs.optical[1]);
                integers("native_surface1_tint_words", inputs.tints[1]);
                integers("native_surface1_uv_control", inputs.uv_controls[1]);
                integers("native_optical_controls", inputs.controls);
                scalar("face_oriented_normal", 0.f);
                scalar("surface_emission_exposure", 1.f);
                if (!texture("color", inputs.colour_images[0], TextureView::native, failure) ||
                    !texture("normal", inputs.normal_images[0], TextureView::native, failure) ||
                    !texture("native_angular_mask", inputs.angular_images[0], TextureView::native, failure) ||
                    !texture("surface1_color", inputs.colour_images[1], TextureView::native, failure) ||
                    !texture("surface1_normal", inputs.normal_images[1], TextureView::native, failure) ||
                    !texture("surface1_absorption", inputs.absorption_image, TextureView::native, failure) ||
                    !texture("native_surface1_angular_mask", inputs.angular_images[1], TextureView::native, failure)) {
                    return false;
                }
                auto &match = *instance.matched;
                match.evidence.push_back(
                    "Own complete PS77c/VSb0b independently qualifies 32C/37T/696B, no technique0, scene/object7/79, source33/source34/material39 and original0xc01/0x28050. C36.bit11 selects separately decoded R1 then R0; it does not execute a normal4 layer fold. R0 coverage is native COLOR.x/canonical.a and R1 coverage native COLOR.y/canonical.r");
                match.evidence.push_back(
                    "View transport iterates R1 then R0, retaining (Beer*RGBenergy-1)*coverage+1 at each step and final baseCoverage*(accum-1)+1 before rounded RGB mean. Final scalar alpha and RGB independently multiply cb3[255].x. Two front-only light responses retain R1 transmission squared on base DV and energy; no generic back response substitutes this composition");
                match.notes.push_back(
                    "Explicit workbench lighting, environment and path proposal remain separate from native scene/SH/thermal replacements and full vertex frame. Original R34 is not read locally because C0.bit10 is clear. Both author UV controls require retained reference time; native frame values are not derived from it");
                if (inputs.film_sampling && !native_film_lut(failure)) {
                    return false;
                }
                failure = Missing{"native_runtime_input_unavailable",
                    "native_weapon_two_surface_frame_inputs",
                    "Own PS77c/VSb0b requires global cb3[255].x in the vertex visibility branch and final RGB/scalar-alpha products. C64/C78/C79 do not supply it; no observed frame source exists in the current model request. No zero/one multiplier or executable instance is published"};
                return false;
            }
            bool native_weapon_optical(BindingFailure &failure) {
                NativeWeaponOpticalInputs inputs;
                diagnostics::Failure declaration;
                if (!native_weapon_optical_inputs(fields, inputs, declaration)) {
                    failure =
                        Missing{"material_input_unsupported", "native_weapon_optical_profile", declaration.message};
                    return false;
                }
                if (!reference_material_context(ReferenceMaterialRequestKind::authored_layers, failure) ||
                    !reference_material_context(ReferenceMaterialRequestKind::source_local_no_screen, failure) ||
                    !reference_material_context(
                        ReferenceMaterialRequestKind::source_local_no_external_materials, failure) ||
                    !reference_material_context(
                        ReferenceMaterialRequestKind::uninstanced_reference_defaults, failure) ||
                    !reference_shader_time(failure) || !native_energy_lut(failure)) {
                    return false;
                }
                const auto original = [&](std::string name, const auto &words) {
                    instance.params.insert_or_assign(
                        std::move(name), std::vector<std::uint32_t>(words.begin(), words.end()));
                };
                original("surface0_words", inputs.surface);
                original("native_angular_words", inputs.coefficients);
                original("native_ga_optical_words", inputs.optical);
                original("native_surface0_tint_words", inputs.tint);
                original("native_base_uv_control", inputs.uv_control);
                original("native_optical_controls", inputs.controls);
                scalar("face_oriented_normal", 0.f);
                scalar("surface_emission_exposure", 1.f);
                if (!texture("absorption", inputs.absorption_image, TextureView::native, failure) ||
                    !texture("native_angular_mask", inputs.angular_image, TextureView::native, failure)) {
                    return false;
                }
                auto &match = *instance.matched;
                match.evidence.push_back(
                    "Own b26/VS1a887, a313/VS2a381,3935/VS57cd,5291/VSb941 andda21/VS82e494 independently qualify32C,38or37T,700or696B, absent technique0, scene/object groups8/80or7/79 and native0xc01/0x580b0. Original C0/C4/C8/C12/C16/C36/C64 and all active R34/R38 remain source-owned; byte vertex coverage is distinct from thickness and later frame controls");
                if (inputs.anisotropy) {
                    original("native_anisotropy_words", (*inputs.anisotropy)[0]);
                    original("native_anisotropy_colour_words", (*inputs.anisotropy)[1]);
                    if (!texture("native_anisotropy_map", inputs.anisotropy_image, TextureView::native, failure)) {
                        return false;
                    }
                    match.evidence.push_back(
                        "Own b26 R52 at packet692 uses raw primary UV; C37 and C38 at500/516 preserve two directions, two smoothnesses and DV2+DV1*RGB. Qualified C38.w is exact0; no native thermal/frame diffuse colour is substituted. The separate negative-light response uses its own anisotropic roughness-input DV. Ordinary MRT1 RGB1 under ONE/INV_SRC1_COLOR fixes destination0 without removing primary vertex-coverage weighting");
                } else if (inputs.frame_weight_component) {
                    match.evidence.push_back(std::format(
                        "Own lens PS/VS uses global cb3[255].{} in both the vertex branch and final RGB/MRT1 products. Its C78/C79 feed an additional vertex scalar through unobserved cb3[7] into later native lighting. No per-material table declaration or reference-model request supplies those native frame values",
                        std::string_view("xyzw").substr(*inputs.frame_weight_component, 1)));
                    match.evidence.push_back(
                        "Own lens C0.bit12 reads R8.w at176; low-half times selected R38.B plus high-half reaches the complete layer/external phi chain. Positive film uses original source34/s2 at explicit LOD0 for view energy, Fresnel, light energy and opposite energy. Source33 RG/BA thickness interpolation, single DV, Beer and sequential coverage products remain independent of that sampling qualification");
                }
                if (inputs.front_only_lens) {
                    match.evidence.push_back(
                        "Own PS211/VS093c has no cb3[255] consumer. It retains front-only thickness Fresnel, RG/BA energy, film and view Beer; native MRT1 uses squared coverage before RGB delta multiplication, then negative loss and original FMin. C78/C79 and cb3[7] remain a separate native vertex/scene boundary, not a supplied frame multiplier");
                }
                match.notes.push_back(
                    "Only explicit authored/source-local/no-screen/no-external/uninstanced reference material policies are selected. Native scene/weather/SH/thermal replacements, later C4 consumers, full VS and complete material filtering remain partial; raw source fields and native pixels are retained without manufacturing frame rows");
                if (inputs.film_sampling && !native_film_lut(failure)) {
                    return false;
                }
                if (inputs.frame_weight_component) {
                    failure = Missing{"native_runtime_input_unavailable",
                        "native_weapon_lens_frame_inputs",
                        std::format(
                            "Own lens PS/VS requires observed global cb3[255].{}; the vertex visibility branch and final native RGB/MRT1 coefficients cannot be replaced by a preview constant. Active thin film additionally requires original source34 s2 bias and SRV mip/sRGB range",
                            std::string_view("xyzw").substr(*inputs.frame_weight_component, 1))};
                    return false;
                }
                // PS211 的双源 RGB loss 需要自身场景合成；b26 的普通 MRT1 为 RGB1，目的系数为零。
                instance.state.blend =
                    inputs.front_only_lens ? material::BlendMode::scene_composite : material::BlendMode::opaque;
                instance.state.depth = material::DepthMode::read_only;
                return true;
            }
            /// @brief 绑定独立核验 profile 的真实 source33、resource4.B 与 resource38；缺失时保留来源诊断。
            bool native_primary(BindingFailure &failure) {
                const bool weapon_height = instance.program == "packed_weapon_height_native";
                const bool optical_emission = instance.program == "packed_ga_optical_emission_native";
                if (optical_emission && !native_optical_emission_material(fields)) {
                    failure = Missing{"native_runtime_input_unavailable",
                        "native_optical_emission_inputs",
                        "This optical-emission PS requires its own full shader pair, technique, record and enabled base/extra/curve source inputs; no generic or alternate optical programme is substituted"};
                    return false;
                }
                const bool opaque_optical = instance.program == "packed_ga_variants_absorption_native" ||
                    instance.program == "packed_ga_variants_anisotropic_absorption_native";
                const bool single_premultiplied = instance.program == "packed_ga_variants_premultiplied_native";
                if (single_premultiplied && !native_single_premultiplied_material(fields)) {
                    failure = Missing{"native_runtime_input_unavailable",
                        "native_single_premultiplied_inputs",
                        "This identified single-premultiplied PS requires its own qualified shader pair, technique, packet and enabled original inputs. No opaque or legacy programme substitutes a different source branch"};
                    return false;
                }
                const bool optical_variants = instance.program == "packed_ga_variants_rgb_transparent_native" ||
                    instance.program == "packed_ga_variants_alpha_transparent_native" ||
                    instance.program == "packed_ga_variants_alpha_front_native" ||
                    instance.program == "packed_ga_variants_full_loss_native";
                if (opaque_optical && !native_primary_light_material(fields)) {
                    failure = Missing{"native_runtime_input_unavailable",
                        "native_opaque_optical_ga_inputs",
                        "This opaque optical PS requires its own complete VS and prepass, the active original angular and absorption inputs, and the dual-direction fields for an anisotropic source"};
                    return false;
                }
                if (optical_variants && !native_optical_variant_material(fields)) {
                    failure = Missing{"native_runtime_input_unavailable",
                        "native_optical_ga_variant_inputs",
                        "This identified optical GA PS requires its own qualified VS, source33/material-table39, packet, original images and ordinary output domain. No other field branch or legacy programme is substituted"};
                    return false;
                }
                const bool ga_variants = instance.program == "packed_ga_variants_native" ||
                    instance.program == "packed_ga_plain_beer_native" ||
                    instance.program == "packed_ga_variants_scatter_native" ||
                    instance.program == "packed_ga_variants_emission_native";
                if (ga_variants && !native_primary_light_material(fields)) {
                    failure = Missing{"native_runtime_input_unavailable",
                        "native_opaque_ga_variant_inputs",
                        "This identified opaque GA PS requires its own qualified VS/prepass, source33/material-table39, packet and enabled source inputs. The current source differs; no legacy programme or alternate field branch is substituted"};
                    return false;
                }
                if ((instance.program == "packed_weapon_height_native" ||
                        instance.program == "packed_height_variants_native" ||
                        instance.program == "packed_height_thinfilm_native" ||
                        instance.program == "packed_height_scatter_native" ||
                        instance.program == "packed_height_absorption_native") &&
                    !native_primary_light_material(fields)) {
                    failure = Missing{"native_runtime_input_unavailable",
                        "native_height_variant_profile",
                        "This identified height PS requires its own qualified VS, prepass, source9/source33 declarations and enabled source field branches. The current source differs; no legacy height programme or disabled layer is substituted"};
                    return false;
                }

                if (!native_energy_lut(failure)) {
                    return false;
                }
                std::optional<std::uint32_t> occlusion;
                diagnostics::Failure declaration;
                if (!native_primary_occlusion_image(fields, occlusion, declaration)) {
                    failure = declaration;
                    return false;
                }
                if (!texture("native_occlusion", occlusion, TextureView::linear, failure)) {
                    return false;
                }
                std::optional<std::uint32_t> screen_mask;
                if (!native_primary_screen_mask_image(fields, screen_mask, declaration)) {
                    failure = declaration;
                    return false;
                }
                if (screen_mask) {
                    if (!texture("native_screen_mask", screen_mask, TextureView::native, failure)) {
                        return false;
                    }
                }
                std::array<std::uint32_t, 4> angular_words;
                std::optional<std::uint32_t> angular_image;
                if (!native_primary_angular_inputs(fields, angular_words, angular_image, declaration)) {
                    failure = declaration;
                    return false;
                }
                if (!texture("native_angular_mask",
                        angular_image,
                        ga_variants || optical_variants || opaque_optical || single_premultiplied || optical_emission
                            ? TextureView::native
                            : TextureView::linear,
                        failure)) {
                    return false;
                }
                if (weapon_height && angular_image) {
                    instance.textures.at("native_angular_mask").view = TextureView::native;
                }
                integers("native_angular_words", angular_words);
                auto &match = *instance.matched;
                if (screen_mask) {
                    match.evidence.push_back(weapon_height
                            ? "Own PS82fc C36.bit31 without bit30 preloads its real R61 at648 on raw primary UV before the no-external-material output gate"
                            : "Own PS1b72 C36.bit31 without bit30 preloads original R61 at packet644 on raw primary UV before the no-screen-index AND. The original image is required, prepared and bound in its native view; no descriptor index or external screen material is fabricated");
                    match.notes.push_back(
                        "The explicit source-local/no-external-screen request retains the original false output branch. R61 source preparation is retained even though its sample does not affect this local response; original implicit sampler execution/filtering remains partial");
                }
                bool source_local_screen = false;
                const auto &surface = std::get<MaterialSurfaceConfiguration>(config);
                const bool distorted_variants = instance.program == "packed_distorted_variants_native";
                const bool pan_sh_layers = instance.program == "packed_blend_sh_pan_native";
                const bool multichannel_layers = instance.program == "packed_blend_multichannel_native";
                const bool secondary_layers = instance.program == "packed_blend_d307_native";
                const bool anisotropic_layers = instance.program == "packed_blend_d886_native";
                const bool layers3678 = instance.program == "packed_blend3678_native";
                const bool static_colour2_layers =
                    instance.program == "packed_blend_sh_native" || instance.program == "packed_blend37_native";
                const bool height_optical = instance.program == "packed_height_scatter_native" ||
                    instance.program == "packed_height_absorption_native";
                const bool height_film = instance.program == "packed_height_thinfilm_native";
                const bool height_variants =
                    instance.program == "packed_height_variants_native" || height_optical || height_film;
                const bool native_emission = instance.program == "packed_ga_native_emission" ||
                    instance.program == "packed_ga_native_emission_masked";
                const bool weapon_2649 = surface.pixel_shader == r_PS_WEAPON_2649;
                const bool external_material = surface.pixel_shader == r_PS_WEAPON || weapon_2649;
                const bool thin_c964 = surface.pixel_shader == r_PS_TRANSMISSION_C964;
                const bool thin_rgb = instance.program == "packed_ga_native_rgb_transparent";
                const bool thin_alpha = instance.program == "packed_ga_native_alpha_transparent";
                const bool thin_character = thin_rgb || thin_alpha;
                if (thin_alpha) {
                    // 原 ONE/INV_SRC_ALPHA 的标量背景响应由本模型显式组合，不重复固定函数混合。
                    instance.state.blend = material::BlendMode::scene_composite;
                }
                if ((weapon_height || optical_emission || single_premultiplied || optical_variants || opaque_optical ||
                        ga_variants || thin_c964 || thin_character || distorted_variants || height_variants ||
                        native_emission || weapon_2649 || multichannel_layers || secondary_layers ||
                        anisotropic_layers || layers3678 || static_colour2_layers || pan_sh_layers) &&
                    !reference_material_context(ReferenceMaterialRequestKind::source_local_no_screen, failure)) {
                    return false;
                }
                if ((weapon_height || optical_emission || single_premultiplied || optical_variants || opaque_optical ||
                        ga_variants || external_material || distorted_variants || height_variants || native_emission ||
                        multichannel_layers || secondary_layers || anisotropic_layers || layers3678 ||
                        static_colour2_layers || pan_sh_layers) &&
                    !reference_material_context(
                        ReferenceMaterialRequestKind::source_local_no_external_materials, failure)) {
                    return false;
                }
                const bool height_extended = instance.program == "packed_height_extended_native";
                const bool height_view = instance.program == "packed_height_view_native" || height_extended;
                const bool distorted = instance.program == "packed_distorted_native";
                if ((optical_emission || single_premultiplied || optical_variants || opaque_optical || ga_variants ||
                        height_view || height_variants || distorted || distorted_variants || native_emission ||
                        multichannel_layers || secondary_layers || pan_sh_layers) &&
                    !reference_shader_time(failure)) {
                    return false;
                }
                const bool height =
                    weapon_height || instance.program == "packed_height_native" || height_view || height_variants;
                if (weapon_height &&
                    !reference_material_context(ReferenceMaterialRequestKind::uninstanced_reference_flags, failure)) {
                    return false;
                }
                if ((optical_emission || single_premultiplied || optical_variants || opaque_optical || ga_variants ||
                        height || distorted || distorted_variants) &&
                    !reference_material_context(
                        ReferenceMaterialRequestKind::uninstanced_reference_defaults, failure)) {
                    return false;
                }
                if (distorted &&
                    !reference_material_context(ReferenceMaterialRequestKind::source_local_no_screen, failure)) {
                    return false;
                }
                const bool layered = instance.program == "packed_blend_native" ||
                    instance.program == "packed_blend_sh_native" || instance.program == "packed_blend37_native" ||
                    instance.program == "packed_blend3678_native" || multichannel_layers || secondary_layers ||
                    anisotropic_layers || pan_sh_layers || height || distorted || distorted_variants;
                if (layered && !reference_material_context(ReferenceMaterialRequestKind::authored_layers, failure)) {
                    return false;
                }
                if (optical_emission) {
                    NativeOpticalEmissionInputs inputs;
                    if (!native_optical_emission_inputs(fields, inputs, declaration)) {
                        failure = declaration;
                        return false;
                    }
                    integers("native_optical_controls", inputs.surface.controls);
                    integers("native_base_uv_control", inputs.surface.uv_control);
                    integers("native_surface0_tint_words", inputs.surface.tint);
                    integers("native_ga_optical_words", inputs.surface.optical);
                    integers("native_extra_controls", inputs.extra_words[0]);
                    integers("native_extra_tint0", inputs.extra_words[1]);
                    integers("native_extra_curve0_words", inputs.extra_words[2]);
                    scalar("face_oriented_normal", 0.f);
                    scalar("surface_emission_exposure", 1.f);
                    if (!texture("absorption", inputs.absorption_image, TextureView::native, failure) ||
                        !texture("native_extra_emission0", inputs.emission_image, TextureView::native, failure) ||
                        !texture("native_extra_curve0", inputs.curve_image, TextureView::native, failure)) {
                        return false;
                    }
                    match.evidence.push_back(
                        "Own de9043/VS1a4 and c394/VS74f independently qualify45/43C,43T,928/896B, absent technique0,6/79or78 arguments and native0xc01/0x28050 state. Raw C0/C4/C8/C12/C16/C36 retain own centred authored UV, normal/reflectance/byte tint, source33 RG/BA thickness energy, horizon and single-DV thickness-Fresnel front response");
                    match.evidence.push_back(
                        "Own final Sigma roots have only the view Beer comparison/exponent consumers; their delta reaches only scalar output alpha. Each wrapper fixes no back response and square-first coverage:1-dot(1+coverage squared*(Beer*viewEnergy-1),rounded one-third). Original vertex byte alpha remains distinct from thickness and later C4 luminance control");
                    match.evidence.push_back(
                        "Own first extra layer reads real R96/R99 at904/916 or872/884, C108/C110/C113 at548/564/612 or516/532/580 and original primary UV. Alpha-positive curve/mix and C108.bit0 local gain exposure precede the independent C36.y.bit0 final exposure of the complete mixture. No absent R94/R95 or disabled later layer is manufactured");
                    match.notes.push_back(
                        "Workbench shader seconds and exposure are explicit provider-prepared inputs, not observations of native clocks or CVars. Original s3 curve sampler/SRV and complete material filtering remain partial workbench sampling; source34 film s2 state is not borrowed. Native SH/lamp/scene, spectral/thermal modes, populated instance/screen/material rows and later C4 consumers remain outside the recovered local response; straight background transport is renderer policy");
                }
                if (opaque_optical) {
                    NativeOpaqueOpticalInputs inputs;
                    if (!native_opaque_optical_inputs(fields, inputs, declaration)) {
                        failure = declaration;
                        return false;
                    }
                    integers("native_optical_controls", inputs.surface.controls);
                    integers("native_base_uv_control", inputs.surface.uv_control);
                    integers("native_surface0_tint_words", inputs.surface.tint);
                    integers("native_ga_optical_words", inputs.surface.optical);
                    scalar("face_oriented_normal", 1.f);
                    scalar("surface_emission_exposure", 1.f);
                    if (!texture("absorption", inputs.absorption_image, TextureView::native, failure)) {
                        return false;
                    }
                    if (inputs.anisotropic) {
                        integer("native_optical_absorption_disabled", !inputs.absorption_image);
                        integers("native_anisotropy_words", inputs.anisotropy);
                        integers("native_anisotropy_colour_words", inputs.lobe_colour);
                        if (!texture("native_anisotropy_map", inputs.anisotropy_image, TextureView::native, failure)) {
                            return false;
                        }
                    }
                    if (inputs.secondary_colour) {
                        const auto &layer = *inputs.secondary_colour;
                        integers("native_secondary_colour_words", layer.surface);
                        integers("native_secondary_colour_coefficients", layer.coefficients);
                        integers("native_secondary_colour_tint", layer.tint);
                        integers("native_secondary_colour_uv", layer.uv);
                        if (!texture("layer_color", layer.colour_image, TextureView::native, failure) ||
                            !texture("surface_mask", layer.weight_image, TextureView::linear, failure)) {
                            return false;
                        }
                        match.evidence.push_back(layer.weight_image
                                ? "PS0251 C36.x bit7 selects R50 at720. Its red sample on primary UV multiplies the original vertex weight before the secondary UV R1 colour and reflectance fold. The original normal12 keeps the base normal and optical fields"
                                : "D280 C36.x bit11 selects the original authored colour0 layer with SECONDARY_TEXCOORDS and R1 at584. Its vertex byte weight drives RGB and reflectance interpolation; normal12 preserves the primary normal and opacity still comes from its own R12 depth input");
                    }
                    if (inputs.absorption_image) {
                        match.evidence.push_back(
                            "Own PS0251/VSbc92 and PS75ed/VSce2d independently qualify34or30C,38or37T,732or664B, groups7/64or63, own masked prepass and opaque raster0x800/blend0. Real R34 absorption and R38 optical mask remain required even though parsed configuration has no transmission member. Authored50-node colour UV and own static prepass R12 UV remain separate; byte alpha uses the existing strict128/255 cutoff");
                        match.evidence.push_back(inputs.anisotropic
                                ? "Own0251 reads R52 at724 using raw primary UV and native BC3_UNORM view. C37 gives common RG tangent direction, two distinct normal biases and two smoothnesses. Its two independently recovered DV values combine once as DV2+DV1*(C38.rgb+C38.w*Cd) before the single front response. Current qualified C38.w is exact0; nonzero native frame-colour contribution remains unavailable. The BA-energy Beer back response remains separate"
                                : "Own75ed independently matches the single-DV front, source33 BA energy and two-exponential Beer back response. R34 and C8 optical fields are not inferred from bit10 or a parsed transmission label");
                        if ((inputs.surface.controls[0] & 0x40000000u) != 0u) {
                            match.notes.push_back(
                                "This 0251 branch uses its own D6F5/8A96 depth pair. C36.x bit30 disables external material composition. C36.y bits3/4 use R29 and Source23 with C64 only in the native sensor output selected by Source68 or scene constants. The ordinary model reference retains the R34 and R52 lighting inputs");
                        }
                    } else if (surface.pixel_shader == rules::r_PS_MASKED_ANISOTROPIC_1F35) {
                        match.evidence.push_back(
                            "Own 1F35/C296 and D6F5/8A96 retain the 34C/38T/732B source and colour/depth argument groups. Its original shader uses R38 at704 and R52 at724. The declared R34 through R37 slots have no sample instruction and the native lighting uses the two front DV values and Source33 B/A");
                    } else {
                        match.evidence.push_back(
                            "Own D280/C296 colour24 and D6F5/8A96 depth0 qualify the original 34C/34T/716B record, "
                            "71/16 arguments and opaque colour state. Depth uses original R12 at628 and byte alpha. "
                            "Colour reads R52 at708 and C37/C38 at500/516, combines the two DV terms as "
                            "DV2 + DV1 * C38.rgb, and uses Source33 BA with its ordinary Fresnel response. "
                            "Original C0 disables material absorption");
                    }
                    match.notes.push_back(
                        "Explicit source-model authored time, no-screen/no-external and uninstanced reference requests bound the local optical response. Native scene/SH/thermal/material-instance replacements, original light-cap inputs and complete texture filtering are not observations or reconstructed defaults");
                }
                if (single_premultiplied) {
                    NativeSinglePremultipliedInputs inputs;
                    if (!native_single_premultiplied_inputs(fields, inputs, declaration)) {
                        failure = declaration;
                        return false;
                    }
                    integers("native_base_uv_control", inputs.uv_control);
                    integers("native_surface0_tint_words", inputs.tint_words);
                    integer("native_dual_source_coverage", surface.pixel_shader == r_PS_DUAL_SOURCE_0246);
                    scalar("face_oriented_normal", surface.two_sided ? 1.f : 0.f);
                    if (surface.pixel_shader == "0000000000000000") {
                        match.evidence.push_back(
                            "Own PS542/VSf6af separately qualifies30C/33T/648B, groups6/79, absent technique0, source33/material39 and raster0xc01/blend0x28050. Own R12 at564 multiplies original COLOR.x through928/5500 to the independently matched four-node output alpha9962; C4 control1357/5508 remains a distinct later scene producer. Required R38 at624 is a preload with no Beer/back consumer");
                    } else if (surface.pixel_shader == r_PS_PREMULTIPLIED_28A3) {
                        match.evidence.push_back(
                            "Own PS28a3/VSf6af qualifies 30C/33T/648B, groups6/78, absent technique0 and raster0xc01/blend0x28050. C0.x bit20 makes R12 at564 use the original strict greater-than 128/255 at %725 before multiplying vertex coverage at %728. The ordinary alpha at %9692 retains the original square and destination dot3. R38 at624 remains the program's original angular preload");
                    } else if (surface.pixel_shader == r_PS_PREMULTIPLIED_71EC) {
                        match.evidence.push_back(
                            "Own PS71ec/VSf6af qualifies 30C/33T/648B, groups6/79, absent technique0 and raster0xc01/blend0x28050. C0.x bit7 is clear and the base coverage retains the original vertex input. Ordinary alpha %9918 squares coverage, computes the complementary destination and reduces it with the original rounded dot3. R38 at624 retains its original preload");
                    } else if (surface.pixel_shader == r_PS_DUAL_SOURCE_0246) {
                        match.evidence.push_back(
                            "Own PS0246/VSf6af qualifies 30C/33T/648B, groups6/79, raster0xc01/blend0x580b0 and no technique0. Ordinary MRT1 RGB is coverage squared at %9959. The renderer packs this equal RGB destination coefficient into the workbench blend input while keeping the authored vertex coverage for source RGB");
                        match.notes.push_back(
                            "Native R29/C64 and Source23 feed the separate output selected by cb3[19].w and Source68. The workbench file-local colour does not reconstruct that sensor output or its per-draw fields");
                    } else if (surface.pixel_shader ==
                        "0000000000000000") {
                        match.evidence.push_back(
                            "Own PS429/VS1a4ce independently qualifies32C/33T/680B, groups6/79, absent technique0, source33/material39 and raster0xc01/blend0x28050. Own R12 at596 uses its authored50-node UV and original byte alpha; scalar10018 preserves1-dot((1-coverage squared).xxx, rounded one-third). R38 at656 supplies the actual AO/angular inputs without Beer/back response; C4 grid is1x1 and smoothness byte sum235 keeps the proved saturation domain");
                        match.notes.push_back(
                            "Own VS1a4ce extra t9 values have literal data ancestry only into IRRADZ_COMPFCT.w. The explicit source-model geometry/local-light request does not reconstruct that native row or complete VS; original colour/default markers and frame/scene boundaries remain separate");
                    } else if (surface.pixel_shader == r_PS_PREMULTIPLIED_A923) {
                        match.evidence.push_back(
                            "A923 and VS127 retain their original 32C/33T/680B record, original 6/79 colour arguments, absent technique0 and 0xc00/0x28050 state. R12@596 and the original vertex byte produce coverage. The ordinary alpha branch squares coverage at %10247 and uses the original dot3 normalization. R38@656 remains an original declared operand");
                        match.notes.push_back(
                            "The additional %5521 accumulator contributes only to the native Source68 or cb3[19].w and cb3[254].x selected output. The ordinary workbench request supplies the file-local colour and coverage branch");
                    } else {
                        match.evidence.push_back(
                            "Own PSf0b8/VS127 qualifies32/33/680B, absent technique0, groups6/79, source33/material39 and raster0xc00/blend0x28050. Own original COLOR.x and R12 at596 form primary coverage through932/1372/4848/5504, independently of later C4 control1361/5512. Own10237..10240 preserves1-dot(1-coverage squared, rounded one-third); R38 at656 is preloaded without a local Beer/back consumer");
                    }
                    match.evidence.push_back(
                        "Each own C12 raw RGB byte consumer retains rounded normalization, square, subtract-one/multiply-one/add-one and sampled-colour multiplication. Own C16 uses the independently matched50-node centred UV with explicit workbench seconds, rather than the legacy algebraically simplified UV or float tint projection");
                    match.notes.push_back(
                        "Only the independently qualified ordinary source-local/no-screen/no-external and uninstanced reference material is prepared. Native scene replacements, SH/lamps, C4 later frame control, full normal filtering and the original native clock remain partial; reference tangent-frame normalization and straight-delta background transport are workbench policies");
                }
                if (optical_variants) {
                    NativeOpticalVariantInputs inputs;
                    if (!native_optical_variant_inputs(fields, inputs, declaration)) {
                        failure = declaration;
                        return false;
                    }
                    if (inputs.screen_visibility_required) {
                        failure = Missing{"native_runtime_input_unavailable",
                            "native_screen_visibility_inputs",
                            "Own PSd1c reads source16/t16,space1 with cb3[68].yzw and the native screen coordinate before material evaluation; a set 8x4 tile bit discards the fragment. The current source-model request supplies neither that bitmap nor its actual addressing frame. The separate no-external-screen-material policy does not imply a zero bitmap"};
                        return false;
                    }
                    integers("native_optical_controls", inputs.controls);
                    integers("native_base_uv_control", inputs.uv_control);
                    integers("native_surface0_tint_words", inputs.tint);
                    integers("native_ga_optical_words", inputs.optical);
                    scalar("face_oriented_normal", surface.two_sided ? 1.f : 0.f);
                    scalar("surface_emission_exposure", 1.f);
                    if (instance.program == "packed_ga_variants_rgb_transparent_native") {
                        integer("native_square_destination_coverage", surface.pixel_shader == r_PS_OPTICAL_8AFF);
                    }
                    if (surface.pixel_shader == r_PS_OPTICAL_6D2F) {
                        match.evidence.push_back(
                            "Own PS6D2F/VSce2d uses 30C/37T/664B, 7/80 colour arguments, c01/28050 state and no technique0. R34 supplies the original Beer RGB, R38 supplies thickness and the material RGB keeps its native coverage weight. The final single target alpha is literal 1 under ONE/INV_SRC_ALPHA, giving zero destination contribution");
                        match.notes.push_back(
                            "The source-local reference retains the native material response with its own source images and Source33 energy. The original Source68 frame sensor, scene output, fog and full light integration remain separate inputs");
                    } else if (surface.pixel_shader == r_PS_OPTICAL_AD4B) {
                        match.evidence.push_back(
                            "Own PSAD4B/VS72e8 qualifies 30C/37T/664B, 6/79 original colour arguments and c00/28050. The raw R12 red times vertex coverage feeds the first product at %8446 and the second at %11284. The original rounded one-third reduction produces %11291; the ordinary alpha retains it. Native SV_IsFrontFace controls the orientation of the normal");
                        match.notes.push_back(
                            "The source-local branch retains R34 absorption, R38 thickness and Source33 energy. The alternative final alpha from the scene-dependent %13232 arm and its current inputs remain outside the ordinary model reference");
                    } else if (surface.pixel_shader == r_PS_OPTICAL_7615) {
                        match.evidence.push_back(
                            "Own PS7615/VS72e8 qualifies 30C/37T/664B, 6/79 colour arguments and c01/28050. C0 disables the R12 opacity branch and the original vertex coverage %6220 feeds %8440 and %11278. The rounded one-third reduction produces the ordinary scalar alpha at %11285. The single-sided original has no SV_IsFrontFace input");
                        match.notes.push_back(
                            "R34 absorption, R38 thickness and Source33 energy are required. The alternative final alpha at %13226 depends on current scene inputs outside the ordinary model reference");
                    } else if (surface.pixel_shader == r_PS_OPTICAL_8AFF) {
                        match.evidence.push_back(
                            "Own PS8AFF/VSf6af qualifies 30C/37T/664B, 6/79 colour arguments and c01/580b0, with no technique0. R34 supplies RGB absorption and actual R38 supplies the thickness and angular channels. The ordinary MRT1 uses %10465 to square original vertex coverage before multiplying the channel deltas at %10466, %10468 and %10470");
                        match.notes.push_back(
                            "The file-local response keeps the three destination coefficients and authored angular gain. Sensor-selected replacements of green and blue destination and their current scene inputs remain outside this model request");
                    } else if (instance.program == "packed_ga_variants_full_loss_native" &&
                        surface.pixel_shader == "2b4b8a0d972a8ddd") {
                        match.evidence.push_back(
                            "Own55e8/VS1a887 independently qualifies30C/37T/664B, groups8/80 and absent technique0. Own singleDV29, direct-roughness backDV, thickness Fresnel and RGBA source33 energy retain their original consumers. Only the explicit source-local ordinary branch selects MRT1 RGB1 and destination0/effective coverage1; the separate native special-scene output scalar is not reinterpreted as primary coverage. Original COLOR.x/raw byte3 remains canonical alpha and weights primary RGB once");
                    } else if (instance.program == "packed_ga_variants_full_loss_native") {
                        match.evidence.push_back(
                            "Own105c independently qualifies PS105c/VS5a30,32C/37T/696B and groups7/80. Every final native MRT1 RGB store is literal1 under ONE/INV_SRC1_COLOR, so the fixed wrapper publishes destination0 and effective coverage1. Original opacity still weights primary RGB and emission; viewBeer is not substituted as a destination coefficient");
                    } else if (surface.pixel_shader ==
                            "0000000000000000" ||
                        surface.pixel_shader == "0000000000000000") {
                        match.evidence.push_back(
                            "Own078f/VS1a4ce and6780/VS6eb independently retain their front-only, square-first scalar destination graph, original vertex/R12 coverage and respective32C/696B/groups6/79 or30C/664B/groups6/78. Own078f source8 RGB times C8.y packed halves supplies base emission; R0.bit17 and C36.y.bit0 are separate editable workbench-exposure consumers. Actual R0.bit17 is off and final C36.y.bit0 is on; no upper C8.z thermal scalar is relabelled as an instance gain");
                    } else if (surface.pixel_shader == r_PS_OPTICAL_7F2F) {
                        match.evidence.push_back(
                            "Own PS7f2f/VSf6af qualifies 30C/37T/664B, groups6/78, c01/28050 and absent technique0. R34 RGB feeds the original view Beer, R38 supplies thickness and R8 is multiplied by its original packed C8.y emission. The native alpha at %10237 squares vertex coverage before RGB destination loss and the rounded one-third reduction. Source C36.y is zero, so the final exposure branch is inactive");
                    } else if (surface.pixel_shader == r_PS_OPTICAL_69E8) {
                        match.evidence.push_back(
                            "69E8 and VS127 retain their original 32C/37T/696B record and 6/79 colour arguments. Original R34 supplies the three absorption channels for the view response. Coverage squared at %10787 multiplies the native RGB destination terms before %10795 reduces them. Ordinary direct lighting retains the front response");
                        match.notes.push_back(
                            "The additional %5997 accumulator modifies alpha only in the output selected by native Source68 or cb3[19].w and cb3[254].x. Those scene inputs remain outside the ordinary model reference");
                    } else if (surface.pixel_shader ==
                        "0000000000000000") {
                        match.evidence.push_back(
                            "Own040/VS127 independently qualify32C/37T/696B and exactC0/C36. All three clamped absorption channels feed only the view Beer/destination chain; none feeds the actual primary-light RGB sinks. The fixed front-only response preserves thickness Fresnel and squared-coverage scalar destination, not a fabricated negative-light Beer lobe");
                        match.notes.push_back(
                            "Own040 retains actual vertex alpha, face sign on the normal column, R34/R38 sources and original ONE/INV_SRC_ALPHA state. Source33's own declaration is preserved; workbench LOD0 and full native sampler/frame behavior remain distinct partial scopes");
                    } else {
                        match.evidence.push_back(
                            "Own8ee/2e9/d151/6f independently qualify full PS/VS,30/32C,37T,664/696B, groups6/78or79, absent technique0 and original raster/blend words. Raw C0/C4/C8/C12/C16/C36 retain authored centred UV, normal, byte tint, source33, absorptionR34 and only actually preloadedR38; original vertex alpha and enabledR12 remain primary coverage");
                        match.evidence.push_back(
                            "Own8ee/d151 retain scalar output alpha from their sequential view-delta coverage products, plus-one and rounded one-third dot, with Beer back response. Own2e9 keeps RGB MRT1 loss with its complementary destination coefficient. Own6f has front-only response, separately squared coverage and actual SV_IsFrontFace sign on the normal column; the three scalar programmes retain native ONE/INV_SRC_ALPHA premultiplied state");
                        match.evidence.push_back(
                            "Own d151 bit11 is clear and the independently traced reachable phi chain selects original thickness1/255, not1. Each original sampled image view is preserved; raw bit fields are not zeroed to manufacture that branch");
                    }
                    match.notes.push_back(
                        "Explicit source-local/no-screen/no-external and uninstanced requests select the recovered ordinary local output. Original C36 frame/sensor branches, including R29 in8ee/2e9/6f, are not claimed disabled or substituted as opacity. Native current clock, material instances, SH/lights/scene replacements, full filtering and refraction remain partial; path straight-delta background transport is workbench policy");
                }
                if (ga_variants) {
                    NativeGaVariantInputs inputs;
                    if (!native_ga_variant_inputs(fields, inputs, declaration)) {
                        failure = declaration;
                        return false;
                    }
                    if (instance.program == "packed_ga_plain_beer_native") {
                        match.evidence.push_back(
                            "Own PSe4e8/VS90a8 and PS7f11/VS7beb prepass retain37C/37T/776B, source33 and the exact original raster/C0/C36 words. Plain pow5 single-DV front and B/A lookup energy precede the independently matched negative-light Beer response. Original R34 at736 and R38 at752 remain separate; vertex alpha is the own VS literal1, not a missing colour-stream default");
                        match.notes.push_back(
                            "Original asset reference positions and normals are displayed by the explicit source-model request. Own VS90a8 native draw-controlled wave amplitude and conditional position/normal changes are not restored or assumed zero; native_displacement=false is not an inactivity proof. Native frame/instance, sampler state, SH/scene/light tails remain partial");
                    }
                    if (surface.pixel_shader == "0000000000000000") {
                        match.evidence.push_back(
                            "Own827/VS445 and PS75df/VS8a96 independently retain46C/40T/936B, exact C0/C36 and C108.w10411. Source R38 B/R preload does not create a local RGB scatter or thickness consumer: bit11/13 are preserved while native_ga_scatter remains false. The actual first extra emission uses R95 at904, R96 at908 and curve R99 at920 with separate local C108 exposure and final C36 exposure");
                    }
                    if (inputs.extra) {
                        const auto &extra = *inputs.extra;
                        integers("native_extra_controls", extra.controls);
                        integers("native_emission_controls", inputs.controls);
                        // 仅未消费的 ABI 槽写零；原字段不存在仍由 optional 保留，不制造 native 来源。
                        const std::array<std::uint32_t, 4> unused{};
                        integers("native_extra_transform", extra.transform.value_or(unused));
                        integers("native_extra_waves", extra.waves.value_or(unused));
                        integers("native_extra_disturbance_controls", extra.disturbance.value_or(unused));
                        instance.params.insert_or_assign(
                            "native_ga_extra_has_mask", std::vector<std::uint32_t>{extra.mask_image ? 1u : 0u});
                        instance.params.insert_or_assign("native_ga_extra_has_disturbance",
                            std::vector<std::uint32_t>{extra.disturbance_image ? 1u : 0u});
                        scalar("surface_emission_exposure", 1.f);
                        if (!texture("native_extra_mask", extra.mask_image, TextureView::native, failure) ||
                            !texture(
                                "native_extra_disturbance", extra.disturbance_image, TextureView::native, failure)) {
                            return false;
                        }
                        for (std::size_t layer = 0; layer < 2; ++layer) {
                            integers(std::format("native_extra_tint{}", layer), extra.tints[layer].value_or(unused));
                            integers(
                                std::format("native_extra_curve{}_words", layer), extra.curves[layer].value_or(unused));
                            if (!texture(std::format("native_extra_emission{}", layer),
                                    extra.emission_images[layer],
                                    TextureView::native,
                                    failure) ||
                                !texture(std::format("native_extra_curve{}", layer),
                                    extra.curve_images[layer],
                                    TextureView::native,
                                    failure)) {
                                return false;
                            }
                            if (extra.curve_images[layer]) {
                                auto &curve_sampler =
                                    instance.textures.at(std::format("native_extra_curve{}", layer)).sampler;
                                curve_sampler.address_u = material::Address::repeat;
                                curve_sampler.address_v = material::Address::repeat;
                                curve_sampler.address_w = material::Address::repeat;
                                curve_sampler.filter = material::Filter::linear;
                            }
                        }
                        match.evidence.push_back(
                            "Own076c/ceca/5efa independently retain C108 and their actual C109/110..117 declarations. Each active image96/97 alpha selects its own ordered emission mix, with source99/100 curves only under their own bits. Actual076c has R95 disturbance and first animated UV; ceca has only the first animated layer;5efa has rawUV layers, original baseE and no R94 declaration or read");
                        match.notes.push_back(
                            "C108.w.bit0 and C36.y.bit0 independently consume the explicit editable workbench exposure. Parallax/view-gain and sequence branches outside the qualified actual flags remain unavailable. Declared SRGB colour, mask and disturbance views are preserved; native full filtering and runtime frame state remain partial");
                    }
                    if (inputs.absorption_image &&
                        !texture("absorption", inputs.absorption_image, TextureView::native, failure)) {
                        return false;
                    }
                    integers("native_base_uv_control", inputs.uv_control);
                    integers("native_surface0_tint_words", inputs.tint);
                    integers("native_ga_optical_words", inputs.optical);
                    instance.params.insert_or_assign(
                        "native_ga_scatter", std::vector<std::uint32_t>{inputs.scatter ? 1u : 0u});
                    instance.params.insert_or_assign(
                        "face_oriented_normal", std::vector<float>{inputs.face_oriented ? 1.f : 0.f});
                    scalar("coverage_map_enabled", surface.opacity ? 1.f : 0.f);
                    match.evidence.push_back(
                        "Own full opaque GA PS/VS and prepass qualify their actual packet, source33 and material-table39 argument. The original base C0/C4/C8/C12/C16 words retain single-surface colour/normal/AO, centred authored-time UV and angular consumers. R1..3 x|y selects their actual inactive arms; no whole shader alias or zero replacement for unused author words is used");
                    match.evidence.push_back(inputs.scatter
                            ? "Own94f6/7b06 use independently matched two-exponential backweight with single-DV front response. Thickness comes from own C8.z at172 times the actual angular alpha; it is not the old scatter wrapper C4.w producer. Original R12 static prepass UV and native byte-alpha use the existing strict128/255 cutoff when enabled"
                            : "Each own PS independently retains the single-DV direct response and source33 energy lookup. R0.bit13 alone does not select a scatter model; actual652a has no two-exponential backweight consumer");
                    if (surface.pixel_shader == "0000000000000000") {
                        match.evidence.push_back(
                            "Own PSebe/VS8de qualifies37C/37T/776B, groups7/64 and opaque17df/28e7. R38 is independently bound at752. Its compiled base exposes only maskB and conditionalR for bit12/14/15; original bit10/11 do not produce Beer absorption or thickness. C8.z upper10-half belongs only to the inactive base emission branch; no unrelated optical image or coefficient is substituted");
                    }
                    match.notes.push_back(
                        "Source-model no-screen/no-external and uninstanced reference inputs plus editable shader-time are explicit workbench requests, not observations of native runtime arrays or clocks. Native SH/view/light tail, including the separately traced C78/C79 OBJECT_POSITION.w producer, thermal/scene/output modes and full filtering remain partial");
                }
                if (height_variants) {
                    NativeHeightVariantInputs inputs;
                    if (!native_height_variant_inputs(fields, inputs, declaration)) {
                        failure = declaration;
                        return false;
                    }
                    if (!inputs.integer_power_qualified) {
                        failure = Missing{"native_runtime_input_unavailable",
                            "native_height_integer_power_inputs",
                            "This authored height power is outside the currently qualified complete i32 conversion domain. Its native reference-threshold conversion endpoint is not established; no layer-zero or alternate power is substituted"};
                        return false;
                    }
                    if (height_film) {
                        std::array<std::array<std::uint32_t, 4>, 2> film;
                        if (!native_height_thin_film_words(fields, film, declaration)) {
                            failure = declaration;
                            return false;
                        }
                        if (!native_light || !native_light->film_lut || *native_light->film_lut >= images.size() ||
                            native_light->film_diagnostic) {
                            failure = Missing{native_light && native_light->film_diagnostic
                                    ? native_light->film_diagnostic->code
                                    : "required_input_missing",
                                "native_thin_film_sampling_inputs",
                                native_light && native_light->film_diagnostic
                                    ? native_light->film_diagnostic->message
                                    : "This own thin-film PS requires its retained source34 image, original view mip range and independently supplied s2 sampler bias"};
                            return false;
                        }
                        // 仅已建立的图像和采样资格可到达发布点；当前 reader 保留明确采样缺口。
                        integers("native_film0_words", film[0]);
                        integers("native_film1_words", film[1]);
                        if (!texture("ff24_thin_film", native_light->film_lut, TextureView::native, failure)) {
                            return false;
                        }
                    }
                    integers("native_height_variant_controls", inputs.controls);
                    instance.params.insert_or_assign(
                        "face_oriented_normal", std::vector<float>{inputs.face_oriented ? 1.f : 0.f});
                    scalar("coverage_map_enabled", surface.opacity ? 1.f : 0.f);
                    scalar("surface_emission_exposure", 1);
                    if (height_optical) {
                        NativeHeightOpticalInputs optical;
                        if (!native_height_optical_inputs(fields, optical, declaration)) {
                            failure = declaration;
                            return false;
                        }
                        if (optical.secondary_frame &&
                            !reference_material_context(
                                ReferenceMaterialRequestKind::secondary_vertex_defaults, failure)) {
                            return false;
                        }
                        // 仅显式缺流请求供应原 VS 的 packed 默认值；未启用的路径只填未消费 ABI0。
                        instance.params.emplace("native_height_secondary_frame_word",
                            std::vector<std::uint32_t>{optical.secondary_frame ? 0xff8080ffu : 0u});
                        instance.params.emplace(
                            "native_height_beer", std::vector<std::uint32_t>{optical.beer ? 1u : 0u});
                        for (std::size_t layer = 0; layer < optical.words.size(); ++layer) {
                            integers(std::format("native_optical{}_words", layer), optical.words[layer]);
                            if (!texture(std::format("native_height_absorption{}", layer),
                                    optical.absorption_images[layer],
                                    TextureView::native,
                                    failure)) {
                                return false;
                            }
                        }
                        floats("native_height_reference_emission_gains", std::array<double, 3>{0, 0, 0});
                    } else {
                        floats("native_height_reference_emission_gains", std::array<double, 2>{0, 0});
                    }
                }
                const bool premultiplied_basic = instance.program == "packed_ga_native_premultiplied_basic";
                const bool premultiplied =
                    instance.program == "packed_ga_native_premultiplied" || premultiplied_basic || single_premultiplied;
                const bool sh_transparent = instance.program == "packed_ga_native_sh_transparent" || thin_character;
                const bool transparent = instance.program == "packed_ga_native_transparent" || sh_transparent;
                const bool absorption = instance.program == "packed_ga_native_absorption";
                if (premultiplied || transparent || layered || native_emission || optical_emission) {
                    std::array<std::uint32_t, 4> original_surface;
                    if (!native_primary_surface_words(fields, original_surface, declaration)) {
                        failure = declaration;
                        return false;
                    }
                    // 既有预乘/透明配置只投影 UV；原始启用位仍须来自本材质 resource0。
                    instance.params.insert_or_assign(
                        "surface0_words", std::vector<std::uint32_t>(original_surface.begin(), original_surface.end()));
                }
                if (native_emission) {
                    NativeEmissionPrimaryInputs inputs;
                    if (!native_emission_primary_inputs(fields, inputs, declaration)) {
                        failure = declaration;
                        return false;
                    }
                    integers("native_extra_controls", inputs.extra_controls);
                    integers("native_emission_controls", inputs.surface_controls);
                    if (!texture("native_extra_mask", inputs.mask_image, TextureView::native, failure)) {
                        return false;
                    }
                    for (std::size_t i = 0; i < inputs.emission_images.size(); ++i) {
                        if (!inputs.emission_images[i]) {
                            continue;
                        }
                        if (!inputs.tints[i]) {
                            failure = diagnostics::Failure{
                                "invalid_content", "Native emission tint is absent for an active source image"};
                            return false;
                        }
                        integers(std::format("native_extra_tint{}", i), *inputs.tints[i]);
                        if (!texture(std::format("native_extra_emission{}", i),
                                inputs.emission_images[i],
                                TextureView::native,
                                failure)) {
                            return false;
                        }
                    }
                    if (inputs.animated_transform) {
                        integers("native_extra_transform", *inputs.animated_transform);
                        integers("native_extra_waves", *inputs.animated_waves);
                    }
                    if (inputs.disturbance_controls) {
                        integers("native_extra_disturbance_words", *inputs.disturbance_controls);
                        if (!texture(
                                "native_extra_disturbance", inputs.disturbance_image, TextureView::native, failure)) {
                            return false;
                        }
                    }
                    match.evidence.push_back(instance.program == "packed_ga_native_emission"
                            ? "Own PSc52d/VS445 independently qualifies45C/40T/916B, tech24groups7/64 and originalprepass. Its C108/C110/C111/C112 and R94/R96 retain the actual one-layer animatedUV and15-node extra mix; no C109 or second-layer word is fabricated"
                            : "Own PS57dc/VS404 independently qualifies46C/41T/936B, tech24groups7/64 and originalmasked prepass. C109/R95 preserve their own18-node disturbance; separate C110/R96 and C114/R97 retain the two15-node alpha mixes and its independent opacity/vertex-alpha clip coverage");
                    match.evidence.push_back(
                        "Own1192/1194 base coverage is literal1 and the explicit source-local request preserves its5621/5681 then6277/6337 no-service phi arms. Masked opacity/vertex alpha independently controls the originalcutout admission, not an invented continuous primary-light gain; no currentdraw or framecoverage value is fabricated");
                    match.evidence.push_back(
                        "Each source independently retains its rawC4 RGBF0/normal/gloss, original29-node bit-sqrt DV, integer-bit Fresnel, actualsource33/s2 energy and resource4.B horizon. Source108 gain multiplies only its extra layers; source36.y bit0 applies separately after all extra mixes and the unconditionalR94.R mask");
                    match.notes.push_back(
                        "Shader time and emission exposure are explicit editable workbench inputs re-prepared from the source. Native arbitrary clock/current exposure, perdraw prefix, populatedscreen/external materials, SH/scene/fog/thermal, lamps and complete filtering remain partial; disabled curve/third-layer paths are not admitted by this profile");
                }
                if (weapon_2649) {
                    match.evidence.push_back(
                        "Own PS2649/VS c61d and the original PS17df or PS7d2058 depth pair qualify the 30C/33T/648B static source. PS7d2058 writes the draw identifier and packed geometric normal without a material lookup. The ordinary output keeps alpha zero and the opaque blend state");
                    match.evidence.push_back(
                        "PS2649 omits the separate per-draw halfRGB transform of PS1b72. The verified C36 words leave R29 and final emission exposure inactive. The source-local rendering retains the original base reflectance, angular inputs and Source33 light response");
                    if (!surface.normal) {
                        match.evidence.push_back(
                            "C0.x bit5 is clear. The original base response uses the geometric normal and smoothness 0.35 without the R4 binding");
                    }
                    if (surface.emission) {
                        match.evidence.push_back(
                            "C0.x bit6 enables R8 at 548. The three original packed C8.y coefficients multiply the sampled R8 RGB. Bit17 is clear so the intrinsic emission excludes native exposure");
                    }
                    match.notes.push_back(
                        "The explicit source-local model request excludes native external material and screen replacement. Frame scene, filtering, and complete game lighting remain partial");
                } else if (external_material) {
                    match.evidence.push_back(
                        "Native PS1b72/VS c61d independently qualifies the actual character material30/33/648B record, groups7/65, source33/s2 and resource38 at624. Its own34-node normal decoder, raw reflectance,29-node single DV, RGBF0, Fresnel, LUT and angular consumers retain their source producers");
                    match.evidence.push_back(
                        "The separately encoded v2 source-local request excludes external per-draw material replacements. Original761/766/771 false arms preserve all15 source-base fields through3408/4656/5904; native160B flags and324B records are not fabricated. An independent no-external-screen policy preserves the own6076/6724 no-service phi arms. Own2169 coverage remains literal1 and is distinct from the later2175 C4 control");
                    match.notes.push_back(
                        "Only the source-authored static base and local primary response are prepared. Populated external material tables, per-draw halfRGB/emission, native scene/thermal substitutions, lamps/SH and complete derivative/filter inputs remain partial; oldrequestv1 and older model contexts do not grant the new material policy");
                }
                if (layered) {
                    NativeLayeredPrimaryInputs inputs;
                    if (!native_layered_primary_inputs(fields, inputs, declaration)) {
                        failure = declaration;
                        return false;
                    }
                    integers("native_base_uv_control", inputs.base_uv_control);
                    if (anisotropic_layers) {
                        NativeAnisotropicPrimaryInputs anisotropic;
                        if (!native_anisotropic_primary_inputs(fields, anisotropic, declaration)) {
                            failure = declaration;
                            return false;
                        }
                        integers("native_anisotropy_words", anisotropic.words);
                        if (!texture("native_anisotropy_map", anisotropic.image, TextureView::native, failure)) {
                            return false;
                        }
                        scalar("coverage_map_enabled", 0.f);
                        match.evidence.push_back(
                            "Own PSd886/VS8d7 qualifies33C/34T/700B, groups7/64 and opaque7d2058/c804. Original R52 at692 supplies RG direction, B strength and A normal bias; raw float2 C37 at500 enters two independent normalizations and its own anisotropic direct denominator. Its static colour2/normal4 first layer retains R50 and byteRGB; disabled colour keeps original literals");
                        match.notes.push_back(
                            "Only explicit authored source-local reference is prepared. Current1x1 sequence and zero UV velocities require no invented native clock. Original material images and source33 remain required. Workbench tangent frame and primary lights are explicit reference inputs; native VS interpolation, SH/highlight, frame/scene replacements and complete filters remain partial");
                    }
                    if (secondary_layers) {
                        if (inputs.secondary_frame &&
                            !reference_material_context(
                                ReferenceMaterialRequestKind::secondary_vertex_defaults, failure)) {
                            return false;
                        }
                        instance.params.emplace("native_secondary_frame_word",
                            std::vector<std::uint32_t>{inputs.secondary_frame ? 0xff8080ffu : 0u});
                        scalar("coverage_map_enabled", 1.f);
                        match.evidence.push_back(
                            "Own PSd307/VS906e qualifies30C/37T/664B, groups7/63, source33, R50 at656 and angular38..41 at640..652. Original byteRGB times R50, first mode0 and second colour0/normal4 layers preserve their own UV, producers and enable bits. Own SV_IsFrontFace sign orients the normal column");
                        match.notes.push_back(
                            "Explicit authored source-local reference and workbench time are required. Enabled bit18 independently requires v5 model/everyusingSurface source-absent markers and all extra offsetsFFFFFFFF; own VS absent UV copies packed primary UV and decodes the raw FF8080FF frame before two dot2 consumers. This is not identity or an observed runtime row. Own4cd/8a96 depth uses R12 red times original alpha with strict128/255 workbench coverage; native scene/frame replacements, dither and complete filtering remain partial");
                    }
                    if (static_colour2_layers) {
                        scalar("coverage_map_enabled", surface.opacity ? 1.f : 0.f);
                        match.evidence.push_back(instance.program == "packed_blend_sh_native"
                                ? "Own PSf854/VS404 independently qualifies32C/33T/680B and source33. Its exact static first colour2/normal4 layer preserves sourceR50/byteRGB, disabled-colour RGB1/F0, original raw tint words and source-selected sampled-mask or bit21-constant angular consumer while retaining the native R38 preload. Own0d84/8a96 masked coverage uses R12red times original vertexalpha; separately qualified opaque2650/c804 has no coverage sample or alpha multiplier"
                                : "Own PS46ea/VS8de independently qualifies37C/33T/760B and source33. All8241 original instructions and360blocks match077 after31texture addresses and oneC64 relocation; its independently admitted one or three colour2/normal4 layers retain independent R50 RGB/byteRGB weights, static UVs, normalXY/minAO/rationalG and base colour/reflectance carry. Ownf8b5/28e7 prepass has no opacity sample");
                        match.notes.push_back(
                            "Only explicit source-local authored layers, no screen/external substitutions and original asset reference geometry are requested. Static source transforms require no fabricated current native clock. Native instance/frame/dither/thermal/SH/scene/lamp and complete filtering remain partial; reference geometry is not a claim that native draw-controlled position/normal waves are inactive");
                    }
                    if (pan_sh_layers) {
                        // R50 保留原图声明的 sRGB / UNORM 视图；只替换 view，不改变既有图像和采样器。
                        instance.textures.at("surface_mask").view = TextureView::native;
                        scalar("coverage_map_enabled", 0.f);
                        match.evidence.push_back(
                            "Own F854/VS404 opaque2650/c804 preserves32C/33T/680B and source33. Exact first colour0/normal8 uses original R50.R times vertexR, then continuous R13 red at600 before the1/255 skip. Original layer colour/reflection interpolation, normal addition, minAO and linear smoothness have independent own source roots; base angular is carried and original R39 preload remains declared");
                        match.notes.push_back(
                            "R17.z38000000 supplies authored V velocity0.5. The existing explicit workbench shader-time request drives the original milliseconds/frac/centred transform; no native current clock is invented. Layer opacity is only a local mixing weight, not opaque output coverage. Native SH/thermal/scene/instance/lamp and complete sampling remain partial");
                    }
                    if (layers3678) {
                        scalar("coverage_map_enabled", surface.opacity ? 1.f : 0.f);
                        match.evidence.push_back(surface.opacity
                                ? "Own PS3678/VSdec131 qualifies37C/33T/760B and actual masked37 prepass7f11/7beb. R38/R39 at736/740 retain independent angular preloads. The exact active colour1/normal8 layer preserves multiplied colour, base reflectance, added normalXY, minAO and linear smoothness with separate enable bits"
                                : "Own PS3678/VSdec131 opaque static first layer retains R50 at752 times original byteRGB, disabled-colour RGB1/F0 literals, colour2 and normal4 addedXY/minAO/rationalG. Ownc959/28e7 opaque prepass declares no opacity sample, and the inactive layer angular branch creates no R39 sample");
                        match.notes.push_back(surface.opacity
                                ? "Explicit source-local authored reference excludes screen/external replacements. Static source UV uses no invented shader clock. Own prepass VS alpha is literal1; R12 red at676 uses raw prepass UV and deterministic strict128/255 workbench coverage. Native frame dither/fade, instance replacements, SH/thermal/scene/lamp inputs and complete filtering remain partial"
                                : "Only explicit source-local authored layers and asset reference positions/normals are previewed. The native wave amplitude comes from a runtime draw word, not this material packet or the native_displacement marker. Conditional position and normal waves are not applied or assumed zero. Native frame/instance, SH/thermal/scene/lamp and complete sampling remain partial");
                    }
                    if (multichannel_layers) {
                        scalar("coverage_map_enabled", surface.opacity ? 1.f : 0.f);
                        integer("native_multichannel_dual_roughness", inputs.dual_roughness);
                        if (inputs.dual_roughness) {
                            match.evidence.push_back(
                                "Own D1F6/445 and 17DF/C804 qualify the 32C/37T/696B source and retain C36.x bit11, its colour0/normal8 fold, original R5 and declared angular reads. Front response uses smoothness times 0.8 for Source33 B/A and primary DV, and saturate(smoothness times 1.46) for the second DV");
                            match.notes.push_back(
                                "This opaque reference uses original model geometry and retained authored fields. Native draw row dithering, cluster light response and current scene inputs remain separate");
                        } else {
                            match.evidence.push_back(
                                "Own PS6461/VS445 separately qualifies32C/37T/696B, source33, resource50 at688 and angular38..41 at672..684. Original colour0/2 and normal0/4 modes, independent enable bits, optional colour literals and all four raw UV transforms retain this shader's own producers");
                            match.notes.push_back(
                                "The explicit source-local authored reference and workbench shader-time select the retained local layer branch. The own0043/8a96 masked prepass uses original R12 red, static prepass UV and VS alpha with deterministic strict128/255 coverage; native frame dither/fade, instance replacements, scene/SH/lamp inputs and complete filtering remain partial. This color PS has no native front-face sign input");
                        }
                    }
                    for (std::size_t i = 0; i < inputs.tints.size(); ++i) {
                        integers(std::format("native_surface{}_tint_words", i), inputs.tints[i]);
                    }
                    for (std::size_t i = 0; i < inputs.coefficients.size(); ++i) {
                        integers(std::format("native_surface{}_coefficients", i + 1), inputs.coefficients[i]);
                        if (!texture(std::format("native_surface{}_angular_mask", i + 1),
                                inputs.angular_images[i],
                                weapon_height ? TextureView::native : TextureView::linear,
                                failure)) {
                            return false;
                        }
                    }
                    match.evidence.push_back(
                        "The actual FF24 character composition requests authored reference materials and preserves that policy in ff24.model/2, independently of geometry reference_pose_only. The separately frozen vertex-material policy requests the original VS absent-colour default only for verified source absence. Original instance tint/UV selector false arms choose C13..15 and resource1..3.w; no native160B row or zero flags are fabricated. Legacy and standalone contexts remain unavailable");
                    match.evidence.push_back(
                        "Each independently qualified layer profile retains raw resource4..7 and resource12..15 tint bytes; no projected colour/smoothness coefficients replace their original multiply/add and byte-square order. Source RGB/resource50 weights retain the layer's own mode and independent bit22 normal, bit23 occlusion, bit24 smoothness and bit14 angular consumers before the shared native primary response");
                    if (distorted_variants) {
                        NativeDistortedPrimaryInputs original;
                        if (!native_distorted_primary_inputs(fields, original, declaration)) {
                            failure = declaration;
                            return false;
                        }
                        integers("native_distorted_controls", original.controls);
                        scalar("coverage_map_enabled", surface.opacity ? 1.f : 0.f);
                        instance.params.insert_or_assign("native_distorted_extra_enabled",
                            std::vector<std::uint32_t>{original.extra_words ? 1u : 0u});
                        // 两个原始 PS 的 C36.y.bit0 都独立控制最终 E；额外发光另有 C108.w.bit0。
                        // 明示工作台初始倍率；不声称已观测原生 cb3[4].x。
                        scalar("surface_emission_exposure", 1);
                        if (original.extra_words) {
                            integers("native_distorted_extra_gain", (*original.extra_words)[0]);
                            integers("native_distorted_extra_tint", (*original.extra_words)[1]);
                            integers("native_distorted_extra_curve", (*original.extra_words)[2]);
                            if (!texture(
                                    "native_extra_emission", original.extra_emission, TextureView::native, failure) ||
                                !texture("native_extra_curve", original.extra_curve, TextureView::native, failure)) {
                                return false;
                            }
                            // 原 PS 使用固定 s3：native state9 -> min/mag linear、UVW repeat。
                            // 曲线用 SampleLevel0；不把动态 s7..10 的完整过滤策略冒作已恢复。
                            auto &curve_sampler = instance.textures.at("native_extra_curve").sampler;
                            curve_sampler.address_u = material::Address::repeat;
                            curve_sampler.address_v = material::Address::repeat;
                            curve_sampler.address_w = material::Address::repeat;
                            curve_sampler.filter = material::Filter::linear;
                        } else {
                            match.notes.push_back(
                                "Own PS4c05/VS8a96 masked prepass retains its source R12 alpha image, raw static UV and strict greater-than128/255 coverage as the deterministic workbench branch. Native cb3[30].w stochastic dither and frame-dependent thresholds are not supplied or observed");
                        }
                        match.evidence.push_back(
                            "Own PSdc608/VSc296 and PS1c1ce/VS652 independently qualify their34/38/732B and47/40/948B records, tech24groups7/64 and source33/s2. Disturbance resource20 at660/868 uses original resource52 seconds; base and added-layer UV preserve their distinct subtraction/addition ordering. Native byte colour, own mode0 versus colour1/normal8 folds, prepass opacity and source96-alpha extra emission remain separate consumers");
                        match.notes.push_back(
                            "Explicit source-model v4 time, authored source layers, no external/screen substitutions and native-uninstanced reference inputs are reconstructed workbench requests. Both own final C36.y.bit0 consumers retain the raw bit and use the required editable workbench exposure. PS1c1ce independently applies C108.w.bit0 to the extra-emission gain before that final consumer. Neither input is a native CVar observation. Native populated rows, thermal/SH/scene/lamp inputs and complete filtering remain partial");
                    }
                    if (distorted) {
                        match.evidence.push_back(
                            "Own PS571/VS652 independently qualifies34constant/34texture/716B, tech24groups7/64 and exactsource9/source33. Originalmask50 at708 and nativecolourbyte0/1/2 weights feed owncolour2,33node normal4 and42node mode0 graphs. SourceR38..41 are692..704, independently of the077 packet");
                        match.evidence.push_back(
                            "OriginalC52 directseconds pan precedes RG*2-1 disturbance. Ownbase retains disturbance*strength then subtract0.5 then addsourceUV; each ownlayer retains sourceUV+disturbance*strength then subtract0.5. Centredscale and originalfractional millisecond angular/pan operations follow their separate source orders. preview_material_time_seconds is an explicitly requested editable workbench value, not a nativeclock default");
                    } else if (height_extended) {
                        match.evidence.push_back(
                            "Own PS2439 independently retains1x1 sequence selectors, centred UV transform, active original half2 pan and explicit workbench time. Its own mask/colour2/normal4/mode0, view and diffuse-only additional-response nodes are equal at independently verified source boundaries; no native VS/draw or current clock is aliased");
                    } else if (height_view) {
                        match.evidence.push_back(
                            "Own PS3ceb retains1x1 source sequence selectors, original centred UV scale/rotation, active half2 pan and explicit workbench shader-time. Layer2 mode0 and layer3 normal4 keep separate colour, normal, AO, smoothness, angular and additional diffuse scalar consumers; original geometry-normal/view weighting precedes the cutoff. No native current clock, arbitrary wrap helper or populated instance record is fabricated");
                    } else if (height_optical) {
                        match.evidence.push_back(
                            "Own55b2/7fa/ae18 independently retain their actual5a30 VS, masked prepass, source9/source33 and32constant packet. Each actual mode0/normal4 layer preserves byte RGB/mask weights, own timeUV, rawC8..11 optical coefficients and resource34..41 declarations; bit12thinfilm is excluded by its actual off source flags");
                    } else if (height_variants) {
                        match.evidence.push_back(
                            "Own c64f/ed88/99e2 independently qualify their colour/depth PS/VS, tech24 source9 and source33, packet layouts and enabled layer modes. Original centred timeUV, byte RGB/resource50 weights, separate colour0/2 and normal0/4 folds retain the actual consumers; no native draw or current clock is inferred");
                    } else if (!distorted_variants) {
                        match.evidence.push_back(
                            "Each enabled resource16..19 has zero angular/pan velocities and half2(1,1) centred scale; its own resource4..7 sequence grid is1x1. The static UV expression retains its centred transform; no surface_time default, native clock or instance frame is supplied. Every enabled resource38..41 coarse preload retains its original image and lease even when a local coefficient is zero");
                    }
                }
                if (distorted) {
                    std::array<std::uint32_t, 4> controls;
                    if (!native_primary_scatter_controls(fields, controls, declaration)) {
                        failure = declaration;
                        return false;
                    }
                    integers("native_distortion_controls", controls);
                    scalar("native_distorted_reference_emission_gain", 0);
                    scalar("surface_emission_exposure", 1);
                    match.evidence.push_back(
                        "BaseE retains originalC8.y packedhalf coefficients times its actualimage; ownPS571 has no row+52 basegain. SourceR1/R2 emissionbits areoff and their unconditional+76/+100 producers are dead at every retained Econsumer. Only enabledR3 uses its ownrow+124 gain before sourceimage, followed by the originalmode0 Efold; no160B runtime row is fabricated");
                    match.evidence.push_back(
                        "OwnR0.bit17 and C36.y.bit0 separately selectcb3[4].x at their originallocal/final Econsumers. surface_emission_exposure is an explicit editable workbench multiplier; the actualnative cb3 exposure is unobserved. Coverage1266 remainsliteral1 through its own no-screen phi; C4 latercontrol is not a primarygain");
                    match.notes.push_back(
                        "Only ownsource-local mask/layer/UV and primaryresponse use these explicitworkbench time/exposure and independently requested layer3 initialscalar. Nativearbitrary clock wrap/floor, populatedinstance rows, perdrawRGB/emission prefix, temperature/thermal/scene and lamp/SH/filter inputs remain partial; oldcontexts and standalone do not gain time or scalar policies");
                }
                if (height) {
                    floats("native_height_reference_thresholds", std::array<double, 4>{0, 0, 0, 0});
                    if (weapon_height) {
                        std::array<std::uint32_t, 4> controls;
                        if (!native_primary_scatter_controls(fields, controls, declaration)) {
                            failure = declaration;
                            return false;
                        }
                        integers("native_weapon_height_controls", controls);
                        scalar("native_height_reference_third_emission_gain", 0.f);
                        scalar("surface_emission_exposure", 1.f);
                        instance.textures.at("surface_mask").view = TextureView::native;
                        match.evidence.push_back(
                            "Own PS82fc/ VSc61d qualifies30C/34T/652B, tech24groups7/65, opaque17df/c804 depth and original source9/source33. Four original R51 curves retain C4..7.w, thresholds16/20/24/28 and ordered dot4. R1/R2 runtime Camo enables independently require the explicit initial Source9 flags reference; only that request selects their file-zero carry. Third weight uses original R50.B times canonical byte2 only under own R3.y bit2; its other arm is literal1. Its separate bit16 remap and curve cross-suppression are closed by actual original words");
                        match.evidence.push_back(
                            "Own third colour0/normal0 or normal8 preserves separate colour/normal/AO/smoothness/angular and emission consumers. Only the independently requested uninstanced reference scalar at row+124 is0; no160B instance row, native draw index or runtime source data is manufactured. Optional R61 at648 remains an independently required original preload under its own C36 gate");
                        match.notes.push_back(
                            "Only explicit authored, source-local no-screen/no-external and uninstanced reference requests select this response. Native populated rows, thermal/frame/SH/lamp/tiled-light filtering, exact original sampler and complete VS execution remain partial. Workbench final emission exposure is separate from the reference row gain");
                        match.notes.push_back(
                            "Own17df depth PS still selects a160B source9 row through native draw index27 and reads row+12.byte0 for its screen-random discard. This preview uses asset reference geometry and its separately qualified main-colour opaque coverage; the independent +4 flags marker supplies neither that depth byte nor the current native draw index");
                    } else if (height_optical) {
                        match.evidence.push_back(
                            "Own55b2 has its independently matched two-exponential SSS backweight and split-smoothness dualDV. Own7fa/ae18 have their separately matched Beer, backroughness, reflected-view halfvector and backresponse, with the actual front dualDV. Absorption stays unclamped through each original mode0 interpolation or normal4 addition and only then uses127; rawthickness andscatter weights remain independent");
                        match.notes.push_back(
                            "Only explicit source-model v4 time, authored/no-screen/no-external scope and uninstanced reference thresholds/gains76/100/124 are supplied. Native populated rows, frame/thermal/SH/lamp/filter services remain partial. Enabled secondary UV/frame requires model+everyusingSurface v5 source-absent markers and original extra offsetsFFFFFFFF. OwnVS absentUV copies original packedprimaryUV; its rawFF8080FF normalframe is decoded by the exact original byte multiply/subtract before its two dot2 consumers. Older colour-only snapshots and present extra streams remain unavailable");
                    } else if (height_variants) {
                        match.evidence.push_back(
                            "Explicit model v4 source-local, authored-layer and uninstanced reference requests provide only actual height thresholds and enabled +76/+100 emission gains. Masked prepasses retain their independently checked R12 image/static UV and strict128/255 workbench cutoff; native stochastic threshold and populated scene overrides remain unavailable");
                        match.notes.push_back(
                            "Only the defined fptosi domain is executable. Native frame/SH/lamp/thermal and complete filtering remain partial; source-local time and exposure are explicit workbench inputs, not observations of current native state");
                    } else if (height_view) {
                        std::array<std::uint32_t, 4> controls;
                        if (!native_primary_scatter_controls(fields, controls, declaration)) {
                            failure = declaration;
                            return false;
                        }
                        integers("native_height_view_controls", controls);
                        // 明示工作台倍率；两个原生曝光消费者均不声称观测到 cb3[4].x。
                        scalar("surface_emission_exposure", 1);
                        floats("native_height_reference_emission_gains", std::array<double, 2>{0, 0});
                        if (height_extended) {
                            match.evidence.push_back(
                                "Own PS2439/VS8de independently qualifies37/34/764B and tech24groups7/64, exact source9/source33 and the actual prepass VS28e/PSf8b. All8578 own SSA nodes and379 control terminators are independently compared;32 texture addresses and the separate C64 address retain their own packet producers. This independent programme shares the proven numerical source, not the PS identity or record");
                            match.evidence.push_back(
                                "Own t9space1 row+12 is decoded as unsigned byte1 timesf32(0x3c010204), with endpoints0->0,127->1,254->2 and255->2.007874. The independently requested initial uninstanced material state makes the four finite C40/41/42.w and C43.x amplitudes zero; no native draw amount,160B row or packed current state is synthesized");
                            match.notes.push_back(
                                "Finite reference inputs therefore have zero positional wave offset, but the native true path still normalizes its geometric normal. Its separate draw-byte amount and exact native VS normalization/interpolation are not observed. The workbench independently normalizes skinned and world vertex normals, then preserves their interpolated raw_world_normal for the recovered height-view bit-rsqrt; this is an explicit reference-geometry boundary, not whole-VS equivalence");
                        } else {
                            match.evidence.push_back(
                                "Own PS3ceb/VS445 independently qualifies32/34/684B and tech24groups7/64, original source33 and exact source9 declaration0603090009000701. Own t9space1 consumers select thresholds24/28 and separate emission gains100/124 from the proven uninstanced reference initialization. Own height/view, mask, normal4 and additional diffuse-only response are independently qualified; old preview threshold and implicit surface_time values are not published");
                        }
                        match.evidence.push_back(
                            "Own layer1 colour2 and normal4 retain separate bit4/5/22/23/24 weights, original mask.R times native vertex byte0 and the unordered-less cutoff. Its no-colour branch keeps literal RGB1 and F0 asfloat(0x3d11e05f); mode2 retains base reflectance and emission. Base emission uses own C8.y packed halves and source image without a row+52 gain. Own R0.bit17 and C36.y.bit0 apply the explicit workbench exposure at separate local and final consumers");
                        match.notes.push_back(
                            "The original raw geometric normal, workbench view and explicit shader-time supply the recovered local source branch. Current native clock transformation, populated instance rows, scene/thermal/SH, native filtering and complete frame replacement retain their separate boundaries");
                    } else {
                        scalar("native_height_reference_first_emission_gain", 0);
                        scalar("native_height_reference_emission_gain", 0);
                        match.evidence.push_back(
                            "Native PS9f7c/VS445 independently qualifies32/34/684B,tech24groups7/64, own source33/s2, exact source9 and height resource51 at676. Each own R1/R2.y bit0false selects its t9space1 row+20/24; width/power come from original C5/C6.w at128/144. Original division by zero, DXIL SaturateNaN-to-zero, bit exponent and unordered-less1/255 layer cutoff are retained");
                        match.evidence.push_back(
                            "Private requestv3 independently selects the proven native uninstanced reference initial material scalars. CPU56e1740 zero-initializes160B row0,56e6ca0 copies count*160,5443080 uploads that buffer,5720c30 publishes codeBuffer9 and57e0b40 retains descriptor index9. Only height scalars and independently enabled first/second layer emission gains76/100 are reconstructed; no160B row or current native draw index is created");
                        match.notes.push_back(
                            "Only the independently qualified static mode0 height layer and local primary response use these explicit reference defaults. WGV threshold selection, other layer modes, dynamic populated instance rows, time, scene lamp/SH/filter inputs remain partial; oldrequestv1/v2, standalone and unscoped contexts do not gain this policy");
                    }
                }
                if (absorption) {
                    std::optional<std::uint32_t> absorption_image;
                    if (!native_primary_absorption_image(fields, absorption_image, declaration)) {
                        failure = declaration;
                        return false;
                    }
                    if (!texture("absorption", absorption_image, TextureView::native, failure)) {
                        return false;
                    }
                    match.evidence.push_back(
                        "Native PSc445/VS5a30 separately qualifies 32/37/696B, groups7/64 and active resource34 at packet656/resource38 at packet672; opposite-normal Beer absorption and reflected-view half-vector DV are independent from the305/d11 exponential scattering law");
                }
                if (transparent || absorption) {
                    std::array<std::uint32_t, 4> absorption_words;
                    if (!native_primary_absorption_words(fields, absorption_words, declaration)) {
                        failure = declaration;
                        return false;
                    }
                    integers("native_absorption_words", absorption_words);
                }
                if (thin_character) {
                    match.evidence.push_back(thin_rgb
                            ? "Own PS5192/VS53e independently qualifies32/37/696B and tech24groups6/79. All631 CFG blocks and12775 actual producer/consumer values agree with the qualified numerical thin core at the separately proved non-face-oriented normal boundary; full source/packet/coverage edges are retained"
                            : "Own PS0855/VS53e independently qualifies32/37/696B and tech24groups6/79. Its10032-value primary/view graph and494 control blocks retain the original thin response; its independent1974-value coverage graph and296 controls preserve actual producers without a scalar boundary");
                    match.evidence.push_back(thin_alpha
                            ? "Own11423..11430 sequential coverage products, RGB plus-one, rounded one-third dot and one-minus-dot select a fixed scalar background coefficient. This wrapper never substitutes the RGB-MRT output or an editable selector"
                            : "Own11433..11438 retains sequential coverage products and independent RGB-MRT loss. This profile does not inherit the other PS's scalar-alpha projection or face sign");
                    match.evidence.push_back(
                        "Original source-local/no-external-screen policy selects only proved no-service phi arms; actual VS53e source colours or its independently requested absent-colour default retain the rounded byte multiply. No native draw index, screen table or populated instance record is fabricated");
                    match.notes.push_back(
                        "Only the source-authored reference material and recovered local front/back/Beer/LUT response are prepared. Native per-draw prefix, populated screen/scene/fog/thermal/SH, lamp cap/width and complete filtering remain partial; ray straight-delta transport is renderer policy");
                } else if (thin_c964) {
                    match.evidence.push_back(
                        "Native PSc964/VS53e725 independently qualifies its actual character32/37/696B record, tech24groups6/79, resource34 at656, resource38 at672 and the original resource8.z half at172. Own vertex coverage105->926->1469->5522->6265 reaches the primary10562..10572 sinks, independently of thickness4634");
                    match.evidence.push_back(
                        "The explicit source-local/no-external-screen policy preserves all25 own per-draw/frame no-service phi lanes. Own VS absent-colour material values require the separately frozen Surface2 reference policy; preparedRGBA uses the original rounded byte multiply. Native draw149, frame407 and GPU colour-base publication are not fabricated");
                    match.evidence.push_back(
                        "Own thin integer-bit Fresnel, source33 RG/BA energy, post-bit6 local-colour/backroughness and reflected-view Beer/DV graphs independently equal the shared numerical response. This wrapper fixes back response and sequential destination coverage products; native11459/61/63 multiply coverage by the earlier8600..8602 product, while47df retains its own square-first order");
                    match.notes.push_back(
                        "Only the source-authored static reference material and recovered local optical response are prepared. Native SH/scene/thermal/frame overrides, populated screen services, lamps and complete filtering remain partial; straight-delta transport is renderer policy");
                } else if (sh_transparent) {
                    match.evidence.push_back(
                        "Native PSa796/VS53e725 independently qualifies 32/37/696B, tech24 groups6/79, resource34 at packet656 and resource38 at packet672; thickness is its own raw resource8.z half at packet172, distinct from vertex coverage");
                    match.evidence.push_back(
                        "Own thickness-squared integer-bit Fresnel and source33 RG/BA mixture feed front energy and the opposite-normal Beer/reflected-view DV response; only this wrapper publishes the fixed back-response capability, while PS47df explicitly keeps it disabled");
                    match.notes.push_back(
                        "Native a796 local response retains its own packet and enabled material inputs. Native SH, scene/fog, later exposure and frame overrides remain partial; ray straight-delta background transport is renderer policy");
                } else if (transparent) {
                    match.evidence.push_back(
                        "Native PS47df/VS093c independently qualifies 32/37/696B, tech24 groups7/79, source33 RG/BA interpolation and integer-bit Fresnel exponent driven by thickness squared; primary vertex coverage remains a separate value chain");
                    match.notes.push_back(
                        "Native transparent local response retains resource34 at packet656, original byte-squared tint, log2 times negative-ln2 then packed-half absorption, and native source33 numerical energy. Later scene/fog/SH and frame overrides remain partial; ray straight-delta background transport is renderer policy");
                }
                if (premultiplied_basic) {
                    match.evidence.push_back(
                        "Native PSd4fa/VS1a4 independently qualifies 32/33/680B, tech24 groups6/79, source33 and a single29-node bit-sqrt DV at the original smoothness; it does not use PS309's0.8/1.46 lobe producers or its dual-DV correction");
                    match.evidence.push_back(
                        "Its own opacity resource12 at596 multiplies original vertex alpha; the entire coverage phi chain reaches primary accumulators and the original1-dot(1-coverage squared,1/3) output alpha. Resource36 bit28 alpha override, bit7 colour mask and nonlinear/threshold alpha branches are excluded from this qualification; its original resource16 has zero angular/pan velocity and unit centred scale, and resource4 has a1x1 sequence, so no preview time replaces a native frame input");
                    match.notes.push_back(
                        "PSd4fa C4 luminance control is consumed by the later scene/exposure phase, independently of primary coverage. Native per-draw/frame replacements and irradiance/highlight inputs remain partial; ray straight-delta background transport is renderer policy");
                } else if (premultiplied && !single_premultiplied) {
                    match.evidence.push_back(
                        "Native PS309/VS127 separately qualifies tech24 argument groups6/79, raw resource0 flags, 0.8/1.46 smoothness lobes and the ordered dual-DV correction; primary coverage and native ONE/INV_SRC_ALPHA alpha are retained independently of later C4 gain");
                    match.notes.push_back(
                        "PS309 C4 luminance control is consumed by its later scene/exposure phase. Native frame overrides and that later scene phase remain partial; ray straight-delta background transport is renderer policy, not native refraction");
                }
                match.evidence.push_back(
                    "FF24 independently qualified PS/VS source33 LUT with fixed s2 linear/clamp at LOD0, RGB F0, bit-sqrt DV, integer-bit Fresnel and resource4.B horizon");
                match.evidence.push_back(
                    "Native resource4 raw words retain colour-A reflectance and normal-R smoothness byte multiply/add before f32(0x3b808080), and normal G/A strength from the same original low-rounded coefficient; legacy packed programme projections are unchanged");
                if (!premultiplied && !transparent && !surface.vertex_alpha && !surface.opacity) {
                    match.evidence.push_back(
                        "Native opaque primary-light accumulator scalar traces independently to literal-one base coverage; resource4 low-byte luminance control reaches a separate later frame/scene branch and is not a local direct-light multiplier");
                }
                if (surface.pixel_shader == r_PS_MULTICHANNEL) {
                    match.evidence.push_back(
                        "Native PS6461/VS445 separately qualifies 32/37/696B and tech24 groups7/64; resource4 is at564 and the original resource38 preload at672. Its complete instruction and CFG comparison preserves the independent six trailing descriptor addresses and the same-block phi renaming; raw C4 normal/reflectance, coverage, single-DV, Fresnel and angular consumers retain their actual source chains");
                }
                if (surface.pixel_shader == r_PS37_SH) {
                    match.evidence.push_back(
                        "Native PS3678/VSdec131 independently qualifies37/33/760B, groups7/64 and source33; all8419 native instructions and368 control blocks retain their actual producers after31 texture-descriptor relocations and the separate resource64 relocation. Resource4 is at644 and resource38 at736; the original double-sided normal sign, raw C4 and local single-DV/angular response are retained. Conditional resource64 at580 reaches the later native thermal phase, not a primary-light factor");
                    if (surface.native_displacement) {
                        match.notes.push_back(layers3678
                                ? "The retained native_displacement marker identifies the own reference prepass. Actual VS wave amplitude is runtime draw word2 bits16..23 divided by254; its positive branch modifies both positions and normals using original C39..43. The workbench explicitly displays source reference geometry, not native amplitude0 or a restored runtime wave"
                                : "This source enables native vertex displacement; its original resource39..43 words remain in source fields, while the workbench reference geometry does not restore that displacement or its native frame inputs");
                    }
                }
                if (surface.pixel_shader == r_PS_PROP_BASE) {
                    match.evidence.push_back(
                        "Native PS9bf/VS865 separately qualifies 30/33/648B and tech24 groups7/63; resource4 is at packet532 and the original coarse resource38 preload at624. Its own RGB F0, single bit-sqrt DV, bit-Fresnel, B/A source33 energy and angular consumer are independently equal at actual source boundaries");
                    match.notes.push_back(
                        "This local PS9bf base response excludes enabled iridescence/coat, native smoothness remapping, the alternate colour-tint branch, opacity and extra layers. Native per-draw/scene replacements and later C4 luminance consumption remain partial; no constant-count or programme-name alias selects the source");
                }
                if (instance.program == "packed_ga_native_scatter" || absorption || sh_transparent) {
                    std::array<std::uint32_t, 4> controls;
                    if (!native_primary_scatter_controls(fields, controls, declaration)) {
                        failure = declaration;
                        return false;
                    }
                    if (surface.pixel_shader == r_PS_SH_F9 && !(controls[0] & 1073741824u)) {
                        if (!reference_material_context(
                                ReferenceMaterialRequestKind::source_local_no_screen, failure)) {
                            return false;
                        }
                        source_local_screen = true;
                    }
                    integers("native_scatter_controls", controls);
                    if (instance.program == "packed_ga_native_scatter") {
                        std::array<std::uint32_t, 4> optical_words;
                        if (!native_primary_absorption_words(fields, optical_words, declaration)) {
                            failure = declaration;
                            return false;
                        }
                        integers("native_absorption_words", optical_words);
                        match.evidence.push_back(
                            "Native305/d11/f9b thickness half is resource8.z at packet172, independently traced through the actual buffer address and raw word; enabled bit11 multiplies that half by resource38.A before the original1/255 floor");
                        integer("native_scatter_dual_roughness",
                            surface.pixel_shader == r_PS_CHANNEL_ATLAS || surface.pixel_shader == r_PS_SH_F9);
                    }
                    if (sh_transparent) {
                        match.evidence.push_back(thin_character
                                ? "Own thin back roughness consumes its original post-resource36.x-bit6 local-colour phi, independently from thickness/coverage; source33 RG/BA and resource8.z/38.A retain their actual producers"
                                : thin_c964
                                ? "Native c964 own back roughness consumes its post-resource36.x-bit6 resource38 colour. Current sourcebit13 is clear, leaving its local colour zero; required resource38 alpha still feeds own thickness, and no diffuse-colour factor is added to the back accumulator"
                                : "Native a796 back roughness luma consumes the post-resource36.x-bit6 resource38-colour phi; native Beer thickness and thin-layer RG/BA source33 energy retain their own producers, with no diffuse-colour factor added to the back accumulator");
                    } else if (absorption) {
                        match.evidence.push_back(
                            "Native back DV uses its own roughness: saturate((1-smoothness)*(f32(4.7037506103515625)*F0.g+f32(0.427946001291275))+dot(post-resource36.x-bit6 resource38 colour,luminance)); Beer uses native packed-half thickness/absNdotL and source33 opposite-normal B/A energy without an invented diffuse-colour multiplier");
                    } else {
                        match.evidence.push_back(
                            "Native local scattering uses resource38 RGB/G, packet+108 byte16 times2/255, resource38 A times the packed-half thickness, the original two exponentials, and source33 opposite-normal energy; d11/f9b independently retain 0.8/1.46 smoothness lobes and its ordered DV mixture");
                    }
                }
                if (surface.pixel_shader == r_PS_SH_F9) {
                    match.evidence.push_back(
                        "Native PSf9b/VS5a30 independently qualifies 32/33/680B, groups7/64, its own unconditional0.8/1.46 smoothness producers,59-node dual-DV and44-node two-exponential back weight; resource38 at656 and resource8.z at172 retain their actual source chains");
                    if (source_local_screen) {
                        match.evidence.push_back(
                            "Actual resource36.x bit30 and bit31 are clear. A separately encoded source-local/no-external-screen-materials reference request selects the original4293/4997 no-service phi arms; normal, colour, reflectance, coverage, smoothness and optical lanes retain their original local producers. No draw119,65535 sentinel, frame-grid bits or screen pixels are fabricated; the unconditional dual-roughness/scattering response is unchanged");
                        match.notes.push_back(
                            "This is an explicit workbench source-local material request, independent from tint/UV and vertex defaults. Native populated per-draw/frame screen services and other instance/scene replacements remain unavailable");
                    } else {
                        match.evidence.push_back(
                            "Native resource36.x bit30 closes the actual per-draw screen branch; it does not select dual roughness. This profile has no channel-atlas input and does not borrow d11 reference-zero eligibility");
                    }
                }
                if ((surface.uv_words[0] & 16384u) && (angular_words[2] >> 24u)) {
                    match.evidence.push_back(std::format(
                        "Native local angular term uses surface0 bit14, resource38.R at packet+{} or bit21 constant, packet+108 high byte /255, and the original integer-bit (1-VH)^5 response with diffuse-normalized colour",
                        surface.texture_start +
                            (surface.pixel_shader == r_PS_EXTRA || surface.pixel_shader == r_PS_MULTICHANNEL ||
                                        surface.pixel_shader == r_PS_SH_TRANSMISSION || thin_character
                                    ? 124
                                    : 108)));
                }
                if (surface.uv_words[0] & (4096u | 32768u)) {
                    match.notes.push_back(
                        "Declared native iridescence/coat branches remain partial; no disabled optical branch is treated as an active material limitation");
                }
                match.notes.push_back(
                    "Resource4 low-byte luminance control and its original conditional replacements remain in raw fields; their native frame/scene consumption is outside this local-light response");
                match.notes.push_back(
                    "Native lamp cap/width, SH, scene overrides and frame radiance are not restored. Each own original source33 sampler declaration remains in source fields; workbench sampling uses the retained single-mip LUT at explicit LOD0. Complete material sampling and dynamic filter/frame overrides remain partial");
                return true;
            }
            bool texture(
                std::string name, std::optional<std::uint32_t> slot, TextureView view, BindingFailure &failure) {
                if (!slot) {
                    return true;
                }
                const auto found =
                    std::ranges::find(this->source.texture_slots, *slot, &asset::MaterialTextureSlot::index);
                if (found != this->source.texture_slots.end() && found->diagnostic) {
                    failure = Missing{found->diagnostic->code,
                        "texture",
                        std::format("{} (native slot {}): ", name, *slot) + found->diagnostic->message};
                    return false;
                }
                if (found == this->source.texture_slots.end() || !found->image ||
                    *found->image >= this->images.size()) {
                    failure = Missing{"required_input_missing",
                        "texture",
                        localization::message(
                            "message.material-instance.image_is_absent_from_the_material_s_appearance", {name})};
                    return false;
                }
                instance.textures.emplace(std::move(name), material::TextureRef{*found->image, view, {}});
                return true;
            }
            template<class Range> void floats(std::string name, const Range &values) {
                instance.params.emplace(std::move(name), std::vector<float>(values.begin(), values.end()));
            }
            template<class Range> void integers(std::string name, const Range &values) {
                instance.params.emplace(std::move(name), std::vector<std::uint32_t>(values.begin(), values.end()));
            }
            void scalar(std::string name, float value) {
                instance.params.emplace(std::move(name), std::vector<float>{value});
            }
            void integer(std::string name, bool value) {
                instance.params.emplace(std::move(name), std::vector<std::uint32_t>{value ? 1u : 0u});
            }
            bool emission(const std::string &prefix,
                const std::optional<MaterialEmission> &e,
                BindingFailure &operation_failure) {
                if (!e.has_value()) {
                    return true;
                }
                const auto &image_field = e->image;
                if (!texture(prefix + "emission", image_field, TextureView::native, operation_failure)) {
                    return false;
                }

                const auto &coefficients_field = e->coefficients;
                floats(prefix + "emission_coefficients", coefficients_field);

                const auto &exposed_field = e->exposed;
                const auto read_4 = static_cast<bool>(exposed_field);
                scalar(prefix + "emission_exposed", read_4 ? 1.f : 0.f);

                return true;
            }
            bool transmit(const std::optional<MaterialTransmission> &t, BindingFailure &operation_failure) {
                const auto &image_field = t->image;
                if (!texture("absorption", image_field, TextureView::native, operation_failure)) {
                    return false;
                }

                const auto &coverage_field = t->coverage;
                if (!texture("coverage", coverage_field, TextureView::native, operation_failure)) {
                    return false;
                }

                const auto &thickness_field = t->thickness;
                const auto &thickness = thickness_field;
                if (thickness.has_value()) {
                    if (!texture("thickness_map", thickness->image, TextureView::native, operation_failure)) {
                        return false;
                    }
                }
                scalar("transmission_enabled", 1.f);
                const auto &factor_field = t->factor;
                const auto read_6 = static_cast<float>(factor_field);
                scalar("absorption_factor", read_6);
                scalar("thickness", 1.f / 255.f);
                float thickness_factor = 1.f;
                if (thickness.has_value()) {
                    const auto read_8 = static_cast<float>(thickness->factor);
                    thickness_factor = read_8;
                }
                scalar("thickness_map_enabled", !thickness.has_value() ? 0.f : 1.f);
                scalar("thickness_factor", thickness_factor);
                const auto &read_9 = t->coverage;
                scalar("coverage_map_enabled", !read_9.has_value() ? 0.f : 1.f);
                const auto &tint_field = t->tint;
                floats("absorption_tint", tint_field);

                const auto &layer_field = t->layer;
                const auto &layer = layer_field;
                scalar("layer_enabled", !layer.has_value() ? 0.f : 1.f);
                if (!layer.has_value()) {
                    return true;
                }
                const auto &color_field = layer->color;
                if (!texture("layer_color", color_field, TextureView::native, operation_failure)) {
                    return false;
                }

                const auto &normal_field = layer->normal;
                if (!texture("layer_normal", normal_field, TextureView::linear, operation_failure)) {
                    return false;
                }

                const auto &absorption_field = layer->absorption;
                if (!texture("layer_absorption", absorption_field, TextureView::native, operation_failure)) {
                    return false;
                }

                const auto &read_15 = layer->thickness;
                const auto &read_16 = read_15.image;
                if (!texture("layer_thickness", read_16, TextureView::native, operation_failure)) {
                    return false;
                }

                const auto &read_17 = layer->tint;
                floats("layer_tint", read_17);

                const auto &absorption_tint_field = layer->absorption_tint;
                floats("layer_absorption_tint", absorption_tint_field);

                const auto &read_19_normal_strength = layer->normal_strength;
                const auto read_20_normal_strength = static_cast<float>(read_19_normal_strength);
                scalar(std::string("layer_") + "normal_strength", read_20_normal_strength);

                const auto &read_19_smoothness_scale = layer->smoothness_scale;
                const auto read_20_smoothness_scale = static_cast<float>(read_19_smoothness_scale);
                scalar(std::string("layer_") + "smoothness_scale", read_20_smoothness_scale);

                const auto &read_19_smoothness_bias = layer->smoothness_bias;
                const auto read_20_smoothness_bias = static_cast<float>(read_19_smoothness_bias);
                scalar(std::string("layer_") + "smoothness_bias", read_20_smoothness_bias);

                const auto &read_19_reflectance_scale = layer->reflectance_scale;
                const auto read_20_reflectance_scale = static_cast<float>(read_19_reflectance_scale);
                scalar(std::string("layer_") + "reflectance_scale", read_20_reflectance_scale);

                const auto &read_19_reflectance_bias = layer->reflectance_bias;
                const auto read_20_reflectance_bias = static_cast<float>(read_19_reflectance_bias);
                scalar(std::string("layer_") + "reflectance_bias", read_20_reflectance_bias);

                const auto &read_19_absorption_factor = layer->absorption_factor;
                const auto read_20_absorption_factor = static_cast<float>(read_19_absorption_factor);
                scalar(std::string("layer_") + "absorption_factor", read_20_absorption_factor);

                const auto &read_21 = layer->thickness;
                const auto &read_22 = read_21.factor;
                const auto read_23 = static_cast<float>(read_22);
                scalar("layer_thickness_factor", read_23);

                return true;
            }
            bool evidence(const std::string &pixel, BindingFailure &operation_failure);
            /**
             * @brief 只对提供方核验且禁止动画变形的参考姿态使用原生零通道分支。
             * @note 原生无动画树路径清零 DObj 通道数组；动态姿态和独立材质均不能借用该值。
             * 原生 PS 仍无条件采样 resource53/54，因此两张声明图像的来源诊断必须保留。
             */
            bool reference_channels(BindingFailure &failure) {
                const auto unavailable = [&]() {
                    failure = Missing{"native_runtime_input_unavailable",
                        "mayhem_channels",
                        "The channel-atlas zero-weight branch requires an FF24 model with verified bind pose and reference-pose-only native surfaces. Independent material and dynamic deformation have no verified MAYHEM weights"};
                    return false;
                };
                if (!model || model->model.payload.provider_id != "native" ||
                    model->model.payload.format != "ff24.model" ||
                    (model->model.payload.version != 1 && model->model.payload.version != 2) ||
                    !model->model.skeleton || !model->model.skeleton->bind_pose_verified) {
                    return unavailable();
                }
                bool found = false;
                for (const auto &slot : model->slots) {
                    if (slot.material != model->material) {
                        continue;
                    }
                    for (const auto &mesh : model->model.meshes) {
                        if (mesh.material_slot != slot.slot) {
                            continue;
                        }
                        found = true;
                        if (!mesh.skin || !mesh.skin->reference_pose_only ||
                            mesh.skin->reference_pose_only->reason != "unsupported_deformation") {
                            return unavailable();
                        }
                        model_geometry::SurfaceSnapshot record;
                        diagnostics::Failure read_failure;
                        std::uint16_t flags;
                        if (!model_geometry::mesh_record(mesh, record, read_failure) ||
                            !model_geometry::u16(record.header, 0, flags, read_failure)) {
                            failure = read_failure;
                            return false;
                        }
                        // 本次已证 XSurface bit7 的每顶点通道路径；bit8 的其它缓存布置尚未准入。
                        if ((flags & 0x180) != 0x80 || !(flags & 2)) {
                            return unavailable();
                        }
                    }
                }
                if (!found) {
                    return unavailable();
                }
                std::array<std::uint32_t, 2> atlas;
                if (diagnostics::Failure read_failure; !channel_atlas_images(fields, atlas, read_failure)) {
                    failure = read_failure;
                    return false;
                }
                for (const auto native_slot : atlas) {
                    const auto slot =
                        std::ranges::find(source.texture_slots, native_slot, &asset::MaterialTextureSlot::index);
                    if (slot != source.texture_slots.end() && slot->diagnostic) {
                        failure = Missing{slot->diagnostic->code, "channel_atlas_images", slot->diagnostic->message};
                        return false;
                    }
                    if (slot == source.texture_slots.end() || !slot->image || *slot->image >= images.size()) {
                        failure = Missing{"required_input_missing",
                            "channel_atlas_images",
                            "The native channel-atlas image source is absent"};
                        return false;
                    }
                    const auto &image = images[*slot->image];
                    const auto &diagnostic = image.diagnostic ? image.diagnostic : image.description.diagnostic;
                    if (diagnostic) {
                        failure = Missing{diagnostic->code, "channel_atlas_images", diagnostic->message};
                        return false;
                    }
                }
                return true;
            }
            bool secondary_frame(BindingFailure &operation_failure) {
                if (secondary_qualified) {
                    return true;
                }
                if (!this->model) {
                    operation_failure = Missing{"required_input_missing",
                        "secondary_vertex_inputs",
                        qcodex::localization::message(
                            "message.material-instance.secondary_frame_fallback_requires_an_actual_model_and_native_vertex_records")};
                    return false;
                }
                bool found = false;
                for (const auto &slot : this->model->slots) {
                    if (slot.material == this->model->material) {
                        for (const auto &mesh : this->model->model.meshes) {
                            if (mesh.material_slot == slot.slot) {
                                found = true;
                                bool checked_value;
                                if (diagnostics::Failure checked_failure;
                                    !no_extra_vertex_streams(mesh, checked_value, checked_failure)) {
                                    operation_failure = checked_failure;
                                    return false;
                                }
                                if (!checked_value) {
                                    operation_failure = Missing{"material_input_unsupported",
                                        "secondary_vertex_inputs",
                                        localization::message(
                                            "message.material-instance.model_surface_has_present_unrecovered_secondary_uv_frame_streams")};
                                    return false;
                                }
                            }
                        }
                    }
                }

                if (!found) {
                    operation_failure = Missing{"required_input_missing",
                        "secondary_vertex_inputs",
                        qcodex::localization::message(
                            "message.material-instance.no_actual_model_surface_uses_the_requested_material")};
                    return false;
                }
                secondary_qualified = true;

                return true;
            }
            const MaterialSnapshot &fields;
            const asset::MaterialData &source;
            std::span<const asset::MaterialImage> images;
            const MaterialConfiguration &config;
            const ModelMaterialSource *model;
            const MaterialNativeLightInputs *native_light;
            bool secondary_qualified = false;
        };
        bool Binding::evidence(const std::string &pixel, BindingFailure &operation_failure) {
            const auto *selected_configuration = std::get_if<MaterialSurfaceConfiguration>(&this->config);
            if (!selected_configuration) {
                operation_failure = diagnostics::Failure{
                    "invalid_content", "Material configuration kind differs from its selected algorithm"};
                return false;
            }
            const auto &source_config = *selected_configuration;

            auto &info = *instance.matched;
            const auto &texture_start_field = source_config.texture_start;
            const auto start = static_cast<std::size_t>(texture_start_field);
            info.evidence = {qcodex::localization::message("message.material-instance.native_color_ps", {pixel}),
                qcodex::localization::message(
                    "message.material-instance.gpu_layout_color_normal_coefficients_100_tint_228", {start, start + 16}),
                qcodex::localization::message(
                    "message.material-instance.original_raster_blend_fields_136_144_are_qualified_before_binding_color_a_encodes")};
            info.notes.clear();
            if (instance.program != "packed_weapon_lens_native" &&
                instance.program != "packed_weapon_lens_front_native" &&
                instance.program != "packed_weapon_anisotropic_native" &&
                instance.program != "packed_blend_f65c_native" && instance.program != "packed_transmission_native" &&
                instance.program != "packed_blend_native" && instance.program != "packed_blend_sh_native" &&
                instance.program != "packed_blend_sh_pan_native" && instance.program != "packed_blend37_native" &&
                instance.program != "packed_blend3678_native" &&
                instance.program != "packed_blend_multichannel_native" &&
                instance.program != "packed_blend_d307_native" && instance.program != "packed_blend_d886_native" &&
                instance.program != "packed_distorted_native" &&
                instance.program != "packed_distorted_variants_native" &&
                instance.program != "packed_height_variants_native" &&
                instance.program != "packed_height_thinfilm_native" &&
                instance.program != "packed_height_scatter_native" &&
                instance.program != "packed_height_absorption_native" && instance.program != "packed_ga_native077" &&
                instance.program != "packed_ga_native_basic" && instance.program != "packed_ga_native_scatter" &&
                instance.program != "packed_ga_variants_native" && instance.program != "packed_ga_plain_beer_native" &&
                instance.program != "packed_ga_variants_scatter_native" &&
                instance.program != "packed_ga_variants_emission_native" &&
                instance.program != "packed_ga_variants_rgb_transparent_native" &&
                instance.program != "packed_ga_variants_alpha_transparent_native" &&
                instance.program != "packed_ga_variants_alpha_front_native" &&
                instance.program != "packed_ga_variants_full_loss_native" &&
                instance.program != "packed_ga_variants_absorption_native" &&
                instance.program != "packed_ga_variants_anisotropic_absorption_native" &&
                instance.program != "packed_ga_native_premultiplied" &&
                instance.program != "packed_ga_native_premultiplied_basic" &&
                instance.program != "packed_ga_variants_premultiplied_native" &&
                instance.program != "packed_ga_optical_emission_native" &&
                instance.program != "packed_ga_native_transparent" &&
                instance.program != "packed_ga_native_absorption" &&
                instance.program != "packed_ga_native_sh_transparent" &&
                instance.program != "packed_ga_native_rgb_transparent" &&
                instance.program != "packed_ga_native_alpha_transparent" &&
                instance.program != "packed_ga_native_emission" &&
                instance.program != "packed_ga_native_emission_masked") {
                info.notes.push_back(qcodex::localization::message(
                    "message.material-instance.preview_tangent_frame_and_lighting_approximate_native_brdf_sh_ao_and_lut_runtime"));
            }
            info.notes.push_back(qcodex::localization::message(
                "message.material-instance.repeat_linear_approximates_native_samplers_8_10_complete_filtering_anisotropy_and_lod_policy"));
            if (pixel == r_PS_CHANNEL_ATLAS) {
                info.evidence.push_back(
                    "Verified FF24 bind pose and reference-pose-only native surfaces select the no-animation branch. The native pose evaluator clears channel weights; atlas sum=0, divisor=1 and base factor=1 preserve base colour and normal");
                info.evidence.push_back(
                    "Native resource53/54 atlas declarations and source reads remain required despite zero channel weights");
                info.notes.push_back(instance.program == "packed_ga_native_scatter"
                        ? "Only the proven no-animation base and local scattering/primary-light mathematics are prepared. Dynamic MAYHEM channels, native scene lights and SH remain separate unsupported scope"
                        : "Only the proven no-animation base mathematics is prepared. Dynamic MAYHEM channel production and the complete native lighting response are not supported");
            }
            const auto &config_layers_field = source_config.layers;
            if (config_layers_field.has_value()) {
                if (instance.program == "packed_blend_f65c_native") {
                    info.evidence.push_back(
                        "Own PSf65c/VSce2 retains30C/37T/664B, tech24groups7/63 and opaque7d2058/c804. Static base plus colour0-disabled/normal4 first layer retain original byteRGB, R35 absorption, R38/R39 and raw R8/R9; bit12 film uses angular.B and the original normal4 additive fold");
                    info.notes.push_back(
                        "Source33 B*f0+A and source34 corrections to front Fresnel, front energy and Beer back energy are independently recovered. The actual native seven-mip SRV/sRGB range and current s2 bias remain unavailable; active film preparation stops before executable publication. Native frame, scene/SH and external material replacements remain partial; exact-zero bit Fresnel retains the explicit finite workbench endpoint");
                } else if (instance.program == "packed_transmission_native") {
                    info.evidence.push_back(
                        "Own DDBD/VSce2d and C629/VS5a30 independently retain30/32C,37T,664/696B records, tech24groups7/79 and7/81 and absent technique0. Source33 RG/BA thickness interpolation, own29-node DV and thickness Fresnel, mode0/4 absorption/thickness/normal folds and bit12 source34 correction retain their exact source producers");
                    info.evidence.push_back(
                        "Own bit12 reads resource8..11.w low/high half pair times the selected angularB, while bit15 reads resource4..7.w top10-half and reaches only its second-reflection additional diffuse consumer. The view Beer coefficient weights native source1/t1 RGB and cb3[22].y inside MRT0; it is not the fixed-function destination coefficient");
                    if (native_layered_transmission_film_material(fields)) {
                        info.notes.push_back(
                            "Own active source34 uses its retained native seven-mip sRGB LUT, but actual s2 runtime bias and original SRV mip/sRGB range remain unavailable. Explicit source-local authored UV/tint/vertex and workbench time do not provide these sampling inputs; preparation remains blocked");
                    }
                    info.notes.push_back(
                        "Ordinary local MRT1 is RGB1, so ONE/INV_SRC1_COLOR has zero destination and the workbench supplies no straight background/ray delta. Native source1 image, refracted UV, s6/s4 choice and gain, DDBD's frame-selected MRT1 rewrite, WGV, populated replacements, SH/lamp/thermal/SSR and complete filtering remain unavailable. The shared bit-exponent power retains the explicit finite workbench endpoint at exact zero");
                } else if (instance.program == "packed_distorted_native") {
                    info.evidence.push_back(
                        "Own PS571 original byte RGB and resource50 mask select independent colour2/normal4/mode0 layers; UV/time and raw coefficients retain this PS's separately qualified consumers");
                } else if (instance.program == "packed_height_extended_native") {
                    info.evidence.push_back(
                        "Own PS2439 height/view, byte RGB/resource50 and source33 retain the independently qualified local layer/primary expressions;37-constant bindings and VS8de are checked separately from the shared numerical shader source");
                } else if (instance.program == "packed_height_view_native") {
                    info.evidence.push_back(
                        "Own PS3ceb height/view and original byte RGB/resource50 inputs retain independently qualified mode0/normal4, active UV and additional diffuse-only consumers with explicit workbench shader-time");
                } else if (instance.program == "packed_height_thinfilm_native") {
                    info.evidence.push_back(
                        "Own BF4e/VS906 qualifies its opaque entity prepass,652B layout,source9/source33/source34 declarations and normal8 height fold. Its original resource8/9 film scalar and primary-light LUT correction remain distinct from ordinary077; power and native multi-mip/s2 qualification are explicit input gates");
                } else if (instance.program == "packed_height_variants_native" ||
                    instance.program == "packed_height_scatter_native" ||
                    instance.program == "packed_height_absorption_native") {
                    info.evidence.push_back(instance.program == "packed_height_variants_native"
                            ? "Own c64f/ed88/99e2 preserve independently verified shader/prepass identities, source-local original height/mask/UV fields and mode-specific folds; the original integer-power conversion domain is an explicit preparation requirement"
                            : "Own55b2/7fa/ae18 preserve their separate fullshader identities, actual masked prepasses, source-local height/mask/UV and per-layer optical producers. SSS versus Beer backresponse and front dualDV are independently proved, not inferred from the height programme name");
                } else if (instance.program == "packed_height_native") {
                    info.evidence.push_back(
                        "Own PS9f7c height and original byte RGB inputs retain the independently qualified static mode0 layer and explicit uninstanced reference scalars; no native clock or implicit surface_time is supplied");
                } else if (instance.program == "packed_blend_sh_pan_native") {
                    info.evidence.push_back(
                        "Own F854/VS404 opaque source retains first colour0/normal8, continuous R13 mix weight, R50/vertexR and authored UV pan with explicit workbench seconds; opaque output remains1 and actual front-face normal sign is preserved");
                } else if (instance.program == "packed_blend_sh_native" ||
                    instance.program == "packed_blend37_native") {
                    info.evidence.push_back(
                        "Own independently qualified PSf854/46ea static colour2/normal4 source fields retain actual R50 and original vertex byteRGBA, no layer colour access, and separate own raw prepass identities. Only their verified arithmetic is shared; source packet, geometry and current native frame inputs are not aliased");
                } else if (instance.program == "packed_blend3678_native") {
                    info.evidence.push_back(
                        "Own PS3678 active first layer uses original vertex byte RGB, separately bound packet736/740 angular masks, colour1 multiply and normal8 added XY/minAO/linearG; actual depth companion consumes literal-one alpha independently from original RGB layer weights");
                } else if (instance.program == "packed_blend_d886_native") {
                    info.evidence.push_back(
                        "Own PSd886 static colour2/normal4 source independently retains R50/RGB, angular masks, R52 encoded direction/strength/bias and raw C37. Its tangent-half/normal-half denominator is anisotropic and is not replaced by native077 single DV");
                } else if (instance.program == "packed_blend_d307_native") {
                    info.evidence.push_back(
                        "Own PSd307/VS906e retains independent30/37/664B source addresses, mode0 then colour0/normal4 folds, active UV, raw source RGB/R50, its own face sign and masked prepass. Enabled secondary UV/frame requires a separately frozen absent-stream request; other profiles do not grant it");
                } else if (instance.program == "packed_blend_multichannel_native") {
                    info.evidence.push_back(
                        "Own PS6461/VS445 uses independently verified active UV/time, source RGB/resource50 weights, colour0/2 and normal0/4 folds, own37-texture addresses and actual optional masked prepass. It does not alias the PS077 source record or supply native runtime frame values");
                } else if (instance.program == "packed_blend_native") {
                    info.evidence.push_back(
                        "Own PS077/VS445 independently qualifies static mode0 or colour2/normal4 per source layer. Original byte RGB/resource50 weights, disabled-colour RGB1/F0 literals, minAO, rational smoothness and added normalXY retain their own consumers. Colour2 preserves base reflectance and emission; no time or native instance flags are fabricated");
                } else {
                    info.evidence.push_back(qcodex::localization::message(
                        "message.material-instance.ps077a_layer_uv_native_vertex_rgb_resource50_weights_linear_multiply_add_color_and"));
                }
                if (instance.program != "packed_blend_f65c_native" && instance.program != "packed_blend_native" &&
                    instance.program != "packed_blend_sh_native" && instance.program != "packed_blend_sh_pan_native" &&
                    instance.program != "packed_blend37_native" && instance.program != "packed_blend3678_native" &&
                    instance.program != "packed_blend_multichannel_native" &&
                    instance.program != "packed_blend_d307_native" && instance.program != "packed_blend_d886_native" &&
                    instance.program != "packed_distorted_native" &&
                    instance.program != "packed_distorted_variants_native" &&
                    instance.program != "packed_weapon_height_native" && instance.program != "packed_height_native" &&
                    instance.program != "packed_height_view_native" &&
                    instance.program != "packed_height_extended_native" &&
                    instance.program != "packed_height_variants_native" &&
                    instance.program != "packed_height_thinfilm_native" &&
                    instance.program != "packed_height_scatter_native" &&
                    instance.program != "packed_height_absorption_native") {
                    info.notes.push_back(qcodex::localization::message(
                        "message.material-instance.surface_preview_time_defaults_to_zero_runtime_instance_uv_sequence_frame_and_material"));
                }
            }

            const auto &distortion_field = source_config.distortion;
            if (distortion_field.has_value() && instance.program != "packed_distorted_native" &&
                instance.program != "packed_distorted_variants_native") {
                info.evidence.push_back(qcodex::localization::message(
                    "message.material-instance.resource20_rg_disturbance_resource52_uv_control_and_resource53_per_layer_strength_precede_center"));
            }

            const auto &height_weights_field = source_config.height_weights;
            if (height_weights_field.has_value() && instance.program != "packed_weapon_height_native" &&
                instance.program != "packed_height_native" && instance.program != "packed_height_view_native" &&
                instance.program != "packed_height_extended_native" &&
                instance.program != "packed_height_variants_native" &&
                instance.program != "packed_height_thinfilm_native" &&
                instance.program != "packed_height_scatter_native" &&
                instance.program != "packed_height_absorption_native") {
                info.evidence.push_back(qcodex::localization::message(
                    "message.material-instance.resource51_rgba_threshold_curves_packed11_half_widths_and_integer_exponent_approximation_retain_independent"));
                info.notes.push_back(qcodex::localization::message(
                    "message.material-instance.explicit_height_instance_controls_default_to_zero_not_a_game_draw_threshold_depth"));
            }

            if (pixel == r_PS_SH || pixel == r_PS37_SH || pixel == r_PS_SH5E || pixel == r_PS_SH34) {
                info.evidence.push_back(qcodex::localization::message(
                    "message.material-instance.qualified_sh_variants_retain_raster_front_face_sign_on_the_normal_column_tangent"));
            }
            if (pixel == r_PS_SH5E || pixel == r_PS_SH34 || pixel == r_PS_SH_F9 || pixel == r_PS_EXTRA ||
                pixel == r_PS_PROP_BASE || pixel == r_PS_MULTICHANNEL ||
                std::ranges::any_of(surfaces, [&](const auto &p) {
                return p.pixel == pixel;
            })) {
                info.notes.push_back(qcodex::localization::message(
                    "message.material-instance.program_specific_extra_descriptors_direction_fields_runtime_lighting_coefficients_and_subsequent_ao_sh"));
            }
            if (pixel == r_PS_WEAPON && instance.program != "packed_ga_native_basic") {
                info.notes.push_back(qcodex::localization::message(
                    "message.material-instance.only_the_weapon_base_branch_is_projected_runtime_instance_flags_separate_camouflage_templates"));
            }
            const auto &triangle_prepass_field = source_config.triangle_prepass;
            const auto &triangle = triangle_prepass_field;
            if (triangle.has_value()) {
                const auto &read_6 = (*triangle)[0];
                const auto ps = static_cast<std::string>(read_6);
                const bool pipeline = ps == r_PREPASS_PIPELINE_TRIANGLES || ps == r_PREPASS_PIPELINE_PACKED;
                const auto &read_7 = (*triangle)[1];
                const auto read_8 = static_cast<std::string>(read_7);
                info.evidence.push_back(qcodex::localization::message(
                    "message.material-instance.qualified_opaque_triangle_prepass_ps_vs_no_texture_sampling_discard",
                    {ps,
                        std::move(read_8),
                        (pipeline
                                ? qcodex::localization::message(
                                      "message.material-instance.outputs_triangle_pipeline_identity_and_geometric_normal_buffer23_supplies_only_pipeline_identity")
                                : qcodex::localization::message(
                                      "message.material-instance.outputs_triangle_identity_and_geometric_normal_without_resources"))}));
            }
            const auto &native_displacement_field = source_config.native_displacement;
            const auto read_10 = static_cast<bool>(native_displacement_field);
            if (read_10) {
                info.notes.push_back(qcodex::localization::message(
                    "message.material-instance.native_draw_controlled_displacement_is_not_applied_to_the_reference_pose_geometry_game"));
            }

            const auto &transparent_profile_field = source_config.transparent_profile;
            const auto &transparent = transparent_profile_field;
            const auto &transmission_field = source_config.transmission;
            const auto &transmission = transmission_field;
            if (transmission.has_value()) {
                info.evidence.push_back(qcodex::localization::message(
                    "message.material-instance.absorption_uses_native_squared_rgb_tint_and_packed_half_factor_thickness_is_at"));
                if (pixel == r_PS_SH_TRANSMISSION) {
                    info.evidence.push_back(
                        "Native SH transmission a796 uses VS 53e725, two-sided face orientation, resource34 RGB "
                        "absorption and resource38 A times the original packed-half thickness, clamped to 1/255");
                }
                if (pixel == r_PS_LAYERED_TRANSMISSION) {
                    info.evidence.push_back(qcodex::localization::message(
                        "message.material-instance.second_layer_weight_uses_resource50_a_r_and_vertex_a_r_color_decoded"));
                }
                if (instance.program != "packed_weapon_lens_native" &&
                    instance.program != "packed_weapon_lens_front_native" &&
                    instance.program != "packed_weapon_anisotropic_native" &&
                    instance.program != "packed_ga_optical_emission_native" &&
                    instance.program != "packed_transmission_native" &&
                    instance.program != "packed_ga_native_transparent" &&
                    instance.program != "packed_ga_native_sh_transparent" &&
                    instance.program != "packed_ga_native_rgb_transparent" &&
                    instance.program != "packed_ga_native_alpha_transparent" &&
                    instance.program != "packed_ga_native_emission" &&
                    instance.program != "packed_ga_native_emission_masked") {
                    info.notes.push_back(qcodex::localization::message(
                        "message.material-instance.remaining_specular_energy_uses_preview_schlick_fresnel_native_coating_brdf_lut_is_absent"));
                }
            }
            const auto &premultiplied_field = source_config.premultiplied;
            const auto read_14 = static_cast<bool>(premultiplied_field);
            if (read_14) {
                if (instance.program == "packed_ga_optical_emission_native") {
                    info.evidence.push_back(
                        "Own optical-emission output alpha uses view Beer energy, separately squared primary coverage, RGB plus-one and the rounded one-third dot. Native ONE/INV_SRC_ALPHA with read-only depth remains distinct from simple coverage-squared alpha");
                } else if (instance.program == "packed_ga_native_alpha_transparent") {
                    info.evidence.push_back(
                        "Own PS0855 retains raw primary coverage and derives scalar output alpha from its Beer/view-energy coefficient, two sequential coverage products, RGB plus-one and rounded one-third dot. Explicit scene composition preserves the original ONE/INV_SRC_ALPHA background relation with read-only depth and no duplicate fixed blend");
                } else {
                    info.evidence.push_back(qcodex::localization::message(
                        "message.material-instance.native_premultiplied_one_inv_src_alpha_read_only_depth_retains_raw_rgb_coverage"));
                }
            } else {
                const auto &opacity_field = source_config.opacity;
                bool condition_read_23 = static_cast<bool>(opacity_field.has_value());
                if (condition_read_23) {
                    condition_read_23 = static_cast<bool>(!transparent.has_value());
                }
                if (condition_read_23) {
                    const auto &masked_prepass_field = source_config.masked_prepass;
                    const auto &prepass = masked_prepass_field;
                    localization::Text alpha_evidence = "one";
                    const auto &vertex_alpha_field = source_config.vertex_alpha;
                    const auto read_17 = static_cast<bool>(vertex_alpha_field);
                    if (read_17) {
                        alpha_evidence =
                            localization::message("message.material-instance.native_vertex_a_missing_stream_one");
                    }

                    const auto &read_18 = (*prepass)[0];
                    const auto read_19 = static_cast<std::string>(read_18);
                    const auto &read_20 = (*prepass)[1];
                    const auto read_21 = static_cast<std::string>(read_20);
                    info.evidence.push_back(qcodex::localization::message(
                        "message.material-instance.qualified_cutout_ps_vs_independent_linear_resource12_r_times_must_be_strictly_greater",
                        {std::move(read_19), std::move(read_21), start + 48, alpha_evidence}));
                    info.notes.push_back(qcodex::localization::message(
                        "message.material-instance.scene_depth_fade_is_rejected_by_admission_runtime_blue_noise_thresholds_do_not"));
                }
            }

            if (transparent.has_value()) {
                info.rule_id = "ff24.static-transparent";
                const auto &pixel_field = transparent->pixel;
                const auto read_25 = static_cast<std::string>(pixel_field);
                const auto &vertex_field = transparent->vertex;
                const auto read_27 = static_cast<std::string>(vertex_field);
                const auto &constants_field = transparent->constants;
                const auto read_29 = static_cast<std::size_t>(constants_field);
                const auto &textures_field = transparent->textures;
                const auto read_31 = static_cast<std::size_t>(textures_field);
                info.evidence.push_back(qcodex::localization::message(
                    "message.material-instance.qualified_static_transparent_ps_vs_constants_textures_native_r0_flags_primary_half_uv",
                    {std::move(read_25), std::move(read_27), read_29, read_31}));
                info.notes.push_back(qcodex::localization::message(
                    "message.material-instance.runtime_uv_coverage_remapping_scene_depth_branches_and_disabled_layers_require_separate_recovered"));
                const auto &layers_field = source_config.layers;
                if (layers_field.has_value()) {
                    info.evidence.push_back(qcodex::localization::message(
                        "message.material-instance.transparent_added_layers_independently_interpolate_or_add_absorption_thickness_using_native_normal_blend"));
                }
            }
            const bool emissive = source_config.emission.has_value() ||
                (source_config.layers && std::ranges::any_of(source_config.layers->fields, [](const auto &layer) {
                return layer && layer->emission;
            }));

            if (emissive) {
                info.evidence.push_back(qcodex::localization::message(
                    "message.material-instance.r0_r3_bit6_selects_resource8_11_emission_with_three_packed_half_coefficients_independent"));
                info.notes.push_back(qcodex::localization::message(
                    "message.material-instance.explicit_preview_emission_exposure_defaults_to_one_native_night_thermal_vision_postprocessing_and"));
            }
            if (source_config.techset_projection) {
                info.notes.push_back(*source_config.techset_projection);
            }
            if (secondary_qualified) {
                info.evidence.push_back(qcodex::localization::message(
                    "message.material-instance.native_e0_offsets_7_10_are_absent_on_every_using_model_surface_secondary"));
                info.notes.push_back(qcodex::localization::message(
                    "message.material-instance.only_the_proven_absent_secondary_stream_branch_is_supported_present_streams_require_their"));
            }

            return true;
        }
        MaterialBindingReady inspect(const material::InstanceDesc &instance) {
            MaterialBindingReady result;
            result.algorithm = instance.algorithm;
            result.label = localization::render(instance.label, "en");
            for (const auto &[name, texture] : instance.textures) {
                result.textures.emplace(name,
                    MaterialBoundTexture{texture.image,
                        texture.view == TextureView::linear     ? "linear"
                            : texture.view == TextureView::srgb ? "srgb"
                                                                : "native"});
            }
            for (const auto &[name, value] : instance.params) {
                std::visit([&](const auto &values) {
                    using T = typename std::decay_t<decltype(values)>::value_type;
                    MaterialBoundParameter parameter;
                    if constexpr (std::is_same_v<T, float>) {
                        parameter.type = "f32";
                        parameter.values = std::vector<double>(values.begin(), values.end());
                    } else {
                        parameter.type = std::is_same_v<T, std::uint32_t> ? "u32" : "i32";
                        parameter.values = values;
                    }
                    result.params.emplace(name, std::move(parameter));
                }, value);
            }
            const auto &state = instance.state;
            result.render_state.blend = state.blend == material::BlendMode::premultiplied ? "premultiplied"
                : state.blend == material::BlendMode::scene_composite                     ? "scene_composite"
                : state.blend == material::BlendMode::masked                              ? "masked"
                                                                                          : "opaque";
            result.render_state.two_sided = state.two_sided.value_or(false);
            if (state.depth) {
                result.render_state.depth = "read_only";
            }
            result.render_state.alpha_cutoff = state.alpha_cutoff;
            const auto &match = *instance.matched;
            result.matched = {match.adapter,
                match.profile,
                match.rule_id,
                "approximate",
                localization::render_all(match.evidence, "en"),
                localization::render_all(match.notes, "en")};
            return result;
        }
    } // namespace
    bool material_instance(const MaterialSnapshot &fields,
        const asset::MaterialData &source,
        std::span<const asset::MaterialImage> images,
        const source::FormatIdentity &identity,
        MaterialInstanceBinding &output,
        diagnostics::Failure &failure,
        const ModelMaterialSource *model,
        const MaterialNativeLightInputs *native_light) {
        const auto &admission = fields.rule_admission;
        const auto program = recognized_material_program(fields);
        MaterialInstanceBinding result;
        if (admission.state != "candidate") {
            std::string detail;
            AdmissionFailureDetail failure_detail{{admission.state,
                                                      admission.detail,
                                                      admission.rule_id,
                                                      admission.gate,
                                                      admission.algorithm,
                                                      admission.program,
                                                      admission.mapping_id},
                colour_candidate_identity(fields),
                {}};
            if (!describe_json(failure_detail, detail, failure)) {
                return false;
            }
            const bool runtime_input_missing = admission.state == "runtime_input_unavailable";
            result.resolution.diagnostic = asset::DataDiagnostic{admission.state == "not_requested" ? "not_requested"
                    : runtime_input_missing ? "native_runtime_input_unavailable"
                    : program               ? "material_contract_unsatisfied"
                                            : "material_program_unrecognized",
                std::move(detail)};
            if (admission.state != "not_requested") {
                const ShaderDiagnostic *input_failure =
                    fields.techset_diagnostic ? &*fields.techset_diagnostic : nullptr;
                if (!input_failure && fields.techset) {
                    for (const auto &technique : fields.techset->techniques) {
                        if (!technique || technique->kind != 24) {
                            continue;
                        }
                        for (const auto &shader : technique->shaders) {
                            if (shader && (shader->stage == "ps" || shader->stage == "vs") &&
                                !shader_native_key(*shader) && shader->program.diagnostic) {
                                input_failure = &*shader->program.diagnostic;
                                break;
                            }
                        }
                    }
                }
                result.resolution.support.checked = !input_failure;
                result.resolution.support.level =
                    program ? material::SupportLevel::partial_blocked : material::SupportLevel::unresolved;
                result.resolution.support.issues.push_back({material::IssueSeverity::error,
                    program ? "inputs" : "interpretation",
                    program ? "material_program_inputs_unavailable" : "material_program_unresolved",
                    program ? std::string(*program) : admission.gate,
                    result.resolution.diagnostic->message});
                if (runtime_input_missing) {
                    result.resolution.source_preparation = asset::MaterialSourcePreparation::unavailable;
                    result.resolution.support.issues.clear();
                    result.resolution.support.issues.push_back({material::IssueSeverity::error,
                        "source",
                        "native_runtime_input_unavailable",
                        admission.gate,
                        result.resolution.diagnostic->message});
                }
                if (input_failure) {
                    failure_detail.source_diagnostic = *input_failure;
                    if (!describe_json(failure_detail, detail, failure)) {
                        return false;
                    }
                    result.resolution.diagnostic = asset::DataDiagnostic{input_failure->code, std::move(detail)};
                    result.resolution.source_preparation = asset::MaterialSourcePreparation::unavailable;
                    result.resolution.support.issues.clear();
                    result.resolution.support.issues.push_back({material::IssueSeverity::error,
                        "source",
                        input_failure->code,
                        fields.techset ? "shader_identity" : "techset",
                        result.resolution.diagnostic->message});
                }
            }
            result.inspection = MaterialBindingNotAdmitted{
                admission.state == "not_requested" ? "not_requested" : "unavailable", admission};
            output = std::move(result);
            return true;
        }
        if (!admission.configuration) {
            failure = {"invalid_content", "Material candidate has no configuration"};
            return false;
        }
        Binding binding(fields, source, images, *admission.configuration, model, native_light);
        binding.initialize(admission, identity);
        BindingFailure preparation_failure;
        const bool prepared = binding.instance.algorithm == "material.eye" ? binding.eye(preparation_failure)
                                                                           : binding.basic(preparation_failure);
        if (prepared) {
            result.inspection = inspect(binding.instance);
            result.resolution.support.checked = true;
            result.resolution.support.level = material::SupportLevel::partial_previewable;
            // 来源证据/历史适用域说明不逐条变成当前启用行为的缺口。
            // FF24 这些本机路径保留已证局部输入，当前仍使用预览响应及采样策略。
            result.resolution.support.issues.push_back({material::IssueSeverity::warning,
                "algorithm",
                "native_material_response_partial",
                program ? std::string(*program) : admission.algorithm,
                localization::message("message.material-instance.ff24_material_response_partial")});
            if (binding.instance.program == "packed_ga_plain_beer_native") {
                result.resolution.support.issues.push_back({material::IssueSeverity::warning,
                    "vertex",
                    "native_vertex_draw_state_not_observed",
                    "0000000000000000",
                    "Own VS90a8 draw-controlled position/normal wave is not restored. The explicit workbench request displays original asset reference geometry; neither the native_displacement marker nor absent runtime inputs establishes native amplitude zero"});
            }
            if (binding.instance.program == "packed_blend37_native" &&
                std::get<MaterialSurfaceConfiguration>(*admission.configuration).native_displacement) {
                result.resolution.support.issues.push_back({material::IssueSeverity::warning,
                    "vertex",
                    "native_vertex_draw_state_not_observed",
                    std::string(r_PS37),
                    "Own VS8de draw-controlled position/normal wave inputs are not restored. The explicit workbench view uses original asset reference geometry; native amplitude is not inferred to be zero"});
            }
            if (binding.instance.program == "packed_blend3678_native" &&
                std::get<MaterialSurfaceConfiguration>(*admission.configuration).native_displacement) {
                result.resolution.support.issues.push_back({material::IssueSeverity::warning,
                    "vertex",
                    "native_vertex_draw_state_not_observed",
                    std::string(r_PS37_SH),
                    "Own VSdec131 runtime draw-word wave amplitude and its conditional position/normal changes are not restored. The explicit workbench view uses original asset reference geometry; native amplitude is not inferred to be zero"});
            }
            if (binding.instance.program == "packed_ga_variants_native" &&
                std::get<MaterialSurfaceConfiguration>(*admission.configuration).pixel_shader ==
                    "4f3593d451d7c769" &&
                std::get<MaterialSurfaceConfiguration>(*admission.configuration).native_displacement) {
                result.resolution.support.issues.push_back({material::IssueSeverity::warning,
                    "vertex",
                    "native_vertex_draw_state_not_observed",
                    "3ed92f16d58ce170",
                    "Own VS4d7 native draw-controlled position/normal displacement is not restored. The explicit workbench view uses original asset reference geometry; neither native_displacement nor the uninstanced material request establishes native amplitude zero"});
            }
            if (binding.instance.program == "packed_ga_variants_native" &&
                std::get<MaterialSurfaceConfiguration>(*admission.configuration).pixel_shader ==
                    "0000000000000000" &&
                std::get<MaterialSurfaceConfiguration>(*admission.configuration).native_displacement) {
                result.resolution.support.issues.push_back({material::IssueSeverity::warning,
                    "vertex",
                    "native_vertex_draw_state_not_observed",
                    "7c24e5717d42ef4c",
                    "Own VS8de native draw-controlled position/normal wave inputs are not restored. The explicit workbench view uses original asset reference geometry; finite authored C39..43 does not establish native amplitude zero"});
            }
            if (program && *program == r_PS35) {
                const auto &configuration = std::get<MaterialSurfaceConfiguration>(*admission.configuration);
                if (configuration.native_displacement) {
                    result.resolution.support.issues.push_back({material::IssueSeverity::warning,
                        "vertex",
                        "native_vertex_draw_state_not_observed",
                        std::string(r_VS35),
                        "Native draw-controlled displacement state is not observed; the local preview uses reference-pose geometry"});
                }
            }
            if (binding.instance.program == "packed_height_extended_native" ||
                (binding.instance.program == "packed_height_variants_native" &&
                    std::get<MaterialSurfaceConfiguration>(*admission.configuration).pixel_shader ==
                        "0000000000000000")) {
                result.resolution.support.issues.push_back({material::IssueSeverity::warning,
                    "vertex",
                    "native_vertex_draw_state_not_observed",
                    "7c24e5717d42ef4c",
                    "The explicit uninstanced material reference has zero finite wave amplitudes; native draw amount and its conditional normal normalization remain unobserved. This local response uses the workbench reference geometry and vertex-normal convention"});
            }
            result.resolution.instance = std::move(binding.instance);
            result.resolution.source_preparation = asset::MaterialSourcePreparation::ready;
        } else {
            if (const auto *error = std::get_if<diagnostics::Failure>(&preparation_failure)) {
                failure = *error;
                return false;
            }
            const auto &missing = std::get<Missing>(preparation_failure);
            MaterialBindingIssue detail{localization::render(missing.detail, "en"), missing.gate, admission.rule_id};
            std::string message;
            if (!describe_json(detail, message, failure)) {
                return false;
            }
            result.resolution.diagnostic = asset::DataDiagnostic{missing.code, std::move(message)};
            result.resolution.source_preparation = asset::MaterialSourcePreparation::unavailable;
            result.resolution.support.checked = true;
            result.resolution.support.level = material::SupportLevel::partial_blocked;
            result.resolution.support.issues.push_back(
                {material::IssueSeverity::error, "inputs", missing.code, missing.gate, missing.detail});
            if (missing.code != "native_runtime_input_unavailable") {
                result.resolution.instance = std::move(binding.instance);
            }
            result.inspection = MaterialBindingUnavailable{"unavailable", missing.code, std::move(detail)};
        }
        output = std::move(result);
        return true;
    }
} // namespace qcodex::asset_readers::ff24::native
