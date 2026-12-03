// Whole-u32 atomics preserve adjacent packed-bin carry and the prior word.
uint thin_packed_add(uint word, uint value) {
    uint previous;
    InterlockedAdd(engine_preparation_packed_bins[word], value, previous);
    return previous;
}
void thin_cutoff_min(uint pixel, uint cutoff) {
    uint previous;
    InterlockedMin(engine_preparation_overflow_cutoff[pixel], cutoff, previous);
}
// Bounded PS7af single-layer LOD0 entry. Its exact material route is active.
// Signed conversion uses the matched cached compiler profile: static inference,
// not a measurement of original game GPU execution. Whole material acceptance
// still includes the separately documented runtime and sparse-domain gaps.
// All scene/light/instance settings below are labelled preview inputs.

SurfaceThinTransmissionAttributes evaluate_material(Surface s) {
    precise float2 uv = qcm_thin_surface_uv(s.uv, params.r85, params.r89, params.scene_time);
    // Original implicitLOD s9/s11 selection. Dynamic filter/mip/bias is not
    // captured: the declaration documents the explicit preview SamplerState policy.
    precise float4 side = ((float4)(1.0));
    if ((params.r85.x & (1u << 14u)) != 0u) { side = sample_side(uv); }
    qcm_ThinSurfaceSamples samples = qcm_ThinSurfaceSamples_make(sample_color(uv), sample_normal(uv),
        sample_transmission(uv).rgb, side, sample_gate(s.uv).r);
    qcm_ThinSurfaceEvaluation evaluated = qcm_thin_surface_evaluate(params.c8, params.r85, params.r86,
        params.r87, params.r88, samples, s.raw_world_normal, s.world_tangent.xyz,
        s.world_tangent.w, s.front_facing, s.color.x);
    return SurfaceThinTransmissionAttributes_make(evaluated.attributes, evaluated.support.supported);
}

uint thin_flags() {
    return uint(preparation_params.vbt_flags);
}

bool thin_configuration() {
    uint flags = thin_flags();
    return float(flags) == preparation_params.vbt_flags
        && qcm_vbt_dense_configuration(64u, flags) && (flags & 32u) == 0u
        && preparation_params.depth_units_scale > 0.0
        && preparation_params.log_depth_abc.x >= 0.0
        && preparation_params.log_depth_abc.y > 0.0
        && preparation_params.log_depth_abc.z > 0.0;
}

int2 thin_scene_pixel(float2 sv_xy, uint2 raster_extent) {
    precise float2 viewport = ((float2)(engine_preparation_extent.viewport.xy));
    precise float2 scene_xy = sv_xy * viewport / ((float2)(raster_extent));
    return ((int2)(scene_xy));
}

float thin_depth(float3 world) {
    // Declared decoded preview quantity, not original t65/t122 or position.w.
    return engine_view_depth(world) * preparation_params.depth_units_scale;
}

float thin_coverage(SurfaceThinTransmissionAttributes a, Surface s, float2 sv_xy, uint2 raster_extent) {
    int2 pixel = thin_scene_pixel(sv_xy, raster_extent);
    precise float scene_world_depth = engine_scene_view_depth(pixel);
    precise float scene_depth = scene_world_depth;
    if (scene_world_depth < asfloat(0x7f7fffffu)) {
        scene_depth = scene_world_depth * preparation_params.depth_units_scale;
    }
    precise float fragment_depth = thin_depth(s.world_position);
    precise float instance_coverage = qcm_oit_instance_coverage(a.local.layer_coverage,
        params.instance_coverage, params.instance_soft_transition > 0.5,
        params.instance_threshold, params.instance_weight_scale);
    precise float fade = qcm_oit_depth_fade(scene_depth, fragment_depth, params.inverse_depth_width);
    // No decals/wetness/material replacement in this declared isolated scene.
    return (1.0 * instance_coverage) * fade;
}

// Native separate diffuse/specular endpoints, with real native t31 samples.
// R/I/W/J/C and main/visibility/shape are explicit prepared preview values;
// their original producers/frame values are not reconstructed by this entry.
struct ThinLightingResult {
    float3 rgb;
    // Only the finite width-prefix domain is newly qualified here.
    bool width_success;
    uint width_issues;
};

ThinLightingResult thin_lighting(Surface s, SurfaceThinTransmissionAttributes a, float coverage, float roughness, uint filtered_smoothness_word, qcm_ThinEnergy view_energy, float3 reflectance_rgb) {
    ThinLightingResult result = (ThinLightingResult)0;
    // Existing declared uniforms are explicitly authored selected-scale/width
    // endpoints. filtered_smoothness_word is from the same CURRENT PREVIEW
    // producer as environment roughness, not an original quad/MUFU/GPU word.
    // This helper is called only after the bounded MRT eligibility guards.
    qcm_ThinWidthWordResult width_tuple = qcm_thin_width_prefix_word(qcm_ThinWidthWordInput_make(
        asuint(params.light_smoothness_scale),
        filtered_smoothness_word,
        asuint(params.light_width_normalization),
        true, a.supported));
    result.width_issues = width_tuple.issues;
    if (!width_tuple.success || width_tuple.issues != 0u) {
        return result;
    }
    precise float nv = clamp(dot(a.local.world_normal, s.view_dir), 0.0, 1.0);
    qcm_ThinLightingResponse environment = qcm_thin_environment_response(nv, roughness, reflectance_rgb,
        view_energy, 0.0, 0.0, coverage, params.reflected_radiance,
        params.prepared_diffuse, params.diffuse_weight, params.diffuse_fill,
        params.additive_radiance);
    precise float nl = dot(params.main_direction, a.local.world_normal);
    precise float2 light_uv = qcm_thin_light_lut_uv(nl, asfloat(width_tuple.effective_word));
    precise float2 light_ab = brdf_energy_texture.SampleLevel(brdf_energy_sampler, light_uv, 0.0).rg;
    qcm_ThinLightingResponse coefficient = qcm_thin_main_response(a.local.world_normal, s.view_dir,
        params.main_direction, width_tuple, reflectance_rgb, a.local.micro_shadow,
        0.0, 0.0, params.light_cap_threshold, params.light_transverse_coefficient,
        params.selfvis_normalization, params.alternate_normalization > 0.5,
        view_energy.multiscatter, light_ab);
    qcm_ThinLightingResponse main = qcm_thin_apply_light(coefficient, params.main_radiance,
        params.main_visibility, coverage);
    qcm_ThinLightingResponse response = qcm_thin_add_responses(environment, main);
    result.rgb = qcm_thin_finish_material(response, thin_diffuse_color(a),
        params.instance_radiance_scale);
    result.width_success = true;
    return result;
}

void fs_preparation(VertexOutput input, bool front_facing : SV_IsFrontFace) {
    Surface s = engine_surface(input, front_facing);
    SurfaceThinTransmissionAttributes a = evaluate_material(s);
    precise float depth = thin_depth(s.world_position);
    precise float coverage = thin_coverage(a, s, input.clip_position.xy,
        engine_preparation_extent.grid.xy);
    if (!a.supported || !thin_configuration() || frame.light_count.y == 0u
        || depth * preparation_params.log_depth_abc.x + preparation_params.log_depth_abc.y <= 0.0) {
        discard;
    }
    precise float nv = clamp(dot(a.local.world_normal, s.view_dir), 0.0, 1.0);
    // Current isolated classification bit0 is explicitly off. No runtime
    // opacity/frame override is inferred. a_pre has no view specular energy.
    precise float alpha = qcm_vbt_prepass_alpha(coverage, a.local.transmission, nv, params.c8.y, params.c8.z);
    precise float z = qcm_vbt_log_depth(depth, preparation_params.log_depth_abc);
    qcm_VbtDeposit deposit = qcm_vbt_prepass_deposit(alpha, z, 64u);
    if (!deposit.enabled) { return; }
    uint2 grid = engine_preparation_extent.grid.xy;
    uint2 pixel = ((uint2)(input.clip_position.xy));
    if (any(pixel >= grid)) { discard; }
    uint flat = pixel.y * grid.x + pixel.x;
    // Per-pixel16 packed groups; original whole-word atomic wrapping and OLD
    // returns are preserved. Adjacent bins are not independent byte atomics.
    uint old0 = thin_packed_add(flat * 16u + deposit.groups.x, deposit.combined);
    uint old1 = old0;
    if (!deposit.same_group) {
        old1 = thin_packed_add(flat * 16u + deposit.groups.y, deposit.v1);
    }
    uint cutoff = qcm_vbt_overflow_candidate(deposit, old0, old1, 64u);
    if (cutoff < 64u) { thin_cutoff_min(flat, cutoff); }
}

struct ThinMrtOutput {
    float4 color : SV_Target0;
    float3 auxiliary : SV_Target1;
    float3 chroma : SV_Target2;
};

ThinMrtOutput fs_accumulation(VertexOutput input, bool front_facing : SV_IsFrontFace, uint sample_index : SV_SampleIndex) {
    Surface s = engine_surface(input, front_facing);
    SurfaceThinTransmissionAttributes a = evaluate_material(s);
    // Derivative is from signed geometric normal, before nonuniform discards;
    // final material mapped N only supplies view energy and native lighting.
    precise float3 ng = s.raw_world_normal * select(front_facing, 1.0, -1.0);
    qcm_OitFilteredMaterial filtered = qcm_oit_filtered_material(a.local.smoothness, ng, params.derivative_scale);
    precise float roughness = filtered.roughness;
    precise float nv = clamp(dot(a.local.world_normal, s.view_dir), 0.0, 1.0);
    precise float3 reflectance_rgb = qcm_thin_reflectance(a.local.encoded_reflectance, a.local.color);
    precise float2 view_uv = qcm_oit_brdf_uv(nv, asfloat(filtered.filtered_smoothness_word));
    precise float2 ab = brdf_energy_texture.SampleLevel(brdf_energy_sampler, view_uv, 0.0).rg;
    qcm_ThinEnergy energy = qcm_thin_energy(ab, reflectance_rgb);
    precise float depth = thin_depth(s.world_position);
    precise float coverage = thin_coverage(a, s, input.clip_position.xy,
        engine_preparation_extent.viewport.xy);
    if (!a.supported || !thin_configuration() || frame.light_count.y == 0u
        || frame.light_count.z != 4u || sample_index >= 4u
        || depth * preparation_params.log_depth_abc.x + preparation_params.log_depth_abc.y <= 0.0) {
        discard;
    }
    precise float z = qcm_vbt_log_depth(depth, preparation_params.log_depth_abc);
    // Original 7af multiplies pixel position by the declared raster scale;
    // here the common coherent 2x grid extent supplies that preview ratio.
    precise float2 ratio = ((float2)(engine_preparation_extent.grid.xy))
        / ((float2)(engine_preparation_extent.viewport.xy));
    uint2 pixel = ((uint2)(input.clip_position.xy * ratio));
    if (any(pixel >= engine_preparation_extent.grid.xy)) { discard; }
    qcm_VbtSampleCoordinates coordinates = qcm_vbt_sample_coordinates(pixel, z, 64u,
        1.0 / ((float2)(engine_preparation_extent.grid.xy)));
    precise float3 integral = engine_preparation_integral.SampleLevel(engine_preparation_volume_sampler, float3(coordinates.uv, coordinates.z), 0.0).rgb;
    // Water classification0 is the declared no-water preview, not a recovered
    // original classification/texture. No absent-VBT K=1 path is provided.
    precise float3 k = qcm_vbt_terminal_k(integral, coordinates.z, 64u, depth,
        0u, 0.0, thin_flags(), 0.0);
    precise float3 angular = qcm_thin_surface_angular_transmission(a.local.transmission,
        a.local.world_normal, s.view_dir, params.c8.y);
    precise float opacity = qcm_oit_lit_opacity(coverage, angular, energy.specular, a.local.additional_lobe);
    ThinLightingResult lit = thin_lighting(s, a, coverage, roughness,
        filtered.filtered_smoothness_word, energy, reflectance_rgb);
    // Existing production failure policy: discard means missing contribution.
    // No shared status/error encoding exists in this three-optical-MRT route.
    if (!lit.width_success || lit.width_issues != 0u) { discard; }
    // Native terminal C8.z13 suppresses Target0 RGB while retaining its alpha
    // and the optical statistics in the companion accumulation target.
    qcm_OitAccumulation encoded = qcm_oit_accumulate(lit.rgb, k, opacity,
        (params.c8.z & (1u << 13u)) != 0u);
    ThinMrtOutput output = (ThinMrtOutput)0;
    output.color = encoded.color;
    output.auxiliary = encoded.auxiliary;
    // The isolated scene has no colored optical contributors. This explicit
    // empty target is not a recovered arbitrary game's chroma accumulator.
    output.chroma = ((float3)(0.0));
    return output;
}