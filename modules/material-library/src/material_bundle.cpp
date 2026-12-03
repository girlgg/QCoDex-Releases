#include <qcodex/material_library/bundle.hpp>
namespace qcodex::material_library {
    const material::Bundle &material_bundle() {
        static const auto value = [] {
            material::Bundle bundle;
            bundle.id = "builtin.materials";
            bundle.revision = "independent-programs-1";
#include "material_bundle_data.inc"
            bundle.models.push_back({"standard", "MaterialSurfaceResponse", "models/common/standard.hlsl", {}, true});
            bundle.models.push_back({"terrain_ordinary_raster",
                "TerrainRasterAttributes",
                "models/common/terrain_ordinary_raster.hlsl",
                {},
                true});
            bundle.models.push_back({"native_scope_colour",
                "NativeScopeColourAttributes",
                "models/iw24/native_scope_colour.hlsl",
                {"iw24_scope_primary"}});
            bundle.models.push_back({"packed_native_scope_anisotropic",
                "iw24_DualAnisotropicAbsorptionAttributes",
                "models/iw24/native_scope_anisotropic.hlsl",
                {"iw24_anisotropic_absorption", "iw24_scope_primary"}});
            bundle.models.push_back({"surface_rgb_response_preview",
                "SurfaceLitAttributes",
                "models/qcm/surface_rgb_response_preview.hlsl",
                {}});
            bundle.models.push_back({"surface_rare1a_rgb_preview",
                "SurfaceLitAttributes",
                "models/qcm/surface_rare1a_rgb_preview.hlsl",
                {"qcm_rare1a_post_layer"}});
            bundle.models.push_back({"surface_r84_directional_preview",
                "SurfaceLitAttributes",
                "models/qcm/surface_r84_directional_preview.hlsl",
                {"qcm_r84_directional"}});
            bundle.models.push_back(
                {"surface_9ef_side_preview", "SurfaceLitAttributes", "models/qcm/surface_9ef_side_preview.hlsl", {}});
            bundle.models.push_back({"surface_fc_optical_preview",
                "SurfaceLitAttributes",
                "models/qcm/surface_fc_optical_preview.hlsl",
                {}});
            bundle.models.push_back({"surface_ps582_local_response",
                "SurfaceLitAttributes",
                "models/ps582/surface_ps582_local_response.hlsl",
                {}});
            bundle.models.push_back({"surface_af43_surface_preview",
                "SurfaceLitAttributes",
                "models/qcm/surface_af43_surface_preview.hlsl",
                {}});
            bundle.models.push_back({"surface_character_e662_preview",
                "SurfaceLitAttributes",
                "models/qcm/surface_character_e662_preview.hlsl",
                {}});
            bundle.models.push_back({"surface_character_2e05_surface_preview",
                "SurfaceLitAttributes",
                "models/qcm/surface_character_2e05_surface_preview.hlsl",
                {"qcm_character_2e05_types"}});
            bundle.models.push_back(
                {"surface_hair16c_reference", "SurfaceLitAttributes", "models/qcm/surface_hair16c_reference.hlsl", {}});
            bundle.models.push_back({"surface_96c5_diffuse_preview",
                "Surface96c5DiffusePreviewAttributes",
                "models/qcm/surface_96c5_diffuse_preview.hlsl",
                {},
                true,
                true});
            bundle.models.push_back({"surface_ps582_surface_preview",
                "SurfaceLitAttributes",
                "models/ps582/surface_ps582_surface_preview.hlsl",
                {}});
            bundle.models.push_back({"surface_f323_surface_preview",
                "SurfaceLitAttributes",
                "models/qcm/surface_f323_surface_preview.hlsl",
                {}});
            bundle.models.push_back({"surface_da2f",
                "SurfaceDa2fAttributes",
                "models/qcm/surface_da2f.hlsl",
                {"qcm_native_light", "qcm_da2f_local"}});
            bundle.models.push_back({"map0b65_rough_diffuse",
                "qcm_Map0b65Attributes",
                "models/qcm/map0b65_rough_diffuse.hlsl",
                {"qcm_native_light"},
                false,
                false,
                "models/qcm/map0b65_rough_diffuse_ray.hlsl"});
            bundle.models.push_back({"surface_lit",
                "SurfaceLitAttributes",
                "models/qcm/surface_lit.hlsl",
                {"qcm_native_light"},
                false,
                false,
                "models/qcm/surface_lit_ray.hlsl",
                "models/qcm/surface_lit_ray_components.hlsl",
                {"models/qcm/surface_lit_common.hlsl"}});
            bundle.models.push_back(
                {"surface_lit_coat", "SurfaceLitCoatAttributes", "models/qcm/surface_lit_coat.hlsl", {}});
            bundle.models.push_back({"surface_pair",
                "qcm_SurfacePairAttributes",
                "models/qcm/surface_pair.hlsl",
                {"qcm_native_light", "qcm_r84_directional"},
                false,
                false,
                "models/qcm/surface_pair_ray.hlsl",
                "models/qcm/surface_pair_ray_components.hlsl",
                {"models/qcm/surface_lit_common.hlsl"}});
            bundle.models.push_back({"surface_eye",
                "SurfaceEyeAttributes",
                "models/qcm/surface_eye.hlsl",
                {"qcm_eye_types", "qcm_eye_optics", "qcm_eye_scatter"}});
            bundle.models.push_back({"surface_eye_local",
                "SurfaceEyeAttributes",
                "models/qcm/surface_eye_local.hlsl",
                {"qcm_eye_types", "qcm_eye_optics"}});
            bundle.models.push_back({"surface_eye_current",
                "SurfaceEyeAttributes",
                "models/qcm/surface_eye_current.hlsl",
                {"qcm_eye_types", "qcm_eye_optics", "qcm_eye_scatter"},
                false,
                false,
                "models/qcm/surface_eye_current_ray.hlsl"});
            bundle.models.push_back({"surface_thin_transmission",
                "SurfaceThinTransmissionAttributes",
                "models/qcm/surface_thin_transmission.hlsl",
                {"qcm_thin_surface", "qcm_thin_lighting"}});
            bundle.models.push_back({"surface_skin_f586_single_strict",
                "F586SAttributes",
                "models/f586/surface_skin_f586_single_strict.hlsl",
                {"qcm_skin_f586_postloop"}});
            bundle.models.push_back({"surface_skin_f586_multilayer",
                "F586MAttributes",
                "models/f586/surface_skin_f586_multilayer.hlsl",
                {"qcm_skin_f586_postloop"}});
            bundle.models.push_back({"surface_skin_f586_continuation",
                "SurfaceF586ContinuationAttributes",
                "models/f586/surface_skin_f586_continuation.hlsl",
                {"qcm_skin_f586_postloop"}});
            bundle.models.push_back({"surface_skin_f586",
                "SurfaceSkinF586Attributes",
                "models/f586/surface_skin_f586.hlsl",
                {"qcm_skin_f586_postloop"}});
            bundle.models.push_back({"surface_scope_optical",
                "SurfaceScopeOpticalAttributes",
                "models/qcm/surface_scope_optical.hlsl",
                {"qcm_oit", "qcm_scope_optical"}});
            bundle.models.push_back({"surface_eyelash_c1",
                "SurfaceEyelashC1Attributes",
                "models/qcm/surface_eyelash_c1.hlsl",
                {"qcm_eyelash_surface"}});
            bundle.models.push_back({"packed_lit",
                "PackedLitAttributes",
                "models/iw24/lit.hlsl",
                {},
                false,
                false,
                "models/iw24/lit_ray.hlsl"});
            bundle.models.push_back({"packed_native077",
                "PackedLitAttributes",
                "models/iw24/native077.hlsl",
                {"iw24_primary_brdf", "iw24_packed_native_types", "iw24_projected_weather"},
                false,
                false,
                "models/iw24/native077_ray.hlsl"});
            bundle.models.push_back({"packed_native_layered_transmission",
                "PackedLitAttributes",
                "models/iw24/native_layered_transmission.hlsl",
                {"iw24_primary_brdf", "iw24_packed_native_types", "iw24_transmission_primary"},
                false,
                false,
                "models/iw24/native_layered_transmission_ray.hlsl"});
            bundle.models.push_back({"packed_native_absorption_film",
                "PackedLitAttributes",
                "models/iw24/native_absorption_film.hlsl",
                {"iw24_primary_brdf", "iw24_packed_native_types", "iw24_thin_film_primary"},
                false,
                false,
                "models/iw24/native_absorption_film_ray.hlsl"});
            bundle.models.push_back({"packed_native_anisotropic_absorption",
                "PackedLitAttributes",
                "models/iw24/native_anisotropic_absorption.hlsl",
                {"iw24_primary_brdf", "iw24_packed_native_types", "iw24_anisotropic_absorption"},
                false,
                false,
                "models/iw24/native_anisotropic_absorption_ray.hlsl"});
            bundle.models.push_back({"packed_native_anisotropic",
                "PackedLitAttributes",
                "models/iw24/native_anisotropic.hlsl",
                {"iw24_primary_brdf", "iw24_packed_native_types", "iw24_anisotropic_primary"},
                false,
                false,
                "models/iw24/native_anisotropic_ray.hlsl"});
            bundle.models.push_back({"packed_native_thinfilm",
                "PackedLitAttributes",
                "models/iw24/native_thinfilm.hlsl",
                {"iw24_primary_brdf", "iw24_packed_native_types", "iw24_thin_film_primary"},
                false,
                false,
                "models/iw24/native_thinfilm_ray.hlsl"});
            bundle.models.push_back({"packed_native_scatter",
                "PackedLitAttributes",
                "models/iw24/native_scatter.hlsl",
                {"iw24_primary_brdf", "iw24_packed_native_types"},
                false,
                false,
                "models/iw24/native_scatter_ray.hlsl"});
            bundle.models.push_back({"packed_native_premultiplied",
                "PackedLitAttributes",
                "models/iw24/native_premultiplied.hlsl",
                {"iw24_primary_brdf", "iw24_packed_native_types"},
                false,
                false,
                "models/iw24/native_premultiplied_ray.hlsl"});
            bundle.models.push_back({"packed_native_weapon_pair",
                "PackedLitAttributes",
                "models/iw24/native_weapon_pair.hlsl",
                {"iw24_primary_brdf", "iw24_packed_native_types", "iw24_weapon_pair_primary", "iw24_thin_film_primary"},
                false,
                false,
                "models/iw24/native_weapon_pair_ray.hlsl"});
            bundle.models.push_back({"packed_native_weapon_anisotropic",
                "PackedLitAttributes",
                "models/iw24/native_weapon_anisotropic.hlsl",
                {"iw24_primary_brdf", "iw24_packed_native_types", "iw24_anisotropic_absorption"},
                false,
                false,
                "models/iw24/native_weapon_anisotropic_ray.hlsl"});
            bundle.models.push_back({"native_weapon_two_surface_lens",
                "iw24_WeaponTwoSurfaceAttributes",
                "models/iw24/native_weapon_two_surface_lens.hlsl",
                {"iw24_weapon_two_surface_primary"},
                false,
                false,
                "models/iw24/native_weapon_two_surface_lens_ray.hlsl"});
            bundle.models.push_back({"native_weapon_lens",
                "PackedLitAttributes",
                "models/iw24/native_weapon_lens.hlsl",
                {"iw24_primary_brdf", "iw24_packed_native_types", "iw24_weapon_optical_primary"},
                false,
                false,
                "models/iw24/native_weapon_lens_ray.hlsl"});
            bundle.models.push_back({"native_weapon_lens_front",
                "PackedLitAttributes",
                "models/iw24/native_weapon_lens_front.hlsl",
                {"iw24_primary_brdf", "iw24_packed_native_types", "iw24_weapon_optical_primary"},
                false,
                false,
                "models/iw24/native_weapon_lens_front_ray.hlsl"});
            bundle.models.push_back({"packed_native_transparent",
                "PackedLitAttributes",
                "models/iw24/native_transparent.hlsl",
                {"iw24_primary_brdf", "iw24_packed_native_types"},
                false,
                false,
                "models/iw24/native_transparent_ray.hlsl"});
            bundle.models.push_back({"packed_native_world976c",
                "PackedLitAttributes",
                "models/iw24/world_976c.hlsl",
                {"iw24_primary_brdf", "iw24_packed_native_types"},
                false,
                false,
                "models/iw24/world_976c_ray.hlsl"});
            bundle.models.push_back({"packed_native_world_b167",
                "PackedLitAttributes",
                "models/iw24/world_b167.hlsl",
                {"iw24_primary_brdf", "iw24_packed_native_types"},
                false,
                false,
                "models/iw24/world_b167_ray.hlsl"});
            bundle.models.push_back({"packed_native_absorption",
                "PackedLitAttributes",
                "models/iw24/native_absorption.hlsl",
                {"iw24_primary_brdf", "iw24_packed_native_types"},
                false,
                false,
                "models/iw24/native_absorption_ray.hlsl"});
            bundle.models.push_back({"packed_eye",
                "PackedEyeAttributes",
                "models/iw24/eye.hlsl",
                {"iw24_eye_types"},
                false,
                false,
                "models/iw24/eye_ray.hlsl"});
            bundle.models.push_back({"packed_eye_native",
                "PackedEyeAttributes",
                "models/iw24/eye_native.hlsl",
                {"iw24_eye_types", "iw24_primary_brdf", "qcm_eye_optics"},
                false,
                false,
                "models/iw24/eye_native_ray.hlsl"});
            return bundle;
        }();
        return value;
    }
}
