#include <qcodex/localization/message.hpp>
// Original IW FF24 Rule::uses_vertex_colors/alpha and Adapter::vertex_inputs.
#include "material_vertices.hpp"
#include "model_geometry.hpp"
#include "packed_geometry.hpp"
#include <qcodex/serialization/cbor.hpp>
#include "material_evidence.hpp"
#include "material_profiles.hpp"
#include "material_programs.hpp"
#include <bit>
#include <cmath>
namespace qcodex::asset_readers::ff24::native {
    bool channel_atlas_images(
        const MaterialSnapshot &fields, std::array<std::uint32_t, 2> &output, diagnostics::Failure &failure) {
        if (fields.table_38.size() != 32 || fields.table_28.size() != 35 || std::uint8_t(fields.table_28[32]) != 53 ||
            std::uint8_t(fields.table_28[33]) != 54) {
            failure = {"invalid_content", "Channel-atlas resource53/54 declarations differ from the native packet"};
            return false;
        }
        const std::array<std::uint32_t, 2> slots{
            std::uint32_t(fields.table_28[32] >> 8), std::uint32_t(fields.table_28[33] >> 8)};
        if (slots[0] >= fields.images.size() || slots[1] >= fields.images.size()) {
            failure = {"invalid_content", "Channel-atlas image declaration exceeds the native image table"};
            return false;
        }
        output = slots;
        return true;
    }
    bool watch_rtt_image(const MaterialSnapshot &fields, std::uint32_t &output, diagnostics::Failure &failure) {
        if (fields.table_38.size() != 33 || fields.table_28.size() != 33 || std::uint8_t(fields.table_28[27]) != 38) {
            failure = {"invalid_content", "Watch RTT resource38 declaration differs from the native packet"};
            return false;
        }
        const auto slot = std::uint32_t(fields.table_28[27] >> 8);
        if (slot >= fields.images.size()) {
            failure = {"invalid_content", "Watch RTT image declaration exceeds the native image table"};
            return false;
        }
        output = slot;
        return true;
    }
    bool material_needs_image(
        const MaterialSnapshot &fields, std::uint32_t slot, bool &output, diagnostics::Failure &failure) {
        const auto &admission = fields.rule_admission;
        if (admission.state != "candidate") {
            output = false;
            return true;
        }
        if (!admission.configuration) {
            failure = {"invalid_content", "Material candidate has no configuration"};
            return false;
        }
        if (const auto *eye = std::get_if<MaterialEyeConfiguration>(&*admission.configuration)) {
            if (admission.program == "world_d591_reference") {
                NativeWorldD591Inputs inputs;
                if (!native_worldd591_inputs(fields, inputs, failure)) {
                    return false;
                }
                output = std::ranges::find(inputs.images, slot) != inputs.images.end();
                return true;
            }
            output = eye->color == slot || eye->normal == slot;
            if (admission.program == "dual_uv_compact_native") {
                NativeCompactEyeInputs inputs;
                if (!native_compact_eye_primary_inputs(fields, inputs, failure)) {
                    return false;
                }
                output = output || inputs.emission_image == slot;
            }
            return true;
        }
        if (std::holds_alternative<MaterialScopeConfiguration>(*admission.configuration)) {
            MaterialScopeConfiguration scope;
            if (!native_scope_colour_inputs(fields, scope, failure)) {
                return false;
            }
            if (scope != std::get<MaterialScopeConfiguration>(*admission.configuration)) {
                failure = {"invalid_content",
                    "Scope colour configuration differs from its original shader and image declarations"};
                return false;
            }
            output = slot == scope.scope_primary_image || slot == scope.scope_relief_image;
            return true;
        }
        const auto &c = std::get<MaterialSurfaceConfiguration>(*admission.configuration);
        if (admission.program == "world_d2d_masked_reference") {
            NativeWorldD2DMaskedInputs inputs;
            if (!native_worldd2d_masked_inputs(fields, inputs, failure)) {
                return false;
            }
            output = inputs.mask_image == slot ||
                inputs.base.intrinsic_emission && inputs.base.intrinsic_emission->image == slot ||
                std::ranges::any_of(inputs.base.images, [slot](const auto &image) {
                return image && *image == slot;
            });
            return true;
        }
        if (admission.program == "world_2b24_reference") {
            NativeWorldCoverageInputs inputs;
            if (!native_world2b24_inputs(fields, inputs, failure)) {
                return false;
            }
            output =
                inputs.coverage_image == slot || std::ranges::any_of(inputs.base.images, [slot](const auto &image) {
                return image && *image == slot;
            });
            return true;
        }
        if (admission.program == "world_432d_reference") {
            NativeWorldLayeredInputs inputs;
            if (!native_world432d_inputs(fields, inputs, failure)) {
                return false;
            }
            output = std::ranges::any_of(inputs.base.images,
                         [slot](const auto &image) {
                return image && *image == slot;
            }) ||
                std::ranges::any_of(inputs.layers[0].images, [slot](const auto &image) {
                return image && *image == slot;
            });
            return true;
        }
        if (admission.program == "world_a02f_reference") {
            NativeWorldLayeredInputs inputs;
            if (!native_worlda02f_inputs(fields, inputs, failure)) {
                return false;
            }
            output = std::ranges::any_of(inputs.base.images,
                         [slot](const auto &image) {
                return image && *image == slot;
            }) ||
                std::ranges::any_of(inputs.layers[0].images,
                    [slot](const auto &image) {
                return image && *image == slot;
            }) ||
                inputs.layers[0].weight_mask == slot;
            return true;
        }
        if (admission.program == "world_81445_reference") {
            NativeWorldLayeredInputs inputs;
            if (!native_world81445_inputs(fields, inputs, failure)) {
                return false;
            }
            output = std::ranges::any_of(inputs.base.images, [slot](const auto &image) {
                return image && *image == slot;
            });
            for (std::size_t i = 0; i < 2; ++i) {
                const auto &layer = inputs.layers[i];
                output = output || layer.weight_curve == slot || layer.weight_mask == slot ||
                    (layer.intrinsic_emission && layer.intrinsic_emission->image == slot) ||
                    std::ranges::any_of(layer.images, [slot](const auto &image) {
                    return image && *image == slot;
                });
            }
            return true;
        }
        if (admission.program == "world_b350_reference") {
            NativeWorldB350Inputs inputs;
            if (!native_worldb350_inputs(fields, inputs, failure)) {
                return false;
            }
            const auto &base = inputs.layers.base;
            const auto &layer = inputs.layers.layers[0];
            output = std::ranges::any_of(base.images,
                         [slot](const auto &image) {
                return image && *image == slot;
            }) ||
                std::ranges::any_of(layer.images,
                    [slot](const auto &image) {
                return image && *image == slot;
            }) ||
                layer.weight_curve == slot || layer.weight_mask == slot || inputs.layer_tint_mask == slot;
            return true;
        }
        if (admission.program == "world95e_layered_reference" || admission.program == "world3fd_layered_reference" ||
            admission.program == "world_7df5_layered_reference") {
            NativeWorldLayeredInputs inputs;
            const bool available = admission.program == "world_7df5_layered_reference"
                ? native_world7df5_layered_inputs(fields, inputs, failure)
                : admission.program == "world3fd_layered_reference"
                ? native_world3fd_layered_inputs(fields, inputs, failure)
                : native_world95e_layered_inputs(fields, inputs, failure);
            if (!available) {
                return false;
            }
            output = std::ranges::any_of(inputs.base.images,
                         [slot](const auto &image) {
                return image && *image == slot;
            }) ||
                inputs.base.colour_preload == slot || inputs.base.colour_tint_mask == slot ||
                inputs.base.alternate_preload == slot;
            for (std::size_t layer = 1; layer < inputs.layer_count; ++layer) {
                output = output ||
                    std::ranges::any_of(inputs.layers[layer - 1].images,
                        [slot](const auto &image) {
                    return image && *image == slot;
                }) ||
                    inputs.layers[layer - 1].weight_curve == slot || inputs.layers[layer - 1].weight_mask == slot;
            }
            return true;
        }
        if (admission.program == "world8fc_reference" || admission.program == "world95e_reference" ||
            admission.program == "world95e_intrinsic_reference" || admission.program == "world3fd_reference" ||
            admission.program == "world3fd_intrinsic_reference" || admission.program == "world_d2d_reference" ||
            admission.program == "world_d0c9_reference" || admission.program == "world_7df5_reference") {
            NativeWorldLocalInputs inputs;
            const bool available = admission.program == "world8fc_reference"
                ? native_world8fc_inputs(fields, inputs, failure)
                : admission.program == "world_d2d_reference"  ? native_worldd2d_inputs(fields, inputs, failure)
                : admission.program == "world_7df5_reference" ? native_world7df5_inputs(fields, inputs, failure)
                : admission.program == "world_d0c9_reference" ? native_worldd0c9_inputs(fields, inputs, failure)
                : (admission.program == "world3fd_reference" || admission.program == "world3fd_intrinsic_reference")
                ? native_world3fd_inputs(fields, inputs, failure)
                : admission.program == "world95e_intrinsic_reference"
                ? native_world95e_intrinsic_inputs(fields, inputs, failure)
                : native_world95e_inputs(fields, inputs, failure);
            if (!available) {
                return false;
            }
            output = std::ranges::any_of(inputs.images,
                         [slot](const auto &image) {
                return image && *image == slot;
            }) ||
                inputs.colour_preload == slot || inputs.colour_tint_mask == slot || inputs.alternate_preload == slot ||
                (inputs.intrinsic_emission && inputs.intrinsic_emission->image == slot);
            return true;
        }
        if (admission.program == "world_fe11_reference") {
            NativeWorldCoverageInputs inputs;
            if (!native_worldfe11_inputs(fields, inputs, failure)) {
                return false;
            }
            output = inputs.coverage_image == slot || inputs.base.images[2] == slot ||
                (inputs.base.intrinsic_emission && inputs.base.intrinsic_emission->image == slot);
            return true;
        }
        if (admission.program == "world_b167_reference") {
            NativeWorldOpticalInputs inputs;
            if (!native_worldb167_inputs(fields, inputs, failure)) {
                return false;
            }
            output = (inputs.base.intrinsic_emission && inputs.base.intrinsic_emission->image == slot) ||
                inputs.absorption_image == slot || inputs.base.alternate_preload == slot ||
                std::ranges::any_of(inputs.base.images, [slot](const auto &image) {
                return image && *image == slot;
            });
            return true;
        }
        if (admission.program == "world_e7f5_reference") {
            NativeWorldOpticalInputs inputs;
            if (!native_worlde7f5_inputs(fields, inputs, failure)) {
                return false;
            }
            output = inputs.absorption_image == slot || inputs.base.alternate_preload == slot ||
                std::ranges::any_of(inputs.base.images, [slot](const auto &image) {
                return image && *image == slot;
            });
            return true;
        }
        if (admission.program == "world_8c3a_reference") {
            NativeWorldOpticalInputs inputs;
            if (!native_world8c3a_inputs(fields, inputs, failure)) {
                return false;
            }
            output = inputs.absorption_image == slot || inputs.sensor_preload == slot ||
                inputs.base.alternate_preload == slot ||
                std::ranges::any_of(inputs.base.images, [slot](const auto &image) {
                return image && *image == slot;
            });
            return true;
        }
        if (admission.program == "world_f0df_reference") {
            NativeWorldOpticalInputs inputs;
            if (!native_worldf0df_inputs(fields, inputs, failure)) {
                return false;
            }
            output = inputs.absorption_image == slot ||
                (inputs.base.intrinsic_emission && inputs.base.intrinsic_emission->image == slot) ||
                std::ranges::any_of(inputs.base.images, [slot](const auto &image) {
                return image && *image == slot;
            });
            return true;
        }
        if (admission.program == "world_d5bfc4_reference") {
            NativeWorldOpticalInputs inputs;
            if (!native_worldd5bfc4_inputs(fields, inputs, failure)) {
                return false;
            }
            output = inputs.coverage_image == slot || inputs.absorption_image == slot ||
                std::ranges::any_of(inputs.base.images, [slot](const auto &image) {
                return image && *image == slot;
            });
            return true;
        }
        if (admission.program == "world_f4a8_reference") {
            NativeWorldCoverageInputs inputs;
            if (!native_worldf4a8_inputs(fields, inputs, failure)) {
                return false;
            }
            output = inputs.coverage_image == slot ||
                (inputs.base.intrinsic_emission && inputs.base.intrinsic_emission->image == slot) ||
                std::ranges::any_of(inputs.base.images, [slot](const auto &image) {
                return image && *image == slot;
            });
            return true;
        }
        if (admission.program == "world_4fc1_reference") {
            NativeWorldOpticalInputs inputs;
            if (!native_world4fc1_inputs(fields, inputs, failure)) {
                return false;
            }
            output = inputs.absorption_image == slot || inputs.base.alternate_preload == slot ||
                std::ranges::any_of(inputs.base.images, [slot](const auto &image) {
                return image && *image == slot;
            });
            return true;
        }
        if (admission.program == "world_fa19_reference") {
            NativeWorldLocalInputs inputs;
            if (!native_worldfa19_inputs(fields, inputs, failure)) {
                return false;
            }
            output = inputs.alternate_preload == slot || std::ranges::any_of(inputs.images, [slot](const auto &image) {
                return image && *image == slot;
            });
            return true;
        }
        if (admission.program == "world_6bd6_reference") {
            NativeWorldCoverageInputs inputs;
            if (!native_world6bd6_inputs(fields, inputs, failure)) {
                return false;
            }
            output = inputs.coverage_image == slot || inputs.base.alternate_preload == slot ||
                std::ranges::any_of(inputs.base.images, [slot](const auto &image) {
                return image && *image == slot;
            });
            return true;
        }
        if (admission.program == "world_cf85_reference") {
            NativeWorldCoverageInputs inputs;
            if (!native_worldcf85_inputs(fields, inputs, failure)) {
                return false;
            }
            output = inputs.coverage_image == slot || inputs.base.alternate_preload == slot ||
                std::ranges::any_of(inputs.base.images, [slot](const auto &image) {
                return image && *image == slot;
            });
            return true;
        }
        if (admission.program == "world_803a_reference") {
            NativeWorldCoverageInputs inputs;
            if (!native_world803a_inputs(fields, inputs, failure)) {
                return false;
            }
            output = inputs.coverage_image == slot || inputs.base.alternate_preload == slot ||
                std::ranges::any_of(inputs.base.images, [slot](const auto &image) {
                return image && *image == slot;
            });
            return true;
        }
        if (admission.program == "world_583b_reference") {
            NativeWorldCoverageInputs inputs;
            if (!native_world583b_inputs(fields, inputs, failure)) {
                return false;
            }
            output = inputs.coverage_image == slot || inputs.base.alternate_preload == slot ||
                std::ranges::any_of(inputs.base.images, [slot](const auto &image) {
                return image && *image == slot;
            });
            return true;
        }
        if (admission.program == "world_976c_reference") {
            NativeWorldOpticalInputs inputs;
            if (!native_world976c_inputs(fields, inputs, failure)) {
                return false;
            }
            output =
                inputs.absorption_image == slot || std::ranges::any_of(inputs.base.images, [slot](const auto &image) {
                return image && *image == slot;
            });
            return true;
        }
        if (admission.program == "world_e137_reference") {
            NativeWorldOpticalInputs inputs;
            if (!native_worlde137_inputs(fields, inputs, failure)) {
                return false;
            }
            output =
                inputs.absorption_image == slot || std::ranges::any_of(inputs.base.images, [slot](const auto &image) {
                return image && *image == slot;
            });
            return true;
        }
        if (admission.program == "world_631c_reference") {
            NativeWorldOpticalInputs inputs;
            if (!native_world631c_inputs(fields, inputs, failure)) {
                return false;
            }
            output = inputs.absorption_image == slot || inputs.base.alternate_preload == slot ||
                std::ranges::any_of(inputs.base.images, [slot](const auto &image) {
                return image && *image == slot;
            });
            return true;
        }
        if (admission.program == "world_6e49_reference") {
            NativeWorldOpticalInputs inputs;
            if (!native_world6e49_inputs(fields, inputs, failure)) {
                return false;
            }
            output =
                inputs.absorption_image == slot || std::ranges::any_of(inputs.base.images, [slot](const auto &image) {
                return image && *image == slot;
            });
            return true;
        }
        if (admission.program == "world_3511_reference") {
            NativeWorldOpticalInputs inputs;
            if (!native_world3511_inputs(fields, inputs, failure)) {
                return false;
            }
            output =
                inputs.absorption_image == slot || std::ranges::any_of(inputs.base.images, [slot](const auto &image) {
                return image && *image == slot;
            });
            return true;
        }
        if (admission.program == "world_7f9d_reference") {
            NativeWorldOpticalInputs inputs;
            if (!native_world7f9d_inputs(fields, inputs, failure)) {
                return false;
            }
            output =
                inputs.absorption_image == slot || std::ranges::any_of(inputs.base.images, [slot](const auto &image) {
                return image && *image == slot;
            });
            return true;
        }
        if (admission.program == "packed_weapon_two_surface_lens_native") {
            NativeWeaponTwoSurfaceInputs inputs;
            if (!native_weapon_two_surface_inputs(fields, inputs, failure)) {
                return false;
            }
            output = inputs.absorption_image == slot ||
                std::ranges::find(inputs.colour_images, slot) != inputs.colour_images.end() ||
                std::ranges::find(inputs.normal_images, slot) != inputs.normal_images.end() ||
                std::ranges::find(inputs.angular_images, slot) != inputs.angular_images.end();
            return true;
        }
        if (admission.program == "packed_weapon_pair_native" ||
            admission.program == "packed_weapon_pair_anisotropic_native") {
            NativeWeaponPairInputs inputs;
            if (!native_weapon_pair_inputs(fields, inputs, failure)) {
                return false;
            }
            output = std::ranges::find(inputs.images, slot) != inputs.images.end() || inputs.direction_image == slot ||
                inputs.screen_preload == slot;
            return true;
        }
        if (admission.program == "packed_weapon_scope_anisotropic_native") {
            NativeScopeAnisotropicInputs inputs;
            if (!native_scope_anisotropic_inputs(fields, inputs, failure)) {
                return false;
            }
            output = slot == inputs.colour_image || slot == inputs.normal_image || slot == inputs.opacity_image ||
                slot == inputs.angular_image || slot == inputs.direction_image;
            return true;
        }
        if (admission.program == "packed_weapon_height_optical_native") {
            NativeWeaponHeightOpticalInputs inputs;
            if (!native_weapon_height_optical_inputs(fields, inputs, failure)) {
                return false;
            }
            output = slot == inputs.colour_image || slot == inputs.normal_image || slot == inputs.absorption_image ||
                slot == inputs.angular_image || slot == inputs.height_image || slot == inputs.layer_angular_image ||
                slot == inputs.layer_emission_image;
            return true;
        }
        if (c.pixel_shader == rules::r_PS_CHANNEL_ATLAS) {
            std::array<std::uint32_t, 2> atlas;
            if (!channel_atlas_images(fields, atlas, failure)) {
                return false;
            }
            if (atlas[0] == slot || atlas[1] == slot) {
                output = true;
                return true;
            }
        }
        if (c.pixel_shader == rules::r_PS_WATCH_RTT) {
            std::uint32_t local;
            if (!watch_rtt_image(fields, local, failure)) {
                return false;
            }
            output = local == slot;
            return true;
        }
        if ((admission.program == "packed_weapon_lens_native" ||
                admission.program == "packed_weapon_lens_front_native" ||
                admission.program == "packed_weapon_anisotropic_native") &&
            native_weapon_optical_material(fields)) {
            NativeWeaponOpticalInputs inputs;
            if (!native_weapon_optical_inputs(fields, inputs, failure)) {
                return false;
            }
            if (inputs.absorption_image == slot || inputs.angular_image == slot || inputs.anisotropy_image == slot) {
                output = true;
                return true;
            }
        }
        if (admission.program == "packed_blend_f65c_native" && native_absorption_film_material(fields)) {
            NativeAbsorptionFilmInputs inputs;
            if (!native_absorption_film_inputs(fields, inputs, failure)) {
                return false;
            }
            if (inputs.absorption_image == slot ||
                std::ranges::find(inputs.angular_images, slot) != inputs.angular_images.end()) {
                output = true;
                return true;
            }
        }
        if (admission.program == "packed_transmission_native" && native_layered_transmission_material(fields)) {
            NativeLayeredTransmissionInputs inputs;
            if (!native_layered_transmission_inputs(fields, inputs, failure)) {
                return false;
            }
            if (std::ranges::any_of(inputs.angular_images,
                    [slot](const auto image) {
                return image == slot;
            }) ||
                std::ranges::any_of(inputs.absorption_images, [slot](const auto image) {
                return image == slot;
            })) {
                output = true;
                return true;
            }
        }
        if ((admission.program == "packed_ga_variants_absorption_native" ||
                admission.program == "packed_ga_variants_anisotropic_absorption_native") &&
            native_primary_light_material(fields)) {
            NativeOpaqueOpticalInputs inputs;
            if (!native_opaque_optical_inputs(fields, inputs, failure)) {
                return false;
            }
            if (inputs.absorption_image == slot || inputs.anisotropy_image == slot) {
                output = true;
                return true;
            }
        }
        if (admission.program == "packed_ga_optical_emission_native" && native_optical_emission_material(fields)) {
            NativeOpticalEmissionInputs inputs;
            if (!native_optical_emission_inputs(fields, inputs, failure)) {
                return false;
            }
            if (inputs.absorption_image == slot || inputs.emission_image == slot || inputs.curve_image == slot) {
                output = true;
                return true;
            }
        }
        if (native_primary_light_material(fields)) {
            std::optional<std::uint32_t> screen_mask;
            if (!native_primary_screen_mask_image(fields, screen_mask, failure)) {
                return false;
            }
            if (screen_mask == slot) {
                output = true;
                return true;
            }
            if (admission.program == "packed_ga_plain_beer_native") {
                NativeGaVariantInputs inputs;
                if (!native_ga_variant_inputs(fields, inputs, failure)) {
                    return false;
                }
                if (inputs.absorption_image == slot) {
                    output = true;
                    return true;
                }
            }
            if (admission.program == "packed_ga_variants_emission_native") {
                NativeGaVariantInputs inputs;
                if (!native_ga_variant_inputs(fields, inputs, failure)) {
                    return false;
                }
                if (!inputs.extra) {
                    failure = {"invalid_content", "Own GA emission programme has no actual extra source inputs"};
                    return false;
                }
                const auto &extra = *inputs.extra;
                if (extra.mask_image == slot || extra.disturbance_image == slot ||
                    std::ranges::any_of(extra.emission_images,
                        [slot](const auto image) {
                    return image == slot;
                }) ||
                    std::ranges::any_of(extra.curve_images, [slot](const auto image) {
                    return image == slot;
                })) {
                    output = true;
                    return true;
                }
            }

            if (admission.program == "packed_blend_d886_native") {
                NativeAnisotropicPrimaryInputs anisotropic;
                if (!native_anisotropic_primary_inputs(fields, anisotropic, failure)) {
                    return false;
                }
                if (anisotropic.image == slot) {
                    output = true;
                    return true;
                }
            }
            if (admission.program == "packed_ga_native_emission" ||
                admission.program == "packed_ga_native_emission_masked") {
                NativeEmissionPrimaryInputs inputs;
                if (!native_emission_primary_inputs(fields, inputs, failure)) {
                    return false;
                }
                if (inputs.mask_image == slot || inputs.disturbance_image == slot ||
                    std::ranges::any_of(inputs.emission_images, [slot](const auto image) {
                    return image == slot;
                })) {
                    output = true;
                    return true;
                }
            }
            if (admission.program == "packed_distorted_variants_native") {
                NativeDistortedPrimaryInputs inputs;
                if (!native_distorted_primary_inputs(fields, inputs, failure)) {
                    return false;
                }
                if (inputs.extra_emission == slot || inputs.extra_curve == slot) {
                    output = true;
                    return true;
                }
            }
            if (admission.program == "packed_height_scatter_native" ||
                admission.program == "packed_height_absorption_native") {
                NativeHeightOpticalInputs inputs;
                if (!native_height_optical_inputs(fields, inputs, failure)) {
                    return false;
                }
                if (std::ranges::any_of(inputs.absorption_images, [slot](const auto image) {
                    return image == slot;
                })) {
                    output = true;
                    return true;
                }
            }
            std::optional<std::uint32_t> occlusion;
            if (!native_primary_occlusion_image(fields, occlusion, failure)) {
                return false;
            }
            if (occlusion == slot) {
                output = true;
                return true;
            }
            std::optional<std::uint32_t> absorption;
            if (!native_primary_absorption_image(fields, absorption, failure)) {
                return false;
            }
            if (absorption == slot) {
                output = true;
                return true;
            }
            std::array<std::uint32_t, 4> angular_words;
            std::optional<std::uint32_t> angular_image;
            if (!native_primary_angular_inputs(fields, angular_words, angular_image, failure)) {
                return false;
            }
            if (angular_image == slot) {
                output = true;
                return true;
            }
            if (c.layers) {
                NativeLayeredPrimaryInputs layers;
                if (!native_layered_primary_inputs(fields, layers, failure)) {
                    return false;
                }
                if (std::ranges::any_of(layers.angular_images, [slot](const auto image) {
                    return image == slot;
                })) {
                    output = true;
                    return true;
                }
            }
        }
        const auto image = [slot](std::optional<std::uint32_t> value) {
            return value && *value == slot;
        };
        const auto emission = [slot](const std::optional<MaterialEmission> &value) {
            return value && value->image == slot;
        };
        if (image(c.color) || image(c.normal) || image(c.opacity) || image(c.tint_mask) || emission(c.emission) ||
            (c.distortion && c.distortion->image == slot) || (c.height_weights && c.height_weights->image == slot)) {
            output = true;
            return true;
        }
        if (c.layers) {
            if (image(c.layers->mask)) {
                output = true;
                return true;
            }
            for (const auto &layer : c.layers->fields) {
                if (!layer) {
                    continue;
                }
                if (image(layer->color) || image(layer->normal) || image(layer->opacity) || emission(layer->emission) ||
                    (layer->transmission &&
                        (image(layer->transmission->absorption) || image(layer->transmission->thickness)))) {
                    output = true;
                    return true;
                }
            }
        }
        if (c.transmission) {
            const auto &t = *c.transmission;
            if (t.image == slot || image(t.coverage) || (t.thickness && t.thickness->image == slot) ||
                (t.layer &&
                    (t.layer->color == slot || t.layer->normal == slot || t.layer->absorption == slot ||
                        t.layer->thickness.image == slot))) {
                output = true;
                return true;
            }
        }
        output = false;
        return true;
    }
    bool no_extra_vertex_streams(
        const asset::MeshData &mesh, bool &operation_output, diagnostics::Failure &operation_failure) {
        if (mesh.payload.format == "ff24.world_mesh") {
            operation_output = bool(false);
            return true;
        }
        model_geometry::SurfaceSnapshot record;
        if (!model_geometry::mesh_record(mesh, record, operation_failure)) {
            return false;
        }
        const auto &header = record.header;
        for (const auto offset : std::span{model_geometry::snapshot_layout(record).extra_streams}.first<4>()) {
            std::uint32_t read_3;
            if (!u32(header, offset, read_3, operation_failure)) {
                return false;
            }
            if (read_3 != UINT32_MAX) {
                operation_output = bool(false);
                return true;
            }
        }
        operation_output = bool(true);
        return true;
    }
    /** @brief 与自身 D1EE/e0AA 的25节点相同次序还原 f32 位置；不复用旧 double CPU 解码。
     * @note volatile 中间值与 precise 模式阻止常量除法重排、FMA 或更宽精度合并。
     */
#if defined(_MSC_VER)
#pragma float_control(precise, on, push)
#endif
    static std::array<float, 3> source31_position(std::uint64_t packed, const std::array<float, 4> &bounds) {
        std::array<float, 3> result;
        for (std::size_t lane = 0; lane < 3; ++lane) {
            volatile float divisor = 2097151.0f;
            volatile float normalized = float((packed >> (lane * 21)) & 2097151u) / divisor;
            volatile float doubled = normalized * 2.f;
            volatile float signed_position = doubled - 1.f;
            volatile float scaled = bounds[3] * signed_position;
            volatile float position = bounds[lane] + scaled;
            result[lane] = position;
        }
        return result;
    }
#if defined(_MSC_VER)
#pragma float_control(pop)
#endif
    /** @brief 只在独立 World v2 能力与同一原始 Surface/文件行验证后发布真实 source buffer 与位置。 */
    static bool source31_vertices(const asset::MeshData &mesh,
        const WorldMaterialReference *reference,
        material::VertexMaterialInputs &output,
        diagnostics::Failure &failure) {
        const auto unavailable = [&](std::string detail) {
            failure = {"required_input_missing", "native_world_source31: " + std::move(detail)};
            return false;
        };
        if (!reference || reference->policy != world_material_reference_policy ||
            reference->vertex_material != world_absent_colour_reference_policy ||
            reference->smodel_source != world_smodel_source_reference_policy || !reference->source ||
            mesh.payload.provider_id != "native" || mesh.payload.format != "ff24.surface" ||
            mesh.payload.version != 1 || mesh.skin || !mesh.uvs || !mesh.normals || !mesh.tangents) {
            return unavailable(
                "the actual World v2 file-source and absent-colour reference requests are required; old World v1/Model2/native_fields do not authorize this consumer");
        }
        model_geometry::SurfaceSnapshot snapshot;
        if (!model_geometry::mesh_record(mesh, snapshot, failure)) {
            return false;
        }
        if (snapshot.world_surface_source_issue) {
            return unavailable(*snapshot.world_surface_source_issue);
        }
        if (snapshot.world_material_policy != reference->policy ||
            snapshot.world_vertex_material_policy != reference->vertex_material || !snapshot.world_surface_source ||
            !snapshot.packed_positions || !snapshot.buffer_source) {
            return unavailable("original row, packed position range or frozen Surface provenance is absent");
        }
        const auto &source = *snapshot.world_surface_source;
        const auto &buffer = *snapshot.buffer_source;
        const auto &layout = model_geometry::snapshot_layout(snapshot);
        if (source.policy != world_smodel_source_reference_policy || source.world != *reference->source ||
            source.rows.empty() || source.model_source.empty() || source.model_revision.empty() ||
            source.model_key.size() != 16 || buffer.decoded_sha256.size() != 64 ||
            buffer.info.size() != layout.buffer_size || snapshot.header.size() != layout.surface_size ||
            !snapshot.colors.empty()) {
            return unavailable("complete WorldRef, file model/header identity and original buffer provenance differ");
        }
        std::uint32_t vertices, colour_offset, packed_offset, buffer_bytes;
        if (!u32(snapshot.header, layout.vertices, vertices, failure) ||
            !u32(snapshot.header, layout.color_offset, colour_offset, failure) ||
            !u32(snapshot.header, layout.position_offset, packed_offset, failure) ||
            !u32(buffer.info, layout.buffer_bytes, buffer_bytes, failure)) {
            return false;
        }
        if (vertices != mesh.positions.size() || colour_offset != UINT32_MAX ||
            snapshot.packed_positions->size() != std::size_t(vertices) * 8 || packed_offset > buffer_bytes ||
            std::size_t(vertices) * 8 > buffer_bytes - packed_offset) {
            return unavailable("the same original vertex count/offset and absent colour stream are required");
        }
        const auto &row = source.rows.front();
        for (const auto &candidate : source.rows) {
            std::uint16_t table;
            if (candidate.metadata.size() != 4 || candidate.data.size() != 32 ||
                !model_geometry::u16(candidate.metadata, 0, table, failure)) {
                return unavailable("the complete parallel4B and32B rows are required");
            }
            if (table != candidate.model_table || candidate.metadata[2] != candidate.lod ||
                candidate.metadata[3] != candidate.surface || candidate.surface != mesh.surface_index ||
                candidate.data != row.data) {
                return unavailable(
                    "all equivalent original model-table/LOD/Surface aliases must have identical32B rows");
            }
        }
        std::array<float, 4> bounds;
        float new_scale;
        if (!model_geometry::f32(snapshot.header, layout.position_scale, new_scale, failure)) {
            return false;
        }
        std::array<float, 3> extents;
        for (std::size_t lane = 0; lane < 3; ++lane) {
            float centre;
            if (!model_geometry::f32(row.data, lane * 4, bounds[lane], failure) ||
                !model_geometry::f32(snapshot.header, layout.bounds_center[lane], centre, failure) ||
                !model_geometry::f32(snapshot.header, layout.bounds_extent[lane], extents[lane], failure)) {
                return false;
            }
            const float expected = new_scale > 0 ? 0.f : centre;
            if (std::bit_cast<std::uint32_t>(expected) != std::bit_cast<std::uint32_t>(bounds[lane])) {
                return unavailable("Source31 row centre differs from the same original XSurface");
            }
        }
        if (!model_geometry::f32(row.data, 12, bounds[3], failure)) {
            return false;
        }
        const float expected_scale = new_scale > 0 ? new_scale : std::max({extents[0], extents[1], extents[2]});
        if (std::bit_cast<std::uint32_t>(expected_scale) != std::bit_cast<std::uint32_t>(bounds[3])) {
            return unavailable("Source31 scale differs from the same original XSurface");
        }
        material::VertexMaterialInputs result;
        result.positions.emplace();
        result.positions->reserve(vertices);
        for (std::size_t vertex = 0; vertex < vertices; ++vertex) {
            std::uint64_t packed;
            if (!u64(*snapshot.packed_positions, vertex * 8, packed, failure)) {
                return false;
            }
            result.positions->push_back(source31_position(packed, bounds));
        }
        // offset0 是所选真实行的紧凑视图，不是原生 row0；后续直接接同一原始 N×8B 区间。
        result.source_buffer = row.data;
        result.source_buffer.insert(
            result.source_buffer.end(), snapshot.packed_positions->begin(), snapshot.packed_positions->end());
        // 本请求单独选择自身 VS 缺颜色流的 literal1 输出，不宣称当前 native colour-base==0。
        result.colors = std::vector<asset::Vec4>(vertices, {1.f, 1.f, 1.f, 1.f});
        if (!result.validate(vertices, failure)) {
            return false;
        }
        output = std::move(result);
        return true;
    }
    /** @brief 从同一完整 World 来源准备实际两/三层的原 UV、颜色 lane 和法线平面。
     * @param[in] colour_lanes B350 为2、A02为0、81445为3；分别保留原 xy/zw0、无颜色或 xyz/w0。
     * @param[in] expected_layers 自身来源要求的总层数；不据快照自动扩权其它程序。
     * @note 完整 World 身份、同 zone 原字及全部平面长度必须一致；失败不发布 output，不制造页表或当前 draw。
     */
    bool world_file_layer_vertices(const asset::MeshData &mesh,
        const WorldMaterialReference *world_reference,
        std::uint32_t colour_lanes,
        std::uint32_t expected_layers,
        material::VertexMaterialInputs &operation_output,
        diagnostics::Failure &operation_failure) {
        const bool has_vertex_colour = colour_lanes != 0;
        if ((expected_layers != 2 && expected_layers != 3) || colour_lanes > 3 ||
            mesh.payload.provider_id != "native" || mesh.payload.version != 1 ||
            mesh.payload.format != "ff24.world_mesh" || mesh.skin || !mesh.uvs || !mesh.normals || !mesh.tangents ||
            !world_reference || world_reference->policy != world_material_reference_policy ||
            !world_reference->source) {
            operation_failure = {"required_input_missing",
                "native_world_layer_geometry: own World programme needs its actual reference-geometry request, complete World source and original World mesh N/T/UV"};
            return false;
        }
        WorldMeshSnapshot snapshot;
        WorldMeshLayout layout;
        if (!read_world_mesh_snapshot(mesh.payload, snapshot, layout) ||
            snapshot.material_policy != world_material_reference_policy || !snapshot.layer_source ||
            *snapshot.layer_source != *world_reference->source || (has_vertex_colour && !snapshot.ugb52_colour) ||
            !snapshot.ugb68_normal1 || (expected_layers == 3 && !snapshot.ugb72_normal2)) {
            operation_failure = {"required_input_missing",
                "native_world_layer_present_streams: full World identity and original NF68, required NF72 and source COLOR52 planes must be retained; old snapshots, missing streams and unrelated policies do not supply defaults"};
            return false;
        }
        std::uint32_t vertices, layers, source_class, colour_offset, normal1_offset, normal2_offset = 0;
        std::uint16_t surface_vertices;
        if (!u32(snapshot.ugb, layout.draw_vertices, vertices, operation_failure) ||
            !u32(snapshot.ugb, layout.layer_count, layers, operation_failure) ||
            !u32(snapshot.ugb, layout.stream_source, source_class, operation_failure) ||
            !u32(snapshot.ugb, layout.colour, colour_offset, operation_failure) ||
            !u32(snapshot.ugb, layout.normal1, normal1_offset, operation_failure) ||
            (expected_layers == 3 && !u32(snapshot.ugb, layout.normal2, normal2_offset, operation_failure)) ||
            !model_geometry::u16(snapshot.surface, layout.surface_vertices, surface_vertices, operation_failure)) {
            return false;
        }
        if (source_class != layout.file_stream_source || (has_vertex_colour ? !colour_offset : colour_offset != 0) ||
            !normal1_offset || (expected_layers == 3 && !normal2_offset) || layers != expected_layers || !vertices ||
            vertices != surface_vertices || vertices != mesh.positions.size() || mesh.uvs->size() != vertices ||
            mesh.normals->size() != vertices || mesh.tangents->size() != vertices ||
            snapshot.uv_layers.size() != std::size_t(vertices) * expected_layers * 8 ||
            (has_vertex_colour && snapshot.ugb52_colour->size() != std::size_t(vertices) * 4) ||
            snapshot.ugb68_normal1->size() != std::size_t(vertices) * 4 ||
            (expected_layers == 3 && snapshot.ugb72_normal2->size() != std::size_t(vertices) * 4)) {
            operation_failure = {"required_input_missing",
                "native_world_layer_present_streams: own same-zone FFFF file row, expected two/three complete UV planes and present normal-frame/colour extents are required; no runtime page or absent-stream fallback is selected"};
            return false;
        }
        material::VertexMaterialInputs result;
        std::vector<std::array<float, 4>> colours(has_vertex_colour ? vertices : 0), frames(vertices),
            frames2(expected_layers == 3 ? vertices : 0);
        result.texcoords.resize(expected_layers);
        for (auto &channel : result.texcoords) {
            channel.resize(vertices);
        }
        for (std::size_t vertex = 0; vertex < vertices; ++vertex) {
            std::uint32_t frame;
            if (!u32(*snapshot.ugb68_normal1, vertex * 4, frame, operation_failure)) {
                return false;
            }
            if (has_vertex_colour) {
                std::uint32_t colour;
                if (!u32(*snapshot.ugb52_colour, vertex * 4, colour, operation_failure)) {
                    return false;
                }
                colours[vertex] = {float(colour & 255u) * std::bit_cast<float>(0x3b808081u),
                    float((colour >> 8u) & 255u) * std::bit_cast<float>(0x3b808081u),
                    colour_lanes == 3 ? float((colour >> 16u) & 255u) * std::bit_cast<float>(0x3b808081u) : 0.f,
                    0.f};
            }
            std::uint32_t second_frame = 0;
            if (expected_layers == 3 && !u32(*snapshot.ugb72_normal2, vertex * 4, second_frame, operation_failure)) {
                return false;
            }
            for (std::size_t lane = 0; lane < 4; ++lane) {
                const float scaled = float((frame >> (lane * 8u)) & 255u) * std::bit_cast<float>(0x3c008081u);
                frames[vertex][lane] = scaled - 1.f;
                if (expected_layers == 3) {
                    const float second_scaled =
                        float((second_frame >> (lane * 8u)) & 255u) * std::bit_cast<float>(0x3c008081u);
                    frames2[vertex][lane] = second_scaled - 1.f;
                }
            }
            for (std::size_t channel = 0; channel < expected_layers; ++channel) {
                for (std::size_t lane = 0; lane < 2; ++lane) {
                    std::uint32_t word;
                    if (!u32(snapshot.uv_layers,
                            vertex * expected_layers * 8 + channel * 8 + lane * 4,
                            word,
                            operation_failure)) {
                        return false;
                    }
                    if (!channel && std::bit_cast<std::uint32_t>((*mesh.uvs)[vertex][lane]) != word) {
                        operation_failure = {"invalid_content",
                            "World layer public primary UV differs from its actual original file plane"};
                        return false;
                    }
                    result.texcoords[channel][vertex][lane] = std::bit_cast<float>(word);
                }
            }
        }
        if (has_vertex_colour) {
            result.colors = std::move(colours);
        }
        result.normal_transforms.push_back(std::move(frames));
        if (expected_layers == 3) {
            result.normal_transforms.push_back(std::move(frames2));
        }
        if (!result.validate(vertices, operation_failure)) {
            return false;
        }
        operation_output = std::move(result);
        return true;
    }
    /** @brief 真原字经既有位置source_buffer和loc19转发；不使用公有VBO归一化的N/T。 */
    static bool worldd591_vertices(const asset::MeshData &mesh,
        const WorldMaterialReference *reference,
        material::VertexMaterialInputs &output,
        diagnostics::Failure &failure) {
        const auto reject = [&](std::string detail) {
            failure = {"native_runtime_input_unavailable", "native_worldd591_vertex_frame: " + detail};
            return false;
        };
        if (!reference || reference->file_pose != world_file_pose_reference_policy) {
            return reject("the explicit World file-pose/frame reference request is absent");
        }
        material::VertexMaterialInputs result;
        if (!source31_vertices(mesh, reference, result, failure)) {
            return false;
        }
        model_geometry::SurfaceSnapshot source;
        if (!model_geometry::mesh_record(mesh, source, failure)) {
            return false;
        }
        if (source.world_file_pose_policy != reference->file_pose || !source.packed_frames || !source.buffer_source ||
            source.packed_frames->size() != mesh.positions.size() * 4) {
            return reject(
                "the own marker and complete original10109 vertex frame plane are required; old Source31 position permission does not supply them");
        }
        const auto &layout = model_geometry::snapshot_layout(source);
        std::uint32_t frame_offset, buffer_bytes;
        if (!u32(source.header, layout.frame_offset, frame_offset, failure) ||
            !u32(source.buffer_source->info, layout.buffer_bytes, buffer_bytes, failure)) {
            return false;
        }
        if (frame_offset > buffer_bytes || source.packed_frames->size() > buffer_bytes - frame_offset) {
            return reject("the original frame range exceeds its authenticated Surface buffer");
        }
        std::vector<asset::Vec4> words;
        words.reserve(mesh.positions.size());
        for (std::size_t vertex = 0; vertex < mesh.positions.size(); ++vertex) {
            std::uint32_t word;
            if (!u32(*source.packed_frames, vertex * 4, word, failure)) {
                return false;
            }
            words.push_back({float(word & 65535u), float(word >> 16u), 0.f, 0.f});
        }
        result.material_values.push_back(std::move(words));
        if (!result.validate(mesh.positions.size(), failure)) {
            return false;
        }
        output = std::move(result);
        return true;
    }
    /** @brief 同一个实际文件来源准备初读和reprepare的逐放置输入；不制造preview identity。 */
    bool worldd591_material_instances(const MaterialSnapshot &fields,
        const asset::MeshData &mesh,
        const asset::SceneGeometry *scene,
        std::uint32_t mesh_index,
        std::vector<asset::MaterialInstancePreparation> &output,
        diagnostics::Failure &failure) {
        const auto reject = [&](std::string detail) {
            failure = {"native_runtime_input_unavailable", "native_worldd591_file_pose: " + detail};
            return false;
        };
        NativeWorldD591Inputs inputs;
        if (!native_worldd591_inputs(fields, inputs, failure)) {
            return false;
        }
        if (!scene || mesh_index >= scene->meshes.size() || scene->meshes[mesh_index].payload != mesh.payload) {
            return reject(
                "the actual same-Scene mesh and source payload are required; standalone/identity instances are not authorized");
        }
        model_geometry::SurfaceSnapshot source;
        if (!model_geometry::mesh_record(mesh, source, failure)) {
            return false;
        }
        const auto &reference = *fields.world_reference;
        if (source.world_file_pose_policy != reference.file_pose || !source.world_surface_source ||
            source.world_surface_source->world != *reference.source || source.world_surface_source->rows.empty()) {
            return reject("complete same-World/model/LOD/Surface ownership is absent");
        }
        std::optional<std::uint32_t> owner;
        std::optional<std::uint32_t> level;
        for (std::size_t model = 0; model < scene->models.size(); ++model) {
            for (std::size_t lod = 0; lod < scene->models[model].lods.size(); ++lod) {
                if (std::ranges::find(scene->models[model].lods[lod].meshes, mesh_index) !=
                    scene->models[model].lods[lod].meshes.end()) {
                    if (owner) {
                        return reject("the selected file Surface has no unique scene model/LOD owner");
                    }
                    owner = static_cast<std::uint32_t>(model);
                    level = static_cast<std::uint32_t>(lod);
                }
            }
        }
        if (!owner || !level) {
            return reject("the selected file Surface has no scene model/LOD owner");
        }
        std::vector<asset::MaterialInstancePreparation> result;
        for (std::size_t index = 0; index < scene->model_instances.size(); ++index) {
            const auto &placement = scene->model_instances[index];
            if (placement.model_index != *owner) {
                continue;
            }
            const auto &payload = placement.payload;
            if (payload.provider_id != "native" || payload.format != "ff24.placement" ||
                (payload.version != 1 && payload.version != 2)) {
                return reject("the selected placement lacks its original FF24 file payload");
            }
            WorldPlacementSnapshot pose;
            WorldPlacementLayout layout;
            if (!read_world_placement(payload, pose, layout) || !pose.file_reference ||
                pose.file_reference->policy != world_file_pose_reference_policy ||
                pose.file_reference->world != *reference.source ||
                pose.instance_index >= pose.file_reference->instance_count) {
                return reject("the complete file pose, collection and same-World permission are required");
            }
            std::uint16_t model_table;
            std::uint32_t first, count;
            if (!model_geometry::u16(pose.collection, layout.model_index, model_table, failure) ||
                !u32(pose.collection, layout.first_instance, first, failure) ||
                !u32(pose.collection, layout.instance_count, count, failure)) {
                return false;
            }
            if (model_table != pose.file_reference->model_table || first > pose.file_reference->instance_count ||
                count > pose.file_reference->instance_count - first || pose.instance_index < first ||
                pose.instance_index - first >= count ||
                std::ranges::none_of(source.world_surface_source->rows, [&](const auto &row) {
                return row.model_table == model_table && row.lod == *level && row.surface == mesh.surface_index;
            })) {
                return reject("original collection index and model-table/LOD/Surface ownership differ");
            }
            asset::SceneTransform expected;
            if (!world_file_pose(pose.pose, layout, expected, failure)) {
                return false;
            }
            if (expected != placement.transform) {
                return reject("the public placement no longer matches its original file pose");
            }
            asset::Vec4 q_words{};
            float norm = 0;
            for (std::size_t lane = 0; lane < 4; ++lane) {
                std::uint16_t word;
                if (!model_geometry::u16(pose.pose, layout.quaternion + lane * 2, word, failure)) {
                    return false;
                }
                q_words[lane] = float(word);
                const float q = float(word) * (2.f / 65535.f) - 1.f;
                const float vs_divided = float(word) / 65535.f;
                const float vs_doubled = vs_divided * 2.f;
                const float vs_q = vs_doubled - 1.f;
                if (std::bit_cast<std::uint32_t>(q) != std::bit_cast<std::uint32_t>(vs_q)) {
                    return reject(
                        "the verified file domain requires equal VS-divided and PS-multiplied pose components");
                }
                norm += q * q;
            }
            std::uint16_t scale;
            if (!model_geometry::u16(pose.pose, layout.scale, scale, failure)) {
                return false;
            }
            // 当前已证文件域的归一化不会改变q；其它文件pose留明确输入门，不近似套用。
            if (norm != 1.f || !std::isfinite(half_float(scale)) || half_float(scale) < 1e-6f) {
                return reject("the independently verified unit-norm file quaternion/positive halfscale domain differs");
            }
            asset::MaterialInstancePreparation prepared;
            prepared.source = asset::MaterialInstanceSource::scene_model;
            prepared.placement = static_cast<std::uint32_t>(index);
            prepared.inputs = material::InstanceMaterialInputs{{q_words, {float(scale), 0.f, 0.f, 0.f}}};
            if (!prepared.inputs->validate(2, failure)) {
                return false;
            }
            result.push_back(std::move(prepared));
        }
        if (result.empty()) {
            return reject("no actual file placement matches this World Surface; no identity or row0 is substituted");
        }
        output = std::move(result);
        return true;
    }
    /** @brief 由两个各自核验的 World Surface caller 准备原 byteRGBA / 缺流参考颜色；单位 alpha 不授予最终帧。
     * @param[in] missing_colour 原颜色范围或参考权限缺失时的调用方诊断。
     * @param[in] nonunit_colour 原 byte3 非单位值时的调用方运行期边界。
     * @note 不分配 positions 或伪造原颜色 bytes；输出只在自身完整 World/Surface 资格后使用。
     */
    static bool world_unit_colour_inputs(const asset::MeshData &mesh,
        const model_geometry::SurfaceSnapshot &source,
        const WorldMaterialReference &reference,
        material::VertexMaterialInputs &result,
        diagnostics::Failure &operation_failure,
        const diagnostics::Failure &missing_colour,
        const diagnostics::Failure &nonunit_colour) {
        std::uint32_t colour_offset;
        if (!u32(source.header,
                model_geometry::snapshot_layout(source).color_offset,
                colour_offset,
                operation_failure)) {
            return false;
        }
        if (colour_offset == UINT32_MAX && source.colors.empty() &&
            source.world_vertex_material_policy == world_absent_colour_reference_policy &&
            reference.vertex_material == world_absent_colour_reference_policy) {
            // own VS95 的缺流参考分支为 FFFFFFFF；byte3 对应 COLOR.x，独立缺流请求不观测当前 selector。
            result.colors = std::vector<asset::Vec4>(mesh.positions.size(), {1.f, 1.f, 1.f, 1.f});
        } else {
            if (colour_offset == UINT32_MAX || source.colors.size() != mesh.positions.size() * 4u) {
                operation_failure = missing_colour;
                return false;
            }
            auto &colours = result.colors.emplace<std::vector<asset::Vec4>>();
            colours.reserve(mesh.positions.size());
            constexpr float normalize_byte = std::bit_cast<float>(std::uint32_t{0x3b808081u});
            for (std::size_t at = 0; at < source.colors.size(); at += 4) {
                if (source.colors[at + 3] != 255u) {
                    operation_failure = nonunit_colour;
                    return false;
                }
                colours.push_back({source.colors[at] * normalize_byte,
                    source.colors[at + 1] * normalize_byte,
                    source.colors[at + 2] * normalize_byte,
                    source.colors[at + 3] * normalize_byte});
            }
        }
        return true;
    }
    bool material_vertices(const MaterialAdmission &admission,
        const asset::MeshData &mesh,
        material::VertexMaterialInputs &operation_output,
        diagnostics::Failure &operation_failure,
        const WorldMaterialReference *world_reference) {
        if (admission.program == "world_d591_reference") {
            return worldd591_vertices(mesh, world_reference, operation_output, operation_failure);
        }

        if (admission.program == "world_d2d_masked_reference" || admission.program == "world_fe11_reference") {
            return source31_vertices(mesh, world_reference, operation_output, operation_failure);
        }
        material::VertexMaterialInputs result;
        if (admission.state != "candidate") {
            operation_failure = {"material_program_unrecognized",
                localization::message(
                    "message.material-vertices.iw_ff24_material_has_no_admitted_native_configuration")};
            return false;
        }
        if (admission.algorithm == "material.eye") {
            operation_output = std::move(result);
            return true;
        }
        if (admission.configuration && std::holds_alternative<MaterialScopeConfiguration>(*admission.configuration)) {
            operation_failure = {"native_runtime_input_unavailable",
                "native_weapon_scope_eye_relief_inputs: own VS855 eye-relief varying depends on cb3[258].xyz, original per-instance transform/eye projections and vertex position. Primary mesh UV and reference material defaults do not supply this required material vertex channel"};
            return false;
        }
        const auto *configuration =
            admission.configuration ? std::get_if<MaterialSurfaceConfiguration>(&*admission.configuration) : nullptr;
        if (!configuration) {
            operation_failure = {"invalid_content", "Material candidate has no surface configuration"};
            return false;
        }
        if (admission.program == "world_b167_reference") {
            if (mesh.payload.provider_id != "native" || mesh.payload.format != "ff24.surface" ||
                mesh.payload.version != 1 || mesh.skin || !mesh.uvs || !mesh.normals || !mesh.tangents) {
                operation_failure = {"required_input_missing",
                    "WorldB167 requires its own actual file Surface, primary UV and reference N/T; native packed World pages or Model2 are not qualified"};
                return false;
            }
            model_geometry::SurfaceSnapshot source;
            if (!model_geometry::mesh_record(mesh, source, operation_failure)) {
                return false;
            }
            if (source.world_material_policy != world_material_reference_policy || !source.buffer_source ||
                !world_reference || world_reference->policy != world_material_reference_policy ||
                !world_reference->source || source.world_surface_source_issue || !source.world_surface_source ||
                source.world_surface_source->world != *world_reference->source) {
                operation_failure = {"required_input_missing",
                    "WorldB167 Surface requires its independent World policy, matching complete WorldRef and original buffer provenance"};
                return false;
            }
            // 本 PS 活跃文件局部根不消费 COLOR；保留公共未消费载体，不生成原生白色或 alpha。
            operation_output = std::move(result);
            return true;
        }
        if (admission.program == "world_e7f5_reference") {
            if (mesh.payload.provider_id != "native" || mesh.payload.format != "ff24.surface" ||
                mesh.payload.version != 1 || mesh.skin || !mesh.uvs || !mesh.normals || !mesh.tangents) {
                operation_failure = {"required_input_missing",
                    "WorldE7F5 requires its own actual file Surface, primary UV and reference N/T; native packed World pages or Model2 are not qualified"};
                return false;
            }
            model_geometry::SurfaceSnapshot source;
            if (!model_geometry::mesh_record(mesh, source, operation_failure)) {
                return false;
            }
            if (source.world_material_policy != world_material_reference_policy || !source.buffer_source ||
                !world_reference || world_reference->policy != world_material_reference_policy ||
                !world_reference->source || source.world_surface_source_issue || !source.world_surface_source ||
                source.world_surface_source->world != *world_reference->source) {
                operation_failure = {"required_input_missing",
                    "WorldE7F5 Surface requires its independent World policy, matching complete WorldRef and original buffer provenance"};
                return false;
            }
            // 本 PS 活跃文件局部根不消费 COLOR；保留公共未消费载体，不生成原生白色或 alpha。
            operation_output = std::move(result);
            return true;
        }
        if (admission.program == "world_8c3a_reference") {
            if (mesh.payload.provider_id != "native" || mesh.payload.format != "ff24.surface" ||
                mesh.payload.version != 1 || mesh.skin || !mesh.uvs || !mesh.normals || !mesh.tangents) {
                operation_failure = {"required_input_missing",
                    "World8C3A requires its own file Surface, primary UV and reference N/T; native packed World pages or Model2 are not qualified"};
                return false;
            }
            model_geometry::SurfaceSnapshot source;
            if (!model_geometry::mesh_record(mesh, source, operation_failure)) {
                return false;
            }
            std::uint32_t colour_offset;
            if (!u32(source.header,
                    model_geometry::snapshot_layout(source).color_offset,
                    colour_offset,
                    operation_failure)) {
                return false;
            }
            if (source.world_material_policy != world_material_reference_policy || !source.buffer_source ||
                !world_reference || world_reference->policy != world_material_reference_policy ||
                !world_reference->source || source.world_surface_source_issue || !source.world_surface_source ||
                source.world_surface_source->world != *world_reference->source ||
                source.world_vertex_material_policy != world_absent_colour_reference_policy ||
                world_reference->vertex_material != world_absent_colour_reference_policy ||
                colour_offset != UINT32_MAX || !source.colors.empty()) {
                operation_failure = {"required_input_missing",
                    "native_world8c3a_unit_coverage: own VS1a923 missing-stream branch requires independently frozen World source-absent-colour, matching complete WorldRef, original buffer provenance, header58=ffffffff and empty original colours; present or unavailable streams are not replaced"};
                return false;
            }
            // 原 VS95=-1 的 byte3/0/1/2 为 A/R/G/B1；本局部响应只消费已核单位 A。
            result.colors = std::vector<asset::Vec4>(mesh.positions.size(), {1.f, 1.f, 1.f, 1.f});
            operation_output = std::move(result);
            return true;
        }
        if (admission.program == "world_f0df_reference") {
            if (mesh.payload.provider_id != "native" || mesh.payload.format != "ff24.surface" ||
                mesh.payload.version != 1 || mesh.skin || !mesh.uvs || !mesh.normals || !mesh.tangents) {
                operation_failure = {"required_input_missing",
                    "WorldF0DF requires its own actual file Surface, primary UV and reference N/T; native packed World pages or Model2 are not qualified"};
                return false;
            }
            model_geometry::SurfaceSnapshot source;
            if (!model_geometry::mesh_record(mesh, source, operation_failure)) {
                return false;
            }
            std::uint32_t colour_offset;
            if (!u32(source.header,
                    model_geometry::snapshot_layout(source).color_offset,
                    colour_offset,
                    operation_failure)) {
                return false;
            }
            if (source.world_material_policy != world_material_reference_policy || !source.buffer_source ||
                source.world_vertex_material_policy != world_absent_colour_reference_policy ||
                colour_offset != UINT32_MAX || !source.colors.empty()) {
                operation_failure = {"required_input_missing",
                    "native_worldf0df_unit_coverage: own VS2eab missing-stream branch requires the independently frozen World source-absent-colour request, original buffer provenance, header58=ffffffff and empty original colours; a present or unavailable stream is not replaced"};
                return false;
            }
            // 自身 VS95=-1→byte3/0/1/2 保留 A/R/G/B1；普通局部覆盖只消费 A。
            result.colors = std::vector<asset::Vec4>(mesh.positions.size(), {1.f, 1.f, 1.f, 1.f});
            operation_output = std::move(result);
            return true;
        }
        if (admission.program == "world_d5bfc4_reference") {
            if (mesh.payload.provider_id != "native" || mesh.payload.format != "ff24.surface" ||
                mesh.payload.version != 1 || mesh.skin || !mesh.uvs || !mesh.normals || !mesh.tangents) {
                operation_failure = {"required_input_missing",
                    "WorldD5BFC4 requires its actual source-local file Surface with primary UV and reference N/T; packed World pages and Model2 are not qualified"};
                return false;
            }
            model_geometry::SurfaceSnapshot source;
            if (!model_geometry::mesh_record(mesh, source, operation_failure)) {
                return false;
            }
            if (source.world_material_policy != world_material_reference_policy || !source.buffer_source) {
                operation_failure = {"required_input_missing",
                    "WorldD5BFC4 Surface lacks its independent World policy or original buffer provenance"};
                return false;
            }
            std::uint32_t colour_offset;
            if (!u32(source.header,
                    model_geometry::snapshot_layout(source).color_offset,
                    colour_offset,
                    operation_failure)) {
                return false;
            }
            if (colour_offset == UINT32_MAX && source.colors.empty() &&
                source.world_vertex_material_policy == world_absent_colour_reference_policy) {
                // own VS83==0→95=-1→byte3×原舍入常量；这是显式文件缺流参考选择，不是当前 selector 观测。
                result.colors = std::vector<asset::Vec4>(mesh.positions.size(), {1.f, 1.f, 1.f, 1.f});
            } else {
                if (colour_offset == UINT32_MAX || source.colors.size() != mesh.positions.size() * 4u) {
                    operation_failure = {"required_input_missing",
                        "native_worldd5bfc4_coverage_inputs: original colour stream or independently requested missing-stream reference is unavailable"};
                    return false;
                }
                auto &colours = result.colors.emplace<std::vector<asset::Vec4>>();
                colours.reserve(mesh.positions.size());
                constexpr float normalize_byte = std::bit_cast<float>(std::uint32_t{0x3b808081u});
                for (std::size_t at = 0; at < source.colors.size(); at += 4) {
                    if (source.colors[at + 3] != 255u) {
                        operation_failure = {"native_runtime_input_unavailable",
                            "native_worldd5bfc4_visibility_inputs: non-unit original vertex coverage needs the original finalRGB-dependent discard domain; external override/frame/sensor input is not supplied by this file-local output"};
                        return false;
                    }
                    colours.push_back({source.colors[at] * normalize_byte,
                        source.colors[at + 1] * normalize_byte,
                        source.colors[at + 2] * normalize_byte,
                        source.colors[at + 3] * normalize_byte});
                }
            }
            operation_output = std::move(result);
            return true;
        }
        if (admission.program == "world_976c_reference") {
            if (mesh.payload.provider_id != "native" || mesh.payload.format != "ff24.surface" ||
                mesh.payload.version != 1 || mesh.skin || !mesh.uvs || !mesh.normals || !mesh.tangents) {
                operation_failure = {"required_input_missing",
                    "World976C requires its own actual file Surface P/N/T/primaryUV; packed World pages, Model2 and native runtime frame are not qualified"};
                return false;
            }
            model_geometry::SurfaceSnapshot source;
            if (!model_geometry::mesh_record(mesh, source, operation_failure)) {
                return false;
            }
            if (source.world_material_policy != world_material_reference_policy || !source.buffer_source ||
                !world_reference || world_reference->policy != world_material_reference_policy ||
                !world_reference->source || source.world_surface_source_issue || !source.world_surface_source ||
                source.world_surface_source->world != *world_reference->source) {
                operation_failure = {"required_input_missing",
                    "World976C Surface lacks its independent World policy, complete matching WorldRef or original buffer/Source31 row provenance"};
                return false;
            }
            for (const auto offset : std::span{model_geometry::snapshot_layout(source).extra_streams}.last<4>()) {
                std::uint32_t original;
                if (!u32(source.header, offset, original, operation_failure)) {
                    return false;
                }
                if (original != UINT32_MAX) {
                    operation_failure = {"native_runtime_input_unavailable",
                        "native_world976c_vertex_stream_inputs: qualified own Surface domain requires the original absent extra UV/frame offsets; an unproved present extra stream is not replaced by identity or zero"};
                    return false;
                }
            }
            if (!world_unit_colour_inputs(mesh,
                    source,
                    *world_reference,
                    result,
                    operation_failure,
                    {"required_input_missing",
                        "native_world976c_coverage_inputs: original colour stream or independently requested missing-stream reference is unavailable"},
                    {"native_runtime_input_unavailable",
                        "native_world976c_visibility_inputs: non-unit original byte3 needs the original finalRGB-dependent ordinary discard; native replacement/sensor/finalRGB inputs are not supplied by this bounded file-local RGB output"})) {
                return false;
            }
            operation_output = std::move(result);
            return true;
        }
        if (admission.program == "world_e137_reference") {
            if (mesh.payload.provider_id != "native" || mesh.payload.format != "ff24.surface" ||
                mesh.payload.version != 1 || mesh.skin || !mesh.uvs || !mesh.normals || !mesh.tangents) {
                operation_failure = {"required_input_missing",
                    "WorldE137 requires its actual source-local file Surface with primary UV and reference N/T; packed World pages and Model2 are not qualified"};
                return false;
            }
            model_geometry::SurfaceSnapshot source;
            if (!model_geometry::mesh_record(mesh, source, operation_failure)) {
                return false;
            }
            if (source.world_material_policy != world_material_reference_policy || !source.buffer_source ||
                !world_reference || world_reference->policy != world_material_reference_policy ||
                !world_reference->source || source.world_surface_source_issue || !source.world_surface_source ||
                source.world_surface_source->world != *world_reference->source) {
                operation_failure = {"required_input_missing",
                    "WorldE137 Surface lacks its independent World policy or original buffer provenance"};
                return false;
            }
            if (!world_unit_colour_inputs(mesh,
                    source,
                    *world_reference,
                    result,
                    operation_failure,
                    {"required_input_missing",
                        "native_worlde137_coverage_inputs: original colour stream or independently requested missing-stream reference is unavailable"},
                    {"native_runtime_input_unavailable",
                        "native_worlde137_visibility_inputs: non-unit original vertex coverage needs the original finalRGB-dependent discard domain; native finalRGB/screen replacement/sensor inputs are not supplied by this bounded file-local RGB-loss output"})) {
                return false;
            }
            operation_output = std::move(result);
            return true;
        }
        if (admission.program == "world_631c_reference") {
            if (mesh.payload.provider_id != "native" || mesh.payload.format != "ff24.surface" ||
                mesh.payload.version != 1 || mesh.skin || !mesh.uvs || !mesh.normals || !mesh.tangents) {
                operation_failure = {"required_input_missing",
                    "World631C requires its actual source-local file Surface with primary UV and reference N/T; packed World pages and Model2 are not qualified"};
                return false;
            }
            model_geometry::SurfaceSnapshot source;
            if (!model_geometry::mesh_record(mesh, source, operation_failure)) {
                return false;
            }
            if (source.world_material_policy != world_material_reference_policy || !source.buffer_source ||
                !world_reference || world_reference->policy != world_material_reference_policy ||
                !world_reference->source || source.world_surface_source_issue || !source.world_surface_source ||
                source.world_surface_source->world != *world_reference->source) {
                operation_failure = {"required_input_missing",
                    "World631C Surface lacks its independent World policy or original buffer provenance"};
                return false;
            }
            std::uint32_t colour_offset;
            if (!u32(source.header,
                    model_geometry::snapshot_layout(source).color_offset,
                    colour_offset,
                    operation_failure)) {
                return false;
            }
            if (colour_offset == UINT32_MAX && source.colors.empty() &&
                source.world_vertex_material_policy == world_absent_colour_reference_policy &&
                world_reference->vertex_material == world_absent_colour_reference_policy) {
                // own VS83==0→95=-1→byte3×原舍入常量；COLOR.y/z/w 分别来自 byte0/1/2；这是显式文件缺流参考选择，不是当前 selector 观测。
                result.colors = std::vector<asset::Vec4>(mesh.positions.size(), {1.f, 1.f, 1.f, 1.f});
            } else {
                if (colour_offset == UINT32_MAX || source.colors.size() != mesh.positions.size() * 4u) {
                    operation_failure = {"required_input_missing",
                        "native_world631c_coverage_inputs: original colour stream or independently requested missing-stream reference is unavailable"};
                    return false;
                }
                auto &colours = result.colors.emplace<std::vector<asset::Vec4>>();
                colours.reserve(mesh.positions.size());
                constexpr float normalize_byte = std::bit_cast<float>(std::uint32_t{0x3b808081u});
                for (std::size_t at = 0; at < source.colors.size(); at += 4) {
                    if (source.colors[at + 3] != 255u) {
                        operation_failure = {"native_runtime_input_unavailable",
                            "native_world631c_visibility_inputs: non-unit original vertex coverage needs the original finalRGB-dependent discard domain; native finalRGB/screen replacement/sensor inputs are not supplied by this bounded file-local RGB-loss output"};
                        return false;
                    }
                    colours.push_back({source.colors[at] * normalize_byte,
                        source.colors[at + 1] * normalize_byte,
                        source.colors[at + 2] * normalize_byte,
                        source.colors[at + 3] * normalize_byte});
                }
            }
            operation_output = std::move(result);
            return true;
        }
        if (admission.program == "world_fa19_reference") {
            if (mesh.payload.provider_id != "native" || mesh.payload.format != "ff24.surface" ||
                mesh.payload.version != 1 || mesh.skin || !mesh.uvs || !mesh.normals || !mesh.tangents) {
                operation_failure = {"required_input_missing",
                    "WorldFA19 requires its actual source-local file Surface with primary UV and reference N/T; packed World pages and Model2 are not qualified"};
                return false;
            }
            model_geometry::SurfaceSnapshot source;
            if (!model_geometry::mesh_record(mesh, source, operation_failure)) {
                return false;
            }
            if (source.world_material_policy != world_material_reference_policy || !source.buffer_source ||
                !world_reference || world_reference->policy != world_material_reference_policy ||
                !world_reference->source || source.world_surface_source_issue || !source.world_surface_source ||
                source.world_surface_source->world != *world_reference->source) {
                operation_failure = {"required_input_missing",
                    "WorldFA19 Surface lacks its independent World policy or original buffer provenance"};
                return false;
            }
            std::uint32_t colour_offset;
            if (!u32(source.header,
                    model_geometry::snapshot_layout(source).color_offset,
                    colour_offset,
                    operation_failure)) {
                return false;
            }
            if (colour_offset == UINT32_MAX && source.colors.empty() &&
                source.world_vertex_material_policy == world_absent_colour_reference_policy &&
                world_reference->vertex_material == world_absent_colour_reference_policy) {
                // own VS2EAB83==0→95=-1→byte3×原舍入常量；COLOR.y/z/w 分别来自 byte0/1/2；这是显式文件缺流参考选择，不是当前 selector 观测。
                result.colors = std::vector<asset::Vec4>(mesh.positions.size(), {1.f, 1.f, 1.f, 1.f});
            } else {
                operation_failure = {"required_input_missing",
                    "native_worldfa19_coverage_inputs: own current domain requires authenticated absent primary colour plus the independent World missing-stream reference; present streams are not generalized"};
                return false;
            }
            operation_output = std::move(result);
            return true;
        }
        if (admission.program == "world_4fc1_reference") {
            if (mesh.payload.provider_id != "native" || mesh.payload.format != "ff24.surface" ||
                mesh.payload.version != 1 || mesh.skin || !mesh.uvs || !mesh.normals || !mesh.tangents) {
                operation_failure = {"required_input_missing",
                    "World4FC1 requires its actual source-local file Surface with primary UV and reference N/T; packed World pages and Model2 are not qualified"};
                return false;
            }
            model_geometry::SurfaceSnapshot source;
            if (!model_geometry::mesh_record(mesh, source, operation_failure)) {
                return false;
            }
            if (source.world_material_policy != world_material_reference_policy || !source.buffer_source ||
                !world_reference || world_reference->policy != world_material_reference_policy ||
                !world_reference->source || source.world_surface_source_issue || !source.world_surface_source ||
                source.world_surface_source->world != *world_reference->source) {
                operation_failure = {"required_input_missing",
                    "World4FC1 Surface lacks its independent World policy or original buffer provenance"};
                return false;
            }
            std::uint32_t colour_offset;
            if (!u32(source.header,
                    model_geometry::snapshot_layout(source).color_offset,
                    colour_offset,
                    operation_failure)) {
                return false;
            }
            if (colour_offset == UINT32_MAX && source.colors.empty() &&
                source.world_vertex_material_policy == world_absent_colour_reference_policy &&
                world_reference->vertex_material == world_absent_colour_reference_policy) {
                // own VS24B583==0→95=-1→byte3×原舍入常量；COLOR.y/z/w 分别来自 byte0/1/2；这是显式文件缺流参考选择，不是当前 selector 观测。
                result.colors = std::vector<asset::Vec4>(mesh.positions.size(), {1.f, 1.f, 1.f, 1.f});
            } else {
                if (colour_offset == UINT32_MAX || source.colors.size() != mesh.positions.size() * 4u) {
                    operation_failure = {"required_input_missing",
                        "native_world4fc1_coverage_inputs: original colour stream or independently requested missing-stream reference is unavailable"};
                    return false;
                }
                auto &colours = result.colors.emplace<std::vector<asset::Vec4>>();
                colours.reserve(mesh.positions.size());
                constexpr float normalize_byte = std::bit_cast<float>(std::uint32_t{0x3b808081u});
                for (std::size_t at = 0; at < source.colors.size(); at += 4) {
                    if (source.colors[at + 3] != 255u) {
                        operation_failure = {"native_runtime_input_unavailable",
                            "native_world4fc1_visibility_inputs: non-unit original vertex coverage needs the original finalRGB-dependent discard domain; native frame/plane/sensor input is not supplied by the bounded reference output"};
                        return false;
                    }
                    colours.push_back({source.colors[at] * normalize_byte,
                        source.colors[at + 1] * normalize_byte,
                        source.colors[at + 2] * normalize_byte,
                        source.colors[at + 3] * normalize_byte});
                }
            }
            operation_output = std::move(result);
            return true;
        }
        if (admission.program == "world_6bd6_reference") {
            if (mesh.payload.provider_id != "native" || mesh.payload.format != "ff24.surface" ||
                mesh.payload.version != 1 || mesh.skin || !mesh.uvs || !mesh.normals || !mesh.tangents) {
                operation_failure = {"required_input_missing",
                    "World6BD6 requires its actual source-local file Surface with primary UV and reference N/T; packed World pages and Model2 are not qualified"};
                return false;
            }
            model_geometry::SurfaceSnapshot source;
            if (!model_geometry::mesh_record(mesh, source, operation_failure)) {
                return false;
            }
            if (source.world_material_policy != world_material_reference_policy || !source.buffer_source ||
                !world_reference || world_reference->policy != world_material_reference_policy ||
                !world_reference->source || source.world_surface_source_issue || !source.world_surface_source ||
                source.world_surface_source->world != *world_reference->source) {
                operation_failure = {"required_input_missing",
                    "World6BD6 Surface lacks its independent World policy or original buffer provenance"};
                return false;
            }
            std::uint32_t colour_offset;
            if (!u32(source.header,
                    model_geometry::snapshot_layout(source).color_offset,
                    colour_offset,
                    operation_failure)) {
                return false;
            }
            if (colour_offset == UINT32_MAX && source.colors.empty() &&
                source.world_vertex_material_policy == world_absent_colour_reference_policy &&
                world_reference->vertex_material == world_absent_colour_reference_policy) {
                // own VS34DB83==0→95=-1→byte3×原舍入常量；COLOR.y/z/w 分别来自 byte0/1/2；这是显式文件缺流参考选择，不是当前 selector 观测。
                result.colors = std::vector<asset::Vec4>(mesh.positions.size(), {1.f, 1.f, 1.f, 1.f});
            } else {
                operation_failure = {"required_input_missing",
                    "native_world6bd6_coverage_inputs: own current domain requires authenticated absent primary colour plus the independent World missing-stream reference; present streams are not generalized"};
                return false;
            }
            operation_output = std::move(result);
            return true;
        }
        if (admission.program == "world_cf85_reference") {
            if (mesh.payload.provider_id != "native" || mesh.payload.format != "ff24.surface" ||
                mesh.payload.version != 1 || mesh.skin || !mesh.uvs || !mesh.normals || !mesh.tangents) {
                operation_failure = {"required_input_missing",
                    "WorldCF85 requires its actual source-local file Surface with primary UV and reference N/T; packed World pages and Model2 are not qualified"};
                return false;
            }
            model_geometry::SurfaceSnapshot source;
            if (!model_geometry::mesh_record(mesh, source, operation_failure)) {
                return false;
            }
            if (source.world_material_policy != world_material_reference_policy || !source.buffer_source ||
                !world_reference || world_reference->policy != world_material_reference_policy ||
                !world_reference->source || source.world_surface_source_issue || !source.world_surface_source ||
                source.world_surface_source->world != *world_reference->source) {
                operation_failure = {"required_input_missing",
                    "WorldCF85 Surface lacks its independent World policy or original buffer provenance"};
                return false;
            }
            std::uint32_t colour_offset;
            if (!u32(source.header,
                    model_geometry::snapshot_layout(source).color_offset,
                    colour_offset,
                    operation_failure)) {
                return false;
            }
            if (colour_offset == UINT32_MAX && source.colors.empty() &&
                source.world_vertex_material_policy == world_absent_colour_reference_policy &&
                world_reference->vertex_material == world_absent_colour_reference_policy) {
                // own VS34DB83==0→95=-1→byte3×原舍入常量；COLOR.y/z/w 分别来自 byte0/1/2；这是显式文件缺流参考选择，不是当前 selector 观测。
                result.colors = std::vector<asset::Vec4>(mesh.positions.size(), {1.f, 1.f, 1.f, 1.f});
            } else {
                if (colour_offset == UINT32_MAX || source.colors.size() != mesh.positions.size() * 4u) {
                    operation_failure = {"required_input_missing",
                        "native_worldcf85_coverage_inputs: original colour stream or independently requested missing-stream reference is unavailable"};
                    return false;
                }
                auto &colours = result.colors.emplace<std::vector<asset::Vec4>>();
                colours.reserve(mesh.positions.size());
                constexpr float normalize_byte = std::bit_cast<float>(std::uint32_t{0x3b808081u});
                for (std::size_t at = 0; at < source.colors.size(); at += 4) {
                    if (source.colors[at + 3] != 255u) {
                        operation_failure = {"native_runtime_input_unavailable",
                            "native_worldcf85_visibility_inputs: non-unit original vertex coverage needs the original finalRGB-dependent discard domain; native frame/plane/sensor input is not supplied by the bounded reference output"};
                        return false;
                    }
                    colours.push_back({source.colors[at] * normalize_byte,
                        source.colors[at + 1] * normalize_byte,
                        source.colors[at + 2] * normalize_byte,
                        source.colors[at + 3] * normalize_byte});
                }
            }
            operation_output = std::move(result);
            return true;
        }
        if (admission.program == "world_803a_reference") {
            if (mesh.payload.provider_id != "native" || mesh.payload.format != "ff24.surface" ||
                mesh.payload.version != 1 || mesh.skin || !mesh.uvs || !mesh.normals || !mesh.tangents) {
                operation_failure = {"required_input_missing",
                    "World803A requires its actual source-local file Surface with primary UV and reference N/T; packed World pages and Model2 are not qualified"};
                return false;
            }
            model_geometry::SurfaceSnapshot source;
            if (!model_geometry::mesh_record(mesh, source, operation_failure)) {
                return false;
            }
            if (source.world_material_policy != world_material_reference_policy || !source.buffer_source ||
                !world_reference || world_reference->policy != world_material_reference_policy ||
                !world_reference->source || source.world_surface_source_issue || !source.world_surface_source ||
                source.world_surface_source->world != *world_reference->source) {
                operation_failure = {"required_input_missing",
                    "World803A Surface lacks its independent World policy or original buffer provenance"};
                return false;
            }
            std::uint32_t colour_offset;
            if (!u32(source.header,
                    model_geometry::snapshot_layout(source).color_offset,
                    colour_offset,
                    operation_failure)) {
                return false;
            }
            if (colour_offset == UINT32_MAX && source.colors.empty() &&
                source.world_vertex_material_policy == world_absent_colour_reference_policy &&
                world_reference->vertex_material == world_absent_colour_reference_policy) {
                // own VS83==0→95=-1→byte3×原舍入常量；COLOR.y/z/w 分别来自 byte0/1/2；这是显式文件缺流参考选择，不是当前 selector 观测。
                result.colors = std::vector<asset::Vec4>(mesh.positions.size(), {1.f, 1.f, 1.f, 1.f});
            } else {
                if (colour_offset == UINT32_MAX || source.colors.size() != mesh.positions.size() * 4u) {
                    operation_failure = {"required_input_missing",
                        "native_world803a_coverage_inputs: original colour stream or independently requested missing-stream reference is unavailable"};
                    return false;
                }
                auto &colours = result.colors.emplace<std::vector<asset::Vec4>>();
                colours.reserve(mesh.positions.size());
                constexpr float normalize_byte = std::bit_cast<float>(std::uint32_t{0x3b808081u});
                for (std::size_t at = 0; at < source.colors.size(); at += 4) {
                    if (source.colors[at + 3] != 255u) {
                        operation_failure = {"native_runtime_input_unavailable",
                            "native_world803a_visibility_inputs: non-unit original vertex coverage needs the original finalRGB-dependent discard domain; native frame/plane/sensor input is not supplied by the bounded reference output"};
                        return false;
                    }
                    colours.push_back({source.colors[at] * normalize_byte,
                        source.colors[at + 1] * normalize_byte,
                        source.colors[at + 2] * normalize_byte,
                        source.colors[at + 3] * normalize_byte});
                }
            }
            operation_output = std::move(result);
            return true;
        }
        if (admission.program == "world_583b_reference") {
            if (mesh.payload.provider_id != "native" || mesh.payload.format != "ff24.surface" ||
                mesh.payload.version != 1 || mesh.skin || !mesh.uvs || !mesh.normals || !mesh.tangents) {
                operation_failure = {"required_input_missing",
                    "World583B requires its actual source-local file Surface with primary UV and reference N/T; packed World pages and Model2 are not qualified"};
                return false;
            }
            model_geometry::SurfaceSnapshot source;
            if (!model_geometry::mesh_record(mesh, source, operation_failure)) {
                return false;
            }
            if (source.world_material_policy != world_material_reference_policy || !source.buffer_source ||
                !world_reference || world_reference->policy != world_material_reference_policy ||
                !world_reference->source || source.world_surface_source_issue || !source.world_surface_source ||
                source.world_surface_source->world != *world_reference->source) {
                operation_failure = {"required_input_missing",
                    "World583B Surface lacks its independent World policy or original buffer provenance"};
                return false;
            }
            std::uint32_t colour_offset;
            if (!u32(source.header,
                    model_geometry::snapshot_layout(source).color_offset,
                    colour_offset,
                    operation_failure)) {
                return false;
            }
            if (colour_offset == UINT32_MAX && source.colors.empty() &&
                source.world_vertex_material_policy == world_absent_colour_reference_policy &&
                world_reference->vertex_material == world_absent_colour_reference_policy) {
                // own VS83==0→95=-1→byte3×原舍入常量；COLOR.y/z/w 分别来自 byte0/1/2；这是显式文件缺流参考选择，不是当前 selector 观测。
                result.colors = std::vector<asset::Vec4>(mesh.positions.size(), {1.f, 1.f, 1.f, 1.f});
            } else {
                if (colour_offset == UINT32_MAX || source.colors.size() != mesh.positions.size() * 4u) {
                    operation_failure = {"required_input_missing",
                        "native_world583b_coverage_inputs: original colour stream or independently requested missing-stream reference is unavailable"};
                    return false;
                }
                auto &colours = result.colors.emplace<std::vector<asset::Vec4>>();
                colours.reserve(mesh.positions.size());
                constexpr float normalize_byte = std::bit_cast<float>(std::uint32_t{0x3b808081u});
                for (std::size_t at = 0; at < source.colors.size(); at += 4) {
                    if (source.colors[at + 3] != 255u) {
                        operation_failure = {"native_runtime_input_unavailable",
                            "native_world583b_visibility_inputs: non-unit original vertex coverage needs the original finalRGB-dependent discard domain; native frame/plane/sensor input is not supplied by the bounded reference output"};
                        return false;
                    }
                    colours.push_back({source.colors[at] * normalize_byte,
                        source.colors[at + 1] * normalize_byte,
                        source.colors[at + 2] * normalize_byte,
                        source.colors[at + 3] * normalize_byte});
                }
            }
            operation_output = std::move(result);
            return true;
        }
        if (admission.program == "world_6e49_reference") {
            if (mesh.payload.provider_id != "native" || mesh.payload.format != "ff24.surface" ||
                mesh.payload.version != 1 || mesh.skin || !mesh.uvs || !mesh.normals || !mesh.tangents) {
                operation_failure = {"required_input_missing",
                    "World6E49 requires its actual source-local file Surface with primary UV and reference N/T; packed World pages and Model2 are not qualified"};
                return false;
            }
            model_geometry::SurfaceSnapshot source;
            if (!model_geometry::mesh_record(mesh, source, operation_failure)) {
                return false;
            }
            if (source.world_material_policy != world_material_reference_policy || !source.buffer_source ||
                !world_reference || world_reference->policy != world_material_reference_policy ||
                !world_reference->source) {
                operation_failure = {"required_input_missing",
                    "World6E49 Surface lacks its independent World policy or original buffer provenance"};
                return false;
            }
            std::uint32_t colour_offset;
            if (!u32(source.header,
                    model_geometry::snapshot_layout(source).color_offset,
                    colour_offset,
                    operation_failure)) {
                return false;
            }
            if (colour_offset == UINT32_MAX && source.colors.empty() &&
                source.world_vertex_material_policy == world_absent_colour_reference_policy &&
                world_reference->vertex_material == world_absent_colour_reference_policy) {
                // own VS83==0→95=-1→byte3×原舍入常量；这是显式文件缺流参考选择，不是当前 selector 观测。
                result.colors = std::vector<asset::Vec4>(mesh.positions.size(), {1.f, 1.f, 1.f, 1.f});
            } else {
                if (colour_offset == UINT32_MAX || source.colors.size() != mesh.positions.size() * 4u) {
                    operation_failure = {"required_input_missing",
                        "native_world6e49_coverage_inputs: original colour stream or independently requested missing-stream reference is unavailable"};
                    return false;
                }
                auto &colours = result.colors.emplace<std::vector<asset::Vec4>>();
                colours.reserve(mesh.positions.size());
                constexpr float normalize_byte = std::bit_cast<float>(std::uint32_t{0x3b808081u});
                for (std::size_t at = 0; at < source.colors.size(); at += 4) {
                    if (source.colors[at + 3] != 255u) {
                        operation_failure = {"native_runtime_input_unavailable",
                            "native_world6e49_visibility_inputs: non-unit original vertex coverage needs the original finalRGB-dependent discard domain; native frame/plane/sensor input is not supplied by the bounded reference output"};
                        return false;
                    }
                    colours.push_back({source.colors[at] * normalize_byte,
                        source.colors[at + 1] * normalize_byte,
                        source.colors[at + 2] * normalize_byte,
                        source.colors[at + 3] * normalize_byte});
                }
            }
            operation_output = std::move(result);
            return true;
        }
        if (admission.program == "world_3511_reference") {
            if (mesh.payload.provider_id != "native" || mesh.payload.format != "ff24.surface" ||
                mesh.payload.version != 1 || mesh.skin || !mesh.uvs || !mesh.normals || !mesh.tangents) {
                operation_failure = {"required_input_missing",
                    "World3511 requires its actual source-local file Surface with primary UV and reference N/T; packed World pages and Model2 are not qualified"};
                return false;
            }
            model_geometry::SurfaceSnapshot source;
            if (!model_geometry::mesh_record(mesh, source, operation_failure)) {
                return false;
            }
            if (source.world_material_policy != world_material_reference_policy || !source.buffer_source ||
                !world_reference || world_reference->policy != world_material_reference_policy ||
                !world_reference->source || source.world_surface_source_issue || !source.world_surface_source ||
                source.world_surface_source->world != *world_reference->source) {
                operation_failure = {"required_input_missing",
                    "World3511 Surface lacks its independent World policy or original buffer provenance"};
                return false;
            }
            std::uint32_t colour_offset;
            if (!u32(source.header,
                    model_geometry::snapshot_layout(source).color_offset,
                    colour_offset,
                    operation_failure)) {
                return false;
            }
            if (colour_offset == UINT32_MAX && source.colors.empty() &&
                source.world_vertex_material_policy == world_absent_colour_reference_policy &&
                world_reference->vertex_material == world_absent_colour_reference_policy) {
                // own VS83==0→95=-1→byte3×原舍入常量；这是显式文件缺流参考选择，不是当前 selector 观测。
                result.colors = std::vector<asset::Vec4>(mesh.positions.size(), {1.f, 1.f, 1.f, 1.f});
            } else {
                if (colour_offset == UINT32_MAX || source.colors.size() != mesh.positions.size() * 4u) {
                    operation_failure = {"required_input_missing",
                        "native_world3511_coverage_inputs: original colour stream or independently requested missing-stream reference is unavailable"};
                    return false;
                }
                auto &colours = result.colors.emplace<std::vector<asset::Vec4>>();
                colours.reserve(mesh.positions.size());
                constexpr float normalize_byte = std::bit_cast<float>(std::uint32_t{0x3b808081u});
                for (std::size_t at = 0; at < source.colors.size(); at += 4) {
                    if (source.colors[at + 3] != 255u) {
                        operation_failure = {"native_runtime_input_unavailable",
                            "native_world3511_visibility_inputs: non-unit original vertex coverage needs the original finalRGB-dependent discard domain; native frame/plane/sensor input is not supplied by the bounded reference output"};
                        return false;
                    }
                    colours.push_back({source.colors[at] * normalize_byte,
                        source.colors[at + 1] * normalize_byte,
                        source.colors[at + 2] * normalize_byte,
                        source.colors[at + 3] * normalize_byte});
                }
            }
            operation_output = std::move(result);
            return true;
        }
        if (admission.program == "world_7f9d_reference") {
            if (mesh.payload.provider_id != "native" || mesh.payload.format != "ff24.surface" ||
                mesh.payload.version != 1 || mesh.skin || !mesh.uvs || !mesh.normals || !mesh.tangents) {
                operation_failure = {"required_input_missing",
                    "World7F9D requires its actual source-local file Surface with primary UV and reference N/T; packed World pages and Model2 are not qualified"};
                return false;
            }
            model_geometry::SurfaceSnapshot source;
            if (!model_geometry::mesh_record(mesh, source, operation_failure)) {
                return false;
            }
            if (source.world_material_policy != world_material_reference_policy || !source.buffer_source) {
                operation_failure = {"required_input_missing",
                    "World7F9D Surface lacks its independent World policy or original buffer provenance"};
                return false;
            }
            std::uint32_t colour_offset;
            if (!u32(source.header,
                    model_geometry::snapshot_layout(source).color_offset,
                    colour_offset,
                    operation_failure)) {
                return false;
            }
            if (colour_offset == UINT32_MAX && source.colors.empty() &&
                source.world_vertex_material_policy == world_absent_colour_reference_policy) {
                // own VS83==0→95=-1→byte3×原舍入常量；这是显式文件缺流参考选择，不是当前 selector 观测。
                result.colors = std::vector<asset::Vec4>(mesh.positions.size(), {1.f, 1.f, 1.f, 1.f});
            } else {
                if (colour_offset == UINT32_MAX || source.colors.size() != mesh.positions.size() * 4u) {
                    operation_failure = {"required_input_missing",
                        "native_world7f9d_coverage_inputs: original colour stream or independently requested missing-stream reference is unavailable"};
                    return false;
                }
                auto &colours = result.colors.emplace<std::vector<asset::Vec4>>();
                colours.reserve(mesh.positions.size());
                constexpr float normalize_byte = std::bit_cast<float>(std::uint32_t{0x3b808081u});
                for (std::size_t at = 0; at < source.colors.size(); at += 4) {
                    if (source.colors[at + 3] != 255u) {
                        operation_failure = {"native_runtime_input_unavailable",
                            "native_world7f9d_visibility_inputs: non-unit original vertex coverage needs the original finalRGB-dependent discard domain; native frame/plane/sensor input is not supplied by the bounded reference output"};
                        return false;
                    }
                    colours.push_back({source.colors[at] * normalize_byte,
                        source.colors[at + 1] * normalize_byte,
                        source.colors[at + 2] * normalize_byte,
                        source.colors[at + 3] * normalize_byte});
                }
            }
            operation_output = std::move(result);
            return true;
        }
        if (admission.program == "world_b350_reference" || admission.program == "world_a02f_reference" ||
            admission.program == "world_81445_reference") {
            const bool three_layers = admission.program == "world_81445_reference";
            return world_file_layer_vertices(mesh,
                world_reference,
                three_layers                                      ? 3u
                    : admission.program == "world_b350_reference" ? 2u
                                                                  : 0u,
                three_layers ? 3u : 2u,
                operation_output,
                operation_failure);
        }

        if (admission.program == "world_2b24_reference" || admission.program == "world_f4a8_reference" ||
            admission.program == "world_432d_reference" || admission.program == "world8fc_reference" ||
            admission.program == "world95e_reference" || admission.program == "world95e_layered_reference" ||
            admission.program == "world95e_intrinsic_reference" || admission.program == "world3fd_layered_reference" ||
            admission.program == "world3fd_reference" || admission.program == "world3fd_intrinsic_reference" ||
            admission.program == "world_d2d_reference" || admission.program == "world_d0c9_reference" ||
            admission.program == "world_7df5_reference" || admission.program == "world_7df5_layered_reference") {
            const bool layered = admission.program == "world95e_layered_reference" ||
                admission.program == "world3fd_layered_reference" ||
                admission.program == "world_7df5_layered_reference";
            if (mesh.payload.provider_id != "native" || mesh.payload.version != 1 || mesh.skin || !mesh.uvs ||
                !mesh.normals || !mesh.tangents) {
                operation_failure = {"required_input_missing",
                    "World local output needs the actual World reference mesh, original primary UV and decoded N/T; Model2 or invented vertex defaults do not supply them"};
                return false;
            }
            if ((admission.program == "world_2b24_reference" || admission.program == "world_f4a8_reference" ||
                    admission.program == "world8fc_reference" || admission.program == "world_432d_reference") &&
                mesh.payload.format != "ff24.world_mesh") {
                operation_failure = {"required_input_missing",
                    admission.program == "world_2b24_reference"
                        ? "World2B24 requires its own actual single-UV World file geometry; Surface/Model2 do not supply the original vertex producer"
                        : admission.program == "world_432d_reference"
                        ? "World432D requires its own actual single-UV World file geometry; Surface/Model2 does not supply its original vertex producer"
                        : "World8fc needs its original packed World reference geometry; static Surface/Model2 geometry does not supply its own World vertex producer"};
                return false;
            }
            if (mesh.payload.format == "ff24.surface") {
                model_geometry::SurfaceSnapshot source;
                if (!model_geometry::mesh_record(mesh, source, operation_failure)) {
                    return false;
                }
                if (source.world_material_policy != world_material_reference_policy || !source.buffer_source) {
                    operation_failure = {"required_input_missing",
                        "World static-model reference geometry lacks its independently frozen World policy and original surface-buffer provenance; Model2/v6 policies do not replace this request"};
                    return false;
                }
                if (admission.program == "world95e_intrinsic_reference") {
                    std::uint32_t colour_offset;
                    if (!u32(source.header,
                            model_geometry::snapshot_layout(source).color_offset,
                            colour_offset,
                            operation_failure)) {
                        return false;
                    }
                    if (!world_reference || !world_reference->source ||
                        world_reference->policy != world_material_reference_policy ||
                        world_reference->vertex_material != world_absent_colour_reference_policy ||
                        source.world_vertex_material_policy != world_absent_colour_reference_policy ||
                        source.world_surface_source_issue || !source.world_surface_source ||
                        source.world_surface_source->world != *world_reference->source || colour_offset != UINT32_MAX ||
                        !source.colors.empty()) {
                        operation_failure = {"required_input_missing",
                            "World95e intrinsic Surface needs its own complete same-World source/buffer identity and authenticated absent-colour reference capability; old snapshots, present colours and Model2 do not supply this domain"};
                        return false;
                    }
                    // 本局部域不读取 COLOR；缺流权限只限定真实 VS 参考分支，不发布伪造颜色或 native 页状态。
                }
                // 原模型解码器发布的 half2 UV、N/T 和参考位置属于这次场景的实际资产几何。
                // 不将其当作原生 World 页表、当前 draw 或量化上传的恢复。
                if (layered) {
                    std::uint32_t colour_offset;
                    if (!u32(source.header,
                            model_geometry::snapshot_layout(source).color_offset,
                            colour_offset,
                            operation_failure)) {
                        return false;
                    }
                    if (source.world_vertex_material_policy != world_absent_colour_reference_policy ||
                        colour_offset != UINT32_MAX || !source.colors.empty()) {
                        operation_failure = {"required_input_missing",
                            admission.program == "world_7df5_layered_reference"
                                ? "native_world7df5_absent_colour: own VS9d28 reference layer weights require the separate World missing-colour capability and actual absent file stream; Source31/Model2 do not supply a secondary frame or replacement colours"
                                : admission.program == "world3fd_layered_reference"
                                ? "native_world3fd_absent_colour: own VS11263 reference branch requires the separate World missing-colour capability and actual absent file stream; present or unprepared original colours are not replaced"
                                : "native_world95e_absent_colour: the separate World missing-colour reference capability and actual absent file stream are required; present or unprepared original colours are not replaced"};
                        return false;
                    }
                    // own VS9d28/11263 的缺流分支分别已证 literal FFFFFFFF；G/B/A 供实际层权重。
                    // 这是显式参考绘制输入，不表示当前原生页表的 colour-base 为零。
                    result.colors = std::vector<asset::Vec4>(mesh.positions.size(), {1.f, 1.f, 1.f, 1.f});
                }
                operation_output = std::move(result);
                return true;
            }
            if (admission.program == "world95e_intrinsic_reference" || admission.program == "world3fd_reference" ||
                admission.program == "world3fd_intrinsic_reference" ||
                admission.program == "world3fd_layered_reference" || admission.program == "world_d2d_reference" ||
                admission.program == "world_d0c9_reference" || admission.program == "world_7df5_reference" ||
                admission.program == "world_7df5_layered_reference") {
                operation_failure = {"required_input_missing",
                    "This World programme needs its original static-model surface and frozen World reference policy; packed World page geometry is not qualified"};
                return false;
            }
            if (layered) {
                operation_failure = {"required_input_missing",
                    "World95e layered reference currently needs its actual static-model surface and independently proven absent-colour stream; World packed colour pages are not supplied"};
                return false;
            }
            if (mesh.payload.format != "ff24.world_mesh") {
                operation_failure = {"required_input_missing",
                    "World95e reference geometry has no retained World or static-surface source"};
                return false;
            }
            WorldMeshSnapshot snapshot;
            WorldMeshLayout layout;
            if (!read_world_mesh_snapshot(mesh.payload, snapshot, layout) ||
                snapshot.material_policy != world_material_reference_policy) {
                operation_failure = {"required_input_missing",
                    "World local actual geometry lacks its frozen World reference policy or source surface and UGB declaration"};
                return false;
            }
            if (admission.program == "world_2b24_reference" || admission.program == "world_f4a8_reference" ||
                admission.program == "world_432d_reference") {
                std::uint32_t source_class, primary_layers, colour_offset, normal1_offset, normal2_offset;
                if (!u32(snapshot.ugb, layout.stream_source, source_class, operation_failure) ||
                    !u32(snapshot.ugb, layout.layer_count, primary_layers, operation_failure) ||
                    !u32(snapshot.ugb, layout.colour, colour_offset, operation_failure) ||
                    !u32(snapshot.ugb, layout.normal1, normal1_offset, operation_failure) ||
                    !u32(snapshot.ugb, layout.normal2, normal2_offset, operation_failure)) {
                    return false;
                }
                if (!world_reference || world_reference->policy != world_material_reference_policy ||
                    !world_reference->source || !snapshot.layer_source ||
                    *snapshot.layer_source != *world_reference->source || source_class != layout.file_stream_source ||
                    primary_layers != 1 || colour_offset || normal1_offset || normal2_offset) {
                    operation_failure = {"required_input_missing",
                        admission.program == "world_2b24_reference"
                            ? "native_world2b24_primary_geometry: own complete same-source World identity and original FFFF/single-UV/zero52-68-72 declarations are required; current native pages, extra planes, Surface and Model2 are not supplied"
                            : admission.program == "world_f4a8_reference"
                            ? "native_worldf4a8_primary_geometry: own complete same-source World identity and original FFFF/single-UV/zero52-68-72 declaration are required; current Source23/native pose, extra planes, Surface and Model2 are not supplied"
                            : "native_world432d_primary_geometry: complete same-source World identity and original FFFF/single-UV/zero52-68-72 declaration are required; old snapshots, Surface, extra planes and Model2 do not supply them"};
                    return false;
                }
            }
            std::uint32_t vertices, layers;
            std::uint16_t surface_vertices;
            if (!u32(snapshot.ugb, layout.draw_vertices, vertices, operation_failure) ||
                !u32(snapshot.ugb, layout.layer_count, layers, operation_failure) ||
                !model_geometry::u16(snapshot.surface, layout.surface_vertices, surface_vertices, operation_failure)) {
                return false;
            }
            if (!vertices || surface_vertices != vertices || vertices != mesh.positions.size() || !layers ||
                layers > snapshot.uv_layers.size() / 8u / vertices ||
                snapshot.uv_layers.size() != std::size_t(vertices) * layers * 8u || mesh.uvs->size() != vertices) {
                operation_failure = {"invalid_content", "World local reference vertices or original UV plane differ"};
                return false;
            }
            for (std::size_t vertex = 0; vertex < vertices; ++vertex) {
                for (std::size_t lane = 0; lane < 2; ++lane) {
                    std::uint32_t source_word;
                    if (!u32(snapshot.uv_layers, vertex * layers * 8u + lane * 4u, source_word, operation_failure)) {
                        return false;
                    }
                    if (std::bit_cast<std::uint32_t>((*mesh.uvs)[vertex][lane]) != source_word) {
                        operation_failure = {"invalid_content",
                            "World local primary UV no longer equals its original file float2 plane"};
                        return false;
                    }
                }
            }
            // UV0/N/T 由普通几何绑定真实消费；不重复发布一份 UV，也不增加未提供的材质通道。
            operation_output = material::VertexMaterialInputs{};
            return true;
        }
        const auto &c = *configuration;
        const bool alpha = c.vertex_alpha;
        const bool thin_c964 =
            admission.program == "packed_ga_native_sh_transparent" && c.pixel_shader == rules::r_PS_TRANSMISSION_C964;
        const bool native_colours = admission.program == "packed_weapon_pair_native" ||
            admission.program == "packed_weapon_pair_anisotropic_native" ||
            admission.program == "packed_weapon_two_surface_lens_native" ||
            admission.program == "packed_weapon_scope_anisotropic_native" ||
            admission.program == "packed_weapon_height_optical_native" ||
            admission.program == "packed_weapon_lens_native" ||
            admission.program == "packed_weapon_lens_front_native" ||
            admission.program == "packed_weapon_anisotropic_native" ||
            admission.program == "packed_ga_optical_emission_native" ||
            admission.program == "packed_ga_variants_premultiplied_native" ||
            admission.program == "packed_blend_f65c_native" || admission.program == "packed_transmission_native" ||
            admission.program == "packed_ga_variants_native" || admission.program == "packed_ga_plain_beer_native" ||
            admission.program == "packed_ga_variants_scatter_native" || admission.program == "packed_blend_native" ||
            admission.program == "packed_ga_variants_rgb_transparent_native" ||
            admission.program == "packed_ga_variants_alpha_transparent_native" ||
            admission.program == "packed_ga_variants_alpha_front_native" ||
            admission.program == "packed_ga_variants_full_loss_native" ||
            admission.program == "packed_ga_variants_absorption_native" ||
            admission.program == "packed_ga_variants_anisotropic_absorption_native" ||
            admission.program == "packed_blend_sh_native" || admission.program == "packed_blend_sh_pan_native" ||
            admission.program == "packed_blend37_native" || admission.program == "packed_blend3678_native" ||
            admission.program == "packed_blend_multichannel_native" ||
            admission.program == "packed_blend_d307_native" || admission.program == "packed_blend_d886_native" ||
            admission.program == "packed_weapon_height_native" || admission.program == "packed_height_native" ||
            admission.program == "packed_height_view_native" || admission.program == "packed_height_extended_native" ||
            admission.program == "packed_height_variants_native" ||
            admission.program == "packed_height_thinfilm_native" ||
            admission.program == "packed_height_scatter_native" ||
            admission.program == "packed_height_absorption_native" || admission.program == "packed_distorted_native" ||
            admission.program == "packed_distorted_variants_native" ||
            admission.program == "packed_ga_native_rgb_transparent" ||
            admission.program == "packed_ga_native_alpha_transparent" ||
            admission.program == "packed_ga_native_emission_masked" || thin_c964;
        const bool colors = alpha || c.layers.has_value() || (c.transmission && c.transmission->layer);
        if (c.layers) {
            for (const auto &layer : c.layers->fields) {
                if (layer && (layer->words[0] & 0x40000)) {
                    bool absent;
                    if (!no_extra_vertex_streams(mesh, absent, operation_failure)) {
                        return false;
                    }
                    if (!absent) {
                        operation_failure = {"semantic_unknown",
                            localization::message(
                                "message.material-vertices.iw_ff24_secondary_uv_frame_has_a_present_unrecovered_native_vertex_stream")};
                        return false;
                    }
                }
            }
        }
        if (!colors) {
            operation_output = std::move(result);
            return true;
        }
        if (mesh.payload.format == "ff24.world_mesh") {
            operation_failure = diagnostics::Failure{
                "semantic_unknown", "World vertex colour source is not verified for this material"};
            return false;
        }
        model_geometry::SurfaceSnapshot record;
        std::optional<std::string> reference_vertex_material;
        if (!model_geometry::mesh_record(mesh, record, operation_failure, &reference_vertex_material)) {
            return false;
        }
        if (admission.mapping_id == d280_secondary_colour_mapping_id ||
            admission.mapping_id == ps0251_secondary_colour_mapping_id) {
            if (!mesh.uvs || mesh.uvs->size() != mesh.positions.size()) {
                operation_failure = {
                    "required_input_missing", "The optical colour layer requires its original primary UV stream"};
                return false;
            }
            std::vector<asset::Vec2> secondary;
            if (!model_geometry::secondary_material_uvs(record, mesh.positions.size(), secondary, operation_failure)) {
                return false;
            }
            result.texcoords.push_back(*mesh.uvs);
            result.texcoords.push_back(std::move(secondary));
        }
        const auto &header = record.header;
        std::uint32_t read_21;
        if (!u32(header, model_geometry::snapshot_layout(record).color_offset, read_21, operation_failure)) {
            return false;
        }
        if (read_21 == UINT32_MAX) {
            if (native_colours) {
                if (reference_vertex_material != "source_absent_colour_default" || !record.colors.empty()) {
                    operation_failure = {"required_input_missing",
                        "Native vertex material inputs require original colours or an explicit source-absent reference vertex-material request"};
                    return false;
                }
                // 各自已核 VS445/VS652/VS53e/VS8de 的 colour-base0 -> packed0xffffffff -> byte*常量分支；不伪造 UGB row。
                const auto source_default = 255.f * std::bit_cast<float>(0x3b808081u);
                result.colors =
                    std::array<float, 4>{source_default, source_default, source_default, alpha ? source_default : 1.f};
            }
            operation_output = std::move(result);
            return true;
        }

        const auto &bytes = record.colors;
        std::vector<std::array<float, 4>> values(mesh.positions.size());
        for (std::size_t n = 0; n < values.size(); ++n) {
            for (std::size_t lane = 0; lane < 4; ++lane) {
                const auto value = float(bytes[n * 4 + lane]);
                // 已分别核验 VS445/VS652/VS8de 的 RGB 与 VS53e 的 RGBA；其原始 byte 乘同一已舍入常量。
                values[n][lane] = native_colours ? value * std::bit_cast<float>(0x3b808081u) : value / 255.f;
            }
            if (!alpha) {
                values[n][3] = 1.f;
            }
        }
        result.colors = std::move(values);
        if (!result.validate(mesh.positions.size(), operation_failure)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::asset_readers::ff24::native
