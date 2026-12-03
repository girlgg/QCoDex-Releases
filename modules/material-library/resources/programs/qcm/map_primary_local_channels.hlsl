// File-owned static local UVs with source-qualified secondary selection.
// The provider qualifies the primary/secondary UV and normal-frame inputs,
// operands and active local outputs; scene lighting is authored here.
float2 primary_local_uv(float2 raw, uint4 words, uint4 r86, uint4 r89) {
    float3 scale_angle = qcm_map_layer_packed3(words.z);
    return qcm_material_uv_ordered(raw, scale_angle.xy, scale_angle.z,
        qcm_map_half2(words.w), qcm_map_half2(r89.w),
        float2(float((r86.x >> 16u) & 255u), float(r86.x >> 24u)), 0.0, false);
}

qcm_map_layer primary_local_later(Surface s, uint ordinal, uint4 words,
    uint4 r86, uint4 r87, uint4 r88, uint4 r89, inout bool valid, out float weight) {
    qcm_map_six_demand demand = qcm_map_layer_six_demand(words, ordinal);
    weight = 0.0;
    // The qualified native carry modes have no local output dependency.
    // Retain descriptor/source validation without fetching unused pixels.
    if (!demand.weight) { return (qcm_map_layer)0; }
    float2 seed = qcm_map_layer_source_uv(s, words, ordinal, 0u);
    float2 uv = primary_local_uv(seed, words, r86, r89);
    float2 dx = ddx(uv), dy = ddy(uv), gate_dx = ddx(s.uv), gate_dy = ddy(s.uv);
    float gate = 1.0;
    bool gate_resident = false;
    if (ordinal == 1u) {
        gate = sample_l1_gate_grad(s.uv, gate_dx, gate_dy).r;
        gate_resident = engine_l1_gate_is_resident();
    } else if (ordinal == 2u) {
        gate = sample_l2_gate_grad(s.uv, gate_dx, gate_dy).r;
        gate_resident = engine_l2_gate_is_resident();
    } else {
        gate = sample_l3_gate_grad(s.uv, gate_dx, gate_dy).r;
        gate_resident = engine_l3_gate_is_resident();
    }
    weight = qcm_map_layer_color_weight(s.color, words.x, ordinal, gate, 1u);
    valid = valid && gate_resident && isfinite(gate) && isfinite(weight) && all(isfinite(uv));
    float4 colour = 1.0, normal = float4(0.0, 0.5, 1.0, 0.5), tint = 1.0;
    if (demand.colour) {
        if (ordinal == 1u) { colour = sample_l1_color_grad(uv, dx, dy); valid = valid && engine_l1_color_is_resident(); }
        else if (ordinal == 2u) { colour = sample_l2_color_grad(uv, dx, dy); valid = valid && engine_l2_color_is_resident(); }
        else { colour = sample_l3_color_grad(uv, dx, dy); valid = valid && engine_l3_color_is_resident(); }
    }
    if (demand.normal) {
        if (ordinal == 1u) { normal = sample_l1_normal_grad(uv, dx, dy); valid = valid && engine_l1_normal_is_resident(); }
        else if (ordinal == 2u) { normal = sample_l2_normal_grad(uv, dx, dy); valid = valid && engine_l2_normal_is_resident(); }
        else { normal = sample_l3_normal_grad(uv, dx, dy); valid = valid && engine_l3_normal_is_resident(); }
    }
    if (demand.tint) {
        if (ordinal == 1u) { tint = sample_l1_tint_mask_grad(uv, dx, dy); valid = valid && engine_l1_tint_mask_is_resident(); }
        else if (ordinal == 2u) { tint = sample_l2_tint_mask_grad(uv, dx, dy); valid = valid && engine_l2_tint_mask_is_resident(); }
        else { tint = sample_l3_tint_mask_grad(uv, dx, dy); valid = valid && engine_l3_tint_mask_is_resident(); }
    }
    float mask = 1.0, height = 0.0;
    if (demand.weight && qcm_map_layer_bit(words.x, 10u)) {
        if (ordinal == 1u) { mask = sample_l1_mask_grad(uv, dx, dy).r; valid = valid && engine_l1_mask_is_resident(); }
        else if (ordinal == 2u) { mask = sample_l2_mask_grad(uv, dx, dy).r; valid = valid && engine_l2_mask_is_resident(); }
        else { mask = sample_l3_mask_grad(uv, dx, dy).r; valid = valid && engine_l3_mask_is_resident(); }
    }
    if (demand.weight && qcm_map_layer_bit(words.x, 11u)) {
        if (ordinal == 1u) { height = sample_l1_height_grad(uv, dx, dy).r; valid = valid && engine_l1_height_is_resident(); }
        else if (ordinal == 2u) { height = sample_l2_height_grad(uv, dx, dy).r; valid = valid && engine_l2_height_is_resident(); }
        else { height = sample_l3_height_grad(uv, dx, dy).r; valid = valid && engine_l3_height_is_resident(); }
    }
    weight = qcm_map_layer_weight_fold(weight, words.x, mask, height, r86.w);
    valid = valid && isfinite(mask) && isfinite(height) && isfinite(weight);
    qcm_map_layer local = qcm_map_layer_local(words, r86, r87, r88, r89,
        colour, normal, tint, float4(0.0, 0.0, 0.0, 0.0));
    return qcm_map_layer_source_frame(local, words, s.normal_transforms[0], ordinal, 0u);
}

SurfaceLitAttributes evaluate_material(Surface s) {
    SurfaceLitAttributes result = surface_lit_defaults(s);
    result.material_valid = false;
    if (!engine_source_record_validated() || !qcm_map_layer_bit(params.l0_words.y, 12u)
        || params.layer_count < 1.0 || params.layer_count > 4.0) { return result; }

    uint flags = params.l0_words.x;
    float2 uv = primary_local_uv(s.uv, params.l0_words, params.l0_r86, params.l0_r89);
    if (!all(isfinite(uv))) { return result; }
    float2 dx = ddx(uv), dy = ddy(uv);
    float4 colour = 1.0;
    float4 normal = float4(0.0, 0.5, 1.0, 0.5);
    float4 tint = 1.0;
    float4 emission = 0.0;
    bool valid = true;
    if ((flags & 128u) != 0u) {
        colour = sample_l0_color_grad(uv, dx, dy);
        valid = valid && engine_l0_color_is_resident();
    }
    if ((flags & 256u) != 0u) {
        normal = sample_l0_normal_grad(uv, dx, dy);
        valid = valid && engine_l0_normal_is_resident();
    }
    // The base mask also feeds normal-only smoothness remapping.
    if (qcm_map_layer_six_demand(params.l0_words, 0u).tint) {
        tint = sample_l0_tint_mask_grad(uv, dx, dy);
        valid = valid && engine_l0_tint_mask_is_resident();
    }
    // The source qualifier establishes zero authored RGB before admitting active R73.
    if ((flags & 512u) != 0u) {
        emission = sample_l0_emissive_grad(uv, dx, dy);
        valid = valid && engine_l0_emissive_is_resident();
    }

    // Ordinal zero selects unit blend weight and identity normal frame.
    qcm_map_layer local = qcm_map_layer_local(
        params.l0_words, params.l0_r86, params.l0_r87, params.l0_r88, params.l0_r89,
        colour, normal, tint, emission);
    [unroll] for (uint ordinal = 1u; ordinal < 4u; ++ordinal) {
        uint4 words = ordinal == 1u ? params.l1_words : ordinal == 2u ? params.l2_words : params.l3_words;
        if (params.layer_count > float(ordinal) + 0.5 && qcm_map_layer_bit(words.y, 12u)) {
            uint4 r86 = ordinal == 1u ? params.l1_r86 : ordinal == 2u ? params.l2_r86 : params.l3_r86;
            uint4 r87 = ordinal == 1u ? params.l1_r87 : ordinal == 2u ? params.l2_r87 : params.l3_r87;
            uint4 r88 = ordinal == 1u ? params.l1_r88 : ordinal == 2u ? params.l2_r88 : params.l3_r88;
            uint4 r89 = ordinal == 1u ? params.l1_r89 : ordinal == 2u ? params.l2_r89 : params.l3_r89;
            float weight = 0.0;
            qcm_map_layer later = primary_local_later(s, ordinal, words, r86, r87, r88, r89, valid, weight);
            // Keep the continuous source weight, including values below 1/255.
            local = qcm_map_layer_blend(local, later, words.x, weight);
        }
    }
    // The geometry normal follows the rasterized face. Tangent axes retain
    // their orientation unless the file prefix requests a backface flip.
    result = qcm_map_layer_surface_output(s, local, params.prefix_words, 1u,
        float3(0.0, 0.0, 0.0), (SurfaceLitSide)0);
    result.material_valid = valid && all(isfinite(local.rgb)) && isfinite(local.s)
        && isfinite(local.g) && all(isfinite(local.xy)) && isfinite(local.o)
        && all(isfinite(local.e)) && all(isfinite(result.normal));
    if (params.source_direct_burley != 0u) {
        float4 transport = sample_l0_side_grad(uv, dx, dy);
        float3 diffuse = qcm_map_material_diffuse(local);
        float3 mfp = qcm_map_material_mfp(diffuse, params.l0_words, params.l0_r86, params.prefix_words,
            transport, true);
        result.direct_back_transmission = qcm_map_direct_burley(diffuse, mfp, params.l0_words, params.l0_r87,
            transport);
        result.material_valid = result.material_valid && engine_l0_side_is_resident() && all(isfinite(transport))
            && all(isfinite(mfp)) && all(isfinite(result.direct_back_transmission));
    }
    qcm_apply_classified_weather(s, params.prefix_words, params.l0_words.x,
        params.source_classified_weather_depth_filter, result);
    return result;
}
