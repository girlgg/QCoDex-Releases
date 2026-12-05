// Source-local directional material response and screen diffusion.
// Original scene/instance/weather overlays are outside this authored request;
// the provider qualifies that request and the complete enabled source inputs.
SurfaceLitAttributes evaluate_material(Surface s) {
    uint4 words[3] = {params.l0_words,params.l1_words,params.l2_words};
    uint4 r86[3] = {params.l0_r86,params.l1_r86,params.l2_r86};
    uint4 r89[3] = {params.l0_r89,params.l1_r89,params.l2_r89};
    float4 samples[3] = {float4(0.0,0.0,0.0,0.0),float4(0.0,0.0,0.0,0.0),float4(0.0,0.0,0.0,0.0)};
    bool resident[3] = {false,false,false};
    for (uint k = 0u; k < min(params.layer_count,3u); ++k) {
        if ((words[k].y & 0x1000u) == 0u || (words[k].x & 0x10000u) == 0u
            || (r86[k].z & 0x00ff0000u) == 0u) { continue; }
        float2 source_uv = (words[k].x & 0x200000u) != 0u ? s.uv_layers[1] : s.uv;
        qcm_F323Uv uv = qcm_local_layer_uv(words[k], r89[k], s, k, source_uv);
        if (k == 0u) { samples[k] = sample_l0_mfp(uv.value); resident[k] = engine_l0_mfp_is_resident(); }
        else if (k == 1u) { samples[k] = sample_l1_mfp(uv.value); resident[k] = engine_l1_mfp_is_resident(); }
        else { samples[k] = sample_l2_mfp(uv.value); resident[k] = engine_l2_mfp_is_resident(); }
    }
    bool product_order_gloss = (params.source_sample_policy & 256u) != 0u;
    SurfaceLitAttributes a = qcm_local_layers_evaluate_screen(s,samples,resident,true,product_order_gloss);
    a.material_valid = a.material_valid && params.preview_mfp_phase_policy == 1u;
    bool dual_direction = params.source_native_lighting_profile == 3u;
    bool single_direction = params.source_native_lighting_profile == 8u;
    a.material_valid = a.material_valid && (dual_direction || single_direction);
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
        // 4f0c uses the R84/R93 shift alone for both consumers.
        float direction_offset = dual_direction ? asfloat(params.r84_prefix9.w) : 0.0;
        qcm_r84_Directions directions = qcm_r84_directions(direction_sample, params.l0_r93.x,
            a.normal, tangent, bitangent, direction_offset);
        qcm_r84_Vector reflection = qcm_r84_reflection(directions, a.normal, -s.view_dir);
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

// The actual material evaluator above owns the native local fields.
[earlydepthstencil]
qcm_MfpMrtOutput fs_mfp_mrt(VertexOutput input, bool front_facing : SV_IsFrontFace,
    uint sample_index : SV_SampleIndex, uint primitive_index : SV_PrimitiveID) {
    if (!engine_visible_fragment(int2(input.clip_position.xy),sample_index,input.instance_index,primitive_index)) { discard; }
    Surface s = engine_surface_at_sample(input,front_facing,sample_index);
    return qcm_mfp_surface_mrt(s,evaluate_material(s));
}
