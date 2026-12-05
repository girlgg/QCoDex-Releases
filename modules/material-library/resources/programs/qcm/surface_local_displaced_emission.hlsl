/** @brief 以原切线基底和当前视向计算第二层文件定义的采样偏移。 */
float2 layer_emission_view_offset(Surface s, float strength) {
    // PS4957 %250-%266, %1369-%1403: facing only changes the cosine term.
    const float3 normal = s.raw_world_normal;
    const float3 tangent = s.world_tangent.xyz;
    const float3 bitangent = cross(normal, tangent) * s.world_tangent.w;
    const float facing = s.front_facing ? 1.0 : -1.0;
    const float cosine = dot(s.view_dir, normal) * facing;
    if (cosine <= 0.0) {
        return 0.0;
    }
    const float2 projected = -float2(dot(s.view_dir, tangent), dot(s.view_dir, bitangent)) / cosine;
    const float2 ratio = saturate((projected + 5.0) * 0.1);
    return (10.0 * ratio * ratio * (3.0 - 2.0 * ratio) - 5.0) * strength;
}

SurfaceLitAttributes evaluate_material(Surface s) {
    qcm_LocalLayerEmissions layer_emission_inputs = (qcm_LocalLayerEmissions)0;
    const bool image_displacement = (params.source_sample_policy & 16384u) != 0u;
    const bool view_offset = (params.source_sample_policy & 65536u) != 0u;
    if (image_displacement || view_offset) {
        float2 motion;
        bool motion_valid;
        if (image_displacement) {
            const float4 controls = params.layer_displacement_uv;
            const float2 lookup = s.uv * controls.zw + frame.map_time.z * controls.xy;
            motion = (sample_layer_displacement(lookup).rg * 2.0 - 1.0) * params.second_layer_displacement_scale;
            motion_valid = engine_layer_displacement_is_resident();
        } else {
            motion = layer_emission_view_offset(s, params.second_layer_view_offset);
            motion_valid = qcm_f323_finite3(s.raw_world_normal) && qcm_f323_finite4(s.world_tangent);
        }
        const qcm_F323Uv layer_uv = qcm_local_layer_uv(params.l1_words, params.l1_r89, s, 1u, s.uv, motion,
            image_displacement);
        const qcm_LocalUnitEmission layer_emission = qcm_local_unit_emission(params.l1_words.x, params.l1_r87.y,
            params.emissive_bit20_scale, params.emissive_scale, sample_l1_emission(layer_uv.value).rgb,
            layer_uv.valid, engine_l1_emission_is_resident());
        layer_emission_inputs.second = layer_emission.value;
        layer_emission_inputs.second_displacement = motion;
        layer_emission_inputs.valid = layer_emission.valid && motion_valid && qcm_f323_finite2(motion);
        layer_emission_inputs.second_active = true;
        if (params.layer_count == 3u) {
            const qcm_F323Uv third_uv = qcm_local_layer_uv(params.l2_words, params.l2_r89, s, 2u, s.uv);
            const qcm_LocalUnitEmission third_emission = qcm_local_unit_emission(params.l2_words.x, params.l2_r87.y,
                params.emissive_bit20_scale, params.emissive_scale, sample_l2_emission(third_uv.value).rgb,
                third_uv.valid, engine_l2_emission_is_resident());
            const float height = sample_l2_entity_height(s.uv).r;
            // PS09c0 %1045-%1106: Source8 supplies the reference height and R114 is sampled at primary UV.
            const float threshold = 1.0 - saturate(params.preview_third_layer_height);
            const float2 shape = qcm_f323_packed3(params.l2_r86.w).xy;
            const float half_width = min(0.5 * shape.x, 0.5 - abs(0.5 - threshold));
            const float ramp = half_width > 0.0 ? saturate((height - threshold + half_width) / (2.0 * half_width))
                : (height > threshold ? 1.0 : 0.0);
            const float ramp_profile = (4.0 * ramp) * (1.0 - ramp);
            layer_emission_inputs.third = third_emission.value;
            layer_emission_inputs.third_height_factor = saturate(qcm_map_layer_bits_pow(ramp_profile, shape.y));
            layer_emission_inputs.third_active = true;
            layer_emission_inputs.valid = layer_emission_inputs.valid && third_emission.valid &&
                engine_l2_entity_height_is_resident() && qcm_f323_finite(height);
        }
    }
    const float atlas_phase = frame.map_time.z * params.l0_atlas_rate + params.l0_atlas_phase;
    return qcm_evaluate_local_mfp_emission(s, layer_emission_inputs, atlas_phase);
}

[earlydepthstencil]
qcm_MfpMrtOutput fs_mfp_mrt(VertexOutput input, bool front_facing : SV_IsFrontFace,
    uint sample_index : SV_SampleIndex, uint primitive_index : SV_PrimitiveID) {
    if (!engine_visible_fragment(int2(input.clip_position.xy),sample_index,input.instance_index,primitive_index)) { discard; }
    Surface s=engine_surface_at_sample(input,front_facing,sample_index);
    return qcm_mfp_surface_mrt(s,evaluate_material(s));
}
