// Source-qualified local direction/reflection with explicit studio illumination.
// Source-qualified single or dual directional kernels feed both light paths.
// Native scene replacements and analytic lamp cap/width integration stay separate.
SurfaceLitAttributes evaluate_material(Surface s) {
    const bool dual_direction = params.source_native_lighting_profile == 3u;
    const bool single_direction = params.source_native_lighting_profile == 8u;
    const bool product_order_gloss = (params.source_sample_policy & 256u) != 0u;
    qcm_LocalUnitEmission emission = {float3(0.0, 0.0, 0.0), true};
    if ((params.l0_words.x & 512u) != 0u) {
        qcm_F323Uv uv = qcm_local_layer_uv(params.l0_words, params.l0_r89, s, 0u, s.uv);
        emission = qcm_local_unit_emission(params.l0_words.x, params.l0_r87.y,
            params.emissive_bit20_scale, params.emissive_scale, sample_l0_emission(uv.value).rgb,
            uv.valid, engine_l0_emission_is_resident());
    }
    SurfaceLitAttributes a = qcm_local_layers_evaluate(s, false, emission.value, product_order_gloss);
    a.material_valid = a.material_valid && emission.valid && (single_direction || dual_direction);
    if (dual_direction) {
        a.directional_gain = params.source_native_directional_gain;
        a.primary_smoothness_scale = params.source_native_primary_smoothness_scale;
    }
    if ((params.l0_words.y&0x40000u)!=0u) {
        qcm_F323Uv uv=qcm_local_layer_uv(params.l0_words, params.l0_r89, s, 0u, s.uv);
        // Uniform feature branch; sample before any varying validity return.
        float4 direction_sample=sample_l0_direction(uv.value);
        precise float sign=select(!s.front_facing&&((params.prefix.y&4096u)!=0u),-1.0,1.0);
        precise float3 tangent=s.world_tangent.xyz*sign;
        precise float3 bitangent=(cross(s.raw_world_normal,s.world_tangent.xyz)*s.world_tangent.w)*sign;
        qcm_r84_Directions directions=qcm_r84_directions(direction_sample,params.l0_r93.x,
            a.normal,tangent,bitangent,dual_direction ? asfloat(params.r84_prefix9.w) : 0.0);
        qcm_r84_Vector reflection=qcm_r84_reflection(directions,a.normal,-s.view_dir);
        a.material_valid=a.material_valid&&uv.valid&&engine_l0_direction_is_resident()
            &&directions.issues==0u&&reflection.issues==0u;
        if (a.material_valid) {
            a.environment_reflection=float4(reflection.value,1.0);
            a.directional_enabled = true;
            a.directional_first = float4(directions.first, directions.b);
            a.directional_second = directions.second;
        }
    }
    return a;
}
