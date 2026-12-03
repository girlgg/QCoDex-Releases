// Formal Ghost 888fa18 layer-local preview.
// The exact rule validates one or two native records. This file does not
// reconstruct global lighting, final MRT RGB or the unresolved side/MFP path.

SurfaceLitAttributes layered_base_material(Surface s) {
    SurfaceLitAttributes a = surface_lit_defaults(s);
    a.material_valid = false;
    if (params.layer_count < 1.0 || params.layer_count > 2.0) { return a; }

    qcm_surface_lay_Layer acc = qcm_surface_lay_Layer_make(
        float3(0.0, 0.0, 0.0), 0.0, 0.0, float2(0.0, 0.0), 0.0, float3(0.0, 0.0, 0.0));
    bool valid = true;
    bool base = false;

    if (qcm_surface_lay_layer_active_bit(params.l0_words, 12u)) {
        precise float2 uv0 = s.uv * params.l0_uv.xy + params.l0_uv.zw;
        uint flags = params.l0_words.x;
        float4 c = float4(1.0, 1.0, 1.0, 1.0);
        float4 n = float4(0.0, 0.5, 1.0, 0.5);
        float4 t = float4(1.0, 1.0, 1.0, 1.0);
        if (qcm_surface_lay_bit(flags, 7u)) {
            c = sample_l0_color(uv0);
            valid = valid && engine_l0_color_is_resident();
        }
        if (qcm_surface_lay_bit(flags, 8u)) {
            n = sample_l0_normal(uv0);
            valid = valid && engine_l0_normal_is_resident();
        }
        if (qcm_surface_lay_bit(flags, 12u)) {
            t = sample_l0_tint_mask(uv0);
            valid = valid && engine_l0_tint_mask_is_resident();
        }
        acc = qcm_surface_lay_layer_local(
            params.l0_words, params.l0_r86, params.l0_r87, params.l0_r88, params.l0_r89,
            c, n, t, float4(0.0, 0.0, 0.0, 0.0), true);
        base = true;

        // Provider demand is base="always": the exact-hash rule binds this
        // gate even when its sampled result has no later-layer RGB consumer.
        precise float gate = sample_l0_gate(s.uv).r;
        precise float mask = 1.0;
        if (qcm_surface_lay_bit(flags, 10u)) {
            mask = sample_l0_mask(uv0).r;
            valid = valid && engine_l0_mask_is_resident();
        }
        precise float weight0 = qcm_surface_lay_layer_weight(
            s, flags, 0u, gate, mask,
            params.layer_weight_scale, params.layer_weight_operation, params.layer_weight_scope);
        valid = valid && engine_l0_gate_is_resident()
            && isfinite(gate) && isfinite(mask) && isfinite(weight0);
        // Only the verified COLOR output consumes the layer weight.
        acc.rgb *= weight0;
    }

    if (params.layer_count > 1.0 && qcm_surface_lay_layer_active_bit(params.l1_words, 12u)) {
        precise float2 uv1 = s.uv * params.l1_uv.xy + params.l1_uv.zw;
        uint flags = params.l1_words.x;
        float4 c = float4(1.0, 1.0, 1.0, 1.0);
        float4 n = float4(0.0, 0.5, 1.0, 0.5);
        float4 t = float4(1.0, 1.0, 1.0, 1.0);
        if (qcm_surface_lay_bit(flags, 7u)) {
            c = sample_l1_color(uv1);
            valid = valid && engine_l1_color_is_resident();
        }
        if (qcm_surface_lay_bit(flags, 8u)) {
            n = sample_l1_normal(uv1);
            valid = valid && engine_l1_normal_is_resident();
        }
        if (qcm_surface_lay_bit(flags, 12u)) {
            t = sample_l1_tint_mask(uv1);
            valid = valid && engine_l1_tint_mask_is_resident();
        }
        qcm_surface_lay_Layer l1 = qcm_surface_lay_layer_local(
            params.l1_words, params.l1_r86, params.l1_r87, params.l1_r88, params.l1_r89,
            c, n, t, float4(0.0, 0.0, 0.0, 0.0), false);
        precise float gate = sample_l1_gate(s.uv).r;
        precise float mask = 1.0;
        if (qcm_surface_lay_bit(flags, 10u)) {
            mask = sample_l1_mask(uv1).r;
            valid = valid && engine_l1_mask_is_resident();
        }
        precise float weight1 = qcm_surface_lay_layer_weight(
            s, flags, 1u, gate, mask,
            params.layer_weight_scale, params.layer_weight_operation, params.layer_weight_scope);
        valid = valid && engine_l1_gate_is_resident()
            && isfinite(gate) && isfinite(mask) && isfinite(weight1);
        acc = qcm_surface_lay_layer_blend_all(acc, l1, flags, weight1);
    }

    a.albedo = acc.rgb;
    a.reflectance = acc.s;
    a.smoothness = acc.g;
    a.occlusion = acc.o;
    a.emissive = float3(0.0, 0.0, 0.0);
    a.opacity = 1.0;
    a.coverage = 1.0;
    a.transmittance = float3(0.0, 0.0, 0.0);
    if (valid && base) {
        if (params.ps582_normal_frame != 1u) { return a; }
        qcm_Ps582NormalGate preview_gate = qcm_Ps582NormalGate_make(1u, 1u, 2u);
        qcm_Ps582NormalGate source_word_gate = qcm_Ps582NormalGate_make(1u, 1u, 1u);
        qcm_Ps582NormalFrameResult normal_frame = qcm_ps582_normal_frame(qcm_Ps582NormalFrameInputs_make(
            acc.xy, s.raw_world_normal, s.world_tangent,
            select(s.front_facing, 1u, 0u), params.c8.y,
            preview_gate, preview_gate, preview_gate, preview_gate, source_word_gate));
        valid = normal_frame.computed == 1u && normal_frame.issues == 0u;
        if (valid) { a.normal = normal_frame.world_normal; }
    }
    a.material_valid = valid;
    return a;
}

SurfaceLitAttributes evaluate_material(Surface s) {
    return layered_base_material(s);
}
