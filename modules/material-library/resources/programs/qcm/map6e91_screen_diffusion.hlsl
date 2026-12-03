SurfaceLitAttributes evaluate_material(Surface s) {
    qcm_Map6e91LayerSample layer_samples[4];
    SurfaceLitAttributes material = qcm_map6e91_evaluate(s, layer_samples);
    const float3 base_diffuse = surface_lit_diffuse(material);
    material.material_valid = material.material_valid &&
        params.layer_count >= 1u && params.layer_count <= 4u &&
        params.preview_mfp_phase_policy == 1u;
    qcm_apply_classified_weather(s, params.prefix, params.l0_words.x,
        params.source_classified_weather_depth_filter, material);
    if (!material.material_valid) {
        return material;
    }

    float3 accumulated_mfp = 0.0;
    for (uint layer = 0u; layer < params.layer_count; ++layer) {
        const qcm_Map6e91LayerSample input = layer_samples[layer];
        if ((input.flags & 0x10000u) == 0u) {
            continue;
        }
        // %1436/%1444–1448 读取本层图像和原 R86 系列倍率。
        float4 sample_value;
        bool resident;
        if (layer == 0u) {
            sample_value = sample_l0_mfp(input.uv);
            resident = engine_l0_mfp_is_resident();
        } else if (layer == 1u) {
            sample_value = sample_l1_mfp(input.uv);
            resident = engine_l1_mfp_is_resident();
        } else if (layer == 2u) {
            sample_value = sample_l2_mfp(input.uv);
            resident = engine_l2_mfp_is_resident();
        } else {
            sample_value = sample_l3_mfp(input.uv);
            resident = engine_l3_mfp_is_resident();
        }
        const float3 layer_mfp = qcm_map_local_mfp(uint4(input.flags, 0u, 0u, 0u), input.coefficient, sample_value);
        material.material_valid = material.material_valid && resident && qcm_f323_finite3(layer_mfp);
        accumulated_mfp = qcm_lay_mfp_fold(accumulated_mfp, layer_mfp, input.flags, input.weight);
    }

    // %2962–2983 按 C8.X17 使用同一局部漫反射给累积结果着色。%1872 保留首层单位 presence。
    material.screen_mean_free_path = qcm_map_post_aggregate_mfp(base_diffuse, params.prefix, accumulated_mfp);
    material.screen_mfp_presence = 1.0;
    material.material_valid = material.material_valid && qcm_f323_finite3(material.screen_mean_free_path);
    surface_lit_native_local_inputs(material, params.source_native_lighting_profile,
        params.source_native_view_energy_compensation != 0u);
    return material;
}

/** @brief 由当前实际光栅样本发布 PS6E91 源局部扩散输入。 */
[earlydepthstencil]
qcm_MfpMrtOutput fs_mfp_mrt(VertexOutput input, bool front_facing : SV_IsFrontFace,
    uint sample_index : SV_SampleIndex, uint primitive_index : SV_PrimitiveID) {
    if (!engine_visible_fragment(int2(input.clip_position.xy), sample_index, input.instance_index, primitive_index)) {
        discard;
    }
    const Surface s = engine_surface_at_sample(input, front_facing, sample_index);
    return qcm_mfp_surface_mrt(s, evaluate_material(s));
}
